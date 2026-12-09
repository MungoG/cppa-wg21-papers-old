---
title: "Consuming Awaitables Without a Coroutine Frame"
document: P4126R2
date: 2026-12-09
intent: info
audience: EWG, CWG, SG1, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Klemens Morgenstern <klemens.d.morgenstern@gmail.com>"
---

## Abstract

This paper describes how non-coroutine callers can consume C++20 awaitables by declaring an ordinary C++ object that synthesizes a `std::coroutine_handle<>` in place.

System-level asynchronous I/O completes by calling `resume()` on a `std::coroutine_handle<>`. A C++20 coroutine already owns a frame handle, whereas a `std::execution` sender or a callback owns a C++ state object and must heap-allocate an extra helper coroutine frame just to obtain a handle for the operating-system reactor. An opaque base class, `std::frame_cb`, lets any immovable caller-declared object produce a valid `std::coroutine_handle<>` with zero heap allocation while keeping internal frame layouts, pointer signing, calling conventions, and pre-frame storage under compiler control. Keeping the three-pointer `work_node` queue struct separate lets precompiled C++17 codebases share the same scheduler using pre-coroutine headers alone.

## Revision History

### R2: December 2026

- Changed title from "A Universal Continuation Model" to "Consuming Awaitables Without a Coroutine Frame", clarified the system-level I/O purpose (`on_os_completion`), and added BDE callback and sender integration examples ahead of the compiler ABI analysis.
- Replaced the fixed two-pointer `callback_frame` layout model with an opaque `std::frame_cb` base class and compile-time `std::frame_cb_target` binder implemented as `capy::frame_cb` in Boost.Capy.
- Added pre-frame ABI space considerations ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)), transfer lifetime rules, outbound stack-frame limits, and standard-library impact grounded in `[exec]` and `[coroutine.handle]`.
- Decoupled C++17 `work_node` queueing ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) from `std::frame_cb` so C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) compile against pre-coroutine headers.
- Updated protocol terms from _IoAwaitable_ and `io_env` to _ContextAwaitable_ and `await_context`, added pinned Boost.Capy, Boost.Corosio, and `NVIDIA/stdexec` references alongside [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), moved Disclosure after Conclusion, and simplified prose for non-native English readers.

### R1: May 2026 (pre-Brno mailing)

- Formatting corrections.

### R0: April 2026 (post-Croydon mailing)

- Initial version.

## 1. System I/O Needs a Coroutine Handle Without a Heap Allocation

C++20 `<coroutine>` ([`[coroutine.handle]`](https://eel.is/c++draft/coroutine.handle)) represents a suspended continuation as `std::coroutine_handle<>`, and C++26 `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html), [`[exec.connect]`](https://eel.is/c++draft/exec.connect)) lets sender pipelines connect to awaitables. At the operating-system boundary (IOCP, `epoll`, `kqueue`, or `io_uring`), an awaitable I/O operation suspends via `await_suspend` and registers a `std::coroutine_handle<>` with the reactor, either directly or through an executor queue ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)). When the transfer finishes, the completion path resumes that handle:

```cpp
void on_os_completion(std::coroutine_handle<> h)
{
    // ... record bytes transferred or error code ...
    h.resume(); // requires a coroutine_handle<> - where did a non-coroutine caller get h?
}
```

When a C++20 coroutine awaits the operation, the compiler passes the caller's existing frame handle at zero extra cost. When the caller is a `std::execution` sender or a C++ callback, the caller already owns an operation state or callback object, yet C++20 creates a resumable `std::coroutine_handle<>` only for compiler-generated coroutine frames.

To obtain that handle legally, [`[exec.connect]`](https://eel.is/c++draft/exec.connect) specifies `connect-awaitable` as a helper coroutine returning `operation-state-task`, and [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) uses a `bridge_task` coroutine:

```cpp
// Adapted from [exec.connect] for a value-returning awaitable:
// allocates a helper coroutine frame solely to obtain a coroutine_handle<>.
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

Whenever the caller is ordinary non-coroutine code, or whenever separate compilation or type erasure prevents Heap Allocation eLision Optimization (HALO), every I/O operation heap-allocates that extra coroutine frame. [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/coroutine.hpp#L174) avoids that allocation by embedding [`__synthetic_coro_frame`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L489) and hardcoding [`__coro_promise_offset`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__connect_awaitable.hpp#L108-L109) pointer arithmetic against undocumented compiler layouts. [Boost.Capy](https://github.com/cppalliance/capy) and [Boost.Corosio](https://github.com/cppalliance/corosio) replace that layout assumption with an opaque base class. That base class drives OS sockets, DNS lookups, and timers from `NVIDIA/stdexec` in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and launches coroutine I/O from C++17 Bloomberg BDE `bsl::function` callbacks in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) with zero helper coroutine frames.

Non-coroutine callers need a standard way to declare an object, synthesize a `std::coroutine_handle<>` from it, and hand that handle to the reactor without allocating memory.

## 2. How a Caller-Declared Object Consumes an Awaitable

An immovable base class `std::frame_cb` in [`<coroutine>`](https://eel.is/c++draft/coroutine.syn) lets a non-coroutine caller declare an object that synthesizes a `std::coroutine_handle<>` in place. The caller derives its operation state or callback state from `std::frame_cb`, binds static `Resume` and `Destroy` functions at compile time through `std::frame_cb_target`, and calls `handle()`:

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

### 2.1 Callback Callers and Incremental Adoption in BDE

Large callback-based codebases such as Bloomberg's Basic Development Environment (BDE) face function coloring when adopting C++20 coroutines ([P2024R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2024r0.pdf)). Turning a low-level I/O function into a coroutine normally forces callers above it to become coroutines too, which is impractical across thousands of existing `bsl::function` interfaces.

Deriving a small callback object from `std::frame_cb` stops viral coroutine signatures at the component boundary and enables incremental adoption ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)). Shown for a `void`-returning `await_suspend` and a value-returning `await_resume()`, `callback_waiter` needs `<coroutine>` alone:

```cpp
template<class Awaitable, class Callback>
struct callback_waiter final : private std::frame_cb {
    Awaitable aw_;
    Callback cb_;

    static void on_resume(std::frame_cb* p) {
        auto* self = static_cast<callback_waiter*>(p);
        self->cb_(self->aw_.await_resume());
    }

    static void on_destroy(std::frame_cb*) noexcept {}

    callback_waiter(Awaitable aw, Callback cb)
        : std::frame_cb(
            std::frame_cb_target<&on_resume, &on_destroy>{})
        , aw_(std::move(aw))
        , cb_(std::move(cb)) {}

    void start() {
        if (aw_.await_ready()) {
            on_resume(this);
            return;
        }
        aw_.await_suspend(this->handle()); // reactor receives h
    }
};
```

A non-coroutine caller declares `callback_waiter` directly on the stack or inside a connection object with zero heap allocation:

```cpp
callback_waiter op{sock.read_some(buf), [&](auto res) { /* use bytes */ }};
op.start();
ioc.run(); // on_os_completion(h) calls h.resume() -> op.on_resume()
```

When an asynchronous entry point returns before I/O completes, as in BDE's [`demo_2_callback_bridge.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L168) ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)), the bridge constructs that single callback object in the caller's `bslma::Allocator` arena, preserving existing `bsl::function` signatures with zero helper coroutine frame.

### 2.2 Sender Integration Without a Helper Coroutine

The same base class connects an awaitable to a `std::execution` receiver. In a leaf operation state sketch (adapted from `root_work_base` in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and `awaitable_op_state` in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) for a `void`-returning `await_suspend` and a movable value result), `std::execution::connect` returns an immovable object owned inline by the parent sender or caller. Calling `start()` passes `this->handle()` directly to `await_suspend`:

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

    void start() noexcept {
        try {
            if (aw_->await_ready()) {
                on_resume(this);
                return;
            }
            aw_->await_suspend(this->handle()); // reactor receives h
        } catch (...) {
            aw_.reset();
            std::execution::set_error(
                std::move(rcvr_), std::current_exception());
        }
    }
};
```

When `on_os_completion` later calls `h.resume()`, control enters `on_resume` on that declared object with zero helper coroutine allocation. Because `on_resume` and `on_destroy` are members of `awaitable_op_state`, `static_cast<awaitable_op_state*>(p)` is well-formed under `private` inheritance ([`[expr.static.cast]`](https://eel.is/c++draft/expr.static.cast)) without requiring standard layout. Boost.Capy's [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) extends the same pattern to `bool`-returning and handle-returning `await_suspend` as well as two-argument _ContextAwaitable_ `await_suspend(this->handle(), &env_)`. When `await_suspend` returns a non-noop handle, `root_work_base` resumes it through [`safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58) so the caller's thread-local allocator state stays intact.

### 2.3 Handle Contract and Lifetime Rules

Six handle invariants and two runtime rules define the contract for `h = handle()`:

| Aspect | Contract (`h = handle()`) | Reference |
|---|---|---|
| Target constraints | `frame_cb_target` requires non-null `Resume` (may throw) and `noexcept` `Destroy`; template specialization avoids `!= nullptr` rejections under GCC `-fsanitize=undefined` | [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) |
| Dispatch and teardown | `h.resume()` and `h()` call `Resume(this)`; `h.destroy()` calls `Destroy(this)`; `~frame_cb()` is `protected` and trivial, adding zero exit-time work to static or `constinit` objects | [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) |
| Observers and identity | `bool(h)` is `true`, `h.done()` is `false`, `h` is distinct from `noop_coroutine()` and all other live handles, and `coroutine_handle<>::from_address(h.address()) == h` while valid | [`[coroutine.handle.general]`](https://eel.is/c++draft/coroutine.handle.general), [`[coroutine.handle.observers]`](https://eel.is/c++draft/coroutine.handle.observers), [`[coroutine.handle.compare]`](https://eel.is/c++draft/coroutine.handle.compare), [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) |
| Interior address | Repeated calls to `this->handle()` return equal handles with one non-null `address()` until invalidated; `address()` may point inside `*this` rather than equal `static_cast<void*>(this)` | [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import) |
| Type-erased handle | `h` is a `coroutine_handle<void>` for one-argument and _ContextAwaitable_ suspension; `coroutine_handle<Promise>::from_address(h.address())` is ill-formed for `noop_coroutine_promise` and undefined behavior for other non-`void` `Promise` types | [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import), [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) |
| Execution agents | `h.resume()` and `h.destroy()` may run on any execution agent, exempt from the `std::thread`, `std::jthread`, and `main` restriction | [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption) |

- **Pinned lifetime and invalidation:** The caller keeps `*this` alive at a fixed address (on a blocked stack frame, inside a parent sender operation state, or inside a connection slot) until control enters any scheduled `Resume(this)` or `Destroy(this)` callback. A child coroutine's `final_suspend` can symmetric-transfer inbound into `this->handle()` because `*this` outlives the child frame. Either callback may destroy `*this` before returning, and `h.resume()` and `h.destroy()` stop touching `*this` once the callback begins. Calling `h.destroy()` or a self-destroying `Resume` invalidates `h` and `this->handle()`, making post-invalidation use or reentrant `h.destroy()` undefined behavior. While `*this` remains alive before `h.destroy()`, sequential `h.resume()` calls and final `h.destroy()` cleanup remain valid even after an earlier `Resume` threw, and reentrant `h.resume()` is valid if `*this` outlives all active `Resume` calls.
- **Data races:** `std::frame_cb` stores only immutable dispatch state set at construction. Concurrent calls to `handle()`, `bool(h)`, `h.address()`, `h.done()`, and non-destructive `h.resume()` are race-free when callbacks synchronize user state. Calling `h.destroy()` or a lifetime-ending `Resume` must happen-after all other operations on `h` ([`[intro.races]`](https://eel.is/c++draft/intro.races)).

In Boost.Capy, [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91) (`16` bytes on 64-bit, `std::is_standard_layout_v<capy::frame_cb>`) implements this interface. Its test suite [`test/unit/ex/frame_cb.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/test/unit/ex/frame_cb.cpp) verifies `frame_cb_target` constraints, `!std::is_destructible_v<frame_cb>`, `constinit` construction, handle identity, `done() == false`, throwing `resume()` followed by `destroy()`, self-deleting callbacks, `private` inheritance, and `final_suspend` symmetric transfer across GCC (including `-fsanitize=undefined`), Clang, and MSVC.

Declaring a derived `std::frame_cb` object gives non-coroutine callers a standard, zero-allocation `std::coroutine_handle<>` while hiding internal frame representation.

## 3. Why Fixed Frame Pointers Break Compiler ABIs

When WG21 adopted C++20 coroutines ([P0912R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0912r5.html)) instead of frame-visible coroutines ([P1063R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1063r0.pdf)), it gave libraries type-erased handles, separate `.cpp` compilation, and ABI stability. [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html) observed that GCC, Clang, and MSVC share a two-pointer `{resume, destroy}` prefix and explored making `coroutine_handle` specialization and ABI-compatible `from_address` implementation-defined; a June 2025 Sofia EWG poll to forward it as a defect report after removing ABI wording did not reach consensus (`SF 0 / F 9 / N 8 / A 2 / SA 1`).

Earlier revisions of this paper explored standardizing those two raw function pointers at offsets 0 and 1 in a user struct so callers could write `std::coroutine_handle<>::from_address(&cb)`. Requiring fixed user-written pointers creates four compiler ABI problems that an opaque `std::frame_cb` and `std::frame_cb_target` avoid:

- **Object model and LLVM `fastcc` lowering:** [`[coroutine.handle.export.import]`](https://eel.is/c++draft/coroutine.handle.export.import) permits `from_address` only on addresses returned by `coroutine_handle::address()`. In addition, LLVM's `CoroCleanup` lowers `__builtin_coro_resume` to `call fastcc`, including on 64-bit targets. When `from_address(&cb)` is inlined at `-O2` on 64-bit Clang without the inline-assembly barrier in [`capy::frame_cb::handle`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L160-L168), `InstCombine` forwards the C-ABI function pointer into `call fastcc`, treats the calling-convention mismatch as undefined behavior, and replaces the call with `unreachable`.
- **Pointer authentication and Control Flow Integrity:** On ARM64e, C++ function pointers include cryptographic signatures with a different context than `__builtin_coro_resume` expects. Hardware Control Flow Integrity checks indirect coroutine branches in the same way.
- **32-bit x86 calling-convention split:** On 32-bit x86, Clang passes the frame pointer in `%ecx` (`fastcall`) whereas GCC passes it on the stack (`cdecl`). Capy bridges that split with `abi_thunk` and `abi_thunk_noexcept` inside [`frame_cb.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L93-L110), which is awkward to mandate as a raw user layout in shared headers.
- **Pre-frame storage on targets without indirect tail calls:** Targets whose ABIs must restore TOC or GOT registers after cross-DSO calls (or `-O0` builds) cannot execute arbitrary indirect tail calls for symmetric transfer ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794), [llvm#52896](https://github.com/llvm/llvm-project/issues/52896)). Reserving implementation bytes before the `resume` pointer inside `std::frame_cb` gives compilers room for return-state metadata, whereas a user struct passed to `from_address(&cb)` owns zero bytes before `&cb`.

Passing `Resume` and `Destroy` through `std::frame_cb_target` lets each compiler emit `fastcc` thunks, pointer-signed stubs, or pre-frame pointer adjustments without exposing coroutine frame offsets to user code.

## 4. Impact on Standard Library Types and ABI

Applying `std::frame_cb` across `<execution>` and `<coroutine>` affects two facilities and leaves four unchanged:

| Facility | Status | Effect of `std::frame_cb` |
|---|---|---|
| [`[exec.connect]`](https://eel.is/c++draft/exec.connect) (`connect-awaitable`, `operation-state-task`, `connect-awaitable-promise`, `suspend-complete`) | Modified for promise-free awaiters | For a non-templated, promise-free `is-awaiter<A>` from `GET-AWAITER` ([`[exec.awaitable]`](https://eel.is/c++draft/exec.awaitable)), `connect-awaitable-state : private std::frame_cb` embeds the awaiter and receiver inline with zero coroutine allocation and preserves `suspend-complete`'s synchronous `set_value` depth. Awaitables that use `as_awaitable(p)` or `template<class Promise> await_suspend` keep `operation-state-task`, `connect-awaitable-promise`, and `suspend-complete`. |
| [`[exec.with.awaitable.senders]`](https://eel.is/c++draft/exec.with.awaitable.senders) (`with_awaitable_senders::set_continuation`) | Unchanged | `set_continuation` requires `!same_as<OtherPromise, void>` so `unhandled_stopped()` can query the caller promise, rejecting `std::frame_cb::handle()`. |
| [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) (`sender-awaitable`, `awaitable-receiver`) | Unchanged | `awaitable-receiver` stores `coroutine_handle<Promise>` for `unhandled_stopped()`, rejecting `std::frame_cb::handle()`. |
| [`[exec.task]`](https://eel.is/c++draft/exec.task) (`task::state`, `task::promise_type`) | Unchanged | `task::state` drives `task`'s own compiler-allocated `coroutine_handle<promise_type>` directly. |
| [`<coroutine>`](https://eel.is/c++draft/coroutine.syn) ([`[coroutine.handle.general]`](https://eel.is/c++draft/coroutine.handle.general), [`[coroutine.handle.observers]`](https://eel.is/c++draft/coroutine.handle.observers), [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption)) | Extended | [`[coroutine.syn]`](https://eel.is/c++draft/coroutine.syn) declares `frame_cb` and `frame_cb_target`, and `[coroutine.handle]` extends non-promise preconditions, `done()`, cross-agent resumption, and destruction rules alongside [`[dcl.fct.def.coroutine]`](https://eel.is/c++draft/dcl.fct.def.coroutine). |
| [`[coroutine.noop]`](https://eel.is/c++draft/coroutine.noop) (`noop_coroutine()`) | Unchanged | Compiler-owned `noop_coroutine()` already follows the implementation's coroutine frame ABI. |

Adding `std::frame_cb` and `std::frame_cb_target` to `<coroutine>` leaves existing C++20, C++23, and C++26 compiler coroutine frames unchanged. Compiler vendors still need to settle pre-frame storage for targets that lack indirect tail calls ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)) before freezing `sizeof(std::frame_cb)`, because changing `sizeof(std::frame_cb)` later would break derived user types.

In `<execution>`, replacing `operation-state-task` with `connect-awaitable-state` changes the concrete return type of `std::execution::connect(awaitable, rcvr)`. Because `operation-state-task` is exposition-only, coordinating this update before C++26 `<execution>` implementations freeze their ABIs preserves binary compatibility for downstream libraries.

## 5. Keeping `work_node` Separate Preserves C++17 Codebases

Earlier drafts of this design placed `frame_cb` as the base class of `work_node`. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3 separates them so `work_node` stays a plain three-pointer struct (`{resume, destroy, next}` taking `work_node*`) owned through `work_item` and `work_queue`.

Auditing [Boost.Capy](https://github.com/cppalliance/capy) and [Boost.Corosio](https://github.com/cppalliance/corosio) shows that only non-coroutine launch roots ([`run_async_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L70) and [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246)) synthesize a `std::coroutine_handle<>`. Every queued item enters `work_queue` directly as `work_node*`: [`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217), [`strand_impl::invoker_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/src/ex/detail/strand_impl.hpp#L115), [`scheduler_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/detail/scheduler_op.hpp#L53), and [`schedule_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L256).

| Layer | Type | Standard Floor | Role |
|---|---|---|---|
| Coroutine continuation | `std::frame_cb` | `<coroutine>` (C++20+) | Synthesizes `std::coroutine_handle<>` in non-coroutine roots (`run_async_op`, `root_work_base`) |
| Queue and executor item | [`work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) | C++17 (`<utility>` only) | Fixed three-pointer node (`resume`, `destroy`, `next`) for `work_queue` |

Confining `std::frame_cb` to C++20 launch roots lets precompiled C++17 codebases such as Bloomberg BDE ([P4435R0](https://isocpp.org/files/papers/P4435R0.pdf)) submit C++17 work items and drain suspended coroutine chains as `work_item` objects using pre-coroutine headers alone.

## 6. Open Design Trade-offs

Six design choices in `std::frame_cb` remain open for committee evaluation:

1. **Direct invocation and destructor access:** `std::frame_cb` can expose `resume()` and `destroy()` member functions directly, or restrict invocation to `handle()` under `private` inheritance. Keeping `~frame_cb()` `protected` prevents accidental `delete` through `frame_cb*`, whereas making it `public` satisfies `std::is_destructible_v` and allows standalone sentinel objects.
2. **Omission of `from_handle` recovery:** Every callback receives `frame_cb*` directly. Recovering `frame_cb*` from an arbitrary `std::coroutine_handle<>` at runtime would require either a shared standard-library slot-0 trampoline with extra per-object storage and cross-DSO checks, or tagging every compiler coroutine frame and breaking C++20 ABI. Omitting `from_handle` avoids both costs.
3. **`constexpr` construction versus address-discriminated PAC:** Marking the `frame_cb` constructor `constexpr` enables `constinit` operation states and code-space shims or constant-discriminator pointer signing. Address-discriminated ARM64e signing requires the object's runtime address and precludes `constexpr` construction.
4. **Compile-time versus runtime target binding:** Binding `Resume` and `Destroy` via `std::frame_cb_target<Resume, Destroy>` enables zero-storage compile-time shims (`fastcc`, PAC, and pre-frame pointer adjustments), though header templates require care with internal-linkage callbacks. A constructor taking runtime function pointers selects callbacks per instance without extra fields in derived classes, at the cost of extra storage inside `frame_cb` or dynamic thunks on ABI-divergent targets.
5. **Outbound stack frames after local cleanup:** Because `Resume` and `std::execution::set_value` return `void`, a callback cannot return a next `std::coroutine_handle<>` to an iterative trampoline loop. Post-call work (such as destroying `val` in `awaitable_op_state::on_resume`, restoring thread-local state in `safe_resume`, compiling at `-O0`, or running on targets that lack indirect tail calls) adds one stack frame per synchronous hop unless an executor `post()` breaks the chain. Supporting unbounded synchronous chains after cleanup would require a handle-returning signature.
6. **Pre-frame storage across sub-ABIs and inlining:** Reserving implementation storage before `resume` addresses targets that lack indirect tail calls ([GCC Bug 94794](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=94794)). Sizing and coordinating that space across sub-ABIs, `-O0` versus `-O2` builds, cross-DSO boundaries, and templated-coroutine inlining remains open compiler engineering work rather than a settled specification.

Each choice trades interface generality against `sizeof(std::frame_cb)`, `constexpr` support, or compiler ABI complexity.

## 7. Conclusion

System-level I/O operations complete by calling `resume()` on a `std::coroutine_handle<>`. An opaque, immovable `std::frame_cb` base class lets `std::execution` senders and C++ callbacks declare an object in place, synthesize a valid `std::coroutine_handle<>` with zero heap allocation, and pass it directly to awaitables and OS reactors while leaving frame layouts and ABI lowering under compiler control. Keeping `work_node` separate lets precompiled C++17 codebases share the same scheduler on `<utility>` alone, while pre-frame indirect-tail-call storage and outbound synchronous chain depth remain open trade-offs for compiler vendors and library specification.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Klemens Morgenstern authored Boost.Process and Boost.Cobalt and authored [P3203R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3203r0.html).

The authors have a professional interest in the adoption of Boost.Capy and Boost.Corosio, and coroutine-native I/O and `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html), [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that `std::frame_cb` is prototyped in Boost.Capy as `capy::frame_cb`, while pre-frame indirect-tail-call storage and outbound stack-frame limits across compiler ABIs remain open design trade-offs rather than a shipping standard library.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4255R0](https://isocpp.org/files/papers/P4255R0.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf).

Methodology: Linked papers, C++ working-draft references, and Boost.Capy, Boost.Corosio, and `NVIDIA/stdexec` code references were inspected and verified on December 9, 2026.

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
- **Steve Gerbino and Mungo Gill** - For [Boost.Capy](https://github.com/cppalliance/capy) and [Boost.Corosio](https://github.com/cppalliance/corosio) implementation work.
