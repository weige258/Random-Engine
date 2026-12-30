#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <type_traits>
#include <utility>

namespace RandomEngine::Core::Memory
{
    struct RefControlBlock;

    struct RefVisitor
    {
        void* ctx = nullptr;
        void (*edge)(void*, RefControlBlock*) noexcept = nullptr;
        void Edge(RefControlBlock* to) const noexcept { if (edge && to) edge(ctx, to); }
    };

    // 需要参与环回收的类型，在自己命名空间写一次同名重载（ADL 查找）：
    //   inline void TraceEdges(const MyNode& n, RefVisitor& v) noexcept {
    //       if (n.next) v.Edge(n.next.Block());
    //   }
    // 没有这个重载 = 叶子类型。MakeRef 里用 requires 表达式在编译期判定，
    // 叶子类型的 trace 直接为 nullptr，热路径不需要任何运行时探测。
    //
    // 收集者身份戳：每次 CollectFrom 取一个全局唯一值，写进它独占的每个块的 in_S。
    // 用于区分「我的 S」和「别人的 S」，从而绝不读写别人正在使用的 GC 字段。
    inline std::atomic<std::uint64_t> t_stamp{0};

    // 环回收 claim 的序列化锁。多个线程同时释放同环上不同节点时，会各自抢走不同块
    // 的 claim 并打出不完整的候选集 S，导致永久漏收；这把递归自旋锁把整个
    // "抢 claim → CollectFrom → 放 claim" 过程串行化，保证每次收集都看到完整环。
    // 只有非叶子 Release 的收集路径会走这里；AddRef、leaf Release、Lock/Leave 不受阻。
    class CollectSpinlock
    {
        std::atomic<std::thread::id> m_owner{std::thread::id()};
        int m_count = 0;
    public:
        void lock() noexcept
        {
            const auto tid = std::this_thread::get_id();
            if (m_owner.load(std::memory_order_relaxed) == tid) {
                ++m_count;
                return;
            }
            std::thread::id expected;
            while (!m_owner.compare_exchange_weak(expected, tid,
                    std::memory_order_acquire, std::memory_order_relaxed)) {
                expected = std::thread::id();
                std::this_thread::yield();
            }
            m_count = 1;
        }
        void unlock() noexcept
        {
            if (--m_count == 0)
                m_owner.store(std::thread::id(), std::memory_order_release);
        }
    };
    inline CollectSpinlock g_collect_mutex;

    // 编译期判定：有 ADL 可见的 TraceEdges 重载 ⇒ 有出边，需要参与环回收。
    // 没有 ⇒ 叶子类型，trace 直接为 nullptr，热路径不需要任何运行时探测。
    template <class T>
    concept HasTraceEdges = requires(const T& n, RefVisitor& v)
    { TraceEdges(n, v); };

    // 外置控制块：bit63 Closing / bits32..62 Strong / bits0..31 Reader
    struct RefControlBlock
    {
        static constexpr std::uint64_t ClosingBit = 1ull << 63;
        static constexpr std::uint64_t StrongUnit = 1ull << 32;
        static constexpr std::uint64_t StrongMask = 0x7FFFFFFFull << 32;
        static constexpr std::uint64_t ReaderMask = 0xFFFFFFFFull;

        static constexpr std::uint8_t ClaimBit = 1u << 0;
        static constexpr std::uint8_t FreedBit = 1u << 1;

        std::atomic<std::uint64_t> state{0};
        std::atomic<bool>          reaped{false};

        // 独占位：任何会写 target / GC 临时字段 / delete 控制块的路径都必须先抢到它。
        // 抢不到就立刻返回，把工作交给持位者 —— 无自旋、无等待 ⇒ 无锁、无 ABBA。
        // 叶子类型永远不抢（它根本没有出边），热路径零新增原子操作。
        std::atomic<std::uint8_t>  claim{0};

        void* target  = nullptr;
        void (*destroy)(void*) noexcept = nullptr;
        void (*trace)(void*, RefVisitor&) noexcept = nullptr;

        // 回收临时字段：只有持 claim 的线程才写。
        // in_S 用 stamp（0 = 不在任何集合）而非 bool，且必须是原子：
        // 别的线程可能同时在「自己的 S」里给它写值，用 0/非 0 就能一眼区分归属。
        std::uint32_t              gc_refs = 0;
        RefControlBlock*           gc_next = nullptr;
        RefControlBlock*           gc_link = nullptr;
        std::atomic<std::uint64_t> in_S{0};
        bool                       mark = false;

        std::uint32_t StrongCount() const noexcept
        { return std::uint32_t((state.load(std::memory_order_acquire) & StrongMask) >> 32); }
        bool Closed()    const noexcept { return (state.load(std::memory_order_acquire) & ClosingBit) != 0; }
        bool Reaped()    const noexcept { return reaped.load(std::memory_order_acquire); }
        bool HasReader() const noexcept { return (state.load(std::memory_order_acquire) & ReaderMask) != 0; }
        bool Freed()     const noexcept { return (claim.load(std::memory_order_acquire) & FreedBit) != 0; }

        void AddRef() noexcept { state.fetch_add(StrongUnit, std::memory_order_relaxed); }

        void Release() noexcept
        {
            // 叶子快速路径：trace == nullptr 在编译期就确定，没有任何出边 ⇒ 不可能成环。
            // 但要先做完 fetch_sub，strong 归零时仍需 Close/TrySettle 释放控制块。
            if (!trace) {
                const std::uint64_t old = state.fetch_sub(StrongUnit, std::memory_order_acq_rel);
                const std::uint32_t before = std::uint32_t((old & StrongMask) >> 32);
                if (before <= 1)                       // 归零（或防御下溢）
                {
                    if (before == 0) {
                        // 下溢：fetch_sub 把 Strong 字段翻成 0xFFFFFFFF，bit63 也被伪置起。
                        // 用 old 的 ClosingBit 区分「真的已被 Close（析构重入反向引用）」
                        // 和「下溢翻上来的伪 Closed」。前者只修 StrongMask，后者连
                        // ClosingBit 一起清掉再补收尾，否则控制块会泄漏。
                        const bool was_closed = (old & ClosingBit) != 0;
                        state.fetch_and(was_closed ? ~StrongMask : ~(StrongMask | ClosingBit),
                                        std::memory_order_acq_rel);
                        if (!was_closed) { Close(); TrySettle(); }
                    } else {
                        Close();
                        TrySettle();
                    }
                }
                return;
            }

            // 有出边：整个 Release（含 fetch_sub）必须在一个序列化域内。否则 barrier 后
            // 多个线程同时减完引用，先持锁者可能把整环 delete this，后进锁者对已释放控制块
            // 执行 TryClaim() CAS，造成 UAF。
            g_collect_mutex.lock();

            const std::uint64_t old = state.fetch_sub(StrongUnit, std::memory_order_acq_rel);
            const std::uint32_t before = std::uint32_t((old & StrongMask) >> 32);
            if (before <= 1)                       // 归零（或防御下溢）
            {
                // before == 0 是契约外下溢：fetch_sub 把 Strong 字段翻成 0xFFFFFFFF，
                // 若不抹掉，FreeClaimed() 的 StrongCount() != 0 判定永远不过 ⇒ 控制块泄漏。
                // 用 fetch_and 而非 store：保留 Closing/Reader 位，且是原子 RMW，
                // 不会覆盖并发 TryEnter/Leave 对低 32 位的修改。
                if (before == 0) {
                    // 下溢：fetch_sub 把 Strong 字段翻成 0xFFFFFFFF，bit63 也被伪置起。
                    // 用 old 的 ClosingBit 区分「真的已被 Close（析构重入反向引用）」
                    // 和「下溢翻上来的伪 Closed」。前者只修 StrongMask，后者连
                    // ClosingBit 一起清掉再补收尾，否则控制块会泄漏。
                    const bool was_closed = (old & ClosingBit) != 0;
                    state.fetch_and(was_closed ? ~StrongMask : ~(StrongMask | ClosingBit),
                                    std::memory_order_acq_rel);
                    if (!was_closed) { Close(); TrySettle(); }
                } else {
                    Close();
                    TrySettle();
                }
                g_collect_mutex.unlock();
                return;
            }

            if (TryClaim()) {
                CollectFrom();                 // 持 claim 进入，返回前必然 Unclaim
                g_collect_mutex.unlock();
                return;
            }
            g_collect_mutex.unlock();
        }

        // O(1) 关闭入口，立即返回，不等任何人
        void Close() noexcept { state.fetch_or(ClosingBit, std::memory_order_acq_rel); }

        bool TryEnter() noexcept
        {
            std::uint64_t s = state.load(std::memory_order_acquire);
            for (;;)
            {
                if (s & ClosingBit) return false;
                if ((s & ReaderMask) == ReaderMask) return false;
                if (state.compare_exchange_weak(s, s + 1,
                        std::memory_order_acquire, std::memory_order_relaxed)) return true;
            }
        }

        void Leave() noexcept
        {
            state.fetch_sub(1, std::memory_order_acq_rel);
            if (!Closed()) return;             // 常用路径：入口没关，零额外开销
            TrySettle();
        }

        void Trace(RefVisitor& v) noexcept { if (trace && target) trace(target, v); }

    private:
        // 抢独占位。抢不到立即失败，绝不阻塞。
        bool TryClaim() noexcept
        {
            std::uint8_t e = 0;
            return claim.compare_exchange_strong(e, ClaimBit,
                std::memory_order_acquire, std::memory_order_relaxed);
        }
        void Unclaim() noexcept { claim.fetch_and(std::uint8_t(~ClaimBit), std::memory_order_release); }

        // 关闭后的收尾：销毁对象 + 释放控制块。全部在独占位下进行，判定与动作原子化。
        void TrySettle() noexcept
        {
            if (!TryClaim()) return;           // 别人正在收：交给它
            DestroyClaimed();
            if (!FreeClaimed()) Unclaim();     // 未释放 ⇒ 归还独占位，等下次
        }

        // 只销毁对象，不释放控制块。调用方必须持 claim。
        bool DestroyClaimed() noexcept
        {
            const std::uint64_t s = state.load(std::memory_order_acquire);
            if (!(s & ClosingBit) || (s & ReaderMask) != 0) return false;
            if (reaped.exchange(true, std::memory_order_acq_rel)) return false;
            void* p = target;
            target = nullptr;
            if (destroy) destroy(p);
            return true;
        }

        // 唯一的控制块释放入口。调用方必须持 claim。
        // 返回 true 表示已 delete this —— 此后（含 Unclaim）绝不能再碰任何成员。
        bool FreeClaimed() noexcept
        {
            if (!Closed() || !Reaped() || StrongCount() != 0 || HasReader()) return false;
            if (claim.fetch_or(FreedBit, std::memory_order_acq_rel) & FreedBit) return false;
            delete this;
            return true;
        }

        // 局部试删除：从「刚 Release 的块」沿出边走一圈。
        // strong 本身已隐含全部外部根，不需要全表、不需要 RootSet、不需要外部触发。
        // 进入时必须持有 this 的独占位；返回前若未 delete 则 Unclaim。
        void CollectFrom() noexcept
        {
            if (Closed() || Reaped()) { Unclaim(); return; }

            struct Build
            {
                RefControlBlock* head = nullptr;
                RefControlBlock* tail = nullptr;
                std::uint64_t    stamp = 0;
            };

            // 1. 候选集 S = 从本块沿出边的可达闭包（每个成员都已抢到独占位）
            std::uint64_t stamp = t_stamp.fetch_add(1, std::memory_order_relaxed) + 1;
            Build B;
            B.stamp = stamp;
            in_S.store(stamp, std::memory_order_relaxed);
            mark = false; gc_refs = StrongCount();
            gc_next = nullptr; gc_link = nullptr;
            B.head = B.tail = this;

            RefVisitor grow{&B, [](void* c, RefControlBlock* to) noexcept {
                auto* b = static_cast<Build*>(c);
                if (!to || to->in_S.load(std::memory_order_acquire) != 0) return;
                if (to->Freed() || to->Closed() || to->Reaped()) return;
                if (!to->TryClaim()) return;   // 别人正在收它：跳过，最坏只是这次漏收
                to->in_S.store(b->stamp, std::memory_order_relaxed);
                to->mark = false;
                to->gc_refs = to->StrongCount();
                to->gc_next = nullptr; to->gc_link = nullptr;
                if (b->tail) b->tail->gc_next = to; else b->head = to;
                b->tail = to;
            }};
            for (auto* b = B.head; b; b = b->gc_next) b->Trace(grow);

            // 2. 减去 S 内部的入边（只统计属于本次 stamp 的块）
            RefVisitor sub{&stamp, [](void* c, RefControlBlock* to) noexcept {
                if (to && to->in_S.load(std::memory_order_relaxed) == *static_cast<std::uint64_t*>(c)
                    && to->gc_refs) --to->gc_refs;
            }};
            for (auto* b = B.head; b; b = b->gc_next) b->Trace(sub);

            // 3. gc_refs > 0 ⇒ 有 S 外部的 RefPtr 指着它 ⇒ 传播 reachable
            struct Walk { RefControlBlock* st = nullptr; std::uint64_t stamp = 0; };
            Walk W{nullptr, stamp};
            for (auto* b = B.head; b; b = b->gc_next)
                if (b->gc_refs > 0 && !b->mark) { b->mark = true; b->gc_link = W.st; W.st = b; }
            RefVisitor walk{&W, [](void* c, RefControlBlock* to) noexcept {
                auto* w = static_cast<Walk*>(c);
                // 只碰属于本次 stamp 的块：别人的 S 里 mark 是别人在写，绝不能读改写
                if (to && to->in_S.load(std::memory_order_relaxed) == w->stamp && !to->mark)
                { to->mark = true; to->gc_link = w->st; w->st = to; }
            }};
            while (W.st) { auto* b = W.st; W.st = b->gc_link; b->Trace(walk); }

            // 4. 无根子图：整组先 Close，再逐个销毁（避免级联时对方尚未关闭）
            for (auto* b = B.head; b; b = b->gc_next)
                if (!b->mark && b->gc_refs == 0) b->Close();
            for (auto* b = B.head; b; b = b->gc_next)
                if (!b->mark && b->gc_refs == 0) b->DestroyClaimed();

            // 5. 复位 GC 字段并统一释放。必须先取 next，再尝试释放：
            //    FreeClaimed() 返回 true 时该块已 delete，绝不能再解引用它。
            //    顺带补收「遍历期间被别人 Close 掉」的块，避免无人认领的泄漏。
            auto* cur = B.head;
            while (cur)
            {
                auto* next = cur->gc_next;
                cur->in_S.store(0, std::memory_order_relaxed);
                cur->mark = false;
                cur->gc_next = nullptr; cur->gc_link = nullptr;
                if (cur->Closed() && !cur->Reaped()) cur->DestroyClaimed();
                if (!cur->FreeClaimed()) cur->Unclaim();
                cur = next;
            }
        }
    };

    template <class T> struct RefPtr;

    // 安全调用：move-only，见 ClosingBit 直接给空，无等待边 ⇒ 无 ABBA
    template <class T>
    struct ScopedRef
    {
    private:
        T* m_ptr = nullptr; RefControlBlock* m_block = nullptr;
        friend struct RefPtr<T>;
        ScopedRef(T* p, RefControlBlock* b) noexcept : m_ptr(p), m_block(b) {}
    public:
        ScopedRef() noexcept = default;
        ScopedRef(const ScopedRef&) = delete;
        ScopedRef& operator=(const ScopedRef&) = delete;
        ScopedRef(ScopedRef&& o) noexcept : m_ptr(o.m_ptr), m_block(o.m_block)
        { o.m_ptr = nullptr; o.m_block = nullptr; }
        ScopedRef& operator=(ScopedRef&& o) noexcept
        {
            if (this != &o)
            {
                if (m_block) m_block->Leave();
                m_ptr = o.m_ptr; m_block = o.m_block;
                o.m_ptr = nullptr; o.m_block = nullptr;
            }
            return *this;
        }
        ~ScopedRef() { if (m_block) m_block->Leave(); }
        explicit operator bool() const noexcept { return m_ptr != nullptr; }
        T* Get()        const noexcept { return m_ptr; }
        T* operator->() const noexcept { return m_ptr; }
        T& operator*()  const noexcept { return *m_ptr; }
    };

    template <class T>
    struct RefPtr
    {
    private:
        T* m_ptr = nullptr;
        RefControlBlock* m_block = nullptr;
        template <class U> friend struct RefPtr;
    public:
        using element_type = T;
        constexpr RefPtr() noexcept = default;
        constexpr RefPtr(std::nullptr_t) noexcept {}

        static RefPtr FromBlock(T* p, RefControlBlock* b) noexcept
        { RefPtr r; r.m_ptr = p; r.m_block = b; if (b) b->AddRef(); return r; }

        RefPtr(const RefPtr& o) noexcept : m_ptr(o.m_ptr), m_block(o.m_block)
        { if (m_block) m_block->AddRef(); }
        template <class U> requires std::is_convertible_v<U*, T*>
        RefPtr(const RefPtr<U>& o) noexcept : m_ptr(o.m_ptr), m_block(o.m_block)
        { if (m_block) m_block->AddRef(); }

        RefPtr(RefPtr&& o) noexcept : m_ptr(o.m_ptr), m_block(o.m_block)
        { o.m_ptr = nullptr; o.m_block = nullptr; }
        template <class U> requires std::is_convertible_v<U*, T*>
        RefPtr(RefPtr<U>&& o) noexcept : m_ptr(o.m_ptr), m_block(o.m_block)
        { o.m_ptr = nullptr; o.m_block = nullptr; }

        ~RefPtr() { Reset(); }

        RefPtr& operator=(const RefPtr& o) noexcept
        { if (this != &o) RefPtr(o).Swap(*this); return *this; }
        RefPtr& operator=(RefPtr&& o) noexcept
        { if (this != &o) RefPtr(std::move(o)).Swap(*this); return *this; }
        RefPtr& operator=(std::nullptr_t) noexcept { Reset(); return *this; }

        // 先清空再 Release：析构重入时看到的是空
        void Reset() noexcept
        {
            RefControlBlock* b = m_block;
            m_ptr = nullptr; m_block = nullptr;
            if (b) b->Release();
        }
        void Swap(RefPtr& o) noexcept
        { std::swap(m_ptr, o.m_ptr); std::swap(m_block, o.m_block); }

        T* Get()        const noexcept { return m_ptr; }
        T* operator->() const noexcept { return m_ptr; }
        T& operator*()  const noexcept { return *m_ptr; }
        explicit operator bool() const noexcept { return m_ptr != nullptr; }
        RefControlBlock* Block() const noexcept { return m_block; }

        template <class U> bool operator==(const RefPtr<U>& o) const noexcept
        { return m_ptr == o.Get(); }
        bool operator==(std::nullptr_t) const noexcept { return m_ptr == nullptr; }

        template <class U> RefPtr<U> StaticCast() const noexcept
        { return RefPtr<U>::FromBlock(static_cast<U*>(m_ptr), m_block); }
        template <class U> RefPtr<U> DynamicCast() const noexcept
        {
            U* q = dynamic_cast<U*>(m_ptr);
            return q ? RefPtr<U>::FromBlock(q, m_block) : RefPtr<U>{};
        }

        ScopedRef<T> Lock() const noexcept
        {
            if (!m_block || !m_block->TryEnter()) return {};
            return ScopedRef<T>(m_ptr, m_block);
        }
    };

    // 唯一创建入口：零额外参数，使用方零外部调用
    template <class T, class... Args>
    RefPtr<T> MakeRef(Args&&... args)
    {
        auto* b = new RefControlBlock;
        try { b->target = new T(std::forward<Args>(args)...); }
        catch (...) { delete b; throw; }
        b->destroy = [](void* q) noexcept { delete static_cast<T*>(q); };
        if constexpr (HasTraceEdges<T>)
            b->trace = [](void* q, RefVisitor& v) noexcept
            { TraceEdges(*static_cast<T*>(q), v); };   // ADL
        else
            b->trace = nullptr;                        // 叶子：热路径零探测
        return RefPtr<T>::FromBlock(static_cast<T*>(b->target), b);
    }
}

template <class T>
struct std::hash<RandomEngine::Core::Memory::RefPtr<T>>
{
    std::size_t operator()(const RandomEngine::Core::Memory::RefPtr<T>& p) const noexcept
    { return std::hash<T*>{}(p.Get()); }
};