#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <type_traits>

#include "Jobs/Sync/BaseJobFence.hpp"

namespace RandomEngine::Core::Jobs::Sync
{
    /**
     * @brief 一个 JobSystem 内的一组完成同步点，按阶段枚举索引
     *
     * 不含任何同步逻辑，只把三处「必须成组」的操作收成一处：
     *   1. 开抢前整组一次性 Arm（漏一道 → 该阶段 Arrive 被丢弃 → 永挂）
     *   2. 关停时整组一次性 Break（漏一道 → 该阶段 Wait 永挂 → join 死锁）
     *   3. 整组收口判定与诊断
     *
     * 它是「阶段集合」，不是调度器，也不是 RenderGraph。线性组织表达不了
     * 阴影 / GBuffer / 反射并行后汇合进光照这种 DAG，那属于调度层依赖图。
     *
     * 模板参数是【阶段枚举类型】：容量从 Phase::Count 推导，operator[] 只接受 Phase，
     * 别的系统枚举传进来编译期报错。要求从 0 连续编号、最后一项是 Count；
     * static_assert 只能验「是枚举」与「Count > 0」，连续性仍是调用方契约。
     * 组内成员全是同一个 BaseJobFence，底层就是 std::array，不需要异构参数包。
     *
     * 只有一个同步点的边（如某条「录制 → 提交」）直接持有一个 BaseJobFence
     * 成员即可，不必套本类。注意 FixUpdate 的步进线不属于这类边 —— 给它加闸
     * 会毁掉 ScaleController 依赖的「worker 独立追赶」信号，见 BaseJobFence
     * 头部的使用约束。
     *
     * 用法（渲染：每阶段一道同步点，配额按阶段分别给）：
     *
     *   enum class RenderPhase : std::uint8_t
     *   { FrameStart, MeshSubmit, PrimitiveBuild, DrawRecord, FrameEnd, Count };
     *   using RenderFences = BaseJobFenceChain<RenderPhase>;   // JobSystem 私有成员
     *
     *   void RenderFrame()
     *   {
     *       // ① 收上帧：参与者已全离开，且上帧已收口，才允许 Arm 新轮
     *       if (fences[RenderPhase::FrameEnd].Wait(prev_end_epoch) != Result::Reached) ...
     *
     *       // ② 本帧没派发 job 的阶段必须给 0（Arm 内直接收口成 Reached）。
     *       //    统一给同一个配额是错的：没人到达的阶段会被武装成「等 n 个」→ 永挂
     *       const RenderFences::Quorums q{ 0, nMesh, nBuild, 0, 1 };
     *       const auto ep = fences.ArmAll(q);              // ③ 整组武装，早于任何派发
     *
     *       DispatchMeshJobs(ep[1]);                      // ④ job 内只 Arrive，绝不 Wait
     *       if (fences[RenderPhase::MeshSubmit].Wait(ep[1]) != Result::Reached)
     *       { fences.BreakAll(ep); return; }              //    异常路径必须 BreakAll
     *       DispatchBuildJobs(ep[2]);
     *       if (fences[RenderPhase::PrimitiveBuild].Wait(ep[2]) != Result::Reached)
     *       { fences.BreakAll(ep); return; }
     *       SubmitFrame();
     *       fences[RenderPhase::FrameEnd].Arrive(ep[4]);   // ⑤ 提交线程自己到达帧结束
     *       prev_end_epoch = ep[4];
     *   }
     *
     * 需要「超时后用旧数据降级」时（呈现），协调点自己计时，超时即 Break 收口：
     *   if (TimeUpSince(deadline)) { fences.BreakAll(ep); use_last_frame(); }
     *
     * 每道「阶段」都是【该阶段 CPU 工作完成点】，不是 GPU 执行阶段。
     * GPU 不会调用 Arrive，其执行顺序与资源依赖由驱动侧时间线同步，在本组之外。
     *
     * 多帧在飞（渲染三帧流水）：把整组环形化，而不是让组内同步点跨轮复用
     *   std::array<RenderFences, kFrameSlots> m_frames;
     *   m_frames[frame % kFrameSlots].ArmAll(q);
     */
    template <class Phase>
    class BaseJobFenceChain final
    {
        static_assert(std::is_enum_v<Phase>,
                      "BaseJobFenceChain 的模板参数必须是阶段枚举类型");
        static_assert(static_cast<std::size_t>(Phase::Count) > 0,
                      "阶段枚举必须从 0 连续编号，并以 Count 作为最后一项");

    public:
        using Fence = BaseJobFence;
        using Epoch = Fence::Epoch;
        using Count = Fence::Count;
        using Result = Fence::Result;

        static constexpr std::size_t kSize = static_cast<std::size_t>(Phase::Count);

        using Epochs  = std::array<Epoch, kSize>;
        using Quorums = std::array<Count, kSize>;

        BaseJobFenceChain() = default;
        BaseJobFenceChain(const BaseJobFenceChain &) = delete;
        BaseJobFenceChain &operator=(const BaseJobFenceChain &) = delete;

        [[nodiscard]] static constexpr std::size_t Size() noexcept { return kSize; }

        [[nodiscard]] Fence &operator[](Phase phase) noexcept
        {
            const std::size_t i = static_cast<std::size_t>(phase);
            assert(i < kSize && "阶段超出组容量");
            return m_fences[i];
        }
        [[nodiscard]] const Fence &operator[](Phase phase) const noexcept
        {
            const std::size_t i = static_cast<std::size_t>(phase);
            assert(i < kSize && "阶段超出组容量");
            return m_fences[i];
        }

        // ================= 成组控制（协调点） =================

        /** 按阶段配额一次性武装整组，返回每道同步点本轮 Epoch。
         *  各阶段参与数几乎总不相同（1/12/8/2/1），所以只保留数组版。
         *  不参与本帧同步的阶段显式给 0（Arm 内直接收口成 Reached）。
         *  【非原子】逐道 Arm，期间可能已有同步点武装完毕；
         *  契约：ArmAll 全部返回之后才允许派发任何 job。
         */
        [[nodiscard]] Epochs ArmAll(const Quorums &quorums) noexcept
        {
            Epochs epochs{};
            for (std::size_t i = 0; i < kSize; ++i)
                epochs[i] = m_fences[i].Arm(quorums[i]);
            return epochs;
        }

        // 关停专用：无 Epoch 比对，允许越过 Arm。只在 Stop() 里调一次
        void BreakAllForShutdown() noexcept
        {
            for (auto &f : m_fences)
                f.BreakForShutdown();
        }

        // 扩缩容 / 参与者变更 / 超时降级：带本轮 Epoch，收口不会越过 Arm 落到下一轮。
        // 对应不变式 C；ShrinkOne 必须走这个重载，否则新轮会被误伤成 Broken
        void BreakAll(const Epochs &epochs) noexcept
        {
            for (std::size_t i = 0; i < kSize; ++i)
                (void)m_fences[i].Break(epochs[i]);
        }

        // 本轮作废（切不同步 / 资源屏障接管），系统照常运行
        void DisarmAllCurrent() noexcept
        {
            for (auto &f : m_fences)
                f.DisarmCurrent();
        }
        void DisarmAll(const Epochs &epochs) noexcept
        {
            for (std::size_t i = 0; i < kSize; ++i)
                (void)m_fences[i].Disarm(epochs[i]);
        }

        void ResetAll() noexcept
        {
            for (auto &f : m_fences)
                f.Reset();
        }
        // 仅在停全部参与者并 join 之后调用；归零 Epoch 会重新引入 ABA
        void HardResetEpochAll() noexcept
        {
            for (auto &f : m_fences)
                f.HardResetEpoch();
        }

        // ================= 观测 =================
        // 观测一律显式传本轮 Epochs：无参版本会读「当前轮」，跨轮时静默给出
        // 过期结论（上一轮 Reached 会被当成新一轮已到齐）。CurrentEpochs()
        // 只作为快照入口保留，用于诊断与日志

        [[nodiscard]] Epochs CurrentEpochs() const noexcept
        {
            Epochs e{};
            for (std::size_t i = 0; i < kSize; ++i)
                e[i] = m_fences[i].CurrentEpoch();
            return e;
        }

        [[nodiscard]] bool AllReached(const Epochs &epochs) const noexcept
        {
            for (std::size_t i = 0; i < kSize; ++i)
                if (!m_fences[i].IsReached(epochs[i]))
                    return false;
            return true;
        }

        [[nodiscard]] std::size_t ReachedStages(const Epochs &epochs) const noexcept
        {
            std::size_t n = 0;
            for (std::size_t i = 0; i < kSize; ++i)
                if (m_fences[i].IsReached(epochs[i]))
                    ++n;
            return n;
        }

        // 被 Break 打断的阶段数：非零说明这一轮走了异常路径，仅用于日志与记账
        [[nodiscard]] std::size_t BrokenStages() const noexcept
        {
            std::size_t n = 0;
            for (const auto &f : m_fences)
                if (f.Aborted())
                    ++n;
            return n;
        }

    private:
        std::array<Fence, kSize> m_fences;
    };
}