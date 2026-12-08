---
title: "On the Diversity of Coroutine Task Types"
document: P4089R2
date: 2026-12-08
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

The open `Environment` template parameter in `std::execution::task` splits coroutine return types across independent libraries with no general conversion mechanism.

`std::execution::task<T, Environment>` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) was approved for C++26 as a common coroutine task type. Its `Environment` parameter relies on a two-line concept: `queryable`, which refines only `destructible`. When two libraries define distinct environments, neither `task` can convert to the other, and `write_env` requires callers to name and supply every missing query by hand. Evidence from `[exec]`, NVIDIA's GPU environment, Boost.Asio, nine C++ task libraries, and 2026 committee revisions shows that runtime environment concepts preserve single-parameter `task<T>` compatibility across boundaries.

## Revision History

### R2: December 2026

- Fixed `write_env` argument order in Section 5.2 (`write_env(sndr, env)` per [`[exec.write.env]`](https://eel.is/c++draft/exec.write.env)), replaced `scheduler_type` with `start_scheduler_type` (`P3941R4`), corrected the Section 5.4 forwarding-query list (`get_completion_domain<Tag>`, `get_start_scheduler`, `get_scheduler_allocator`, and `get_frame_allocator`, omitting scheduler-only `get_forward_progress_guarantee`), and updated `[exec]` line counts against the `b43bf1d2` draft (`9,469` lines).
- Updated Section 2.1, Section 9, and Section 10 for Brno and B&uacute;zios changes (`P3927R2`, `P3980R1`, `P4028R0`, `P3826R5`, `P4453R1`, `P3950R1`, `P4282R3`, and `P4223R2`).
- Renamed `IoAwaitable` and `io_env` to `ContextAwaitable` and `await_context` (`P4003R4`, `P4172R2`) and replaced the incorrect Section 9 `operator new` parameter statement with out-of-band `get_current_frame_allocator()` (`P4506R0`).
- Converted footnotes and the reference list to inline links, moved `Disclosure` after `Conclusion`, replaced Section 1 with `Introduction` while keeping Sections 2 through 10 numbered, and compressed prose for ESL readers per `source/AGENTS.md`.

### R1: May 2026 (pre-Brno mailing)

- Formatting and link corrections.

### R0: April 2026 (post-Croydon mailing)

- Initial version.

## 1. Introduction

C++20 standardized coroutine mechanics without a standard task type, leaving every async library to define its own return wrapper. C++26 adds `std::execution::task<T, Environment>` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) to serve as a shared coroutine type across libraries.

This paper traces what happens when two independent libraries specialize `Environment`. Using the C++26 working draft at [`cplusplus/draft` commit `b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex), deployed GPU queries in [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/nvexec/stream/common.cuh), production precedent in [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio/reference/awaitable.html), and nine C++ task libraries, it tests whether a two-parameter `task` unifies the ecosystem or fragments public APIs. Companion paper [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf) classifies all five ABI-permanent choices in `std::execution::task`; this paper isolates the `Environment` parameter.

## 2. P3552R3

The interoperability limit examined here and in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) comes from encoding sender environment policy in the coroutine return type. Dietmar K&uuml;hl addressed early task defects with technical precision in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), yet the `Environment` parameter remains part of `task`'s public signature because `P2300R10` configures senders through receiver environments.

### 2.1 Scope

After Sofia approved [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), committee revisions across 2026 modified `task` and `[exec]`:

- **Croydon (March 2026):** [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) and [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html) (Polls 5 and 6) locked `std::allocator_arg` to the leading parameter position for `operator new` while moving child `get_allocator` to the connected receiver; [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html) and [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf) introduced `get_start_scheduler`, renamed `Environment::scheduler_type` to `start_scheduler_type`, and renamed `affine_on` to unary `affine`; [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html) added `get_completion_domain<Tag>`; and [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html) added parallel `bulk` dispatch to `task_scheduler`.
- **Brno and B&uacute;zios (June to November 2026):** Responding to Irish DIS comment IE-133, [P4453R1](https://isocpp.org/files/papers/P4453R1.html) added `get_scheduler_allocator` on the receiver environment to initialize `start_scheduler_type`. [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) and [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) target C++29 `co_return with_error` while retaining `Environment::error_types` and `co_yield` compatibility. SG1 also gave direction consent (`5-4-0-0-0`, [`cplusplus/papers#2785`](https://github.com/cplusplus/papers/issues/2785)) to [P4223R2](https://isocpp.org/files/papers/P4223R2.html) (`std::execution::function` and `get_frame_allocator`) for C++29.
- **Unchanged promise internals:** Work on `let_*` lifetimes ([P3373R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3373r4.pdf)), inlinable receivers ([P3986R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3986r1.pdf)), concept tags ([P4154R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4154r0.html), [P4159R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4159r0.html)), `[exec.let]` simplification ([P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf)), `sender-awaitable` CTAD ([P4485R0](https://isocpp.org/files/papers/P4485R0.html)), `task::valueless()` ([P3813R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3813r0.pdf)), `return_slot()` ([P4304R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4304r0.html)), [LWG 4338](https://cplusplus.github.io/LWG/issue4338), and [LWG 4339](https://cplusplus.github.io/LWG/issue4339) leaves `task<T, Environment>` and `queryable` intact.

Three related topics sit outside this paper: frame-allocator timing and `std::allocator_arg` pollution ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf), [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf), [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf) Section 3.2), compound I/O channel routing ([P4090R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4090r1.pdf), [P4091R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4091r1.pdf)), and `void` completion symmetric transfer ([P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf)).

## 3. The Claim

A standard task type is expected to act as a common currency across libraries and eliminate pairwise bridges. At the same time, [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) Section 3 (Objective 12) writes: "The `task` coroutine provided by the standard library may not always fit user's needs." SG1 notes on [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html), quoted in [P3552R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r0.pdf), add: "There can be more than one `task` type for different needs."

Objective 6 of [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) Section 3 states why `task` fixes its environment type statically: because a coroutine type is fixed before `connect()` supplies a receiver and queries do not encode return types, `task` cannot forward unknown receiver queries to awaited senders automatically. Sections 4 and 5 test what that design choice does to library boundaries.

## 4. `destructible`

[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) defines `queryable` as the base concept for objects that answer property queries - schedulers, senders, receivers, and environments all refine it. [`[exec.queryable.concept]`](https://eel.is/c++draft/exec.queryable.concept) defines `queryable` as:

```cpp
template<class T>
  concept queryable = destructible<T>;
```

Paragraph 2 of `[exec.queryable.concept]` states that any well-formed `q(env, args...)` expression must meet the semantic requirements of `q`, yet the concept itself enforces no query interface or discovery contract at compile time.

## 5. Two Libraries, Two Environments

`Environment` is an open extension point in `task<T, Environment = env<>>`. Inside a coroutine body, `task<T, EnvA>` can `co_await task<U, EnvB>` when `EnvB` uses compatible defaults or constructs from `EnvA` or `EnvA::env_type<...>` ([P4007R4](https://isocpp.org/files/papers/P4007R4.pdf) Section 3.1). Across public library interfaces, however, distinct environment types produce distinct, non-convertible `task` types.

### 5.1 From Trivial to Standard Divergence

| Library A | Library B |
|---|---|
| `struct env_a {};` | `struct env_b {};` |
| `task<int, env_a> compute();` | `task<int, env_b> fetch();` |

Both environments are empty and behave identically, yet `task<int, env_a>` and `task<int, env_b>` are unrelated C++ types. A function parameter, virtual override, header declaration, or container expecting `task<int, env_a>` rejects `task<int, env_b>`. Adding a converting constructor `env_a(auto const&)` compiles only by discarding unknown state.

Divergence appears immediately with standard nested typedefs. If Library A binds a concrete scheduler to avoid type-erased `task_scheduler` overhead, its environment sets:

```cpp
struct env_a {
    using start_scheduler_type = my_thread_pool;
};
```

Library B uses the default `task_scheduler`, or overrides `allocator_type`, `stop_source_type`, or `error_types` (required under `-fno-exceptions` or typed errors, as [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) retains). Calling or storing both tasks behind one interface fails even before any custom query exists.

### 5.2 Custom Queries and `write_env`

Suppose Library A forwards a tenant identifier through its environment:

```cpp
struct get_tenant_id_t {
    static constexpr bool query(
        std::execution::forwarding_query_t) noexcept
    {
        return true;
    }
};
inline constexpr get_tenant_id_t get_tenant_id{};

struct env_a {
    using start_scheduler_type = my_thread_pool;
    tenant_id tid;
    tenant_id query(get_tenant_id_t) const { return tid; }
};
```

Library B knows nothing about `get_tenant_id`. Under [`[exec.write.env]`](https://eel.is/c++draft/exec.write.env), `write_env(sndr, env)` lets a caller inject that query around a sender:

```cpp
auto adapted = std::execution::write_env(
    compute(),
    std::execution::prop{get_tenant_id, my_tid});
```

When Library B defines its own custom query - such as `get_connection_pool` - the caller must know every custom query name from every library and supply each value manually. Because `queryable` provides no query enumeration or discovery mechanism, there is no way for generic library code to bridge unknown environments.

### 5.3 Deployed Domains Use Complex Environments

NVIDIA's [`nvexec/stream/common.cuh`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/nvexec/stream/common.cuh) defines domain-specific forwarding queries in production code:

```cpp
struct get_stream_provider_t
    : STDEXEC::__query<get_stream_provider_t>
{
    STDEXEC_ATTRIBUTE(host, device)
    static constexpr auto query(
        STDEXEC::forwarding_query_t) noexcept -> bool
    {
        return true;
    }
};
```

Its `stream_provider` owns a `cudaStream_t`, pinned and managed `std::pmr::memory_resource*` pointers, stream pools, a `queue::task_hub*`, priority settings, and deferred destruction state, injected into environments via `make_stream_env`:

```cpp
template<class BaseEnv>
auto make_stream_env(
    BaseEnv&& base_env,
    stream_provider* stream_provider) noexcept
{
    return STDEXEC::__env::__join(
        STDEXEC::prop{get_stream_provider, stream_provider},
        static_cast<BaseEnv&&>(base_env));
}
```

Combining a GPU domain (`get_stream_provider`, `get_stream`) with a networking domain (`get_ssl_context`, `get_connection_pool`) requires callers to construct, bind, and lifetime-manage domain resources they did not author. `write_env` provides syntax for key-value injection, not semantic construction of foreign environments.

### 5.4 Growing Standard Query Set

Standard forwarding queries have expanded across every revision of `[exec]`:

- **[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html):** `get_scheduler`, `get_allocator`, `get_stop_token`, `get_domain`, `get_delegation_scheduler`, and `get_completion_scheduler<Tag>` (whereas `get_forward_progress_guarantee` is a scheduler query in [`[exec.get.fwd.progress]`](https://eel.is/c++draft/exec.get.fwd.progress), clarified in [LWG 4635](https://cplusplus.github.io/LWG/issue4635)).
- **[P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html):** `get_await_completion_adaptor`.
- **Croydon ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html)):** `get_start_scheduler` (distinct from `get_scheduler`) and `get_completion_domain<Tag>`.
- **B&uacute;zios ([P4453R1](https://isocpp.org/files/papers/P4453R1.html)) and C++29 ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)):** `get_scheduler_allocator` (adopted at B&uacute;zios for `task`) and `get_frame_allocator` (consented for C++29 `std::execution::function`).

Forwarding only the standard query set misses every custom query that motivates `Environment`, starting with [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) Section 4.7's own `get_value_t` example and `nvexec`'s `get_stream_provider`.

### 5.5 `destructible`

All core concepts in `[exec]` rely on `queryable`:

| Concept | `queryable` requirement |
|---|---|
| `scheduler` | Refines `queryable`, `copyable`, `equality_comparable`, ... |
| `sender` | Requires `get_env(sndr) -> queryable` (`sender_in` constrains `Env` with `queryable`) |
| `receiver` | Requires `get_env(rcvr) -> queryable` |
| `queryable` | `destructible` |

In `cplusplus/draft` at [`b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex), `[exec]` spans `9,469` lines while `[exec.queryable.concept]` defines `queryable` in two lines. Because `queryable` is `destructible`, narrowing the concept after C++26 ships would break conformant environments. Across N libraries with N custom environments, `task<T, Environment>` produces N incompatible public return types.

Jonathan M&uuml;ller observed in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html):

> "As a standardization committee, we are drafting a standard that should outlive us. We are not working on some open-source library, we are designing the foundation for an entire ecosystem."

### 5.6 If `Environment` Has a Default, Who Customizes It?

| Nobody | Somebody |
|---|---|
| The parameter goes unused. | Public `task` types diverge (Section 5.1). |

Defaulting `Environment = env<>` lets callers who accept default `task_scheduler` overhead, `std::allocator<std::byte>`, and `std::exception_ptr`-only errors share one type. The moment any library selects `start_scheduler_type`, `allocator_type`, `error_types`, or custom queries, callers outside that library see a distinct type.

## 6. The Asio Precedent

Boost.Asio's [`awaitable<T, Executor>`](https://www.boost.org/doc/libs/release/doc/html/boost_asio/reference/awaitable.html) is the only production two-parameter coroutine type in C++. Most users stay on the type-erased default `any_io_executor`. When users bind a concrete executor or compose custom awaitables across executor types, incompatibility errors appear:

- Custom awaitable compilation questions in Asio coroutines ([StackOverflow #69280674](https://stackoverflow.com/questions/69280674): *"I am struggling to find out how to implement custom awaitable functions."*).
- Confusion over executor propagation in coroutines ([StackOverflow #78593944](https://stackoverflow.com/questions/78593944)).
- Template errors when binding concrete executors ([StackOverflow #79115751](https://stackoverflow.com/questions/79115751)).
- Friction awaiting across `io_context` boundaries ([StackOverflow #73517163](https://stackoverflow.com/questions/73517163)).
- Custom awaitable authoring barriers ([`chriskohlhoff/asio#795`](https://github.com/chriskohlhoff/asio/issues/795)).

Asio's executor concept is a closed interface, so `any_io_executor` can erase it behind virtual dispatch. `Environment` is an open query set with no fixed virtual table to erase against directly.

## 7. Design Intent

C++20 separated coroutine return types from `promise_type` so that using a coroutine stays an implementation detail behind a stable header signature. Nicol Bolas explained on [StackOverflow #68167497](https://stackoverflow.com/questions/68167497):

> "That a function is a coroutine is intended to be an *implementation detail* of the function. Nothing in a function declaration requires it to be a coroutine. Including the return type."

> "Separating the two is intended to allow existing types that support continuations to be re-implemented internally as coroutines."

The late Gor Nishanov formalized this division in [P1362R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1362r0.pdf) Section 4.4 and [N4287](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n4287.pdf):

| Tier | Responsibility |
|---|---|
| Application users | Call coroutines and awaitables from libraries |
| Library / power users | Define new awaitables for their environment using existing coroutine types |
| Coroutine authors | Define new coroutine task types |
| Infrastructure authors | Build metafunctions and composition adapters |

Nishanov stated in [P0975R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0975r0.html) and at [CppCon 2017](https://www.youtube.com/watch?v=UL3TtTgt3oU):

> "Unlike most other languages that support coroutines, C++ coroutines are open and not tied to any particular runtime or generator type and allow libraries to imbue coroutines with meaning."

> "Different category of people have different desires for their asynchronous runtime so coroutines are open ended, they can hook up to anything you want."

Putting `Environment` into `task<T, Environment>` moves environment customization from awaitables and promises into the public return type. Cross-language data in [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf) reports the same split across fifteen languages: thirteen of fourteen peer languages use colorless calls or one task parameter, and Scala added direct-style `Ox` alongside three-parameter `ZIO[R, E, A]`.

## 8. The Ecosystem

Nine C++ coroutine libraries illustrate the design convergence: seven use one type parameter for the result type and encode execution rules in `promise_type`, while two expose a second parameter.

| Library | Declaration | Params | Source |
|---|---|---:|---|
| `asyncpp` | `template<class T> class task` | 1 | [`task.hpp`](https://github.com/petiaccja/asyncpp/blob/master/include/asyncpp/task.hpp) |
| `Boost.Cobalt` | `template<class T> class task` | 1 | [`task.hpp`](https://github.com/boostorg/cobalt/blob/develop/include/boost/cobalt/task.hpp) |
| `Boost.Capy` | `template<class T = void> struct task` | 1 | [`task.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/task.hpp) |
| `cppcoro` | `template<typename T> class task` | 1 | [`task.hpp`](https://github.com/lewissbaker/cppcoro/blob/master/include/cppcoro/task.hpp) |
| `aiopp` | `template<typename Result> class Task` | 1 | [`task.hpp`](https://github.com/pfirsich/aiopp/blob/main/include/aiopp/task.hpp) |
| `libcoro` | `template<typename return_type> class task` | 1 | [`task.hpp`](https://github.com/jbaldwin/libcoro/blob/main/include/coro/task.hpp) |
| `folly::coro` | `template<typename T> class Task` | 1 | [`Task.h`](https://github.com/facebook/folly/blob/main/folly/coro/Task.h) |
| `Boost.Asio` | `template<class T, class Executor = any_io_executor> class awaitable` | **2** | [`awaitable.hpp`](https://www.boost.org/doc/libs/latest/doc/html/boost_asio/reference/awaitable.html) |
| C++26 `std::execution` | `template<class T = void, class Environment = env<>> class task` | **2** | [`task.hpp`](https://github.com/bemanproject/execution/blob/main/include/beman/execution/detail/task.hpp#L792) |

Each one-parameter library enforces distinct invariants inside `promise_type` without splitting its return type:

| Library | Promise-side invariant |
|---|---|
| `folly::coro` | Cancellation token, fiber scheduler, async stack traces |
| `Boost.Cobalt` | Intrusive cancellation list, Asio executor binding |
| Google `Co` | Immovable prvalue-only `co_await` to prevent dangling references |
| `Boost.Capy` | `await_context` propagation (executor, stop token, frame allocator) and `coro_chain` teardown |
| `cppcoro` | Symmetric transfer, lazy start |
| C++26 `task` | `affine` scheduler via `get_start_scheduler`, sender environment, stop token via `connect`, `error_types` |

Jonathan M&uuml;ller describes Google's `Co` in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html):

> "Google's coroutine library has a pure library solution: Their default coroutine type `Co` is immovable and `co_await` takes it by-value. That way you can only `co_await` prvalue coroutines, which makes it impossible to have dangling references."

Distinct single-parameter task types still interoperate through the C++20 awaitable protocol: Klemens Morgenstern's [`cross_await`](https://github.com/klemens-morgenstern/cross_await) implements four cross-library bridges in 51 to 105 lines each, and [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf), and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) bridge between single-parameter coroutines and `std::execution` senders. [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf) examines how ecosystem growth depends on libraries composing across headers through one shared async interface.

## 9. Concepts Mitigate the Risk

Constraining awaitables with a concept instead of parameterizing the task type keeps `task<T>` at one template parameter while enforcing protocol compatibility at `co_await` sites.

`ContextAwaitable` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.2, implemented in [Capy](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/task.hpp)) is one realization:

```cpp
template<typename A>
concept ContextAwaitable =
    std::is_object_v<A> &&
    std::move_constructible<A> &&
    requires(
        A a,
        std::coroutine_handle<> h,
        await_context const* env) {
        { a.await_ready() } -> std::same_as<bool>;
        { a.await_suspend(h, env) } -> AwaitSuspendResult;
        a.await_resume();
    };
```

Here `await_context` carries the type-erased `executor_ref`, `std::stop_token`, `frame_allocator`, and `chain_state*` pointer. The parent promise forwards `await_context const*` through `await_transform` into every awaited child, keeping `task<T>` at one template parameter (`sizeof(void*)`) across translation units. For `promise_type::operator new`, which runs before `await_suspend` or `connect`, [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.5, [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Section 8, and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf) supply `get_current_frame_allocator()` and `set_current_frame_allocator()`, backed up by `await_context::frame_allocator` across suspension points so signatures stay free of `std::allocator_arg_t`. [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) verifies this boundary across precompiled C++17 codebases.

Nicol Bolas explained the compile-time checking property of `await_transform` on [StackOverflow #76110225](https://stackoverflow.com/questions/76110225):

> "To declare the existence of such a function is to declare that your promise *cannot work* unless it instruments the awaitable... It is also useful for being able to actively shut off specific awaitables, or to only *allow* the use of specific awaitables."

Requiring two-argument `await_suspend(h, env)` makes incompatible async models fail locally at the `co_await` line instead of splitting callers' return types across headers.

Within `std::execution`, Ian Petersen's C++29 proposal [P4223R2](https://isocpp.org/files/papers/P4223R2.html) (`std::execution::function`) independently applies this principle at type-erased sender interfaces. Section 7.3 of `P4223R2` cites an earlier revision of this paper ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf) Section 9) and specifies required environment queries (`Return(Query, Args...)`) as constraints on the caller's environment rather than putting an `Environment` template parameter on `function`.

## 10. Frequently Raised Concerns

**Q1: Nicol Bolas is not normative.** The normative design-intent sources are Nishanov's WG21 papers [P0975R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0975r0.html) and [P1362R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1362r0.pdf). Seven independent one-parameter C++ coroutine libraries in Section 8 and thirteen of fourteen peer languages in [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf) show the same engineering convergence empirically.

**Q2: `ContextAwaitable` is the author's design.** The underlying rule - keeping policy in promises and constraining awaitables rather than return types - holds independently in `cross_await` (Section 8) and Google's `Co<T>`. `ContextAwaitable` and `await_context` are one realization of that rule; `P4223R2`'s query constraints on `std::execution::function` are another inside the sender model.

**Q3: The `Environment` parameter serves real static use cases.** Agreed. `task<T, Environment>` lets static sender pipelines configure `inline_scheduler`, custom allocators, and `-fno-exceptions` `error_types`. The trade-off is type fragmentation across independent library APIs.

**Q4: Coroutine libraries do not interoperate anyway.** [`cross_await`](https://github.com/klemens-morgenstern/cross_await) bridges four task libraries in 51 to 105 lines each, and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) bridges `ContextAwaitable` sockets directly into `std::execution` pipelines with zero extra allocations.

**Q5: Defaulting `Environment = env<>` prevents fragmentation.** Defaults unify libraries only while nobody customizes `Environment`. Whenever any library overrides `start_scheduler_type`, `allocator_type`, `error_types`, or custom queries, callers face distinct return types.

**Q6: Future C++26 or C++29 revisions will close the gap.** Section 2.1 shows that Croydon (`P3941R4`, `P3980R1`, `P3927R2`, `P3826R5`) and B&uacute;zios (`P4453R1`, `P4282R3`) preserved `Environment` and expanded the standard query set. Closing `queryable` after C++26 ships would break conformant environments.

**Q7: `task<T, Environment>` serves as a standard lingua franca.** A single concrete type acts as a lingua franca only across libraries that agree on `Environment`. Across compiled headers and independent domains, a shared concept (`ContextAwaitable`) avoids splitting public signatures.

**Q8: Does C++29 `std::execution::function` (`P4223R2`) eliminate the issue?** `P4223R2` confirms the diagnosis by erasing `task`'s environment type behind `std::execution::function` at ABI boundaries, yet it targets C++29, leaves C++26 `task<T, Environment>` unchanged, and incurs wrapper instruction overhead measured in [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1 (`2,484` vs. `732` instructions on GCC 13.3 cache misses) and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Section 4.

## Conclusion

The open `Environment` parameter in `std::execution::task<T, Environment>` (`P3552R3`) fragments coroutine return types across independent libraries with no general conversion mechanism. The constraint is structural, documented by two-line `queryable = destructible` in `[exec.queryable.concept]`, growing standard and custom query sets in `nvexec` and B&uacute;zios `P4453R1`, production precedent in Boost.Asio, and nine surveyed C++ task libraries. Separating C++20 coroutine interoperability around awaitable concepts (`ContextAwaitable`) preserves single-parameter `task<T>` signatures across compiled libraries while letting `std::execution::task` serve static sender graphs.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author believes coroutine-native I/O is a practical foundation for networking in C++ and has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off. Klemens Morgenstern authored the [`cross_await`](https://github.com/klemens-morgenstern/cross_await) bridges (Section 8) and Peter Dimov identified the frame-allocator propagation gap; neither is a co-author.

One limitation is that C++26 `<execution>` checks rely on `cplusplus/draft` (`b43bf1d2`), `NVIDIA/stdexec`, and `bemanproject/execution` rather than shipping standard libraries.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf), [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf), [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf).

Methodology: Referenced papers, draft sections, and repository links were inspected and verified on December 8, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The author remembers the late Gor Nishanov for the coroutine layering model ([P0975R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0975r0.html), [P1362R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1362r0.pdf)).

The author thanks Peter Dimov for identifying frame-allocator propagation; Klemens Morgenstern for Boost.Cobalt and [`cross_await`](https://github.com/klemens-morgenstern/cross_await); Dietmar K&uuml;hl for [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), [P4453R1](https://isocpp.org/files/papers/P4453R1.html), and `beman::execution`; Ian Petersen for [P4223R2](https://isocpp.org/files/papers/P4223R2.html); Robert Leahy for [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf); Jonathan M&uuml;ller for [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html); Aaron Jacobs for the CppNow 2024 presentation on Google `Co` ([CppNow 2024](https://www.youtube.com/watch?v=k-A12dpMYHo)); Steve Gerbino for bridge implementations; and Mungo Gill, Mohammad Nejati, and Michael Vandeberg for review feedback.
