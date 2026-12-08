---
title: "A Universal Continuation Model"
document: P4126R2
date: 2026-12-08
intent: info
audience: EWG, CWG, SG1, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Klemens Morgenstern <klemens.d.morgenstern@gmail.com>"
---

## Abstract

This paper describes `std::frame_cb`, an opaque base class that lets sender pipelines and callback code consume awaitables without allocating a trampoline frame.

Today, only a C++20 coroutine can produce a resumable `std::coroutine_handle<>`. Because of that gap, a `std::execution` sender or callback adapter must allocate an extra coroutine frame just to wait on an awaitable, unless it relies on undocumented compiler frame internals. Earlier revisions explored requiring two function pointers at fixed frame slots, which clashes with pointer authentication, Control Flow Integrity, calling-convention rules, and compiler pre-frame space. Making `std::frame_cb` opaque eliminates the trampoline allocation while leaving frame layouts under compiler control, and keeping `work_node` separate lets precompiled C++17 codebases stay on pre-coroutine headers.

## Revision History

### R2: December 2026

- Replaced the fixed two-pointer `callback_frame` layout model with an opaque `std::frame_cb` base class and compile-time `std::frame_cb_target` binder implemented as `capy::frame_cb` in Capy.
- Omitted `from_handle` because every callback receives `frame_cb*` directly and runtime discrimination conflicts with zero-overhead layouts.
- Added pre-frame ABI space considerations ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)), transfer lifetime rules, outbound stack-frame limits, a Section 1 trampoline example, and standard library and ABI impact grounded in `[exec]` and `[coroutine.handle]`.
- Decoupled coroutine-free `work_node` queueing ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) from `std::frame_cb` so C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) remain independent of coroutine headers.
- Updated protocol terms from `IoAwaitable` and `io_env` to `_ContextAwaitable_` and `await_context`, added pinned Capy, Corosio, and `NVIDIA/stdexec` references alongside [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), switched to inline hyperlinks, moved Disclosure to the end, and tightened prose.

### R1: May 2026 (pre-Brno mailing)

- Formatting corrections.

### R0: April 2026 (post-Croydon mailing)

- Initial version.

## Non-Coroutine Callers Pay a Trampoline Frame Today

In the _ContextAwaitable_ protocol ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)), an operation suspends via `await_suspend(std::coroutine_handle<>, await_context const*)` and resumes that handle through its executor. When a C++20 coroutine awaits an operation, the compiler passes the caller's existing frame handle at zero extra cost.

A `std::execution` sender pipeline ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) or a callback bridge already owns its operation state, yet C++20 gives non-coroutines no way to mint a `std::coroutine_handle<>`. In [`[exec.connect]`](https://eel.is/c++draft/exec.connect), the standard specifies `connect-awaitable` as a coroutine returning `operation-state-task`, and [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) uses a `bridge_task` coroutine. Both allocate a coroutine frame solely to wait for completion:

```cpp
// Adapted from [exec.connect] for a value-returning awaitable:
// allocates a trampoline frame just to bridge co_await to a receiver.
operation_state_task connect_awaitable(Awaitable aw, Receiver rcvr) {
    std::exception_ptr ep;
    try {
        co_await suspend_complete(
            std::execution::set_value, std::move(rcvr),
            co_await std::move(aw));
    } catch (...) { ep = std::current_exception(); }
    co_await suspend_complete(
        std::execution::set_error, std::move(rcvr), std::move(ep));
}
```

When there is no enclosing coroutine frame to elide into, or when separate compilation or type erasure blocks Heap Allocation eLision Optimization (HALO), each operation allocates that frame. To avoid this cost, [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/coroutine.hpp#L174) embeds [`__synthetic_coro_frame`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L489) and hardcodes [`__coro_promise_offset`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L108-L109) pointer arithmetic.

Implementations in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) eliminate that bridge frame through an explicit base class instead. In [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), one bridge header drives OS sockets, DNS lookups, and timers from `NVIDIA/stdexec` with zero coroutine frames and zero heap allocations. In [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), C++17 Bloomberg BDE `bsl::function` callers launch coroutine I/O with zero trampoline frames.

## Why Mandating Frame Offsets Hurts Compiler ABIs

When WG21 merged C++20 coroutines ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)) instead of frame-visible coroutines ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)), it gave libraries type-erased handles, separate `.cpp` compilation, and ABI stability. [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) explored making `coroutine_handle` specialization and ABI-compatible `from_address` implementation-defined. A Sofia June 2025 EWG poll to forward it as a defect report after removing ABI wording did not reach consensus (`SF 0 / F 9 / N 8 / A 2 / SA 1`), though the paper observed that GCC, Clang, and MSVC share a two-pointer `{resume, destroy}` frame prefix.

Earlier revisions of this paper explored mandating those two pointers in slots 0 and 1 so user code could call `std::coroutine_handle<>::from_address(&cb)`. Mandating raw user-written slots creates four problems for compiler vendors and CWG:

- **Object model and LLVM calling-convention lowering:** [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import) allows `from_address` only on addresses returned by a prior call to `coroutine_handle::address()`. Furthermore, LLVM's `CoroCleanup` lowers `__builtin_coro_resume` to `call fastcc` across architectures, including 64-bit targets. When `from_address(&cb)` is inlined at `-O2` on 64-bit Clang without Capy's inline-assembly barrier in [`frame_cb::handle`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L160-L168), `InstCombine` forwards the stored C-ABI function pointer into `call fastcc`, treats the mismatch as undefined behavior, and folds the path to `unreachable`.
- **Security hardening:** Under ARM64e pointer authentication, C++ function pointers carry signatures that `__builtin_coro_resume` mismatches when branching without matching authentication. Control Flow Integrity likewise checks indirect coroutine dispatch.
- **Calling-convention divergence:** On 32-bit x86, Clang passes the frame pointer in `%ecx` (`fastcall`) while GCC uses `cdecl` (`4(%esp)`). Capy emits `abi_thunk` and `abi_thunk_noexcept` inside [`frame_cb.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L93-L110), which complicates shared standard headers used by both compilers.
- **Targets without indirect tail calls and pre-frame space:** Some targets and ABIs cannot execute arbitrary cross-DSO indirect tail calls (for example, where callers must reload TOC or GOT registers on return, or in unoptimized builds). Existing C++20 coroutines share this limitation ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794), [llvm#52896](https://github.com/llvm/llvm-project/issues/52896)). One remedy reserves implementation storage before the `resume` pointer, filled in by the coroutine ramp or the `frame_cb` constructor. User structs passed to `from_address(&cb)` own zero bytes before `&cb`, whereas an opaque `std::frame_cb` keeps space before the `resume` slot under implementation control.

## An Opaque `std::frame_cb` Base Preserves ABI Freedom

An immovable base class `std::frame_cb` in [`<coroutine>`](https://eel.is/c++draft/coroutine.syn) removes the fixed-slot mandate while keeping zero-allocation execution. The compiler and standard library control `std::frame_cb`'s internal layout, pre-frame space, pointer signing, and calling conventions. User operation states derive from `std::frame_cb` and obtain a handle through `handle()`:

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

Passing `Resume` and `Destroy` as template arguments in `frame_cb_target` lets a compiler-assisted implementation emit ABI-matched `fastcc` lowering, pointer-signed stubs, or pointer-adjustment shims. Six handle invariants and three runtime rules define the explored design for `h = handle()`:

| Aspect | Contract (`h = handle()`) | Reference |
|---|---|---|
| Target constraints | `frame_cb_target` requires non-null `Resume` (may throw) and `noexcept` `Destroy`; specialization checks avoid `!= nullptr` under GCC `-fsanitize=undefined` | New ([`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) for `Resume`) |
| Dispatch and teardown | `h.resume()` and `h()` call `Resume(this)`; `h.destroy()` calls `Destroy(this)`; `~frame_cb()` is trivial, adding no exit-time teardown to static or `constinit` derived types | [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) |
| Observers and identity | `bool(h)` is `true`, `h.done()` is `false`, `h` is distinct from `noop_coroutine()` and all live handles, and `coroutine_handle<>::from_address(h.address()) == h` while valid | [`[coroutine.handle.general]`](https://eel.is/c++draft/coroutine.handle.general), [`[coroutine.handle.observers]`](https://eel.is/c++draft/coroutine.handle.observers), [`[coroutine.handle.compare]`](https://eel.is/c++draft/coroutine.handle.compare), [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) |
| Interior address | Repeated calls to `this->handle()` return equal handles with one non-null `address()` until invalidated, which need not equal `static_cast<void*>(this)`; the thunk bound via `frame_cb_target` adjusts the frame pointer past pre-frame bytes back to `frame_cb*` | [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import) |
| No promise object | `coroutine_handle<Promise>::from_address(h.address())` is ill-formed for `noop_coroutine_promise` and undefined behavior for any other non-`void` `Promise`; targets promise-free protocols rather than [`with_awaitable_senders`](https://eel.is/c++draft/exec.with.awaitable.senders) | [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import), [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) |
| Execution agents | `h.resume()` and `h.destroy()` may execute on any execution agent (exempt from the `std::thread`, `std::jthread`, and `main` restriction) | [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) |

- **Transfer lifetime and repeatability:** `*this` must remain alive until control enters any scheduled `Resume(this)` or `Destroy(this)` callback, and must not sit in a coroutine frame or temporary destroyed earlier. Either callback may destroy `*this` before returning, and `h.resume()` and `h.destroy()` never touch `*this` afterward. Calling `h.destroy()` (even if `Destroy` leaves `*this` alive) or a self-destroying `Resume` invalidates `h` and `this->handle()`; reentrant `h.destroy()` or post-invalidation use is undefined behavior. While `*this` stays alive and `h.destroy()` has not run, sequential `h.resume()` and cleanup `h.destroy()` remain valid even if an earlier `Resume` threw, while reentrant `h.resume()` is valid only if `*this` stays alive until every active enclosing `Resume` finishes accessing `*this`.

- **Outbound stack-frame limit:** Because `Resume` and `Destroy` return `void` rather than passing a `std::coroutine_handle<>` up the call path, calling `.resume()` from `Resume` or `set_value` from `on_resume` adds a stack frame per hop whenever post-call cleanup or local destructors remain (such as `val` in `awaitable_op_state::on_resume` or TLS restoration in `safe_resume`), at `-O0`, or on targets without tail calls (including indirect tail calls for `.resume()`). Otherwise, a `std::frame_cb` callback must act as a terminal leaf or post continuation work to an executor.

- **Data races:** `std::frame_cb` owns only immutable dispatch state initialized at construction. Concurrent calls to `handle()`, `bool(h)`, `h.address()`, `h.done()`, and non-destructive `h.resume()` are race-free when callbacks synchronize user state; `h.destroy()` or a lifetime-ending `Resume` must happen-after all other calls ([`[intro.races]`](https://eel.is/c++draft/intro.races)).

Handle-to-pointer recovery (`from_handle`) is omitted because every callback receives `frame_cb*` directly and runtime discrimination conflicts with zero-overhead layouts.

In a user-defined leaf operation state sketch (adapted from `root_work_base` in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and `awaitable_op_state` in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf)), the derived class outlives the child awaitable, embeds a child returning a movable non-reference value, catches `await_resume()` exceptions, and handles shutdown:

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

Because `on_resume` and `on_destroy` are members of `awaitable_op_state`, `static_cast<awaitable_op_state*>(p)` is well-formed under `private` inheritance ([`[expr.static.cast]`](https://eel.is/c++draft/expr.static.cast)) without standard layout. A child coroutine's `final_suspend` can symmetric-transfer inbound into `this->handle()` because the caller pins `awaitable_op_state` outside the child coroutine frame. Outbound, neither `start()` nor `on_resume` returns a handle up the call path: calling [`safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58) in Capy's [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) restores TLS afterward, and calling `set_value` with a live non-trivial `val` blocks tail-call optimization. Each synchronous hop therefore adds a stack frame unless an executor `post()` breaks the chain.

In Capy, [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91) (`16` bytes on 64-bit, `std::is_standard_layout_v<capy::frame_cb>`) implements this model. Its unit test [`test/unit/ex/frame_cb.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/test/unit/ex/frame_cb.cpp) verifies `frame_cb_target` `requires` constraints, `!std::is_destructible_v<frame_cb>`, `constinit` trivial destruction, handle identity and `done() == false`, throwing `resume()` followed by `destroy()`, self-deleting callbacks in both hooks, `private` inheritance, and `final_suspend` symmetric transfer across GCC (including `-fsanitize=undefined`), Clang, and MSVC.

## Impact on Standard Library Types and ABI

Applying `std::frame_cb` across `<execution>` and `<coroutine>` affects specific public and exposition-only types:

| Facility | Status | Effect of `std::frame_cb` |
|---|---|---|
| [`[exec.connect]`](https://eel.is/c++draft/exec.connect) (`connect-awaitable`, `operation-state-task`, `connect-awaitable-promise`, `suspend-complete`) | Modified for promise-free awaiters | When `GET-AWAITER` ([`[exec.awaitable]`](https://eel.is/c++draft/exec.awaitable)) yields a non-templated promise-free `is-awaiter<A>` (excluding `as_awaitable(p)` and `template<class Promise> await_suspend`), `connect-awaitable-state : private std::frame_cb` embeds the awaiter and receiver inline with zero coroutine allocation. It keeps `suspend-complete`'s synchronous `set_value` depth; `Promise`-requiring or templated-`await_suspend` awaitables keep `operation-state-task`, `connect-awaitable-promise`, and `suspend-complete`. |
| [`[exec.with.awaitable.senders]`](https://eel.is/c++draft/exec.with.awaitable.senders) (`with_awaitable_senders::set_continuation`) | Unchanged | `set_continuation` requires `!same_as<OtherPromise, void>` so `unhandled_stopped()` can query the caller promise; rejects `std::frame_cb::handle()`. |
| [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) (`sender-awaitable`, `awaitable-receiver`) | Unchanged | `awaitable-receiver` stores `coroutine_handle<Promise>` for `unhandled_stopped()`; rejects `std::frame_cb::handle()`. |
| [`[exec.task]`](https://eel.is/c++draft/exec.task) (`task::state`, `task::promise_type`) | Unchanged | `task::state` drives `task`'s own `coroutine_handle<promise_type>` for a `Receiver` and does not use `std::frame_cb`. |
| [`<coroutine>`](https://eel.is/c++draft/coroutine.syn) (`[coroutine.handle.general]`, `[coroutine.handle.observers]`, `[coroutine.handle.resumption]`) | Extended | [`[coroutine.syn]`](https://eel.is/c++draft/coroutine.syn) declares `frame_cb` and `frame_cb_target`; [`[coroutine.handle.general]`](https://eel.is/c++draft/coroutine.handle.general), [`[coroutine.handle.observers]`](https://eel.is/c++draft/coroutine.handle.observers), and [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) extend non-promise preconditions, `done()`, cross-agent resumption, and destruction rules without invoking `[dcl.fct.def.coroutine]`. |
| [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) (`noop_coroutine()`) | Unchanged | Compiler-owned `noop_coroutine()` already conforms to the implementation's coroutine frame ABI. |

**ABI compatibility:** Adding `std::frame_cb` and `std::frame_cb_target` to `<coroutine>` leaves existing C++20, C++23, and C++26 compiler coroutine frame layouts untouched. However, settling the open pre-frame layout for targets without indirect tail calls ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)) before freezing `sizeof(std::frame_cb)` is required so `std::frame_cb`'s own ABI and derived user types do not break later.

In `<execution>`, replacing `operation-state-task` with `connect-awaitable-state` changes the return type of `std::execution::connect(awaitable, rcvr)`. Because `operation-state-task` is exposition-only, coordinating this change before C++26 `<execution>` implementations lock their ABI avoids breaking downstream users.

## Decoupling `work_node` Preserves C++17 Codebases

Earlier design drafts placed `frame_cb` as the base class of `work_node`; [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3 decouples them. In [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), `work_node` is a plain three-pointer struct (`{resume, destroy, next}` taking `work_node*`) owned through `work_item` and `work_queue`.

Auditing [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) confirms that `work_node` stays strictly on the queue and executor side. Only non-coroutine launch roots ([`run_async_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L70) and [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246)) fabricate a synthetic `std::coroutine_handle<>`. All queued work enters `work_queue` directly as `work_node*`: [`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217), [`strand_impl::invoker_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/src/ex/detail/strand_impl.hpp#L115), [`scheduler_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/detail/scheduler_op.hpp#L53), and [`schedule_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L256).

| Layer | Type | Standard Floor | Role |
|---|---|---|---|
| Coroutine continuation | `std::frame_cb` | `<coroutine>` (C++20+) | Produces `std::coroutine_handle<>` (as in Capy's `run_async_op` and `root_work_base`) |
| Queue and executor item | [`work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) | C++17 (no `<coroutine>`) | Fixed three-pointer node (`resume`, `destroy`, `next`) for `work_queue` |

Leaving `work_node` standalone confines `std::frame_cb` to non-coroutine launch roots. Precompiled C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) submit C++17 work items and drain suspended coroutine chains as `work_item` objects using pre-coroutine headers alone.

## Open Design Trade-offs

Six design choices in `std::frame_cb` remain open for committee evaluation:

1. **Direct invocation and destructor access:** `std::frame_cb` can expose `resume()` and `destroy()` directly or restrict invocation to `handle()` under `private` inheritance. Similarly, keeping `~frame_cb()` `protected` prevents accidental `delete` through `frame_cb*`, while `public` enables `std::is_destructible_v` and standalone sentinel objects.
2. **Cost of `from_handle` recovery:** Distinguishing `std::frame_cb` from compiler frames at runtime requires either a shared standard-library trampoline in slot 0 plus extra per-object storage (adding an indirect call, extra bytes, and DSO-identity checks) or tagging every compiler frame (breaking C++20 ABI). Omitting `from_handle` avoids both costs.
3. **`constexpr` construction vs address-discriminated PAC:** Marking `frame_cb`'s constructor `constexpr` supports `constinit` operation states and code-space shims or constant-discriminator signing. Address-discriminated ARM64e pointer signing requires a runtime storage address and precludes `constexpr` construction.
4. **Target binding form:** Restricting constructors to `std::frame_cb_target<Resume, Destroy>` enables zero-storage compile-time shims (`fastcc`, PAC, and pre-frame pointer adjustments), though header templates require care with internal-linkage callbacks. A runtime function-pointer constructor selects callbacks dynamically per instance without extra fields in derived classes, but forces extra storage inside `frame_cb` or dynamic trampolines on ABI-divergent targets.
5. **Outbound handle return vs leaf posting:** Because `Resume` and `std::execution::set_value` return `void`, a callback cannot return a continuation handle up the call path after local cleanup or to an iterative trampoline loop. Only a direct or indirect tail call at the very end of the callback avoids growing the stack when the target permits it. Supporting unbounded synchronous chains after cleanup would require a separate return-handle channel, whereas the present design relies on terminal leaves or executor `post()` calls.
6. **Pre-frame storage across platforms and inlining:** Reserving implementation storage before `resume` (populated by the coroutine ramp or the `frame_cb` constructor) addresses targets without indirect tail calls ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)). While `std::frame_cb`'s opaque layout leaves room for this remedy, sizing and coordinating that storage across a target's sub-ABIs, compilation modes (`-O0` vs `-O2`, cross-DSO), and templated-coroutine inlining boundaries remains open, non-trivial compiler design work rather than a settled specification.

## Conclusion

An opaque, immovable `std::frame_cb` base class gives `std::execution` senders and callback bridges zero-allocation `std::coroutine_handle<>` creation while keeping frame layouts, pre-frame slots, and ABI lowering under implementation control. Keeping `work_node` separate ensures precompiled C++17 codebases interoperate cleanly with coroutine launch roots, while pre-frame indirect-tailcall storage and outbound chain semantics remain open design problems for compiler vendors and library specification.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Klemens Morgenstern authored Boost.Process and Boost.Cobalt and authored [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html).

The authors have a professional interest in the adoption of Boost.Capy and Boost.Corosio, and coroutine-native I/O and `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html), [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that `std::frame_cb` is prototyped in Boost.Capy as `capy::frame_cb`, while pre-frame indirect-tail-call storage and outbound stack-frame limits across compiler ABIs remain open design trade-offs rather than a shipping standard library.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf).

Methodology: Linked papers, C++ working-draft references, and Boost.Capy, Boost.Corosio, and `NVIDIA/stdexec` code references were inspected and verified on December 8, 2026.

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

- **The late Gor Nishanov** - Remembered for the C++20 coroutine model ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)).
- **Christopher Kohlhoff** - For Resumable Expressions ([P0114R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0114r0.pdf)) and continuation executors ([P0113R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0113r0.html)).
- **Geoff Romer, James Dennett, and Chandler Carruth** - For frame-visibility analysis ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)).
- **Lewis Baker** - For unifying frame models ([P1342R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1342r0.pdf)).
- **Niall Douglas** - For presenting [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) at Sofia.
- **Oliver Kowalke and Nat Goodspeed** - For stackful coroutines ([P0876R24](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p0876r24.pdf)).
- **Iain Sandoe and Corentin Jabot** - For ABI and standard-library review feedback.
- **Steve Gerbino and Mungo Gill** - For [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) implementation work.
