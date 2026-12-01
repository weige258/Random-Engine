#pragma once

#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <mutex>

namespace RandomEngine::Core::Jobs::Sync
{
    /**
     * @brief 一个 JobSystem 内「等一批任务到齐」的完成同步点（CPU 侧配额）
     *
     * 机制是 fence（单调轮次 + 配额耗尽），用法是 join：N 个生产者各自 Arrive，
     * 协调点 Wait 收口。不是 std::barrier —— 到达者永不等待，等待者不是参与者。
     *
     * 本类 final、无虚函数、按值持有。要加语义请组合它，不要继承：
     * 它是热路径件（Arrive 每帧每 worker 都调），vtable 与间接寻址都不该出现在这里。
     * GPU 侧的 Fence / Semaphore 属于 RHI 的另一层抽象，不共享本类。
     *
     * 上层那些「fix fence / render start fence / mesh commit fence / draw fence」
     * 不是子类，是【同一个类型的不同实例】：
     *   - 只有一个同步点（FixUpdate 每步一道）→ 直接持有一个本类成员
     *   - 多个阶段（渲染）→ BaseJobFenceChain<RenderPhase>，按阶段枚举索引
     * 想给某个实例加名字，用类型别名或枚举索引，不要派生新类型。
     *
     * 三条不变式（全部正确性的来源）：
     *  A. Epoch / Remaining / Outcome 同处一个原子字。Arm 换轮时「写满剩余 + Pending
     *     + Epoch+1」是一次 store，旧轮迟到者整字 CAS 必失败 → 换轮无 ABA
     *  B. 「最后一个到达」与「写 Reached」是同一次 CAS，不存在「剩余 0 但仍 Pending」
     *  C. 收口只在 Pending 上生效且带轮次比对；一轮只有一个确定结局，
     *     不越过 Arm 落到下一轮（无参 Break/Disarm 是关停专用例外，见下）
     *
     * 硬契约（违反即死锁或静默撕裂）：
     *  1. 归属唯一 JobSystem，作为 private 成员；public 接口不出现本类型
     *  2. Arrive 永不等待：单次无锁 CAS，仅确有等待者时才持锁通知一次
     *  3. Wait 只由协调点（Stepper / 呈现线程）调用；worker 绝不 Wait、绝不自旋
     *  4. 每一轮都必须能收口：扩缩容 / Shutdown 一律先 Break 再停线程，否则 join 永挂
     *  5. 热路径零虚调用
     *  6. 不同步就不 Arm：构造态是 Disarmed，不 Arm 的系统天然 pass-through，
     *     不需要 Mode 开关。但【运行期从「同步」切到「不同步」】必须显式
     *     DisarmCurrent() / Disarm(epoch)，否则已卡在 Wait 的协调点永不释放
     *  7. 只管 CPU 侧配额，GPU 时间线在并列另一层
     *
     * 不内建超时：阶段不可跳过，等待默认无限、只由 Break 中断。
     * 真需要「超时后用旧数据降级」的场合，由上层协调点自己计时，超时后调
     * Break(epoch) 收口 —— 内核只回答到没到齐，不写结局、不做降级记账。
     *
     * 【用在哪里】这是本类最重要的一条使用约束：
     * 只用于「必须等一批 CPU 任务全部写完才能继续」的边，典型是渲染的
     * 并行录制 → vkQueueSubmit：录制 job 全部到齐才允许提交。
     * 不要用它给 FixUpdate 的步进线加闸。StepLine 一旦被闸住，全体 worker
     * 的积压会在同一步归零，ScaleController 的 D 项（排水抑制扩容）与
     * AIMD 快速缩容会把这种「同步伪信号」当成「系统回血」：真过载时抑制
     * 扩容，空闲时又触发缩容-反弹震荡。它依赖的前提正是「worker 各自
     * 追赶 m_step_target、互不等待」，加闸等于拆掉这个反馈。
     */
    class BaseQuorumFence final
    {
    public:
        using Count = std::uint64_t;
        using Epoch = std::uint64_t;

        // 三种确定结局。没有 TimedOut：超时由调用方转成 Broken
        enum class Result : std::uint8_t
        {
            Disarmed, // 本轮作废：未武装 / 被 Disarm / 切到资源屏障
            Reached,  // 配额到齐，正常放行
            Broken    // 被 Break 打断，或本轮已被下一轮顶替（契约违反）
        };

    private:
        // ===== 64 位打包字 =====
        //   bit 63..26  Epoch     38 位  轮次编号，永不回退
        //   bit 25..3   Remaining 23 位  本轮还差多少到达（倒计数）
        //   bit 2..0    Outcome    3 位  轮次结局
        // 用「剩余数」而非「已到达 + 独立 target」，热路径完全不读外部 target，
        // 判定开闸只看本轮字里那份，不会误读别轮配额。
        // 配额量级：FixUpdate 的 quorum 是 worker 数（≤16），渲染录制阶段是
        // 该阶段派发的 job 数（十~百），23 位 838 万已有五个数量级余量；
        // 而 Epoch 耗尽必须停全部 worker 才能 HardResetEpoch，代价高得多，
        // 所以位数优先给轮次：38 位 @720 轮/秒 ≈ 12.1 年。
        using Word = std::uint64_t;

        static constexpr Word kOutcomeBits = 3;
        static constexpr Word kRemainingBits = 23;
        static constexpr Word kOutcomeMask = (Word{1} << kOutcomeBits) - 1;
        static constexpr Word kRemainingMask = (Word{1} << kRemainingBits) - 1;
        static constexpr Word kEpochShift = kOutcomeBits + kRemainingBits;

        static constexpr Count kMaxCount = kRemainingMask;
        static constexpr Epoch kMaxEpoch = (Word{1} << (64 - kEpochShift)) - 1;

        // Pending 只在轮内存在；Disarmed（本轮作废）与 Broken（系统要停）必须分开
        enum class Outcome : std::uint8_t
        {
            Pending = 0,
            Reached = 1,
            Broken = 2,
            Disarmed = 3
        };

        static constexpr Word Pack(Epoch e, Count r, Outcome o) noexcept
        {
            return (static_cast<Word>(e) << kEpochShift) | ((static_cast<Word>(r) & kRemainingMask) << kOutcomeBits) | static_cast<Word>(o);
        }
        static constexpr Epoch EpochOf(Word w) noexcept { return w >> kEpochShift; }
        static constexpr Count RemainingOf(Word w) noexcept
        {
            return (w >> kOutcomeBits) & kRemainingMask;
        }
        static constexpr Outcome OutcomeOf(Word w) noexcept
        {
            return static_cast<Outcome>(w & kOutcomeMask);
        }
        // 只换结局位，剩余数与 Epoch 原样保留
        static constexpr Word WithOutcome(Word w, Outcome o) noexcept
        {
            return (w & ~kOutcomeMask) | static_cast<Word>(o);
        }

        static constexpr Result MapOutcome(Outcome o) noexcept
        {
            switch (o)
            {
            case Outcome::Reached:
                return Result::Reached;
            case Outcome::Broken:
                return Result::Broken;
            default:
                return Result::Disarmed;
            }
        }

        // 初始态：Epoch 0、无剩余、Disarmed（未武装，等待不会挡人）
        std::atomic<Word> m_state{Pack(0, 0, Outcome::Disarmed)};
        std::atomic<Count> m_waiters{0}; // 无等待者时 Arrive 连通知都省掉

        mutable std::mutex m_mutex;
        mutable std::condition_variable m_cv;

        // 安全网：正常唤醒靠锁内 notify，这里只兜住「未来改动漏了通知」，
        // 不至于永久挂死。1s 是兜底频率，不是超时语义
        static constexpr std::chrono::milliseconds kSafetySlice{1000};

        [[nodiscard]] Outcome OutcomeNow() const noexcept
        {
            return OutcomeOf(m_state.load(std::memory_order_acquire));
        }

        // ===== 收口原语：纯 CAS，绝不碰 m_mutex =====
        // 拆成「改状态」与「发通知」两层，是为了让 Await 能在持有 m_mutex 时
        // 安全收口（否则 NotifyWaiters 再拿同一把锁会自锁）。

        // 收口【当前轮】：不比对 Epoch，只给关停 / 切屏障这类
        // 「不管哪一轮都要停」的路径用
        bool CloseCurrentRaw(Outcome o) noexcept
        {
            Word st = m_state.load(std::memory_order_acquire);
            for (;;)
            {
                if (OutcomeOf(st) != Outcome::Pending)
                    return false;
                if (m_state.compare_exchange_weak(st, WithOutcome(st, o),
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_acquire))
                    return true;
            }
        }

        // 收口【指定轮】：Epoch 必须仍然匹配，否则说明本轮已被顶替。
        // 扩缩容 / 参与者变更必须用它，否则会把刚 Arm 的新轮误伤
        bool CloseEpochRaw(Epoch epoch, Outcome o) noexcept
        {
            Word st = m_state.load(std::memory_order_acquire);
            for (;;)
            {
                if (EpochOf(st) != epoch || OutcomeOf(st) != Outcome::Pending)
                    return false; // 被顶替，或本轮已有确定结局：都不覆盖
                if (m_state.compare_exchange_weak(st, WithOutcome(st, o),
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_acquire))
                    return true;
            }
        }

        // 通知必须在锁内发：状态写与等待者重判由同一把 mutex 建立顺序，
        // 不存在「通知落在注册之前」的丢失唤醒窗口。
        // 只给【锁外】调用；持 m_mutex 时一律用上面的 Raw 版本。
        void NotifyWaiters() noexcept
        {
            if (m_waiters.load(std::memory_order_relaxed) != 0)
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_cv.notify_all();
            }
        }
        bool CloseAndNotifyCurrent(Outcome o) noexcept
        {
            if (!CloseCurrentRaw(o))
                return false;
            NotifyWaiters();
            return true;
        }
        bool CloseAndNotifyEpoch(Epoch epoch, Outcome o) noexcept
        {
            if (!CloseEpochRaw(epoch, o))
                return false;
            NotifyWaiters();
            return true;
        }

        // 阻塞等待本轮出现确定结局。Epoch 已被顶替时返回 Broken —— 契约违反，
        // 但按确定结局处理，不会永久等待
        Outcome Await(Epoch my_epoch) noexcept
        {
            // 快照本轮：之后只认这个轮次，被顶替就是 Broken。
            // 不认「当前轮」，否则等待第 10 轮时会被第 11 轮的结果骗过
            const Word st = m_state.load(std::memory_order_acquire);
            if (EpochOf(st) != my_epoch)
                return Outcome::Broken;
            if (OutcomeOf(st) != Outcome::Pending)
                return OutcomeOf(st);

            m_waiters.fetch_add(1, std::memory_order_relaxed);
            Outcome result = Outcome::Pending;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                for (;;)
                {
                    const Word w = m_state.load(std::memory_order_acquire);
                    if (EpochOf(w) != my_epoch)
                    {
                        result = Outcome::Broken;
                        break;
                    }
                    const Outcome o = OutcomeOf(w);
                    if (o != Outcome::Pending)
                    {
                        result = o;
                        break;
                    }
                    // 不变式 B：到齐与写 Reached 是同一次 CAS，这里不可能看到
                    // 「剩余 0 但仍 Pending」。Debug 抓违约，Release 靠安全网兜底
                    assert(RemainingOf(w) != 0 && "不变式 B 被破坏：剩余 0 却仍 Pending");
                    m_cv.wait_for(lock, kSafetySlice);
                }
            }
            m_waiters.fetch_sub(1, std::memory_order_relaxed);
            return result;
        }

    public:
        BaseQuorumFence() = default;
        BaseQuorumFence(const BaseQuorumFence &) = delete;
        BaseQuorumFence &operator=(const BaseQuorumFence &) = delete;
        BaseQuorumFence(BaseQuorumFence &&) = delete;
        BaseQuorumFence &operator=(BaseQuorumFence &&) = delete;

        // ================= 配置（冷路径，确定无一轮在飞） =================

        // 清空计数与结局，但【保留 Epoch】：轮次编号永不回退，否则旧 worker
        // 持有的 Epoch 会与重建后的新一轮撞号。只允许在「确定无一轮在飞」时调用
        void Reset() noexcept
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                const Epoch epoch = EpochOf(m_state.load(std::memory_order_relaxed));
                m_state.store(Pack(epoch, 0, Outcome::Disarmed),
                              std::memory_order_release);
            }
            NotifyWaiters();
        }

        // Epoch 真正归零的重建。与 Reset() 的区别正是后者「保留 Epoch」的理由：
        // 只要还有旧 worker 持有旧 Epoch，归零就会重新引入 ABA。
        // 仅在【停全部参与者 → join 完成 → 确认无一轮在飞】之后调用。
        void HardResetEpoch() noexcept
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_state.store(Pack(0, 0, Outcome::Disarmed),
                              std::memory_order_release);
            }
            NotifyWaiters();
        }

        // ================= 协调点（归属系统的唯一控制线程） =================

        /**
         * @brief 开启一轮，返回本轮 Epoch（派发时必须把它捕获进每个 job）
         *
         * 「剩余数写满 + Pending + Epoch+1」是一次 store → 换轮不引入 ABA。
         * 只允许在上一轮已收口后调用（Reached / Broken / Disarmed 都算）。
         * quorum==0 没有到达者，直接写 Reached，绝不留 Pending 卡住下次 Arm。
         */
        [[nodiscard]] Epoch Arm(Count quorum) noexcept
        {
            // 配额超上限必须硬失败：静默裁剪会在「到齐」提前放行，
            // 剩下未完成的 job 与协调点并发读写同一份数据 —— 宁可崩不可错
            if (quorum > kMaxCount)
                std::abort();

            Epoch epoch;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                const Word cur = m_state.load(std::memory_order_acquire);
                assert(OutcomeOf(cur) != Outcome::Pending && "Arm 只允许在上一轮收口之后调用");
                const Epoch cur_epoch = EpochOf(cur);
                assert(cur_epoch < kMaxEpoch && "Epoch 耗尽：不可逆，须停全部参与者 join 后 HardResetEpoch()");

                epoch = cur_epoch + 1;
                const Outcome init = (quorum > 0) ? Outcome::Pending : Outcome::Reached;
                m_state.store(Pack(epoch, quorum, init), std::memory_order_release);
            }
            NotifyWaiters();
            return epoch;
        }

        // 等指定轮次收口（无限等待，只由 Break / Disarm 中断）。
        // Disarmed 与 Broken 两种结局调用方必须分别处理
        [[nodiscard]] Result Wait(Epoch epoch) noexcept
        {
            return MapOutcome(Await(epoch));
        }

        // 破墙【关停专用】：不比对 Epoch，允许越过 Arm。只在 Stop() 里调一次，
        // 此时不会再 Arm 新轮。Shutdown / Pause 必须先调它再停线程，否则 join 永挂
        void BreakForShutdown() noexcept
        {
            (void)CloseAndNotifyCurrent(Outcome::Broken);
        }

        // 破墙【扩缩容 / 参与者变更 / 超时降级用】：带轮次比对，绝不越过 Arm
        // 落到下一轮，兑现不变式 C。返回 false 表示本轮已收口或已被顶替
        bool Break(Epoch epoch) noexcept
        {
            return CloseAndNotifyEpoch(epoch, Outcome::Broken);
        }

        // 收墙【运行期切到不同步】：不写 Broken，仅给出「本轮作废」结局，
        // 用来释放已卡在 Wait 的协调点（如改由资源屏障接管）。带轮次版同上
        void DisarmCurrent() noexcept
        {
            (void)CloseAndNotifyCurrent(Outcome::Disarmed);
        }
        bool Disarm(Epoch epoch) noexcept
        {
            return CloseAndNotifyEpoch(epoch, Outcome::Disarmed);
        }

        // ================= 参与者（worker，任意线程，永不等待） =================

        // Epoch 必须显式传入：任务入队后可能延迟执行，调用时读到的「当前轮」
        // 未必是它所属的那一轮，隐式取当前轮会把迟到者错记到新轮
        void Arrive(Epoch epoch) noexcept { ArriveMany(epoch, 1); }

        void ArriveMany(Epoch epoch, Count n) noexcept
        {
            if (n == 0)
                return;

            Word st = m_state.load(std::memory_order_acquire);
            for (;;)
            {
                if (EpochOf(st) != epoch)
                    return; // 迟到者：整字比对丢弃
                if (OutcomeOf(st) != Outcome::Pending)
                    return; // 本轮已收口
                const Count remaining = RemainingOf(st);
                if (remaining == 0)
                    return; // 防御：不变式 B 下不可达

                // 先夹取再相减，n 取满 64 位也不溢出
                const Count next = (n >= remaining) ? 0 : remaining - n;
                const Outcome next_outcome =
                    (next == 0) ? Outcome::Reached : Outcome::Pending;
                // 「到齐」与「写 Reached」是同一次 CAS，两者不可能被拆开观测
                if (m_state.compare_exchange_weak(st, Pack(epoch, next, next_outcome),
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_acquire))
                {
                    if (next_outcome == Outcome::Reached)
                        NotifyWaiters(); // 最后一个到达者通知，一轮只一次
                    return;
                }
            }
        }

        // ================= 观测（无锁，协调点非阻塞探测用） =================

        // 指定轮次是否已开闸。该轮已被顶替时返回 true —— 不再挡人
        [[nodiscard]] bool IsReached(Epoch epoch) const noexcept
        {
            const Word w = m_state.load(std::memory_order_acquire);
            if (EpochOf(w) != epoch)
                return true;
            return OutcomeOf(w) != Outcome::Pending;
        }

        [[nodiscard]] Count Remaining() const noexcept
        {
            const Word w = m_state.load(std::memory_order_acquire);
            return OutcomeOf(w) != Outcome::Pending ? 0 : RemainingOf(w);
        }
        [[nodiscard]] Epoch CurrentEpoch() const noexcept
        {
            return EpochOf(m_state.load(std::memory_order_acquire));
        }

        [[nodiscard]] bool Armed() const noexcept
        {
            return OutcomeNow() == Outcome::Pending;
        }
        [[nodiscard]] bool Aborted() const noexcept
        {
            return OutcomeNow() == Outcome::Broken;
        }
        [[nodiscard]] Count Waiters() const noexcept
        {
            return m_waiters.load(std::memory_order_relaxed);
        }
    };
}