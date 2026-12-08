---
title: "A Universal Continuation Model"
document: P4126R2
date: 2026-12-07
intent: info
audience: EWG, SG1, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Klemens Morgenstern <klemens.d.morgenstern@gmail.com>"
---

## Abstract

An opaque `std::frame_cb` base class gives non-coroutine callers a `std::coroutine_handle<>` with zero heap allocation while leaving the frame layout to the implementation.

In C++20, only a compiler-created coroutine produces a `std::coroutine_handle<>`. Because of that limit, a sender pipeline or callback bridge allocates a trampoline coroutine frame just to receive a completion signal. Earlier drafts proposed mandating two function pointers at fixed frame offsets, which interferes with pointer authentication, strict provenance, and custom calling conventions. Defining `std::frame_cb` as an opaque base class lets compilers choose the internal layout, while keeping `work_node` separate lets precompiled C++17 codebases stay strictly on pre-coroutine headers.

## Revision History

### R2: December 2026

- Replaced the fixed two-pointer `callback_frame` layout mandate with an opaque `std::frame_cb` base class and compile-time `std::frame_cb_target` binder shipped in Capy.
- Omitted `from_handle` from the baseline class because every callback receives `frame_cb*` directly and checked discrimination requires compiler support.
- Decoupled coroutine-free `work_node` queueing (`P4003R4`) from `std::frame_cb` so C++17 codebases such as Bloomberg BDE (`P4435R0`) remain independent of coroutine headers.
- Updated protocol terms from `IoAwaitable` and `io_env` to `_ContextAwaitable_` and `await_context`, and added pinned Capy, Corosio, `stdexec`, and BDE references (`P4240R0`, `P4435R0`).
- Moved Disclosure to the end, replaced footnote citations with inline links, removed References, and shortened prose for non-native English readers.

### R1: May 2026 (pre-Brno mailing)

- Formatting corrections.

### R0: April 2026 (post-Croydon mailing)

- Initial version.

## Non-Coroutine Callers Pay a Trampoline Frame Today

In the _ContextAwaitable_ protocol ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)), an I/O operation suspends via `await_suspend(std::coroutine_handle<>, await_context const*)` and resumes that handle through its executor when work completes. When a C++20 coroutine awaits an operation, the compiler supplies the handle from the caller's existing coroutine frame at zero extra cost.

A `std::execution` sender pipeline ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) or a callback API already holds its own operation state. Because C++20 provides only coroutines as producers of a non-noop `std::coroutine_handle<>`, bridging a sender to an awaitable forces a bridge coroutine that allocates one frame per operation ([P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf)).

Working implementations in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) eliminate that bridge frame across GCC, Clang, and MSVC. In [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), a single bridge header drives live OS sockets, DNS lookups, and timers from `NVIDIA/stdexec` pipelines with zero coroutine frames and zero heap allocations. In [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), C++17 Bloomberg BDE `bsl::function` callers launch coroutine I/O with zero trampoline frames.

## Why Mandating Frame Offsets Hurts Compiler ABIs

When WG21 merged C++20 coroutines ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)) instead of frame-visible coroutines ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)), it gave I/O libraries type-erased handles, separate `.cpp` compilation, and ABI stability. [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) (polled at Sofia in June 2025: SF 0 / F 9 / N 8 / A 2 / SA 1) observed that GCC, Clang, and MSVC share a two-pointer `{resume, destroy}` prefix at the start of every coroutine frame.

Earlier revisions of this paper proposed mandating those two function pointers at offsets 0 and 1 so user code could call `std::coroutine_handle<>::from_address(&cb)`. Mandating raw offsets creates three problems for compiler vendors and CWG:

- **Pointer provenance and object model:** `[coroutine.handle.import]` specifies `from_address` only for addresses produced by an existing coroutine frame, forcing Capy to place an inline-assembly barrier inside [`frame_cb::handle`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L139-L147) to prevent Clang alias-analysis misoptimization.
- **Security hardening:** Control Flow Integrity and ARM64e pointer authentication sign or validate internal frame pointers, which raw user structs bypass.
- **Calling-convention divergence:** Some targets, such as 32-bit x86 Clang, use `fastcall` on coroutine frame slots, requiring Capy to emit a calling-convention shim inside [`frame_cb.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L85-L96).

## An Opaque `std::frame_cb` Base Preserves ABI Freedom

Standardizing an immovable base class `std::frame_cb` removes the fixed-layout mandate while keeping zero-allocation execution on current compilers. The compiler and standard library choose `std::frame_cb`'s internal layout, pointer-signing, and calling-convention shims, while user operation states derive from it and obtain a `std::coroutine_handle<>` through a blessed member function. The proposed interface below shows how user classes bind completion functions and obtain a handle:

```cpp
namespace std {

template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*)>
struct frame_cb_target {};

class frame_cb {
    // implementation-defined layout
public:
    template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*)>
    explicit constexpr frame_cb(
        frame_cb_target<Resume, Destroy>) noexcept;

    frame_cb(frame_cb const&) = delete;
    frame_cb& operator=(frame_cb const&) = delete;

    [[nodiscard]] coroutine_handle<> handle() noexcept;
};

}
```

Passing `Resume` and `Destroy` as template arguments in `frame_cb_target` lets an implementation generate an ABI-matched or pointer-signed shim in code space when needed, while emitting two direct pointers on 64-bit GCC, Clang, and MSVC. Three rules complete the contract:

1. **Non-null compile-time targets:** Both `Resume` and `Destroy` must be non-null (`Destroy` must not throw), enforced at compile time.
2. **Self-destruction allowed:** Both `Resume` and `Destroy` callbacks receive `frame_cb*` directly and may end the lifetime of the `std::frame_cb` object before returning, matching self-deleting operation states.
3. **`done()` behavior and omitted `from_handle`:** Calling `h.done()` on a handle produced by `frame_cb::handle()` returns `false`. Handle-to-pointer recovery (`from_handle`) is omitted because every callback already receives `frame_cb*` directly and checked discrimination against compiler-emitted frames requires compiler support.

Inside a proposed sender or callback operation state adapted from `root_work_base` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf)), the derived class embeds a value-returning child awaitable inline and cleans up on shutdown:

```cpp
template<class Awaitable, class Receiver>
struct awaitable_op_state final : private std::frame_cb {
    std::optional<Awaitable> aw_;
    Receiver rcvr_;

    static void on_resume(std::frame_cb* p) noexcept {
        auto* self = static_cast<awaitable_op_state*>(p);
        auto val = self->aw_->await_resume();
        self->aw_.reset();
        std::execution::set_value(std::move(self->rcvr_), std::move(val));
    }

    static void on_destroy(std::frame_cb* p) noexcept {
        auto* self = static_cast<awaitable_op_state*>(p);
        self->aw_.reset();
        std::execution::set_stopped(std::move(self->rcvr_));
    }

    awaitable_op_state(Awaitable aw, Receiver r) noexcept
        : std::frame_cb(std::frame_cb_target<&on_resume, &on_destroy>{})
        , aw_(std::move(aw))
        , rcvr_(std::move(r)) {}
};
```

In Capy, [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_cb.hpp#L83) (`16` bytes on 64-bit, `std::is_standard_layout_v`) implements this exact interface, and [`test/unit/ex/frame_cb.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/test/unit/ex/frame_cb.cpp) verifies `done() == false`, self-deleting callbacks in both `on_resume` and `on_destroy`, `private` inheritance, and direct `final_suspend` symmetric transfer across GCC (including `-fsanitize=undefined`), Clang, and MSVC.

## Decoupling `work_node` Preserves C++17 Codebases

Early drafts placed `frame_cb` as the base class of `work_node` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3). Auditing [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) shows that `work_node` stays strictly on the queue and executor side: only C++20 coroutine roots ([`run_async_op`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/run_async.hpp#L70) and [`root_work_base`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/root_promise_base.hpp#L246)) fabricate a synthetic `std::coroutine_handle<>`, while [`chain_state`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/coro_chain.hpp#L217), `strand`, [`scheduler_op`](https://github.com/cppalliance/corosio/blob/5eb259f64974d9de9290e36d2f1e6480b5f9f494/include/boost/corosio/detail/scheduler_op.hpp#L53), and [`schedule_op`](https://github.com/cppalliance/corosio/blob/5eb259f64974d9de9290e36d2f1e6480b5f9f494/example/execution/corosio_exec.hpp#L256) enter `work_queue` directly as `work_node*`.

| Layer | Type | Standard Floor | Role |
|---|---|---|---|
| Coroutine continuation | `std::frame_cb` | C++29 | Produces `std::coroutine_handle<>` in `run_async` and `root_work_base` |
| Queue and executor item | [`work_node`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/work.hpp#L50) | C++17 | Fixed three-pointer node (`resume`, `destroy`, `next`) for `work_queue` |

Leaving `work_node` as a standalone three-pointer standard-layout struct confines `std::frame_cb` to C++29 coroutine roots. Precompiled C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) continue submitting C++17 work items and draining suspended `coro_chain` (`work_item`) objects across translation-unit boundaries using pre-coroutine headers alone.

## Open Design Trade-offs for EWG, SG1, and LEWG

Four design choices in `std::frame_cb` remain open for committee feedback:

1. **Direct invocation surface:** `std::frame_cb` can expose `resume()` and `destroy()` member functions directly, or restrict invocation to `handle().resume()` and `handle().destroy()`.
2. **Optional `from_handle` recovery:** Capy omits `from_handle(h)` because `Resume` and `Destroy` already receive `frame_cb*` directly and checking arbitrary compiler handles requires compiler support. If the standard library adds `static frame_cb* from_handle(coroutine_handle<> h) noexcept`, it can return `nullptr` on compiler-lowered frames.
3. **Symmetric transfer invariants:** Compilers need explicit preconditions for HALO and devirtualization passes when a coroutine's `final_suspend` transfers into a `std::frame_cb` handle.
4. **Target binding form:** Restricting constructors to `std::frame_cb_target<Resume, Destroy>` avoids runtime thunks on 32-bit calling conventions and signed pointers, whereas runtime function-pointer constructors trade that zero-thunk property for dynamic binding.

## Conclusion

An opaque, immovable `std::frame_cb` base class gives `std::execution` senders and callback bridges zero-allocation `std::coroutine_handle<>` creation while leaving internal frame layouts under compiler control. Keeping `work_node` separate from `std::frame_cb` ensures precompiled C++17 codebases interoperate cleanly with C++29 coroutine roots.

## Disclosure

The author provides information and serves at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Klemens Morgenstern authored Boost.Process and Boost.Cobalt and co-authored [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html).

The authors co-authored [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and related proposals for _ContextAwaitable_ coroutine I/O, which serves domains overlapping with `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) and `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)).

Falco and Morgenstern co-authored [P2469R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p2469r0.pdf) defending the Networking TS in 2021, and Falco built Boost.Beast on Boost.Asio's completion-token model. In the post-coroutine world after C++20 coroutines shipped and WG21 withdrew the Networking TS ([N5007](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5007.pdf)), the author no longer supports the Networking TS.

The author verified all linked papers and Capy and Corosio code references on December 7, 2026, and used AI-assisted tooling for design verification and prose editing.

This paper asks for nothing.

## Acknowledgments

The authors thank Gor Nishanov for the C++20 coroutine model ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)); Christopher Kohlhoff for Resumable Expressions and continuation executors ([P0113R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0113r0.html)); Geoff Romer, James Dennett, and Chandler Carruth for frame-visibility analysis ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)); Lewis Baker for unifying frame models ([P1342R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1342r0.pdf)); Niall Douglas for presenting [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) at Sofia; Oliver Kowalke and Nat Goodspeed for stackful coroutines ([P0876R24](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p0876r24.pdf)); and Steve Gerbino and Mungo Gill for [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) implementation work.
