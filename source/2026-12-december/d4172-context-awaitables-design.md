---
title: "ContextAwaitable for Coroutine-Native Byte-Oriented I/O"
document: P4172R2
date: 2026-12-07
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Steve Gerbino <steve@gerbino.co>"
  - "Mungo Gill <mungo.gill@me.com>"
---

## Abstract

This paper documents the design rationale for the _ContextAwaitable_ protocol and its unified `work` / `chain` execution layer.

[P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) documents the vocabulary: _ContextAwaitable_, _ContextRunnable_, `await_context`, `Executor`, `execution_context`, `work_node`, `work_item`, `work_queue`, `coro_chain`, `chain_state`, `root_promise_base`, and `root_work_base`. This paper is the companion design record. It explains why each facility exists, what alternatives were tested, how domain constraints shaped the design, and how the model works alongside `std::execution` and existing callback-driven systems.

Read P4003R4 first for the vocabulary and protocol; read this paper when you need the design audit trail.

## Revision History

### R2: December 2026

* Aligned protocol names with Capy: _IoAwaitable_ to _ContextAwaitable_, _IoRunnable_ to _ContextRunnable_, `io_env` to `await_context`, `io_awaitable_promise_base` to `context_awaitable_promise_base`, and `get_cached_frame_allocator` / `set_cached_frame_allocator` to `get_current_frame_allocator` / `set_current_frame_allocator`.
* Replaced `continuation` in Section 5.3 with the unified `work` and `chain` layer (`work_node`, `work_item`, `work_queue`, `coro_chain`, `chain_state`, `root_promise_base`, `root_work_base`), decoupled standalone C++17 `work_node` from opaque `frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)), documented `safe_resume` in non-coroutine `root_work_base` bridges, and updated _Executor_ to `dispatch(coro_chain&&)` and `post(work_item&&)`.
* Updated `counting_scope`, `any_read_stream`, and `context_awaitable_promise_base` listings to match Capy, and expanded Section 11.3 domain coverage with Corosio file I/O, local sockets, WolfSSL, and signals.
* Moved Disclosure to the end, removed References, replaced footnote citations with inline links, aligned Section 2 and Section 11 with informational scope, and compressed prose for ESL readers.

### R1: May 2026 (pre-Brno mailing)

* Corrected [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) section cross-references, expanded Section 6.3.1 (The Recycling Pattern), and noted `exec::function` in stdexec.

### R0: April 2026 (post-Croydon mailing)

* Initial draft.

## 1. Introduction

This paper records the design decisions behind [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), implemented in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio).

## 2. Why a Shared Protocol

[P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) defines a **narrow waist**: agreement on how coroutine tasks start, suspend with an execution environment, cancel, allocate frames, and queue work safely. It does not specify sockets, TLS, DNS, or buffer sequences. It gives higher layers a shared foundation so libraries compose across vendors.

Without a shared waist, every library invents its own task type and environment. An HTTP framework built on one model cannot compose with database drivers or RPC stacks built on another. Wrong vocabulary also hardens quickly: Threading `allocator_arg_t` through every public coroutine signature is hard to undo once shipped (Section 8.1).

Leaving each library to define its own model has already been tested. [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html) has existed for over twenty years, yet no shared coroutine execution protocol emerged across C++ networking libraries. A vendor-neutral narrow waist solves that coordination problem across independent libraries.

Historical context on committee networking priorities appears in [P0592R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p0592r5.html), [P2452R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2452r0.html), [P2453R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2453r0.html), [P3185R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3185r0.html), [P3482R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3482r1.html), and [P4099R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4099r1.pdf).

## 3. Audiences

The _ContextAwaitable_ protocol serves three distinct audiences. Complexity stays where expertise exists and remains invisible everywhere else. (Readers unfamiliar with async I/O can start with Appendix A.)

| Audience | Population | Expected Skills | Facilities |
|---|---|---|---|
| Application developer | Largest | C++ basics, `co_await`, error handling | `co_await`, `run`, `run_async`, `await_context` (read-only), `std::stop_token` |
| Framework author | Smallest | Coroutine internals, promises, type erasure, allocators | _ContextRunnable_, `executor_ref`, `memory_resource`, `root_promise_base`, `root_work_base` |
| I/O library author | Moderate | Platform APIs (`epoll`/IOCP/`kqueue`), reactors, cancellation | _ContextAwaitable_, _Executor_, `coro_chain`, `work_item`, `work_queue`, `execution_context` |

### 3.1 Application Developers

Application developers write business logic in coroutine bodies. They `co_await` operations without implementing promises or awaitables:

```cpp
route_task serve_api(route_params& rp)
{
    auto result = co_await db.query("SELECT ...");
    auto json = serialize(result);
    auto [ec] = co_await rp.send(json);
    if (ec) co_return route_error(ec);
    co_return route_done;
}
```

*Design constraint:* If this audience must learn concurrency internals or manually thread executors and allocators through function signatures, the design fails.

### 3.2 Framework Authors

A small group of experts builds task types (`task<T>`, `route_task`, `generator<T>`), combinators, and launch functions. They inherit `context_awaitable_promise_base` (Appendix C) or `root_promise_base`, and use `root_work_base` for non-coroutine bridges.

Different domains need different task types (return policies, error handling, custom `await_transform`). [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) shows that adding an `Environment` template parameter to `task<T, E>` breaks cross-library composition. Keeping `task<T>` at one template parameter and passing `await_context` at runtime avoids that barrier.

### 3.3 I/O Library Authors

I/O library authors write leaf awaitables (`tcp_socket::read_some()`, `corosio::delay()`, `resolver::resolve()`). These are plain structs, not coroutines. In `await_suspend(h, env)`, they read `env->executor` and `env->stop_token`. If `stop_token` is already requested or a speculative non-blocking operation completes immediately, they return `h` (or dispatch inline); otherwise they park the coroutine with `env->park(h)` to obtain a `coro_chain`, submit the OS operation, and return `std::noop_coroutine()`.

### 3.4 Skill Boundaries

Sections 4-7 evaluate each facility against the expected skills of its audience.

## 4. Protocol Basics

### 4.1 `co_await`

When a coroutine runs:

```cpp
auto [ec, n] = co_await socket.read_some(buf);
```

the compiler calls `await_ready()`, `await_suspend(h)`, and `await_resume()`. At suspension time, the awaitable needs three things: who resumes the coroutine (executor), whether it should stop (stop token), and where child frames are allocated (frame allocator).

The _ContextAwaitable_ protocol delivers these through two-argument `await_suspend`:

```cpp
std::coroutine_handle<>
await_suspend(std::coroutine_handle<> h, await_context const* env);
```

### 4.2 `await_context`

`await_context` bundles the execution environment and the segment's shared `chain_state`:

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

*Why these four fields:* Executor, stop token, and frame allocator are what every awaitable needs at suspension time. `chain` points to the root segment's `chain_state` so `env->park(h)` can bind the suspended leaf into an RAII `coro_chain`. Extra application context belongs in `execution_context` services (Section 5.5).

*Why `const*`:* The launch site owns `await_context`, and every coroutine in the chain borrows it. Passing `const*` prevents accidental copies and enforces immutability within a segment. To change parameters for a subtask, use `run` (Section 7.2).

## 5. I/O Operations

### 5.1 _ContextAwaitable_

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

Because C++20 compilers call one-argument `await_suspend(coroutine_handle<>)`, `context_awaitable_promise_base::transform_awaitable` wraps each _ContextAwaitable_ in a `context_awaiter` that forwards `p_->environment()` as the second argument and restores `frame_allocator` in `await_resume()`.

*Why not template on the promise type:* Standard `await_suspend(coroutine_handle<Promise>)` compiles silently when promise and awaitable belong to incompatible async models, causing runtime bugs. Two-argument `await_suspend(h, env)` makes model mismatches fail at compile time. (See [P4094R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4094r1.pdf) Section 6 on keeping protocol boundaries explicit.)

### 5.2 _Executor_

```cpp
std::coroutine_handle<> dispatch(coro_chain&& c) const;
void post(work_item&& w) const;
```

*Why two operations:* `dispatch` resumes a `coro_chain` inline via symmetric transfer when the caller is already on the executor's context (returning `c.release_handle()`), avoiding stack growth ([P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf)). `post` always defers, preventing deadlocks when called while holding a lock.

*Why `Executor` has seven requirements:* Earlier executor efforts ([P0443R14](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p0443r14.html), [P1738R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1738r0.pdf), [P1791R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1791r0.html)) struggled with broad concept hierarchies. Every requirement in _Executor_ is load-bearing:

- Nothrow copy and move: exception safety at suspension points.
- `context()`: lets launch functions find the default frame allocator, lets `chain_state::abandon()` check `is_shutdown()` during teardown, and gives strands and I/O objects access to context-owned services.
- `on_work_started` / `on_work_finished`: keeps `ctx.run()` from returning early while work is in flight.
- `dispatch(coro_chain&&)`: zero-overhead symmetric transfer.
- `post(work_item&&)`: deferred execution for coroutines, native I/O ops, senders, and callbacks.
- `operator==`: strand support.

### 5.3 The `work` and `chain` Layer

In C++20 coroutines, frame ownership points downward (`root -> a -> b -> c`), while executor queues hold leaf `c` at the bottom. Calling `c.destroy()` directly leaks `b` and `a` and skips their destructors. At the same time, reactor queues must mix coroutine chains with native I/O ops, sender opstates, and callbacks in one FIFO queue without heap allocation or pointer-tagging hacks.

Capy solves both by separating coroutine-free queuing, opaque continuation handles, and coroutine chains across three layers:

- **Coroutine-free `work` layer ([`work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50), [`work_item`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L77), [`work_queue`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L216)):** `work_node` is a standalone three-pointer standard-layout struct (`{resume, destroy, next}`) whose hooks take `work_node*` using the ordinary C++ calling convention. `work_item` is an 8-byte move-only RAII handle owning `work_node*`, and `work_queue` is a 16-byte RAII FIFO queue. This layer has no `<coroutine>` dependency, so precompiled C++17 codebases such as Bloomberg BDE stay independent of coroutine continuation types, as demonstrated in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf).
- **Opaque continuation base ([`frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91), [`frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72)):** Modeled on [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), `frame_cb` is an immovable 16-byte base class on 64-bit platforms that binds non-null `Resume` and `noexcept` `Destroy` callbacks at compile time through `frame_cb_target`, protects trivial `~frame_cb()`, and returns a synthetic handle from `handle() noexcept`. It hides internal frame layout and target calling-convention shims and serves only non-coroutine roots such as `run_async_op` and `root_work_base`.
- **Coroutine `chain` specialization ([`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217), [`coro_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L92), [`root_promise_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L120), [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246)):** `chain_state` derives from `work_node` and lives in the segment root, tracking both `leaf_` and `root_`. `coro_chain` derives publicly from `work_item`, so `coro_chain&&` binds directly to `Executor::post(work_item&&)` and `work_queue::push(work_item&&)`. Non-coroutine roots derive privately from `frame_cb` through `root_work_base`.

When a `coro_chain` is destroyed without resuming, `~work_item()` triggers `chain_state::abandon()` to unwind from `root_` so destructors run innermost-first (`c`, then `b`, then `a`): While `!ex_.context().is_shutdown()`, it posts the root unwind to `ex_`; once `is_shutdown()` is `true`, it destroys `root_` in place.

### 5.4 `std::stop_token`

Stop tokens flow forward from the launch site to the I/O object (`CancelIoEx` on IOCP, `IORING_OP_ASYNC_CANCEL` on `io_uring`, or atomic descriptor-slot cancellation on `epoll` / `kqueue` without closing the descriptor). Cancellation is cooperative: The OS operation finishes with an error code and the coroutine always resumes to clean up normally, avoiding the dual-path complexity analyzed in [P4096R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4096r1.pdf) and [P3409R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3409r0.html) (following [P2175R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2175r0.html)).

### 5.5 `execution_context`

I/O objects, timers, and strands bind their shared state to an `execution_context` (which owns the reactor, default frame allocator, and ordered-shutdown `service` singletons) rather than carrying heavy state inside every copied executor. This design comes from the Networking TS ([N4242](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n4242.html), [N4575](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/n4575.pdf), [N4711](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2017/n4711.pdf)) and [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html), and `use_service<T>()` requires no RTTI (implementations can key services on static template-instantiation addresses under `-fno-rtti`). Teardown runs in two phases: `shutdown()` sets `is_shutdown()` to `true` and stops services in reverse creation order while every service still exists, so `chain_state::abandon()` destroys remaining chains in place rather than re-posting them; `destroy()` then deletes the services.

## 6. Task Types

### 6.1 _ContextRunnable_

Launch functions cannot `co_await`, so they need `handle()`, `exception()`, `release()`, `set_continuation()`, and `set_environment()`. _ContextRunnable_ refines _ContextAwaitable_ with these requirements while keeping leaf awaitables free of promise machinery.

### 6.2 `executor_ref`

`executor_ref` type-erases any _Executor_ in two pointers (the target executor pointer and a static vtable pointer). Because I/O coroutines already allocate frames whose lifetimes depend on external events (preventing HALO, see [P2477R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2477r3.html)), type-erasing the executor keeps `task<T>` at one template parameter (avoiding `task<T, E>` in [N5014](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5014.pdf) and [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf)), enables separate compilation, and preserves ABI stability (unlike full-template stacks discussed in [N4046](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n4046.pdf) and [P4099R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4099r1.pdf)).

### 6.3 `memory_resource`

Coroutine frames have repeating sizes and nested lifetimes. In static-library runs of Capy's allocation benchmark ([`bench/allocation.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/bench/allocation.cpp) and [`benchmarks.adoc`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/doc/modules/ROOT/pages/benchmarks.adoc): two million iterations of a 4-deep coroutine chain, 66 frames per iteration), a recycling `std::pmr::memory_resource` yields a 1.26x to 3.10x speedup over `std::allocator` (and 1.28x over `mimalloc` on MSVC):

| Platform | Frame Allocator | Time (ms) | Speedup |
|---|---|---:|---:|
| MSVC | Recycling | 1265.2 | 3.10x |
| MSVC | mimalloc | 1622.2 | 2.42x |
| MSVC | `std::allocator` | 3926.9 | - |
| Apple clang | Recycling | 2297.08 | 1.55x |
| Apple clang | `std::allocator` | 3565.49 | - |
| Linux Clang 23.1.1 | Recycling | 1650.0 | 1.26x |
| Linux Clang 23.1.1 | mimalloc | 2203.0 | 0.94x |
| Linux Clang 23.1.1 | `std::allocator` | 2075.0 | - |

([P0054R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2015/p0054r0.html) established `operator new` as the frame allocation hook; [P2006R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2006r0.pdf) and [P4095R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4095r1.pdf) compare frame and basis-operation lifetimes against [P1525R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1525r0.pdf).)

#### 6.3.1 The Recycling Pattern

In a server loop (accept, read, parse, write), the same coroutines run with the same frame sizes in nested order. A size-keyed free list turns every steady-state frame allocation after warmup into an O(1) cache hit with zero system calls. The strategy is a quality-of-implementation choice; the standard only provides the `memory_resource` hook.

## 7. Application Surface

### 7.1 `run_async`

Non-coroutine code (or any caller detaching a task) launches a coroutine asynchronously with `run_async` ([P4035R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4035r1.pdf) Section 6):

```cpp
int main()
{
    io_context ctx;
    run_async(ctx.get_executor())(server_main());
    ctx.run();
}
```

`run_async` acquires an executor work guard, dispatches the coroutine onto the executor, and returns immediately; `ctx.run()` then drives the queued work. The two-call syntax `run_async(ex)(task())` is required by C++20 `operator new` timing ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)): The first call installs the environment and frame allocator; the second call allocates and starts the coroutine. Optional completion and error handlers prevent silent result or exception loss even though the launch is detached.

### 7.2 `run`

Inside a coroutine, `co_await run(ex, token, alloc)(subtask())` is the structured default for switching executor, stop token, or frame allocator on a lexical subtask. The parent suspends until the child finishes.

### 7.3 Dynamic Scopes (`counting_scope`)

Critics sometimes point to fire-and-forget `run_async(ex)(task())` and argue that coroutines lack structured concurrency. That confuses the explicit unstructured escape hatch ([P4035R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4035r1.pdf) Section 6) with the structured concurrency primitives. A dynamic `counting_scope` is built directly from `root_work_base`, `coro_chain`, `await_context`, and `Executor::post(work_item&&)`:

```cpp
class counting_scope
{
    std::atomic<std::size_t> count_{1}; // 1 token held for join()
    std::atomic<bool> spawned_{false};
    std::atomic<bool> has_ep_{false};
    std::atomic<bool> lost_{false};
    std::exception_ptr ep_;
    std::stop_source stop_;
    coro_chain joiner_;

    template<Executor Ex, ContextRunnable Task>
    struct branch final : root_work_base<branch<Ex, Task>>
    {
        counting_scope* scope_;
        std::pmr::memory_resource* mr_;
        Ex ex_;
        Task task_;

        branch(counting_scope* s, std::pmr::memory_resource* mr, Ex ex, Task t)
            : scope_(s), mr_(mr), ex_(std::move(ex)), task_(std::move(t)) {}

        void start()
        {
            Ex local_ex = ex_;
            executor_ref ex_ref(ex_);
            auto root_h = this->bind_chain(
                ex_ref, scope_->stop_.get_token(), mr_);
            auto task_h = task_.handle();
            task_h.promise().set_continuation(root_h);
            task_h.promise().set_environment(&this->env_);
            coro_chain c = this->env_.park(task_h);
            try {
                local_ex.post(std::move(c));
            } catch (...) {
                auto* s = scope_;
                auto* mr = mr_;
                std::ignore = c.release();
                {
                    Task dead(std::move(task_));
                }
                std::pmr::polymorphic_allocator<>(mr).delete_object(this);
                s->count_.fetch_sub(1, std::memory_order_relaxed);
                throw;
            }
        }

        void on_resume() noexcept
        {
            if (auto e = task_.handle().promise().exception())
                scope_->on_exception(e);
            finish(false);
        }

        void on_abandon() noexcept
        {
            {
                // unwinds c -> b -> a while chain_ and env_ are live
                Task dead(std::move(task_));
            }
            finish(true);
        }

        void finish(bool abandoned) noexcept
        {
            auto* s = scope_;
            auto* mr = mr_;
            std::pmr::polymorphic_allocator<>(mr).delete_object(this);
            s->on_branch_done(abandoned);
        }
    };

    void on_exception(std::exception_ptr e) noexcept
    {
        if (!has_ep_.exchange(true, std::memory_order_acq_rel))
            ep_ = std::move(e);
        stop_.request_stop();
    }

    void on_branch_done(bool abandoned) noexcept
    {
        if (abandoned)
            lost_.store(true, std::memory_order_relaxed);
        if (count_.fetch_sub(1, std::memory_order_acq_rel) == 1)
        {
            auto j = std::move(joiner_);
            if (lost_.load(std::memory_order_relaxed))
                j.reset(); // unwind awaiting join() caller from its root
            else
                j.post();  // resume awaiting join() caller on its executor
        }
    }

public:
    ~counting_scope()
    {
        if ((spawned_.load(std::memory_order_acquire) &&
             count_.load(std::memory_order_acquire) != 0) || joiner_)
            std::terminate(); // unjoined work or unawaited join()
    }

    void request_stop() noexcept { stop_.request_stop(); }

    template<Executor Ex, ContextRunnable Task>
    void spawn(Ex ex, Task t)
    {
        auto* mr = get_current_frame_allocator();
        if (!mr)
            mr = std::pmr::get_default_resource();
        auto* b = std::pmr::polymorphic_allocator<>(mr)
            .new_object<branch<Ex, Task>>(
                this, mr, std::move(ex), std::move(t));
        count_.fetch_add(1, std::memory_order_relaxed);
        b->start();
        spawned_.store(true, std::memory_order_release);
    }

    auto join() noexcept
    {
        struct awaiter
        {
            counting_scope* s_;
            bool await_ready() const noexcept { return false; }
            std::coroutine_handle<> await_suspend(
                std::coroutine_handle<> h, await_context const* env) noexcept
            {
                assert(env);
                s_->joiner_ = env->park(h);
                if (s_->count_.fetch_sub(1, std::memory_order_acq_rel) == 1)
                {
                    auto j = std::move(s_->joiner_);
                    if (s_->lost_.load(std::memory_order_relaxed))
                    {
                        j.reset();
                        return std::noop_coroutine();
                    }
                    return j.release_handle();
                }
                return std::noop_coroutine();
            }
            void await_resume()
            {
                if (s_->ep_)
                    std::rethrow_exception(s_->ep_);
            }
        };
        return awaiter{this};
    }
};
```

This design relies directly on the `work` and `chain` primitives:

- **Zero trampoline coroutine frames:** `branch` derives from `root_work_base<branch<Ex, Task>>` and stores `Ex` by value so `ex_ref` stays valid across deferred `post`. Calling `bind_chain` obtains `root_h` from `frame_cb::handle()` and passes it directly as the task's continuation, while `branch` allocates from the thread-local `frame_allocator`.
- **Automatic stop propagation:** Every branch receives `stop_.get_token()` in `await_context`. The first unhandled exception stores `ep_` and calls `stop_.request_stop()` to cancel sibling branches.
- **Abandonment safety:** If an executor shuts down while a branch is suspended, `~work_item()` calls `branch::on_abandon()`, which destroys `task_` (unwinding `c -> b -> a` innermost-first while `chain_` and `env_` are live) and sets `lost_ = true`. When the last branch finishes, `j.reset()` unwinds the coroutine awaiting `scope.join()` from its root.
- **Race-free accounting:** `count_` starts at `1` for `join()`, `spawned_` records committed work, `local_ex.post` avoids reading `branch` after publishing `c`, and `join()` parks `joiner_` before its `acq_rel` decrement. Unused scopes destroy cleanly, throwing `local_ex.post` cleans up `branch` and rolls back `count_`, and destroying a scope after `spawn()` without awaiting `join()` calls `std::terminate()` even if all branches have already finished.

## 8. Frame Allocator Propagation

[P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) proves that C++20 offers only two channels to deliver an allocator to `operator new`: the parameter list (`allocator_arg_t`) and out-of-band state.

### 8.1 The Parameter List (`allocator_arg_t`)

Passing `std::allocator_arg_t` to a custom promise `operator new` works everywhere, including freestanding targets without TLS. However, requiring it on every handler forces every caller and `co_await` expression in an application to forward the allocator manually; `context_awaitable_promise_base` therefore uses the out-of-band accessor instead.

### 8.2 Out-of-Band Propagation

To keep application signatures clean, the protocol provides two free functions and leaves storage (typically TLS, or a global/map on single-threaded or non-TLS targets) to the implementation:

```cpp
std::pmr::memory_resource* get_current_frame_allocator() noexcept;
void set_current_frame_allocator(std::pmr::memory_resource* mr) noexcept;
```

### 8.3 The Execution Window and `safe_resume`

When a parent coroutine resumes and calls `child()`, `await_resume` has just written the parent's `frame_allocator` to the out-of-band slot, and `child`'s `operator new` reads it before `parent` suspends again.

If intervening code resumes a coroutine from another chain, that other chain could overwrite the slot. `coro_chain::resume()`, [`chain_state::resume()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L371), and [`safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58) prevent this by saving and restoring the slot around `.resume()`, with `chain_state::resume()` guarding `leaf_.resume()` across exceptions as well. Non-coroutine `root_work_base` bridges also call `safe_resume` whenever `await_suspend` returns a non-noop handle so launched tasks never overwrite caller thread-local storage.

```cpp
inline void safe_resume(std::coroutine_handle<> h) noexcept
{
    auto* saved = get_current_frame_allocator();
    h.resume();
    set_current_frame_allocator(saved);
}
```

### 8.4 Concerns About Out-of-Band Propagation

The out-of-band slot is a single-purpose write-through cache whose canonical value lives in `await_context`. Every resume path writes it before the coroutine body runs, and every frame stores its `memory_resource*` in a footer for thread-independent deallocation.

## 9. Ergonomics

With `await_context` and out-of-band frame allocator propagation, application handlers stay clean:

```cpp
route_task https_redirect(route_params& rp)
{
    std::string url = "https://";
    url += rp.req.at(field::host);
    url += rp.url.encoded_path();
    rp.status(status::found);
    rp.res.set(field::location, url);
    auto [ec] = co_await rp.send("redirect");
    if (ec)
        co_return route_error(ec);
    co_return route_done;
}
```

No executor, allocator, or stop-token parameters clutter business logic, and `executor_ref` keeps `task<T>` at one template parameter for separate compilation and a stable ABI.

## 10. Complement: `std::execution` and Callback Frameworks

[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) excels at DAG-shaped parallel and GPU compute graphs. Byte-oriented I/O is mostly sequential chains. The two models complement each other and connect cleanly in both directions:

- **Consuming senders from coroutines:** [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf) specifies `await_sender` to `co_await` a sender and return to the I/O executor.
- **Consuming awaitables from senders:** [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) specifies `as_sender`, and `awaitable_sender_base` in [Capy's `awaitable-sender` example](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/awaitable-sender) lets one operation type satisfy both _ContextAwaitable_ and `std::execution::sender`.
- **Zero-frame bridges via `root_work_base` and `work_node`:** [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) derives privately from opaque [`frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91), binds callbacks via [`frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72), and obtains its handle from `frame_cb::handle()` as explored in [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf). Both [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) sender operation states and callback frameworks such as [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html) and Bloomberg BDE, detailed in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), drive any _ContextAwaitable_ with zero trampoline frames and call `safe_resume` on returned handles. In the other direction, `coro_chain::operator()()` submits directly to `asio::post`, while standalone `work_node` callbacks share `work_queue` and `Executor::post(work_item&&)` without touching `<coroutine>`.

Historical executor analysis across [P0443R14](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p0443r14.html), [P1525R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1525r0.pdf), [P2464R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p2464r0.html), and [P2453R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2453r0.html) is recorded in [P4094R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4094r1.pdf), [P4095R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4095r1.pdf), [P4096R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4096r1.pdf), [P4097R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4097r1.pdf), and [P4098R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4098r1.pdf).

## 11. Evidence and Accountability ([P4133R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4133r0.pdf))

This design was built bottom-up in [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio); each facility was added only when real workloads required it.

### 11.1 Alternative and Complementary Designs

- **Sender/receiver ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)):** Strong for DAGs and heterogeneous compute; less suited to byte-oriented I/O coroutines because `task<T, E>` adds a second template parameter and lacks built-in frame-allocator propagation (see [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf) and [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf)). Notably, `exec::function` in stdexec ([NVIDIA/stdexec#2040](https://github.com/NVIDIA/stdexec/pull/2040)) independently adopted a `get_frame_allocator` query inspired by Capy's recycling allocator.
- **[Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html) completion handlers:** Mature and widely deployed, but lacks standard frame-allocator propagation.
- **Pure coroutine libraries (`cppcoro`, `libcoro`):** Simple, but mutually incompatible without a shared protocol.
- **No shared protocol:** Twenty years without a common coroutine waist produced isolated ecosystems (Section 2).

### 11.2 Decision Record

- **Two-argument `await_suspend(coroutine_handle<>, await_context const*)`** ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.2): Catches protocol mismatches at compile time. *Revisit if* the language adds static awaitable-promise checking without a custom signature.
- **Out-of-band frame allocator propagation** (Section 8): Keeps coroutine signatures clean. *Revisit if* the language passes allocator context to `operator new` directly.
- **Type-erased `executor_ref` and `work_item`/`coro_chain`** ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3): Keeps `task<T>` at one template parameter and guarantees RAII chain teardown and mixed reactor queues. *Revisit if* vtable dispatch proves measurable against I/O latency.
- **Standalone `work_node` decoupled from opaque `frame_cb`** ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.3, [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)): Keeps precompiled C++17 queues independent of `<coroutine>` headers and leaves coroutine frame layout and calling conventions under implementation control inside `frame_cb`. *Revisit if* C++17 compatibility is no longer required.
- **`await_context const*` pointer** ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.1): Makes borrowed ownership explicit.
- **`execution_context` base class** ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.4): Gives RTTI-free per-context service singletons, two-phase reverse-creation shutdown, and the `is_shutdown()` signal for in-place chain teardown.

### 11.3 Domain Coverage

| Domain | Implementation | Platform coverage |
|---|---|---|
| TCP/UDP sockets | [Corosio](https://github.com/cppalliance/corosio) | Linux (`epoll`, `io_uring`), Windows (IOCP), macOS/BSD (`kqueue`), portable (`select`) |
| Local sockets (IPC) | [Corosio](https://github.com/cppalliance/corosio) | `AF_UNIX` stream on all supported platforms; `AF_UNIX` datagram on POSIX; native stream descriptors and Windows handles |
| File I/O | [Corosio](https://github.com/cppalliance/corosio) | Sequential and random-access: Linux (`io_uring`), Windows (IOCP), POSIX thread-pool (`preadv`/`pwritev`) |
| TLS | [Corosio](https://github.com/cppalliance/corosio) | All supported platforms via OpenSSL and WolfSSL |
| DNS resolution | [Corosio](https://github.com/cppalliance/corosio) | All supported platforms |
| Timers | [Corosio](https://github.com/cppalliance/corosio) | All supported platforms |
| Signals | [Corosio](https://github.com/cppalliance/corosio) | All supported platforms (`sigaction` on POSIX, CRT `signal` on Windows) |

[P4125R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4125r1.pdf) reports a derivatives exchange porting from Asio callbacks to coroutine-native I/O with this protocol.

### 11.4 Adoption Metrics and Retrospective

Observational criteria: at least three independent I/O libraries adopting the protocol within five years, cross-library composition without glue code, and verified frame-allocator behavior across GCC, Clang, and MSVC within two years. The authors commit to a public six-year retrospective.

### 11.5 Prediction Registry

| # | Prediction | Criterion | Revisit |
|---|---|---|---|
| 1 | Sufficient for byte-oriented I/O | Database drivers, serial/device I/O, and RPC stacks succeed without protocol changes (file I/O and local-socket IPC validated in Corosio) | +3 years |
| 2 | Out-of-band allocator stays within 10% | Benchmarks on libstdc++, libc++, and MSVC STL | +2 years |
| 3 | Two-call launch syntax is acceptable | >60% of surveyed developers find it transparent or acceptable | +3 years |
| 4 | `executor_ref` vtable cost <5% of I/O | Representative microbenchmarks across platforms | +2 years |
| 5 | Single-parameter `task<T>` suffices | No widely adopted library needs a second template parameter | +5 years |
| 6 | Ecosystem adoption | >=3 independent libraries declare _ContextAwaitable_ conformance | +5 years |

\newpage

## Appendix A: Understanding Asynchronous I/O

Network I/O operates on a completely different timescale than CPU work:

| Operation | Approximate Time |
|---|---|
| CPU instruction | 0.3 ns |
| L1 cache access | 1 ns |
| Main memory access | 100 ns |
| Local network round-trip | 500 &mu;s |
| Internet round-trip | 50-200 ms |

Spawning one thread per connection fails at scale (the [C10K problem](https://www.kegel.com/c10k.html)) due to stack memory and context-switch overhead. Instead, OS kernels provide event loops (`epoll` on Linux, IOCP on Windows, `kqueue` on BSD/macOS) tied to an `execution_context`.

Early async APIs used callbacks ("callback hell"). C++20 coroutines restore sequential control flow:

```cpp
task<> handle_connection(tcp_socket sock)
{
    char buf[1024];
    for (;;) {
        auto [ec, n] = co_await sock.read_some(
            mutable_buffer(buf, sizeof(buf)));
        if (ec)
            co_return;
        co_await process_data(buf, n);
    }
}
```

Inside this model, an `executor` controls where work runs (`dispatch` inline vs `post` deferred), a `strand` serializes handlers without locks, and `std::stop_token` propagates cooperative cancellation down to the OS primitive. [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) implement these pieces in production code.

\newpage

## Appendix B: `any_read_stream`

This excerpt from Capy's [`any_read_stream.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/any_read_stream.hpp#L72) shows how `any_read_stream` preserves _ContextAwaitable_ compliance across a type-erased boundary with zero per-read allocation:

```cpp
class any_read_stream
{
    struct vtable;
    template<ReadStream S, int Mode = 0>
    struct vtable_for_impl;

    void* stream_ = nullptr;
    vtable const* vt_ = nullptr;
    void* cached_awaitable_ = nullptr;
    bool* active_owner_ = nullptr;

    static bool& disowned_active() noexcept
    {
        static bool dummy = false;
        return dummy;
    }

    void disown() noexcept
    {
        if (active_owner_)
        {
            *active_owner_ = false;
            active_owner_ = &disowned_active();
        }
    }

public:
    ~any_read_stream();
    any_read_stream() = default;
    any_read_stream(any_read_stream const&) = delete;
    any_read_stream& operator=(any_read_stream const&) = delete;

    any_read_stream(any_read_stream&& other) noexcept
        : stream_(std::exchange(other.stream_, nullptr))
        , vt_(std::exchange(other.vt_, nullptr))
        , cached_awaitable_(std::exchange(other.cached_awaitable_, nullptr))
    {
        other.disown();
        active_owner_ = std::exchange(other.active_owner_, nullptr);
    }

    any_read_stream& operator=(any_read_stream&& other) noexcept;

    template<ReadStream S>
        requires (!std::same_as<std::decay_t<S>, any_read_stream>)
    any_read_stream(S s);

    template<ReadStream S>
    any_read_stream(S* s);

    bool has_value() const noexcept { return stream_ != nullptr; }
    explicit operator bool() const noexcept { return has_value(); }

    template<MutableBufferSequence MB>
    auto read_some(MB buffers);
};

struct any_read_stream::vtable
{
    void (*construct_awaitable)(
        void* stream, void* storage, std::span<mutable_buffer const> buffers);
    bool (*await_ready)(void*);
    std::coroutine_handle<> (*await_suspend)(
        void*, std::coroutine_handle<>, await_context const*);
    results<std::size_t> (*await_resume)(void*);
    void (*destroy_awaitable)(void*) noexcept;
    std::size_t awaitable_size;
    std::size_t awaitable_align;
    void (*release)(void* stream, void* cached_awaitable) noexcept;
};
```

\newpage

## Appendix C: `context_awaitable_promise_base`

Framework authors (Section 3.2) can inherit [`context_awaitable_promise_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/context_awaitable_promise_base.hpp#L116) to implement _ContextRunnable_ promise types:

```cpp
namespace detail {

inline constexpr std::size_t frame_alignment =
#ifdef __STDCPP_DEFAULT_NEW_ALIGNMENT__
    __STDCPP_DEFAULT_NEW_ALIGNMENT__ > alignof(std::max_align_t)
        ? __STDCPP_DEFAULT_NEW_ALIGNMENT__
        : alignof(std::max_align_t);
#else
    alignof(std::max_align_t);
#endif

template<ContextAwaitable A, class P>
struct context_awaiter
{
    A a_;
    P* p_;

    bool await_ready() noexcept { return a_.await_ready(); }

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

} // namespace detail

template<typename Derived>
class context_awaitable_promise_base
{
    await_context const* env_ = nullptr;
    mutable std::coroutine_handle<> cont_{std::noop_coroutine()};

public:
    static void* operator new(std::size_t size)
    {
        if (size > (std::numeric_limits<std::size_t>::max)() -
                sizeof(std::pmr::memory_resource*))
            throw std::bad_alloc();
        auto* mr = get_current_frame_allocator();
        if (!mr)
            mr = std::pmr::get_default_resource();
        auto total = size + sizeof(std::pmr::memory_resource*);
        void* raw = mr->allocate(total, detail::frame_alignment);
        std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
        return raw;
    }

    static void operator delete(void* ptr, std::size_t size) noexcept
    {
        if (!ptr)
            return;
        std::pmr::memory_resource* mr;
        std::memcpy(&mr, static_cast<char*>(ptr) + size, sizeof(mr));
        auto total = size + sizeof(std::pmr::memory_resource*);
        mr->deallocate(ptr, total, detail::frame_alignment);
    }

    void set_continuation(std::coroutine_handle<> cont) noexcept
    {
        cont_ = cont;
    }

    std::coroutine_handle<> continuation() const noexcept
    {
        return std::exchange(cont_, std::noop_coroutine());
    }

    void set_environment(await_context const* env) noexcept { env_ = env; }

    await_context const* environment() const noexcept
    {
        assert(env_);
        return env_;
    }

    template<typename A>
    decltype(auto) transform_awaitable(A&& a)
    {
        if constexpr (ContextAwaitable<std::decay_t<A>>)
            return detail::context_awaiter<
                std::decay_t<A>, context_awaitable_promise_base>{
                    std::forward<A>(a), this};
        else
            return std::forward<A>(a);
    }

    template<typename T>
    decltype(auto) await_transform(T&& t)
    {
        using Tag = std::decay_t<T>;
        if constexpr (std::is_same_v<Tag, this_coro::environment_tag>)
        {
            assert(env_);
            struct awaiter
            {
                await_context const* env_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                await_context const* await_resume() const noexcept
                {
                    return env_;
                }
            };
            return awaiter{env_};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::executor_tag>)
        {
            struct awaiter
            {
                executor_ref executor_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                executor_ref await_resume() const noexcept
                {
                    return executor_;
                }
            };
            return awaiter{env_->executor};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::stop_token_tag>)
        {
            struct awaiter
            {
                std::stop_token token_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                std::stop_token await_resume() const noexcept
                {
                    return token_;
                }
            };
            return awaiter{env_->stop_token};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::frame_allocator_tag>)
        {
            struct awaiter
            {
                std::pmr::memory_resource* frame_allocator_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                std::pmr::memory_resource* await_resume() const noexcept
                {
                    return frame_allocator_;
                }
            };
            return awaiter{env_->frame_allocator};
        }
        else
        {
            return static_cast<Derived*>(this)->transform_awaitable(
                std::forward<T>(t));
        }
    }
};
```

Derived promise types should override `transform_awaitable` rather than `await_transform` so `this_coro` tags remain active. (In Capy, `root_promise_base<Derived>` extends this base with `chain_state` and `await_context` for segment-owning root coroutines.)

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Falco and Steve Gerbino developed and maintain Boost.Capy and Boost.Corosio. The C++ Alliance employs Mungo Gill.

The authors believe coroutine-native I/O is a practical foundation for networking in C++ and have a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that implementation experience and measurements come from Boost.Capy and Boost.Corosio rather than a shipping standard-library implementation, and the adoption predictions in Section 11 remain unmeasured until multi-library adoption occurs.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf).

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The authors thank Chris Kohlhoff for [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio.html) and Lewis Baker for his work on C++ coroutines and symmetric transfer. We also thank Peter Dimov and Mateusz Pusz for feedback, and Mohammad Nejati, Michael Vandeberg, and Klemens Morgenstern for implementation work. Ian Petersen independently adopted the frame-allocator pattern in stdexec (`exec::function` in [NVIDIA/stdexec#2040](https://github.com/NVIDIA/stdexec/pull/2040)), crediting Capy's recycling allocator.


