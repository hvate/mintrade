/*
* 2026 Hvate
* All rights reserved.
*
* spsc_new — 有界 SPSC 无锁环形队列：索引与数据分离、批量接口、可选预触。
*/
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#if defined(__SSE2__)
#include <emmintrin.h>          // O-7 改法 B: _mm_stream_si128 / _mm_sfence
#endif
// ===========================================================================
//  预触模式（O-8 显式化 / O-7 改法选择）
//
//  预触的**唯一目的**是让数据页在**测量窗口之外**变成"已映射且已脏", 从而消除 push 首次写到某一页时的缺页中断。
//
//  它不参与任何正确性保证 —— 队列永不读"未被 push 发布过"的槽位
//  (push 先写 buffer_ 再 release-store tail_; pop/pop_bulk 只读 [head, tail) ), 所以：① 可以完全不调用; ② 用哪种写法都不影响语义。
// ===========================================================================
enum class PrefaultMode : int {
    kNone = 0,   ///< 什么都不做（只想量"纯构造"时用）
    kFull = 1,   ///< 全量逐元素 memset —— O-7 之前的写法, 保留作对照
    kPage = 2,   ///< 每页写 1 字节 —— 目的不变, 写流量降到 1/页数
    kNt   = 3,   ///< 16B 非临时(NT)存储 —— 去掉写分配的 RFO 与缓存污染; `sizeof(T)%16==0` 时写全零, 小 `T` 走 kPage(O-12)
};

/// 库里给用户的默认值。选 kPage 的理由见 O-7：预触只需要"页存在", 不需要页内任何字节有确定值, 而页是**分配粒度** —— 写 1 字节就使整页常驻。
constexpr PrefaultMode kDefaultPrefault = PrefaultMode::kPage;

inline const char* prefault_name(PrefaultMode m) noexcept {
    switch (m) {
        case PrefaultMode::kNone: return "none";
        case PrefaultMode::kFull: return "full";
        case PrefaultMode::kPage: return "page";
        case PrefaultMode::kNt:   return "nt";
    }
    return "?";
}

// ===========================================================================
//  A-1b: O-1 的**运行时 A/B 开关**
//
//  O-1（把常见路径的 memcpy 长度变编译期常量）的收益一直是靠**跨段比值**估的:
//  `[1]` 里 blk1 591.1 ns vs 8B 692.2 ns = 0.85。但那个比值本身在三次运行里漂到
//  **13.5× / 27× / 1.71×**(README 踩坑 22) —— 也就是说这个 0.85 既可能是 O-1 的收益,
//  也可能只是两段各自的噪声底在相除。
//
//  本开关把"改造前 / 改造后"放进**同一个二进制**, 于是差值不再受跨段、跨进程、
//  跨运行的影响:
//      ./spsc_bench --copy-path legacy        # O-1 之前
//      ./spsc_bench --copy-path specialized   # 现状(默认)
//  同一批 `[1]` 读数直接相减, 就是 O-1 的净效应。若两档**没有差异** ⇒ H1 被否,
//  OPTIMIZATION_REPORT §3.3 那个补丁应撤回。
//
//  ⚠ 语义中立: 两条路**逐槽位等价** —— 同一个 to_write、同一个释放屏障、同一处预取,
//     只有"怎么搬"不同(运行期长度的 memcpy@plt vs 编译期定长的内联展开)。
//     返回值、内存序、可见性都不受影响。
//  ⚠ **非原子**: 只在**建线程之前**设一次; 热路径按普通 bool 读(横竖只有一个字节,
//     而它一旦被写就意味着一场 A/B 正在切换 —— 那种用法本来就不合法)。
// ===========================================================================
inline int g_bulk_pref_arm = 1;   // + B-3/O-3 的运行时 A/B 档; 默认 **1**=prefetchw —— 第十八次单进程三档 A/B 实测: 去掉那条读预取后 Count==1 的 ~100 ns 台阶变 -53 ns, 而 prefetchw 与 off 同值(无害)、64B 上还略好  ⇒ 0=t2 原写法 / 2=off 仅作回退用; 分两行写; 为抵消多出的 1 行, `:80` 处合并了一行 ⇒ **仍零行号漂移**
inline bool g_bulk_legacy_path = false;  // O-1 的 A/B 档: false = specialized(默认) / true = legacy

inline const char* bulk_path_name() noexcept {
    return g_bulk_legacy_path ? "legacy" : "specialized";
}

/// O-1 **之前**的搬运写法, 保住 `--copy-path legacy` 这一档。
///
/// 调用方已把"跨环尾"切成两段 (nb_a, nb_b); 两段长度都是**运行期值** ⇒ 编译器证不出
/// 它很小, 只能发 `memcpy@plt`(参数准备 + call/ret + 通用小拷贝分支 + 寄存器不保)。
/// 对 Count=1..2 这种小批量, 这笔**固定**开销比搬运本身贵一个数量级 —— 实测
/// Count=1 走 bulk 比单条 push 贵约一个数量级（原 §3.1 的定量值系跨段比值，已作废；现行 O-1 净效应见 OPTIMIZATION_REPORT §3.6）。
///
/// ⚠ 刻意 `noinline` 且**非模板**(注意两个"刻意"都是给自检留的路):
///   ① A/B 时它只是 specialized 档里一次**不被走到**的调用, 不参与寄存器分配 ⇒ 不会把 对照组本身改慢;
///   ② 它的 `memcpy@plt` 归属到一个**独立符号**(mangled 名不带 `Lm1E`), 于是
///      `make e1` 的"Count==1 实例内 0 处拷贝调用"判据仍然成立 ——
///      **加开关不该让既有自检变红, 也不该让判据失真**(README 踩坑 25 那一族)。
///
/// ⚠ `inline` + `noinline` 是刻意的组合: 前者给的是**模糊链接**(COMDAT, 程序内只此一份),
///    后者禁止内联。少了 `inline` 这个头文件一被两个 TU include 就重定义。
///    效果 = 一个独立符号 + 冷路径里的一次真调用, 两件都要。
inline __attribute__((noinline))
void bulk_copy_runtime(void* __restrict dst, const void* __restrict src_a, size_t nb_a,
                       const void* __restrict src_b, size_t nb_b) noexcept {
    memcpy(dst, src_a, nb_a);
    if (nb_b != 0)
        memcpy(static_cast<char*>(dst) + nb_a, src_b, nb_b);
}

template <typename T, std::size_t Capacity, std::size_t IndexAlign = 64>
class SPSCQueue {
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "Optimized strictly for trivially copyable types.");
    static_assert(std::is_copy_assignable_v<T>, "push/pop assign slots; use memcpy-based variant if T has no operator=.");

public:
    /// 构造**不再**预触数据页（O-8）。
    ///
    /// 旧实现把"预触全部数据页"塞在构造函数里 —— 于是它成了**隐式副作用**:
    /// 必然发生、无法关闭、无法单独计量, 而它的代价是 O(Capacity*sizeof(T)) 字节的写入
    /// (实测 CAP=64K x 256B 的 16 MiB 档要 4.4 ms)。这直接导致基准的 [4] 段
    /// 分不清"构造"与"预触"各占多少(P23)。
    ///
    /// 现在拆成两步: `SPSCQueue q;` 是 O(1) 的; 需要预触就显式调一次 `q.prefault()`。
    /// 行为等价性: `SPSCQueue q; q.prefault(PrefaultMode::kFull);` 与旧构造函数逐字节等价。
    SPSCQueue() = default;

    /// 预触全部数据页: 把"首次写缺页"从第一次 push 移到**调用本函数的时刻**。
    ///
    /// 幂等; 除页表/缓存状态外无副作用; 可安全重复调用。
    /// ⚠ 调用后 buffer_ 的内容在 kNone/kPage 下是**未定义**的；kNt 只在 `sizeof(T) % 16 == 0`
    ///    时写全零，小 `T`(4B/8B) 自 O-12 起与 kPage 等价、**同样不保证全零** ——
    ///    队列本身不依赖该内容(见文件头注释), 但 valgrind / MSan 会报"读取未初始化内存",
    ///    且任何**外部**依赖"构造后全零"的代码会破。需要全零请用 kFull。
    void prefault(PrefaultMode mode = kDefaultPrefault) noexcept {
        switch (mode) {
            case PrefaultMode::kNone: return;
            case PrefaultMode::kFull:
                prefault_full();
                return;
            case PrefaultMode::kPage:
                prefault_page();
                return;
            case PrefaultMode::kNt:
                prefault_nt();
                return;
        }
    }

	// 唯一小瑕疵：GCC `__builtin_expect` 只是 hint，分支预测器不一定听；高频压测极端抖动场景可以删掉 hint，交给硬件分支预测，部分场景 latency 更

    // ---------- 单次操作（极致内联） ----------
    __attribute__((always_inline)) bool push(const T& item) noexcept {
        uint64_t tail = tail_.load(std::memory_order_relaxed);
        uint64_t head = cached_head_;

        if (tail - head >= Capacity) {   // 防御性 ≥: 不变式若被破坏则判满(拒绝写), 不静默覆盖未读槽
            head = head_.load(std::memory_order_acquire);
            cached_head_ = head;
            if (tail - head >= Capacity)
                return false;
        }
		
        buffer_[tail & kMask] = item;
		
		if (g_bulk_pref_arm == 1) {
			__builtin_prefetch(&buffer_[(tail + 1) & kMask], 1, 1);
		}
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    __attribute__((always_inline)) bool pop(T& out) noexcept {
        uint64_t head = head_.load(std::memory_order_relaxed);
        uint64_t tail = cached_tail_;

        if (head == tail) {
            tail = tail_.load(std::memory_order_acquire);
            cached_tail_ = tail;
            if (head == tail)
                return false;
        }

        out = buffer_[head & kMask];
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // ---------- 批量操作：模板化编译时计数 ----------
    template <size_t Count>
    __attribute__((always_inline)) size_t push_bulk(const T (&items)[Count]) noexcept {
        static_assert(Count > 0, "Batch count must be positive");

        uint64_t tail = tail_.load(std::memory_order_relaxed);
        uint64_t head = cached_head_;

        // 编译期常量折叠：Count 与 avail 取小，生成无分支或极简汇编
        size_t avail = Capacity - static_cast<size_t>(tail - head);
        size_t to_write = (Count < avail) ? Count : avail;

        // cached_head_ 是陈旧视图（消费者可能已推进但本端尚未感知），据此算出的 avail 偏保守。
        // 一旦装不下整批，就先刷新一次 head_ 再重算，保证返回值恒等于 min(Count, 真实空闲)；
        // 否则批量调用方会反复重试却每次只写进一小截，批量优化的意义被抵消。
        // 整批装得下时（常见快路径）不触发刷新，零额外开销。
        if (__builtin_expect(to_write < Count, 0)) {
            head = head_.load(std::memory_order_acquire);
            cached_head_ = head;
            avail = Capacity - static_cast<size_t>(tail - head);
            to_write = (Count < avail) ? Count : avail;
        }
        if (__builtin_expect(to_write == 0, 0))
            return 0;

        const size_t tail_idx = tail & kMask;

        // 使用 __restrict 暗示编译器无重叠，启用 rep movsb 或对齐的 AVX 拷贝
        T* __restrict buf_ptr = buffer_;
        const T* __restrict item_ptr = items;

        // ---- O-1：分三条路，唯一目的是让**常见路径上的 memcpy 长度是编译期常量** ----
        // 长度一旦是运行期值，编译器证不出它很小，只能发 `memcpy@plt` 调用
        // （参数准备 + call/ret + 通用小拷贝分支 + 寄存器不保）。对 Count=1..2 这种小批量，
        // 这笔**固定**开销比搬运本身贵一个数量级 —— 实测 Count=1 走 bulk 路径是
        // 比单条 push 贵约一个数量级（原 §3.1 的定量值系跨段比值，已作废；现行 O-1 净效应见 OPTIMIZATION_REPORT §3.6）。
        if (__builtin_expect(g_bulk_legacy_path, 0)) {
            // ---- A-1b 的 `legacy` 档: 逐字还原 O-1 **之前**的写法 ----
            // 单一路径 + 运行期长度 ⇒ 必然发 memcpy@plt（见 bulk_copy_runtime 的说明）。
            // 与下面三条路**同语义**: 同一个 to_write、同一个释放屏障、同一处预取。
            const size_t first = (Capacity - tail_idx < to_write) ? (Capacity - tail_idx)
                                                                 : to_write;
            bulk_copy_runtime(&buf_ptr[tail_idx], item_ptr, first * sizeof(T),
                              item_ptr + first, (to_write - first) * sizeof(T));
        } else if constexpr (Count == 1) {
            // --- 特化：单条。tail_idx ∈ [0, Capacity-1] 恒成立 ⇒ **永不跨环尾**；
            //     且上面 to_write==0 已提前返回 ⇒ 此处 to_write 必为 1。
            //     直接赋值，与 push() 的快路径同构，彻底不经过 memcpy。---
            buf_ptr[tail_idx] = item_ptr[0];
        } else if (__builtin_expect(to_write == Count, 1)) {
            // --- 常见路径：整批装得下 ⇒ 不跨环尾时长度 = Count*sizeof(T)，编译期常量 ---
            const size_t first = Capacity - tail_idx;
            if (__builtin_expect(first >= Count, 1)) {
                // 不跨环尾：一次定长拷贝，会被展开成常数条向量/标量指令
                memcpy(&buf_ptr[tail_idx], item_ptr, Count * sizeof(T));
            } else {
                // 跨环尾：两段。第二段长度 (Count - first) 仍是运行期，但这是罕见分支
                memcpy(&buf_ptr[tail_idx], item_ptr, first * sizeof(T));
                memcpy(buf_ptr, item_ptr + first, (Count - first) * sizeof(T));
            }
        } else {
            // --- 罕见路径：队列近满，只能写一部分 ⇒ 长度由 to_write 运行期决定 ---
            //     （与改造前**逐字相同**，返回值仍恒等于 min(Count, 真实空闲)）---
            size_t first = Capacity - tail_idx;
            if (first > to_write) first = to_write;
            memcpy(&buf_ptr[tail_idx], item_ptr, first * sizeof(T));
            if (first < to_write) {
                memcpy(buf_ptr, item_ptr + first, (to_write - first) * sizeof(T));
            }
        }

        // 先执行原子 store（释放屏障），尽快让消费者看到新数据
        tail_.store(tail + to_write, std::memory_order_release);

        // 原子 store 完成后，再预取下一批数据（隐藏下次迭代的延迟）; arm: 2=不预取 / 1=prefetchw(O-3) / 0=现状
        if (__builtin_expect(g_bulk_pref_arm != 2 && tail + to_write < head + Capacity, 1)) {
            if (g_bulk_pref_arm == 1) { 
                __builtin_prefetch(&buf_ptr[(tail + to_write) & kMask], 1, 1); 
            } else { 
                __builtin_prefetch(&buf_ptr[(tail + to_write) & kMask], 0, 1); 
            }   // rw/locality **必须是编译期常量**(GCC 对非常量参数直接报错)
        }

        return to_write;
    }

    template <size_t Count>
    __attribute__((always_inline)) size_t pop_bulk(T (&out)[Count]) noexcept {
        static_assert(Count > 0, "Batch count must be positive");

        uint64_t head = head_.load(std::memory_order_relaxed);
        uint64_t tail = cached_tail_;

        // 同 push_bulk：cached_tail_ 陈旧会让 avail 偏保守，装不满整批时刷新一次重算，
        // 使返回值恒等于 min(Count, 真实可读条数)。
        size_t avail = static_cast<size_t>(tail - head);
        size_t to_read = (Count < avail) ? Count : avail;

        if (__builtin_expect(to_read < Count, 0)) {
            tail = tail_.load(std::memory_order_acquire);
            cached_tail_ = tail;
            avail = static_cast<size_t>(tail - head);
            to_read = (Count < avail) ? Count : avail;
        }
        if (__builtin_expect(to_read == 0, 0))
            return 0;

        const size_t head_idx = head & kMask;

        T* __restrict out_ptr = out;
        T* __restrict buf_ptr = buffer_;

        // ---- 与 push_bulk 对称（O-1）：常见路径的 memcpy 长度必须是编译期常量 ----
        if (__builtin_expect(g_bulk_legacy_path, 0)) {
            // ---- A-1b 的 `legacy` 档: 与 push_bulk 同处的说明对称 ----
            // ⚠ 第二段源指针是 **buf_ptr(环首)** —— 不是 `&buf_ptr[head_idx + first]`
            //    (环尾处它正好是 one-past-end, 地址是错的)。这正是"逐字还原"要保住的地方。
            const size_t first = (Capacity - head_idx < to_read) ? (Capacity - head_idx)
                                                                 : to_read;
            bulk_copy_runtime(out_ptr, &buf_ptr[head_idx], first * sizeof(T),
                              buf_ptr, (to_read - first) * sizeof(T));
        } else if constexpr (Count == 1) {
            // 特化：单条。head_idx ∈ [0, Capacity-1] 恒成立 ⇒ 永不跨环尾；to_read 已保证非 0。
            out_ptr[0] = buf_ptr[head_idx];
        } else if (__builtin_expect(to_read == Count, 1)) {
            const size_t first = Capacity - head_idx;
            if (__builtin_expect(first >= Count, 1)) {
                memcpy(out_ptr, &buf_ptr[head_idx], Count * sizeof(T));
            } else {
                memcpy(out_ptr, &buf_ptr[head_idx], first * sizeof(T));
                memcpy(out_ptr + first, buf_ptr, (Count - first) * sizeof(T));
            }
        } else {
            // 罕见路径：与改造前**逐字相同**
            size_t first = Capacity - head_idx;
            if (first > to_read) first = to_read;
            memcpy(out_ptr, &buf_ptr[head_idx], first * sizeof(T));
            if (first < to_read) {
                memcpy(out_ptr + first, buf_ptr, (to_read - first) * sizeof(T));
            }
        }

        head_.store(head + to_read, std::memory_order_release);

        if (__builtin_expect(g_bulk_pref_arm != 2 && head + to_read < tail, 1)) {
            __builtin_prefetch(&buf_ptr[(head + to_read) & kMask], 0, 1);   // rw=0 不变: 下一轮要读(见 push 侧对称位置的说明)
        }

        return to_read;
    }

private:
    static constexpr uint64_t kMask = Capacity - 1;
	
	static constexpr size_t kPaddingLines = 8;
    char pad_before_cached[kPaddingLines * 64];

    // ---------- O-7：预触的三种实现 ----------

    /// 旧写法: 逐元素全量 memset。写流量 = Capacity * sizeof(T) 字节。
    ///
    /// 注: 源码里是 Capacity 次 memset 调用, 而 GCC 在 -O2 以上有 -foptimize-strlen,
    /// **很可能**已经把它们合并成一次 —— 所以"调用开销"**不是**保留/替换它的理由。
    /// 保留它只是为了给 [4] 段留一个与历史读数可比的对照档。
    void prefault_full() noexcept {
        for (size_t i = 0; i < Capacity; ++i)
            memset(&buffer_[i], 0, sizeof(T));
    }

    /// 每页只写 1 字节。写流量: Capacity*sizeof(T) 字节 → ceil(字节数 / 4096) 字节。
    ///
    /// 依据: **页是分配粒度** —— 向某页写入任何一个字节, 都会让内核把整页映射进来并标脏;
    /// 之后对该页任意偏移的写入都不会再缺页。而预触**只需要"页存在"**,
    /// 不需要页内任何字节有确定值(见文件头的正确性说明)。
    /// 16 MiB 档因此从 16 MiB 写流量降到 4 KiB —— 少 4096 倍。
    ///
    /// volatile 阻止编译器把这一串"看起来无用"的哑写优化掉。
    void prefault_page() noexcept {
        constexpr size_t kPage = 4096;
        volatile unsigned char* p = reinterpret_cast<volatile unsigned char*>(buffer_);
        for (size_t off = 0; off < sizeof(buffer_); off += kPage)
            p[off] = 0;
        p[sizeof(buffer_) - 1] = 0;   // 收尾: 保证最后一页也被写到(数据量不是页的整数倍时)
    }

    /// 16B 非临时(NT)存储: 不把目标行读进缓存、也不为写请求独占权, 直接流向内存。
    ///
    /// `sizeof(T) % 16 == 0` 时逐 16B NT 存储, 保留"全零"语义, 但**不污染 L3** —— 对超过 L3 的
    /// 数据区有意义(16 MiB 的全量 memset 会把 L3 冲掉一大半)。
    ///
    /// 小 `T`(`T=4B/8B`)过去在这里退化为 prefault_full() —— 那正是 O-7 要消灭的全量写
    /// (T=8B/CAP=1M ⇒ 8 MiB memset)。O-12 起改为**直接复用 prefault_page()**:
    /// 依据相同 —— **页是分配粒度**, 预触只需要"页存在", 写哪个字节、写几次都不影响语义。
    /// 写流量因此回到页数级(T=8B/CAP=1M: 8 MiB → 2 KiB)。
    /// ⚠ 代价: 小 `T` 档**不再保留"全零"**, 且与 kPage 档**等价** —— 需要全零请用 `--ctor-mode full`。
    ///
    /// ⚠ NT 存储是**弱序**的: 少了 _mm_sfence(), 同线程后续的普通读可能看不到已写入的值,
    ///    表现为"偶发的一次脏数据" —— 最难查的一类缺陷。这句 fence 不能省。
    void prefault_nt() noexcept {
#if defined(__SSE2__)
        if constexpr (sizeof(T) % 16 == 0) {
            // buffer_ 是 alignas(4096), 且 sizeof(T) 是 16 的倍数
            // ⇒ 每个 16B 步长的地址都满足 _mm_stream_si128 的 16B 对齐要求
            const __m128i z = _mm_setzero_si128();
            unsigned char* p = reinterpret_cast<unsigned char*>(buffer_);
            for (size_t off = 0; off < sizeof(buffer_); off += 16)
                _mm_stream_si128(reinterpret_cast<__m128i*>(p + off), z);
            _mm_sfence();
        } else {
            // O-12: T=4B/8B —— 不再走全量 memset, 改用"每页写 1 字节"(与 kPage 档同一实现)。
            prefault_page();
        }
#else
        prefault_full();              // 非 x86: 无 NT 存储, 退化为全量 memset
#endif
    }

    // 关键布局优化：① buffer_ 放最前（4K 对齐）；② head_/tail_ 用模板参数 IndexAlign（默认 4096）分页放置
    //   —— 提成模板参数是为了**同一二进制内实例化两种布局**做同进程配对 A/B（O-19 块，`SPSC_IDXALIGN=1`）。
    // O-19（第二轮，2026-10-23）判读：②「避免预取器污染」已**判不了**（4096 vs 64 同时改跨页/缓存行紧邻/footprint 三件事，
    //   负对照也跳档 ⇒ 目标 0.9103 落在噪声内），但机制侧（缺页）与 footprint **已成立**（sizeof 16384 → 12288、省 25%，
    //   偏移 tail_@12288 → @8256 ⇒ §11.6 固定开销减半）；默认档保持 4096。代价却确定 —— 两索引各占一页 ⇒ 各拖 4032 B 填充；
    //   类自身 alignas(4096) 会再取整 ⇒ 实省 **4096 B** 而非 2×4032；构造期另付：NSDMI 要触碰 3 个新页而非 1–2 个。
    // ⚠ 安全性是**结构性**的、与 IndexAlign 无关（AtomicIndex 自身 alignas(64) 且 sizeof == 64 ⇒ 恒不共享
    //   缓存行，I1a 钉这条承重事实）。LATENCY_METHOD.md §11.6 的 8 KiB 不受影响 —— 它记的是默认档。
    alignas(4096) T buffer_[Capacity];

    // 原子变量独占 64 字节缓存行
    struct alignas(64) AtomicIndex {
        std::atomic<uint64_t> value{0};

        // 转发接口：保持外部 head_/tail_ 的原 std::atomic 调用写法
        uint64_t load(std::memory_order mo) const noexcept {
            return value.load(mo);
        }

        void store(uint64_t v, std::memory_order mo) noexcept {
            value.store(v, mo);
        }
    };

    // 利用 alignas(4096) 强制 head_ 和 tail_ 处于不同的 4K 物理页
    alignas(IndexAlign) AtomicIndex head_;
    alignas(IndexAlign) AtomicIndex tail_;
	
    // 缓存变量各自独占缓存行
    alignas(64) uint64_t cached_head_{0};
    alignas(64) uint64_t cached_tail_{0};

};
