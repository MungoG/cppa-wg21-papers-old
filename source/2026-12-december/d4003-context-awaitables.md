---
title: "A Minimal Coroutine Execution Model"
document: P4003R4
date: 2026-12-07
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Steve Gerbino <steve@gerbino.co>"
  - "Mungo Gill <mungo.gill@me.com>"
---

## Abstract

C++20 coroutines are an untapped resource in the standard. Their language mechanics shipped in C++20, but their shared execution story is ready to be completed. Today, every coroutine library invents its own way to resume, cancel, and allocate frames, so tasks from one framework do not compose with executors from another.

If we lean into coroutines with an open mind, we get everything. We get clean, natural code for users (`co_await f()`), high performance with zero steady-state allocations and RAII teardown, clean integration with `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) senders, and seamless compatibility with existing callback-driven codebases.

The _ContextAwaitable_ protocol delivers three things at every suspension point: an executor, a stop token, and a frame allocator. A coroutine-free `work_item` and `work_queue` layer lets coroutine chains (`coro_chain`), native I/O operations, senders, and callbacks share one executor interface and clean up safely on shutdown. Everything in this paper comes from a complete implementation in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio), illustrated by the self-contained [Compiler Explorer](https://godbolt.org/z/zWeKs3nhf) example.

## Revision History

### R4: December 2026

* Renamed protocol symbols to match Capy: _IoAwaitable_ to _ContextAwaitable_, _IoRunnable_ to _ContextRunnable_, `io_env` to `await_context`, `io_awaitable_promise_base` to `context_awaitable_promise_base`, `get_cached_frame_allocator` / `set_cached_frame_allocator` to `get_current_frame_allocator` / `set_current_frame_allocator`, and `get_io_executor` to `get_context_executor`.
* Replaced `continuation` with the unified `work` and `chain` hierarchy (`work_node`, `work_item`, `work_queue`, `coro_chain`, `chain_state`, `root_promise_base`, and `root_work_base`), keeping `work_node` as a standalone C++17 struct decoupled from `frame_cb`.
* Updated _Executor_ to `dispatch(coro_chain&&)` and `post(work_item&&)` so coroutines, native I/O operations, senders, and callbacks share one queue and RAII teardown model.
* Added Section 7 "One Operation Type Satisfies Both Protocols - Senders and Callbacks": the _AwaitableSender_ concept and `awaitable_sender_base` mixin prototyped in Capy, plus non-coroutine callback compatibility for Boost.Asio and BDE, citing [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf) for the opaque `frame_cb` and `frame_cb_target` design.
* Rewrote Abstract and Conclusion, updated Sections 2-6 with specific cross-references, moved Disclosure to the end, removed Suggested Straw Poll and References, switched to inline hyperlinks with minimal parentheticals, and compressed the text for ESL readers.

### R3: May 2026 (pre-Brno mailing)

* Corrected internal section cross-reference in Acknowledgements and formatting.

### R2: April 2026 (post-Croydon mailing)

* Title changed from "Coroutines for I/O" to "A Minimal Coroutine Execution Model".
* Moved design rationale to [P4172R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r0.pdf) and networking context to [P4100R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4100r0.pdf).

### R1: March 2026 (pre-Croydon mailing)

* Introduced `safe_resume` TLS save/restore and intrusive `continuation`.

### R0: March 2026 (pre-Croydon mailing)

* Initial version.

## 1. Introduction

The model is implemented in [Capy](https://github.com/cppalliance/capy) (protocol) and [Corosio](https://github.com/cppalliance/corosio) (networking). It complements `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)): Each serves the domain where its design pays off, and a coroutine-free `work` layer lets coroutines, senders, and callback-driven frameworks (such as Boost.Asio and BDE) share one execution surface.

## 2. What We Get

The model provides:

| Facility | What users can write |
|---|---|
| _ContextAwaitable_ | Interoperable tasks and awaitables |
| _ContextRunnable_ | Interoperable launch functions |
| _Executor_ | Interoperable executors |
| _ExecutionContext_ | User-defined execution contexts |
| `execution_context` | Platform event loops and services |
| `get_current_frame_allocator`, `set_current_frame_allocator` | Custom frame allocators |
| `executor_ref` | Type-erased executor reference |
| `await_context` | Forward-propagated execution environment |
| `this_coro::environment`, `executor`, `stop_token`, `frame_allocator` | Coroutine environment access tags |
| `work_node`, `work_item`, `work_queue` | Coroutine-free intrusive work and RAII FIFO queue |
| `coro_chain`, `chain_state`, `root_promise_base`, `root_work_base` | RAII coroutine-chain ownership and non-coroutine bridges |

The coroutine-free `work` types (`work_node`, `work_item`, `work_queue`) have no `<coroutine>` dependency and compile in strict C++17 translation units independently of `frame_cb`. Non-coroutine code can post callbacks, native reactor operations, and sender operation states through the exact same `Executor::post(work_item&&)` used by coroutines.

This protocol is a companion to [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) `std::execution`. [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) compares four alternatives - sender/receiver, Boost.Asio completion handlers, pure coroutine libraries, and ecosystem-only conventions - and explains why a shared standard vocabulary is needed.

## 3. What Coroutines Need

A suspended coroutine needs three things: where to resume (executor), whether to stop (stop token), and where child frames are allocated (frame allocator). It also needs a way to launch from non-coroutine code.

### 3.1 How to Suspend

Standard C++ provides one statement for suspension:

```cpp
co_await f();
```

When a coroutine suspends, control passes to the awaitable returned by `f()`. That awaitable holds the suspended coroutine handle and must eventually resume it:

```cpp
std::coroutine_handle<> h = /* ...the suspended coroutine... */;

h.resume();  // resumes on the current thread - which may be wrong
```

Calling `h.resume()` directly resumes on the current thread, possibly while holding a lock or inside a reactor callback. For I/O such as:

```cpp
auto [ec, n] = co_await stream.read_some(buf);
```

the reactor completes the read on an OS thread, and the coroutine must resume on its designated executor. Synchronous awaitables return `true` from `await_ready()` and never suspend. The protocol handles both cases.

### 3.2 How to Resume

When an operation completes, the reactor does not call `h.resume()`. It submits the suspended coroutine chain to its executor:

```cpp
ex.post(std::move(chain)); // or ex.dispatch(std::move(chain))
```

The executor controls when and where the coroutine runs.

### 3.3 How to Stop

Cancellation stays invisible until needed, then takes one line using `std::stop_token`:

```cpp
auto token = co_await this_coro::stop_token;

if (token.stop_requested())
    co_return;
```

### 3.4 How to Launch

A regular function cannot `co_await` (see [P4035R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4035r1.pdf) for escape hatches). A launch function starts the chain and binds the executor, optional stop token, and optional frame allocator:

```cpp
run_async(ex)(my_coroutine());
```

### 3.5 How to Allocate

Every coroutine has a frame. In Capy's allocation benchmark ([`bench/allocation.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/bench/allocation.cpp): two million iterations of a 4-deep coroutine chain, 66 frames per iteration), a recycling frame allocator removes most of that cost:

| Platform    | Frame Allocator  | Time (ms) | Speedup |
|-------------|------------------|----------:|--------:|
| MSVC        | Recycling        |   1265.2  |   3.10x |
| MSVC        | mimalloc         |   1622.2  |   2.42x |
| MSVC        | `std::allocator` |   3926.9  |       - |
| Apple clang | Recycling        |   2297.08 |   1.55x |
| Apple clang | `std::allocator` |   3565.49 |       - |

The protocol provides a customizable default allocator, propagates it automatically to every child frame, keeps function signatures clean, and lets a subtask switch allocators when needed.

## 4. The _ContextAwaitable_ Protocol

Six facilities work together: `await_context` (4.1) bundles the environment, _ContextAwaitable_ (4.2) passes it across `co_await`, _Executor_ and the `work`/`chain` layer (4.3) schedule and own suspended work, `execution_context` (4.4) hosts reactors and services, frame allocator accessors (4.5) solve `operator new` timing, and _ContextRunnable_ (4.6) supports launch functions.

### 4.1 `await_context`

`await_context` carries the executor, stop token, frame allocator, and a pointer to the segment's shared `chain_state`:

```cpp
struct await_context
{
    executor_ref executor;
    std::stop_token stop_token;
    std::pmr::memory_resource* frame_allocator = nullptr;
    chain_state* chain = nullptr;

    coro_chain park(std::coroutine_handle<> h) const noexcept;
    bool is_unwinding() const noexcept;
};
```

When an awaitable suspends a coroutine for later resumption, it calls `env->park(h)`. That records `h` and `frame_allocator` in `chain_state` and returns an owning `coro_chain`.

### 4.2 _ContextAwaitable_

Types satisfying _ContextAwaitable_ take `await_context const*` as a second argument to `await_suspend`:

```cpp
template<typename T>
concept AwaitSuspendResult =
    std::same_as<T, void> ||
    std::same_as<T, bool> ||
    std::same_as<T, std::coroutine_handle<>> ||
    requires(T h) {
        requires std::same_as<T, std::coroutine_handle<
            std::remove_reference_t<decltype(h.promise())>>>;
    };

template<typename A>
concept ContextAwaitable =
    std::is_object_v<A> &&
    std::move_constructible<A> &&
    requires(A a, std::coroutine_handle<> h, await_context const* env) {
        { a.await_ready() } -> std::same_as<bool>;
        { a.await_suspend(h, env) } -> AwaitSuspendResult;
        a.await_resume();
    };
```

Because the C++20 compiler only calls one-argument `await_suspend(coroutine_handle<>)`, the promise's `transform_awaitable` wraps each _ContextAwaitable_ in a small `context_awaiter`:

```cpp
template<ContextAwaitable A, class P>
struct context_awaiter
{
    A a_;
    P* p_;

    bool await_ready() noexcept
    {
        return a_.await_ready();
    }

    template<class Promise>
    auto await_suspend(std::coroutine_handle<Promise> h) noexcept
    {
        return a_.await_suspend(h, p_->environment());
    }

    decltype(auto) await_resume()
    {
        set_current_frame_allocator(p_->environment()->frame_allocator);
        return a_.await_resume();
    }
};
```

The wrapper reads `p_->environment()`, forwards both `h` and `await_context const*` to the child, and reinstalls `frame_allocator` in `await_resume()`. The child stores the pointer in its own promise, so propagation is automatic across the chain and `task<T>` needs only one template parameter. The `context_awaitable_promise_base` CRTP mixin intercepts `this_coro` tags in `await_transform` and wraps _ContextAwaitable_ types in `transform_awaitable`.

The two-argument `await_suspend` is also a compile-time safety check. Mixing incompatible async models fails to compile instead of misbehaving at runtime (see [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 5.1).

### 4.3 _Executor_ and the `work` / `chain` Layer

A core challenge in C++20 coroutines is teardown. In a chain `root -> a -> b -> c`, ownership points downward (`root` owns `a`, `a` owns `b`, `b` owns `c`), while queues hold the suspended leaf `c` at the bottom. Calling `c.destroy()` directly leaks `b` and `a` and skips their destructors. Unwinding must start from `root` so destructors run innermost-first (`c`, then `b`, then `a`).

At the same time, I/O reactors need one FIFO queue that mixes coroutine chains, native reactor operations, sender operation states, and callbacks without heap allocation or pointer-tagging hacks.

Capy solves both problems by splitting work scheduling, synthetic continuation handles, and coroutine chains across three layers:

| Role | `work` (`<coroutine>`-free, C++17) | `frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), C++20) | `chain` & roots (C++20) |
|---|---|---|---|
| Intrusive queue node | [`work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) (`{resume, destroy, next}`) | - | [`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217) `: work_node` |
| Move-only RAII handle | [`work_item`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L77) | - | [`coro_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L92) `: public work_item` |
| RAII FIFO queue | [`work_queue`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L216) | - | *uses `work_queue`* |
| Continuation handle base | - | [`frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91), [`frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72) | *private base of non-coroutine roots* |
| Root segment base | - | *inherited by `run_async_op` and `root_work_base`* | [`root_promise_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L120), [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) |

`work_node` is a standalone three-pointer standard-layout struct whose `resume` and `destroy` hooks take `work_node*` using the ordinary C++ calling convention. Keeping `work_node` separate from `frame_cb` ensures precompiled C++17 codebases such as Bloomberg BDE stay independent of `<coroutine>` headers and compiler frame ABIs, as shown in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) and [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf).

Because `coro_chain` derives publicly from `work_item`, any `coro_chain&&` binds directly to `Executor::post(work_item&&)` and `work_queue::push(work_item&&)` with zero overhead:

```cpp
template<class E>
concept Executor =
    std::is_nothrow_copy_constructible_v<E> &&
    std::is_nothrow_move_constructible_v<E> &&
    requires(E const& ce, E const& ce2, coro_chain c, work_item w) {
        { ce == ce2 } noexcept -> std::convertible_to<bool>;
        { ce.context() } noexcept;
        requires std::is_lvalue_reference_v<decltype(ce.context())> &&
            std::derived_from<
                std::remove_reference_t<decltype(ce.context())>,
                execution_context>;
        { ce.on_work_started() } noexcept;
        { ce.on_work_finished() } noexcept;
        { ce.dispatch(std::move(c)) } -> std::same_as<std::coroutine_handle<>>;
        { ce.post(std::move(w)) };
    };

class executor_ref
{
    void const* ex_ = nullptr;
    detail::executor_vtable const* vt_ = nullptr;

public:
    executor_ref() = default;
    executor_ref(executor_ref const&) = default;
    executor_ref& operator=(executor_ref const&) = default;

    template<class E>
        requires (!std::same_as<std::decay_t<E>, executor_ref> && Executor<E>)
    executor_ref(E const& e) noexcept;

    explicit operator bool() const noexcept;
    execution_context& context() const noexcept;
    void on_work_started() const noexcept;
    void on_work_finished() const noexcept;
    std::coroutine_handle<> dispatch(coro_chain&& c) const;
    void post(work_item&& w) const;
    bool operator==(executor_ref const& other) const noexcept;

    template<class E> E const* target() const noexcept;
    template<class E> E* target() noexcept;
};
```

- **`dispatch(coro_chain&&)`** is coroutine-specific because it returns `std::coroutine_handle<>` for symmetric transfer. If the caller is already on the executor's context, `dispatch` consumes `c` via `c.release_handle()` and returns the leaf handle. Otherwise it falls through to `post(std::move(c))` and returns `std::noop_coroutine()`.
- **`post(work_item&&)`** accepts any `work_item` - a `coro_chain`, a native reactor operation, a [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) `schedule` operation state, or a callback wrapper.
- **RAII ownership and teardown:** Both `dispatch` and `post` take unique ownership on success and leave the handle intact if they throw. If a `work_item` or `work_queue` is destroyed without resuming (such as during `execution_context` shutdown), `~work_item()` calls `node->destroy(node)`. For a `coro_chain`, that unwinds the chain from `root_` (in place if the context is shutting down, or posted to its bound executor if still running).

The `executor_ref` wrapper type-erases any _Executor_ in two pointers. One vtable indirection (~1-2 ns, see [Shachar Shemesh, CppCon 2023](https://www.youtube.com/watch?v=i5MAXAxp_Tw)) is small relative to I/O latency, and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 5.2 traces each requirement of _Executor_.

### 4.4 `execution_context`

```cpp
class execution_context
{
public:
    class service
    {
    public:
        virtual ~service() = default;
    protected:
        service() = default;
        virtual void shutdown() = 0;
    };

    execution_context(execution_context const&) = delete;
    execution_context& operator=(execution_context const&) = delete;
    ~execution_context();
    execution_context();

    template<class T> T& use_service();
    template<class T, class... Args>
    T& make_service(Args&&... args);

    std::pmr::memory_resource* get_frame_allocator() const noexcept;
    void set_frame_allocator(std::pmr::memory_resource* mr) noexcept;
    bool is_shutdown() const noexcept;

protected:
    void shutdown() noexcept;
    void destroy() noexcept;
};

template<class X>
concept ExecutionContext =
    std::derived_from<X, execution_context> &&
    requires(X& x) {
        typename X::executor_type;
        requires Executor<typename X::executor_type>;
        { x.get_executor() } noexcept -> std::same_as<typename X::executor_type>;
    };
```

An executor's `context()` returns the `execution_context` that owns the reactor, services, and default frame allocator (a design borrowed from [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html)). During teardown, `shutdown()` sets `is_shutdown()` to `true`, stops services in reverse creation order, and lets queued `work_item`s and `coro_chain`s unwind in place through RAII.

### 4.5 Frame Allocator Delivery

[P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) identifies two ways to pass an allocator to coroutine `operator new`: the `allocator_arg_t` parameter list, and out-of-band thread-local storage. The protocol specifies two accessors and leaves storage to the implementation:

```cpp
std::pmr::memory_resource*
get_current_frame_allocator() noexcept;

void
set_current_frame_allocator(
    std::pmr::memory_resource* mr) noexcept;
```

Because `operator new` runs before the coroutine body, the allocator must be set before calling the coroutine (see [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 8). When resuming a `coro_chain`, `coro_chain::resume()` (alongside `safe_resume`) saves and restores the thread-local pointer so other chains cannot overwrite the caller's allocator.

### 4.6 _ContextRunnable_ and Launch Functions

Within a coroutine chain, _ContextAwaitable_ handles lifetime, results, and exceptions. Starting a chain from normal C++ code or switching context inside a coroutine requires a launch function. This paper does not propose launch functions directly; _ContextRunnable_ is the concept they use:

- **From regular code (`run_async`):** Starts a chain from synchronous code such as `main()`. The executor is required; the stop token and frame allocator are optional. Callers can discard results or pass completion and exception handlers:

```cpp
run_async(ex)(server_main());

run_async(ex,
    [](int result)         { /* use result */   },
    [](std::exception_ptr) { /* handle error */ }
)(compute());
```

- **From a coroutine (`run`):** Switches executor, stop token, or frame allocator for a lexical subtask:

```cpp
co_await run(worker_ex)(compute());
co_await run(source.get_token())(sensitive_op());
co_await run(pool)(alloc_heavy_op());
co_await run(worker_ex, source.get_token(), pool)(compute());
```

Both forms use two-phase invocation (`run_async(ex)(task())`) so the frame allocator is installed before the child coroutine's `operator new` runs (see [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 7). _ContextRunnable_ specifies the required task and promise members:

```cpp
template<typename T>
concept ContextRunnable =
    ContextAwaitable<T> &&
    requires { typename T::promise_type; } &&
    requires(T& t, T const& ct,
             typename T::promise_type const& cp,
             typename T::promise_type& p) {
        { ct.handle() } noexcept
            -> std::same_as<std::coroutine_handle<typename T::promise_type>>;
        { cp.exception() } noexcept -> std::same_as<std::exception_ptr>;
        { t.release() } noexcept;
        { p.set_continuation(std::coroutine_handle<>{}) } noexcept;
        { p.set_environment(static_cast<await_context const*>(nullptr)) } noexcept;
    } &&
    (std::is_void_v<decltype(std::declval<T&>().await_resume())> ||
     requires(typename T::promise_type& p) {
         p.result();
     });
```

## 5. _ContextAwaitable_ Is Structured Concurrency

C++20 coroutines split ownership and resumption into opposite directions. In a suspended chain `root -> a -> b -> c`, frame ownership points downward (`root` owns `a`, `a` owns `b`, `b` owns `c`), while the reactor or executor queue holds leaf `c` at the bottom. Calling `c.destroy()` directly on that leaf is a trap: It frees `c` alone, leaks `b` and `a`, skips their local RAII destructors, and causes a double-free if `root` later destroys. Unwinding must start from `root` so destructors run innermost-first (`c`, then `b`, then `a`).

The _ContextAwaitable_ protocol and its `work` / `chain` layer prevent this trap with a strict single-owner invariant:

- **Running:** Each parent coroutine owns its child `task`, and `co_await` enforces a lexical boundary.
- **Suspended:** `env->park(h)` records `h` in the root's `chain_state` and returns an 8-byte move-only `coro_chain` (a `work_item`). Queues and awaitables never hold an unowned raw handle.
- **Teardown:** Resuming consumes the `coro_chain`; destroying an unresumed `coro_chain` (`~work_item()`) calls `chain_state::abandon()`, unwinding from `root_` (posted to its executor if still running, or destroyed in place after `is_shutdown()`).

Combinators such as [`when_all`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/when_all.hpp) and [`when_any`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/when_any.hpp) in [Capy](https://github.com/cppalliance/capy) build directly on this invariant:

```cpp
auto [ec, counts] = co_await when_all(std::move(reads));
auto result = co_await when_any(std::move(racers));
```

### 5.1 Structured Scopes Build on `work` and `chain`

Fire-and-forget `run_async(ex)(task())` is only the synchronous `main()` boundary (like `sync_wait`; see [P4035R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4035r1.pdf)). Dynamic structured concurrency primitives such as `counting_scope` build directly on `root_work_base`, `coro_chain`, `await_context`, and `Executor::post(work_item&&)` - with zero trampoline coroutine frames, automatic `stop_token` propagation, and root-downward unwinding on shutdown, detailed in [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 7.3.

## 6. Why Not `std::execution::as_awaitable`?

`std::execution` provides `std::execution::as_awaitable` to wrap a sender as an awaitable. Under type erasure, returning a sender requires heap-allocating the type-erased operation state on `connect` whenever it has no small-buffer optimization (SBO) or exceeds the SBO threshold (measured in [Capy's benchmarks](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/doc/modules/ROOT/pages/benchmarks.adoc)):

| Property | Returns awaitable | Returns sender |
|---|---|---|
| Caller coroutine frame (once) | 1 | 1 |
| Per-operation allocation (type-erased stream) | 0 (preallocated in `any_read_stream`, ~35-36 ns/op) | 1 per `connect` when `op_state` lacks or exceeds SBO (~55-57 ns/op in Beman; 2-3 allocations, ~76-258 ns/op in stdexec `any_sender`) |
| Inline completion (`await_ready`) | Yes (`await_ready()` completes without suspending) | No (default `as_awaitable::await_ready()` returns `false`; `start()` runs post-suspend) |
| Synchronous completion overhead | ~1 ns/op via symmetric transfer (or no suspension when `await_ready()` is `true`) | ~18 ns/op across `await_sender` (`connect`/`start` + atomic check; ~1-2 ns/op when leaf or task provides custom `as_awaitable` or inline-completion trait; sender loops use trampoline at ~2-9 ns/op) |

[P4090R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4090r1.pdf) analyzes this type-erasure allocation cost, and [P4091R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4091r1.pdf) explains why sender three-channel completion conflicts with compound I/O results such as `(error_code, size_t)`. Meanwhile, type erasure through `executor_ref` keeps `task<T>` at one template parameter and supports separate compilation and ABI stability (see [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 6.2).

This model also fits beneath TAPS-shaped networking APIs such as [P3482R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3482r1.html), providing the coroutine execution layer without competing with the API surface.

## 7. One Operation Type Satisfies Both Protocols - Senders and Callbacks

Adopting _ContextAwaitable_ does not isolate I/O from `std::execution` or from existing callback-driven codebases. Because the protocols require no conflicting members, one operation type can serve coroutines, [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) senders, and callbacks at zero extra allocation.

### 7.1 `std::execution` Senders (_AwaitableSender_)

In [Capy's `awaitable-sender` example](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/awaitable-sender), an operation type can satisfy both _ContextAwaitable_ and `std::execution::sender`:

```cpp
template<class S>
concept AwaitableSender =
    ContextAwaitable<S> &&
    std::execution::sender<S>;

struct read_op : awaitable_sender_base<read_op>
{
    // usual ContextAwaitable members; completion signatures
    // are deduced from await_resume()
};
```

`awaitable_sender_base` uses the C++26 `get_completion_signatures` static member function ([P3164R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3164r4.html)) to deduce completion signatures from `await_resume()` with the channel mapping from [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf):

| `await_resume()` result | Completion |
|---|---|
| `void` | `set_value()` |
| `error_code` (or one-element tuple-like holding `error_code`) | `set_value()` on success, `set_error(ec)` on failure, `set_stopped()` on `operation_canceled` |
| any other single value `T` | `set_value(T)` |
| tuple-like `(error_code, payload...)` | rejected at compile time |

At `start()`, the operation state populates `await_context` from receiver queries: `get_context_executor` (or `std::execution::get_scheduler` so `sync_wait` works unmodified), `get_stop_token`, and `get_allocator` (for `std::pmr` resources). The same `read_op` works in both worlds:

```cpp
namespace ex = std::execution;

auto [ec] = co_await read_op{};     // as a ContextAwaitable
ex::sync_wait(                      // as a P2300 sender
    ex::then(read_op{}, on_read));
```

For consuming senders from coroutines, see [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf).

### 7.2 Zero-Frame Bridges with `root_work_base` and `work_node`

Previously, bridging an awaitable to a sender cost one trampoline coroutine frame. In Capy, [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) removes that frame by deriving privately from [`frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91), whose opaque design is explored separately in [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf).

`root_work_base` binds completion and destroy callbacks at compile time through [`frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72), embeds `chain_state` and `await_context`, and obtains a synthetic `std::coroutine_handle<>` from `this->handle()` inside [`bind_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L289). The awaited _ContextAwaitable_ sees a normal handle and `await_context`, calling `on_resume()` on completion or `on_abandon()` on shutdown, which maps to `set_stopped()` for senders. When `await_suspend` returns a non-noop handle, the bridge invokes [`safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58) so the child's frame allocator does not leak into caller thread-local storage. Receivers that supply `get_context_executor` cross with zero heap allocations.

The separate coroutine-free `work` layer serves callback-driven codebases such as Boost.Asio and Bloomberg BDE, documented in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf):

- **Mixed queues (`work_node`, `work_item`, `work_queue`):** Arena-allocated callbacks using a `std::pmr::memory_resource`, such as BDE's `bslma::Allocator`, and [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) `schedule` operation states derive from standalone `work_node` and enter `Executor::post(work_item&&)` and `work_queue` alongside `coro_chain` objects. Precompiled C++17 translation units stay free of `<coroutine>` and pointer-tagging.
- **Asio and BDE bridges:** `coro_chain` and `work_item` provide `operator()()`, so `asio::post(ioc, std::move(chain))` submits and cleans up chains directly. In the reverse direction, callback bridges (such as BDE's `demo_2_callback_bridge`) derive from `root_work_base` to await any _ContextAwaitable_ without allocating a trampoline frame, while Asio `AsyncReadStream` or `AsyncWriteStream` adapters can launch via `run_async` or derive from `root_work_base`.

## 8. Conclusion

The _ContextAwaitable_ protocol and the `work_item` / `coro_chain` execution layer give C++ a minimal, shared coroutine execution model. At every suspension point, `await_context` delivers executor affinity, cancellation via `std::stop_token`, and frame allocator propagation. Two-argument `await_suspend` catches protocol mismatches at compile time, and `coro_chain` / `work_item` RAII guarantees safe root-downward teardown.

With this shared foundation, C++ gains an interoperable layer for coroutine-native I/O, TAPS-shaped networking ([P3482R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3482r1.html)), `std::execution` sender pipelines ([P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf)), and existing callback-driven systems. Without a shared protocol, each framework stays isolated behind incompatible task and executor types.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Falco and Steve Gerbino developed and maintain Boost.Capy and Boost.Corosio. The C++ Alliance employs Mungo Gill.

The authors believe coroutine-native I/O is a practical foundation for networking in C++ and have a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that implementation experience and allocation measurements come from Boost.Capy, Boost.Corosio, and the linked Compiler Explorer prototype rather than a shipping standard-library implementation.

This paper accompanies [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf).

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

**The late Gor Nishanov** - Remembered for the C++20 coroutines language feature that this protocol builds on.

**Christopher Kohlhoff** - For the `execution_context`, executor, and service model in [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html), proved in production over two decades.

**Eric Niebler, Bryce Adelstein Lelbach, Micha&lstrok; Dominiak, Lewis Baker, Lee Howes, Kirk Shoop, Michael Garland, Georgy Evtushenko, and Lucian Radu Teodorescu** - For [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) (`std::execution`), whose completion model and scheduler design this protocol complements.

**Lewis Baker** - For documenting [symmetric transfer](https://lewissbaker.github.io/2020/05/11/understanding_symmetric_transfer), which enables zero-overhead coroutine resumption in Section 4.3.

