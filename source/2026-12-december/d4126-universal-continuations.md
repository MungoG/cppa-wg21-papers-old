---
title: "A Universal Continuation Model"
document: P4126R2
date: 2026-12-07
intent: info
audience: EWG, CWG, SG1, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Klemens Morgenstern <klemens.d.morgenstern@gmail.com>"
---

## Abstract

An opaque `std::frame_cb` base class gives non-coroutine callers a non-noop `std::coroutine_handle<>` with zero heap allocation while keeping frame layout and ABI details implementation-defined.

In C++20, only a compiler-created coroutine produces a non-noop `std::coroutine_handle<>`. Because of that limit, a sender pipeline or callback bridge allocates a trampoline coroutine frame just to receive a completion signal unless it hardcodes undocumented frame internals. Earlier revisions explored mandating two function pointers at fixed frame slots, which breaks under LLVM `fastcc` lowering, ARM64e pointer authentication, Control Flow Integrity, and divergent calling conventions. Defining `std::frame_cb` as an opaque base class lets implementations satisfy their own ABI, while keeping `work_node` separate lets precompiled C++17 codebases stay strictly on pre-coroutine headers.

## Revision History

### R2: December 2026

- Replaced the fixed two-pointer `callback_frame` layout model with an opaque `std::frame_cb` base class and compile-time `std::frame_cb_target` binder implemented as `capy::frame_cb` in Capy.
- Omitted `from_handle` because every callback receives `frame_cb*` directly and runtime discrimination conflicts with zero-overhead layouts.
- Decoupled coroutine-free `work_node` queueing ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) from `std::frame_cb` so C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) remain independent of coroutine headers.
- Updated protocol terms from `IoAwaitable` and `io_env` to `_ContextAwaitable_` and `await_context`, added pinned Capy, Corosio, and `NVIDIA/stdexec` code references alongside [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), switched to inline hyperlinks, moved Disclosure to the end, and tightened prose.

### R1: May 2026 (pre-Brno mailing)

- Formatting corrections.

### R0: April 2026 (post-Croydon mailing)

- Initial version.

## Non-Coroutine Callers Pay a Trampoline Frame Today

In the _ContextAwaitable_ protocol ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)), an I/O operation suspends via `await_suspend(std::coroutine_handle<>, await_context const*)` and resumes that handle through its executor when work completes. When a C++20 coroutine awaits an operation, the compiler supplies the handle from the caller's existing coroutine frame at zero extra cost.

A `std::execution` sender pipeline ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) or a callback API already holds its own operation state. In standard C++26 `[exec.connect]`, `connect-awaitable` is specified as a coroutine (`operation-state-task`), and bridging a `_ContextAwaitable_` to a sender in [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) uses a `bridge_task` coroutine that allocates one frame per operation unless HALO applies. To avoid that frame, [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/coroutine.hpp#L174) embeds [`__synthetic_coro_frame`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L489) and hardcodes [`__coro_promise_offset`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L108-L109) pointer arithmetic.

Working implementations in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) eliminate the bridge frame through an explicit base class instead. In [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), a single bridge header drives live OS sockets, DNS lookups, and timers from `NVIDIA/stdexec` pipelines with zero coroutine frames and zero heap allocations. In [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), C++17 Bloomberg BDE `bsl::function` callers launch coroutine I/O with zero trampoline frames.

## Why Mandating Frame Offsets Hurts Compiler ABIs

When WG21 merged C++20 coroutines ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)) instead of frame-visible coroutines ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)), it gave I/O libraries type-erased handles, separate `.cpp` compilation, and ABI stability. [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) explored making `coroutine_handle` specialization and ABI-compatible `from_address` implementation-defined (a Sofia June 2025 EWG poll to forward it as a defect report after removing ABI wording did not reach consensus: SF 0 / F 9 / N 8 / A 2 / SA 1), observing that GCC, Clang, and MSVC share a two-pointer `{resume, destroy}` prefix at the start of every coroutine frame.

Earlier revisions of this paper explored mandating those two function pointers in slots 0 and 1 so user code could call `std::coroutine_handle<>::from_address(&cb)`. Mandating raw user-written slots creates three problems for compiler vendors and CWG:

- **Object model and LLVM calling-convention lowering:** `[coroutine.handle.export.import]` specifies `from_address` only for addresses returned by a prior call to `coroutine_handle::address()`. Furthermore, LLVM's `CoroCleanup` lowers `__builtin_coro_resume` to `call fastcc` across architectures (including 64-bit targets, not only 32-bit x86). When `from_address(&cb)` is inlined at `-O2` on 64-bit Clang without Capy's inline-assembly barrier inside [`frame_cb::handle`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L139-L147), `InstCombine` forwards the C-ABI (`ccc`) function pointer into `call fastcc`, treats the mismatch as immediate undefined behavior, and folds the path to `unreachable`.
- **Security hardening:** Under ARM64e pointer authentication, C++ function pointers carry authentication signatures that `__builtin_coro_resume` mismatches when branching without matching C++ pointer signing; Control Flow Integrity likewise enforces coroutine-frame dispatch invariants.
- **Calling-convention divergence:** On 32-bit x86, Clang passes the coroutine frame pointer in `%ecx` (`fastcall`) whereas GCC uses `cdecl` (`4(%esp)`), requiring Capy to emit `abi_thunk` inside [`frame_cb.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L85-L96) and complicating shared standard-library headers used by both compilers.

## An Opaque `std::frame_cb` Base Preserves ABI Freedom

An immovable base class `std::frame_cb` in `<coroutine>` removes the fixed-slot mandate while keeping zero-allocation execution on current compilers. Rather than exposing raw frame pointers, the compiler and standard library choose `std::frame_cb`'s internal layout, pointer-signing, and `fastcc` / calling-convention lowering, while user operation states derive from it and obtain a `std::coroutine_handle<>` through `handle()`. The interface explored below shows the mechanism:

```cpp
namespace std {

class frame_cb;

template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*) noexcept>
    requires /* Resume and Destroy are non-null */
struct frame_cb_target {};

class frame_cb {
    // implementation-defined layout
protected:
    ~frame_cb() = default;
public:
    template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*) noexcept>
    explicit constexpr frame_cb(
        frame_cb_target<Resume, Destroy>) noexcept;

    frame_cb(frame_cb const&) = delete;
    frame_cb& operator=(frame_cb const&) = delete;

    [[nodiscard]] coroutine_handle<> handle() noexcept;
};

}
```

Passing `Resume` and `Destroy` as template arguments in `frame_cb_target` lets a compiler-assisted implementation emit ABI-matched `fastcc` lowering, pointer-signed stubs, or direct pointers where machine conventions agree. Six properties define the explored design:

1. **Compile-time target constraints:** `frame_cb_target` constrains `Resume` and `Destroy` to be non-null, and `Destroy`'s `noexcept` parameter type rejects throwing cleanup callbacks at compile time. Implementations can check non-nullness via template specialization rather than `!= nullptr` in constant expressions for GCC `-fsanitize=undefined` compatibility; `Resume` may throw unless a caller requires `noexcept`, matching `coroutine_handle<>::resume()`.
2. **Effects and trivial destruction:** For `h = handle()`, `h.resume()` and `h()` call `Resume(this)`, and `h.destroy()` calls `Destroy(this)`. The protected destructor `~frame_cb()` is trivial, so `constinit` derived operation states incur no dynamic teardown.
3. **Live-handle invariants:** While `*this` is alive and `h.destroy()` has not been entered, repeated calls to `this->handle()` return equal handles with the same non-null `address()`. Those handles satisfy `static_cast<bool>(h) == true`, `coroutine_handle<>::from_address(h.address()) == h`, `h.done() == false`, and distinctness from `noop_coroutine()` and every other live `coroutine_handle` or `frame_cb` object.
4. **Lifetime and repeatability:** Both `Resume` and `Destroy` may end `*this`'s lifetime before returning, and `h.resume()` and `h.destroy()` never access `*this` afterward. Calling `h.destroy()` invalidates `h` and `this->handle()`; reentrant `h.destroy()` or any post-`destroy()` call to `handle()`, `resume()`, `destroy()`, or `done()` is undefined behavior. Sequential `h.resume()` calls repeat if `Resume` leaves `*this` alive without throwing and `destroy()` has not run, while reentrant `h.resume()` is valid only while `*this` remains alive.
5. **No promise object:** `h` has no associated promise (`coroutine_handle<Promise>::from_address(h.address())` is undefined behavior). Because `std::frame_cb` produces `coroutine_handle<>` without a promise, it targets type-erased continuation protocols (`_ContextAwaitable_`, single-argument `await_suspend(coroutine_handle<>)`) rather than C++26 `with_awaitable_senders` (`[exec.with.awaitable.senders]`), whose `set_continuation` requires a non-`void` promise for `unhandled_stopped()`.
6. **Execution-agent migration and data races:** Unlike `[coroutine.handle.resumption]/1`, which leaves resuming on non-`std::thread` execution agents implementation-defined, `std::frame_cb` owns only immutable dispatch state initialized at construction. Concurrent `handle()` and non-destructive `h.resume()` calls are free of internal data races on any execution agent if user callbacks synchronize shared state, while any `h.destroy()` or lifetime-ending `Resume` must happen-after all other calls to `handle()`, `h.resume()`, and `h.destroy()`.

Handle-to-pointer recovery (`from_handle`) is omitted because every callback already receives `frame_cb*` directly and runtime discrimination conflicts with zero-overhead layouts.

In a user-defined sender operation state sketch (adapted from `root_work_base` in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and `awaitable_op_state` in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf)), the derived class embeds a value-returning child awaitable inline, catches `await_resume()` exceptions, and cleans up on shutdown:

```cpp
template<class Awaitable, class Receiver>
struct awaitable_op_state final : private std::frame_cb {
    std::optional<Awaitable> aw_;
    Receiver rcvr_;

    static void on_resume(std::frame_cb* p) noexcept {
        auto* self = static_cast<awaitable_op_state*>(p);
        using val_t = decltype(self->aw_->await_resume());
        std::optional<val_t> val;
        try {
            val.emplace(self->aw_->await_resume());
        } catch (...) {
            self->aw_.reset();
            std::execution::set_error(
                std::move(self->rcvr_), std::current_exception());
            return;
        }
        self->aw_.reset();
        std::execution::set_value(
            std::move(self->rcvr_), std::move(*val));
    }

    static void on_destroy(std::frame_cb* p) noexcept {
        auto* self = static_cast<awaitable_op_state*>(p);
        self->aw_.reset();
        std::execution::set_stopped(std::move(self->rcvr_));
    }

    awaitable_op_state(Awaitable aw, Receiver r)
        : std::frame_cb(
            std::frame_cb_target<&on_resume, &on_destroy>{})
        , aw_(std::move(aw))
        , rcvr_(std::move(r)) {}
};
```

Because `on_resume` and `on_destroy` are members of `awaitable_op_state`, `static_cast<awaitable_op_state*>(p)` is well-formed under `private` inheritance (`[expr.static.cast]`) without requiring standard layout on `awaitable_op_state`. A coroutine's `final_suspend` can symmetric-transfer inbound into `this->handle()`, whereas outbound non-coroutine code in the omitted `start()` (or `Resume`) calls `.resume()` or `post()` on any handle returned by `await_suspend` (complete implementation in `root_work_base` in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), which also supplies `await_context` and `chain_state`).

In Capy, [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L83) (`16` bytes on 64-bit, `std::is_standard_layout_v`) implements this model. Capy keeps `~frame_cb()` public, checks non-null targets via `static_assert` without `requires`, and documents non-throwing `Destroy` as a precondition; [`test/unit/ex/frame_cb.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/test/unit/ex/frame_cb.cpp) verifies `done() == false`, self-deleting callbacks in both `on_resume` and `on_destroy`, `private` inheritance, and direct `final_suspend` symmetric transfer across GCC (including `-fsanitize=undefined`), Clang, and MSVC.

## Decoupling `work_node` Preserves C++17 Codebases

Earlier design drafts placed `frame_cb` as the base class of `work_node`; [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3 decouples them. In [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), `work_node` is a plain three-pointer struct (`{resume, destroy, next}` taking `work_node*`) owned through an RAII `work_item` handle and `work_queue`, while `root_work_base` pairs `frame_cb` with a chain-tracking `chain_state` for non-coroutine launchers.

Auditing [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) confirms that `work_node` stays strictly on the queue and executor side. Only non-coroutine launch roots ([`run_async_op`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/run_async.hpp#L70) and [`root_work_base`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/root_promise_base.hpp#L246)) fabricate a synthetic `std::coroutine_handle<>`. All queued work enters `work_queue` directly as `work_node*`: [`chain_state`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/coro_chain.hpp#L217), [`strand_impl::invoker_node`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/detail/strand_impl.hpp#L115), [`scheduler_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/detail/scheduler_op.hpp#L53), and [`schedule_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L256).

| Layer | Type | Standard Floor | Role |
|---|---|---|---|
| Coroutine continuation | `std::frame_cb` | `<coroutine>` (C++20+) | Produces `std::coroutine_handle<>` (as in Capy's `run_async_op` and `root_work_base`) |
| Queue and executor item | [`work_node`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/work.hpp#L50) | C++17 (no `<coroutine>`) | Fixed three-pointer node (`resume`, `destroy`, `next`) for `work_queue` |

Leaving `work_node` as a standalone three-pointer standard-layout struct confines `std::frame_cb` to non-coroutine launch roots. Precompiled C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) continue submitting C++17 work items and draining suspended coroutine chains as `work_item` objects across translation-unit boundaries using pre-coroutine headers alone.

## Open Design Trade-offs

Five design choices in `std::frame_cb` remain open for committee evaluation:

1. **Direct invocation and destructor access:** `std::frame_cb` can expose `resume()` and `destroy()` directly or restrict invocation to `handle().resume()` and `handle().destroy()` under `private` inheritance. Similarly, keeping `~frame_cb()` `protected` prevents accidental `delete` through `frame_cb*`, while making it `public` enables `std::is_destructible_v` and standalone sentinel objects.
2. **Cost of `from_handle` recovery:** Distinguishing a `std::frame_cb` from a compiler-emitted coroutine frame at runtime forces either a shared standard-library trampoline in slot 0 plus extra per-object callback storage (adding an indirect call, increasing object size, and raising DSO-identity issues across shared libraries) or tagging every compiler coroutine frame (breaking C++20 ABI). Omitting `from_handle` avoids both costs.
3. **`constexpr` construction vs address-discriminated PAC:** Marking `frame_cb`'s constructor `constexpr` supports `constinit` operation states and works with code-space shims or constant-discriminator signing. By contrast, address-discriminated ARM64e pointer authentication (`this`-bound signatures) requires a runtime storage address and would preclude `constexpr` construction.
4. **Target binding form:** Restricting constructors to `std::frame_cb_target<Resume, Destroy>` allows zero-storage compile-time `fastcc` / PAC shims, though header templates require care with internal-linkage callbacks. A runtime function-pointer constructor supports selecting callbacks dynamically per instance without extra pointers in derived classes, but on ABI-divergent targets forces extra callback storage inside `frame_cb` or dynamic trampolines.
5. **Symmetric transfer and optimizer invariants:** Compilers need explicit invariants for HALO, LLVM `fastcc` lowering, alias analysis, and devirtualization passes when a coroutine's `final_suspend` transfers into a `std::frame_cb` handle so optimizers neither fold away calls as UB nor assume a compiler-lowered promise exists.

## Conclusion

An opaque, immovable `std::frame_cb` base class gives `std::execution` senders and callback bridges zero-allocation `std::coroutine_handle<>` creation while keeping internal frame layouts and ABI lowering under implementation control. Keeping `work_node` separate from `std::frame_cb` ensures precompiled C++17 codebases interoperate cleanly with coroutine launch roots.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Klemens Morgenstern authored Boost.Process and Boost.Cobalt and authored [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html).

The authors co-authored [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and related papers on _ContextAwaitable_ coroutine I/O. Coroutine-native I/O and `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html), [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) are complementary; each serves the domain where its design choices pay off.

The authors verified all linked papers and Capy, Corosio, and `NVIDIA/stdexec` code references on December 7, 2026, and used AI-assisted tooling for design verification and prose editing.

This paper asks for nothing.

## Acknowledgments

The authors thank Gor Nishanov for the C++20 coroutine model ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)); Christopher Kohlhoff for Resumable Expressions ([P0114R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0114r0.pdf)) and continuation executors ([P0113R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0113r0.html)); Geoff Romer, James Dennett, and Chandler Carruth for frame-visibility analysis ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)); Lewis Baker for unifying frame models ([P1342R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1342r0.pdf)); Niall Douglas for presenting [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) at Sofia; Oliver Kowalke and Nat Goodspeed for stackful coroutines ([P0876R24](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p0876r24.pdf)); and Steve Gerbino and Mungo Gill for [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) implementation work.
