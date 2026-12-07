---
title: "Fourteen Languages, One Shape: Async Network I/O, Coroutine Frame Allocation, and std::execution"
document: P4045R0
date: 2026-11-29
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Across fifteen networked languages, thirteen of fourteen peers express sequential socket I/O with at most a single-parameter task so multi-layer protocol stacks compose cleanly, whereas forcing C++26 `std::execution::task` to also model a sender (`connect()` running after `promise_type::operator new`) taxes every layer of the call stack with non-elided heap allocations, `std::allocator_arg_t` parameters, or `task<T, Environment>` return-type splits.

Implementing a length-prefixed frame read across fifteen languages shows every peer preserving sequential branches and error handling except pure functional Scala (`Cats Effect IO`, three-parameter `ZIO[R, E, A]`), whose monadic ceremony prompted a virtual-thread alternative (`Ox`), while eleven peers start eagerly and C++ and Rust require cold laziness to avoid synchronizing uncollected shared state. C++26 `std::execution` composes static operation states suited to parallel work graphs and GPU device code, turning pure-sender byte-stream reads into `let_value` closures and sum-type branches. Restoring sequential control flow via `std::execution::task` still forces every coroutine to be a sender whose `promise_type::operator new` executes before `connect()` can supply a receiver allocator. Avoiding a three-line thread-local pointer handoff leaves a five-layer protocol stack choosing among default heap allocations at every layer, `std::allocator_arg_t` parameters on every coroutine, `task<T, Environment>` return-type splits, `std::execution::function` wrapper overhead, or ten unimplemented steps of a C++29 language and ABI redesign, whereas single-parameter `task<T>` recycles frames on shipping compilers and bridges to sender graphs.

## Revision History

### R0: December 2026

- Initial cross-language comparison of asynchronous network I/O designs, start semantics, coroutine frame allocation, and C++26 `std::execution`.

## Introduction

Companion report [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf)<sup>[1]</sup> measures package-registry growth across fifteen languages around async and networking milestones, while [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf)<sup>[2]</sup> maps C++26's thirty sender algorithms to their monadic counterparts and [P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup> analyzes type-erased sender interfaces and frame allocation. None places idiomatic network-framing code from fourteen peer languages alongside a multi-layer C++26 `std::execution::task` stack and single-parameter C++20 coroutines.

Four contributions enter the WG21 record:

1. A fifteen-language taxonomy and archetype comparison implementing the same length-prefixed socket read across fourteen peer languages and C++.
2. An analysis of stackful versus stackless developer trade-offs and eager versus cold-lazy start across managed and non-garbage-collected runtimes.
3. A five-layer protocol-stack comparison (`read_chunk` through `fetch_resource`) contrasting C++26 `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>, [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)<sup>[5]</sup>) against [`Boost.Capy`](https://github.com/cppalliance/capy)'s single-parameter `capy::task<T>`.
4. A synthesis of November 2026 sender-interface proposals ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>, [D4481R0](https://isocpp.org/files/papers/D4481R0.html)<sup>[6]</sup>, [D4482R0](https://isocpp.org/files/papers/D4482R0.html)<sup>[7]</sup>) showing the instruction and language-design costs of avoiding a single thread-local frame-allocator pointer.

Three assumptions bound this comparison. First, length-prefixed byte-stream reads across transport, framing, message, protocol, and SDK layers represent sequential network code rather than parallel or GPU compute graphs. Second, idiomatic code uses each language's primary production networking abstraction rather than raw OS syscalls. Third, multi-library call chains cross translation-unit or virtual boundaries in production servers, so compiler heap-allocation elision cannot be assumed universal.

## Sequential I/O Across Fourteen Languages

This section compares the syntax, execution model, start behavior, and developer experience of asynchronous network I/O across fifteen mainstream languages (with C++ divided between C++20 coroutines and C++26 `std::execution`). Function coloring denotes whether asynchronous functions require a distinct keyword or return wrapper that callers must also adopt to await them. Two subsections examine four representative code archetypes across uncolored stackful calls and stackless state-machine or effect types, followed by an analysis of eager and lazy start semantics.

| Language | Primary Syntax | Execution Model | Stack | Coloring | Start | Runtime |
|---|---|---|---|---|---|---|
| Go | `go`, `chan`, `io.Reader` | M:N goroutines + `netpoller` | Stackful | Colorless | Eager-scheduled (`go`) | Built-in |
| Java (21+) | `Thread.ofVirtual()`, `InputStream` | M:N JVM continuations ([JEP 444](https://openjdk.org/jeps/444)<sup>[8]</sup>) | Stackful | Colorless | Eager-scheduled (`fork`) | Built-in |
| Elixir | `spawn`, `Task.async`, `receive` | Preemptive BEAM actor processes | Stackful | Colorless | Eager-scheduled (`spawn`) | Built-in |
| Ruby (3+) | `Fiber::Scheduler`, `Async` | Cooperative fibers over OS poller | Stackful | Colorless | Eager-inline (`Async`) | External (`async`) |
| PHP (8.1+) | `Fiber`, `Amp\async` | Cooperative fibers over Revolt loop | Stackful | Colorless | Eager-queued (`Amp\async`) | External (`amphp`) |
| Zig (0.16) | `std.Io`, `io.async`, `Future.await` | Pluggable `Io.Threaded` / `Io.Evented` | Stackful (evented) | Colorless (`io` param) | Eager (inline or concurrent) | Stdlib `Io.Threaded` |
| JS / TS | `async` / `await`, `Promise<T>` | Single-thread event loop + microtasks | Stackless | Colored | Eager-inline | Built-in host |
| Python | `async def` / `await`, `asyncio` | Event loop stepping coroutine frames | Stackless | Colored | Lazy (`eager_task_factory` opt-in) | Built-in (`asyncio`) |
| Dart (2+) | `async` / `await`, `Future<T>` | Per-Isolate event loop | Stackless | Colored | Eager-inline | Built-in |
| C# | `async` / `await`, `Task<T>`, `ValueTask<T>` | Compiler state machine on `ThreadPool` | Stackless | Colored | Eager-inline | Built-in (.NET) |
| Kotlin | `suspend fun`, `launch` / `async` | Continuation-passing state machine | Stackless | Colored | Direct (`launch` eager) | Hybrid (`kotlinx`) |
| Swift (6+) | `async` / `await`, `Task`, `actor` | Split async frames on cooperative pool | Stackless | Colored | Direct (`async let` eager) | Built-in |
| Rust | `async fn`, `.await`, `Future<Output = T>` | Poll-driven state machine ([RFC 2394](https://rust-lang.github.io/rfcs/2394-async_await.html)<sup>[9]</sup>) | Stackless | Colored | Lazy (cold `Future`) | External (`tokio`) |
| Scala 3 | `IO[A]`, `ZIO[R, E, A]` / `Ox` (VT) | Effect fibers or JVM virtual threads | Stackless (`IO`) / Stackful (`Ox`) | Colored (`IO`) / Colorless (`Ox`) | Lazy (`IO`, `ZIO`) / Eager (`Ox`, `Future`) | External (`CE`, `ZIO`, `Ox`) |
| C++20 Coro | `co_await`, `co_return`, library `task<T>` | Compiler state-machine frame | Stackless | Colored | Library-defined (lazy in `capy::task`) | External (`Asio`, `Capy`) |
| C++26 Senders | `std::execution`, `task<T, Environment>` | Nested `operation_state` callback graph ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[10]</sup>) | None / Stackless (`task`) | Colored | Lazy (`connect` / `start`) | External I/O scheduler |

*Table 1: Asynchronous execution models across fifteen networked languages. Thirteen of the fourteen peer languages use either uncolored stackful calls or stackless `async`/`await` with at most one result-type parameter; only Scala's pure functional `ZIO[R, E, A]` and C++26's `std::execution::task<T, Environment>` place an environment type parameter into the async return type.*

To compare user-facing code on equal footing, each archetype below reads a four-byte big-endian unsigned length prefix from a byte stream, reads that number of payload bytes, and propagates premature end-of-stream errors.

### Stackful Runtimes

Six peer languages suspend execution inside ordinary functions by switching lightweight stacks or runtime continuations rather than rewriting return types.

**Go**

```go
func readFrame(r io.Reader) ([]byte, error) {
    var hdr [4]byte
    if _, err := io.ReadFull(r, hdr[:]); err != nil { return nil, err }
    buf := make([]byte, binary.BigEndian.Uint32(hdr[:]))
    _, err := io.ReadFull(r, buf); return buf, err
}
```

Go, Java 21+ Virtual Threads ([JEP 444](https://openjdk.org/jeps/444)<sup>[8]</sup>), Elixir BEAM processes, Ruby `Fiber::Scheduler`, and PHP `Fiber` (`Amp`) all preserve plain sequential calls without function coloring across package boundaries. Operational trade-offs move from type signatures to runtime management: Go teams guard against unscoped goroutine leaks, Java operators size downstream connection pools and diagnostic thread dumps, Elixir services balance supervision-tree isolation against single-mailbox bottlenecks, Ruby libraries navigate thread-bound ORM pools and `Ractor` sharing rules, and long-lived PHP workers replace request-scoped memory resets with resident-state hygiene.

**Zig (`std.Io`)**

```zig
fn readFrame(r: *std.Io.Reader, gpa: std.mem.Allocator) ![]u8 {
    const n = try r.takeInt(u32, .big);
    return r.readAlloc(gpa, n);
}
```

Zig deleted its `async` and `await` keywords in favor of an explicit `std.Io` interface ([Zig 0.16.0 Release Notes](https://ziglang.org/download/0.16.0/release-notes.html)<sup>[11]</sup>), passing I/O and allocator handles explicitly while keeping control flow sequential without return-type wrappers, even as evented green-thread backends remain under construction.

### Single-Parameter Tasks

Eight peer ecosystems compile asynchronous functions into stackless state machines or trampolined effect fibers, with seven exposing at most one result parameter and Scala's functional libraries forming the sole multi-parameter exception.

**C# (.NET)**

```csharp
static async Task<byte[]> ReadFrameAsync(Stream s, CancellationToken ct) {
    byte[] hdr = new byte[4]; await s.ReadExactlyAsync(hdr, ct);
    byte[] buf = new byte[BinaryPrimitives.ReadUInt32BigEndian(hdr)];
    await s.ReadExactlyAsync(buf, ct);
    return buf;
}
```

Across managed stackless ecosystems - C# `Task<T>`/`ValueTask<T>`, JavaScript and TypeScript `Promise<T>` (where only 11.0% of respondents in [StateOfJS-2025](https://2025.stateofjs.com/en-US/usage/)<sup>[12]</sup> cite async code among their main struggles), Python `asyncio`, Dart `Future<T>`, Kotlin `suspend`, and Swift `async throws` - callers write ordinary loops, branches, and `try` blocks behind at most a single result-type parameter. Day-to-day friction stays orthogonal to frame allocation: C# carries `CancellationToken` and `ConfigureAwait(false)` conventions, Python `asyncio` splits sync and async packages and requires live task references, Dart UI code checks widget state after suspension, Kotlin guards `CancellationException` inside structured `Job` scopes, and Swift 6 enforces strict compile-time `Sendable` and actor-reentrancy rules. Only Scala's pure functional libraries (`Cats Effect IO[A]` and three-parameter `ZIO[R, E, A]`) replace sequential control flow with monadic `flatMap` chains and environment type parameters - ceremony that directly motivated direct-style `Ox` on JDK 21+ virtual threads.

**Rust**

```rust
async fn read_frame<R: AsyncRead + Unpin>(s: &mut R) -> io::Result<Vec<u8>> {
    let n = s.read_u32().await? as usize;
    let mut buf = vec![0u8; n];
    s.read_exact(&mut buf).await?;
    Ok(buf)
}
```

Rust compiles `async fn` into cold, zero-allocation state machines (`Future<Output = T>`) while preserving sequential `.await?` control flow. In [StateOfRust-2025](https://blog.rust-lang.org/2026/03/02/2025-State-Of-Rust-Survey-results/)<sup>[13]</sup>, 17.62% of respondents rated executor-agnostic async a big problem (nearly double borrow-checker rejections at 9.45%) due to `'static` + `Send` spawn bounds, `Pin` projections, silent drop cancellation, and split runtimes, yet library layers still compose over a single output type parameter.

### Eager Versus Lazy Start

Eleven of the fourteen peer ecosystems start concurrent work eagerly while C++ and Rust require cold laziness. Managed runtimes favor eager execution - running inline until the first suspension point or queuing immediately - because a garbage collector owns in-flight state and synchronous cache hits skip scheduler turns (and runtime-free Zig's `io.async` also completes inline or schedules eagerly before returning). Dart 2.0 took a breaking change to run synchronously until the first `await` after Dart 1.x's deferred microtask start proved bug-prone ([Dart-2.0](https://github.com/dart-lang/sdk/blob/main/CHANGELOG.md#200---2018-08-07)<sup>[14]</sup>), and Python 3.12 added `asyncio.eager_task_factory` so `create_task` begins synchronously, "making some use-cases 2x to 5x faster" ([Python-3.12](https://docs.python.org/3/whatsnew/3.12.html)<sup>[15]</sup>), accepting eager trade-offs such as unawaited-rejection hazards in Node.js and `ExecutionContext` propagation in legacy `scala.concurrent.Future`.

Systems languages without garbage collection or a built-in runtime face a physical ownership constraint: an eager handle such as `std::future` heap-allocates shared state, reference-counts ownership atomically, and locks a mutex to synchronize continuation attachment against concurrent completion ([P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html)<sup>[16]</sup>). Cold laziness - returning an unstarted state machine until polled or awaited - lets the caller wire the continuation, executor, and cancellation token before execution begins, eliminates handoff synchronization, and allows deterministic RAII destruction ([RFC 2394](https://rust-lang.github.io/rfcs/2394-async_await.html)<sup>[9]</sup>, [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[10]</sup>). Rust's `Future<Output = T>`, `Boost.Asio`'s `asio::awaitable<T>`, and `Boost.Capy`'s `capy::task<T>` all achieve that cold laziness (`initial_suspend` returning `suspend_always`) while keeping sequential control flow and a single result-type parameter.

Thirteen of fourteen surveyed peer languages preserve sequential `if`, loop, and error-propagation control flow with at most one result-type parameter on their task handle, allowing multi-layer protocol stacks to compose without leaking allocator or environment parameters across library boundaries.

## Static Graphs Versus Sequential I/O

This section derives the technical properties `std::execution` provides for parallel and accelerator workloads, then expresses the Section 1 frame-reading operation in pure senders to examine what happens to sequential byte-stream I/O.

`std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[10]</sup>) was designed from a concrete observation about `std::future`: An eager handle allocates shared state, synchronizes producer completion against continuation attachment, and erases continuation types. Passing the receiver before work starts (`connect(sndr, rcvr)`) provides three specific capabilities. First, `connect` composes static directed acyclic graphs (DAGs) into a single nested `operation_state` with zero composition-path heap allocation. Second, receivers route value, failure, and cooperative cancellation through three uniform channels (`set_value`, `set_error`, `set_stopped`) without requiring C++ exceptions. Third, together with `async_scope` ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)<sup>[17]</sup>), schedulers enable structured parallel work across CPU pools and GPU device code where CUDA and HIP toolchains do not support C++20 coroutines ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>).

In C++26, which ships no standard socket type, expressing the Section 1 frame read over a hypothetical `async_read_exact` byte-stream sender produces the following pipeline:

```cpp
namespace ex = std::execution;

auto read_frame(tcp_socket& s)
{
    return ex::just(std::array<std::byte, 4>{})
        | ex::let_value([&s](std::array<std::byte, 4>& hdr) {
            return async_read_exact(s, std::span(hdr))
                | ex::let_value([&s, &hdr]() {
                    auto const n = decode_be_u32(hdr);
                    return ex::just(std::vector<std::byte>(n))
                        | ex::let_value([&s](std::vector<std::byte>& buf) {
                            return async_read_exact(s, std::span(buf))
                                | ex::then([&buf]() {
                                    return std::move(buf);
                                });
                        });
                });
        });
}
```

Because a sender expression builds a static type tree before execution begins, caller-owned byte buffers (`hdr`, `buf`) passed to a buffer-borrowing `async_read_exact` sender cannot sit on a stack frame across suspension points; each buffer is lifted into `ex::just` and anchored inside an `ex::let_value` closure so it sits inside the resulting `operation_state` (even if a higher-level helper sender returned `std::uint32_t` by value, sequencing the dependent payload read still requires `ex::let_value`). [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf)<sup>[2]</sup> documents how thirty C++26 sender algorithms form an embedded monadic sublanguage that replaces C++ local declarations, `if` statements, loops, and `try` blocks with combinator pipelines and completion-signature metaprogramming. In [P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup> Section 5.2, Ian Petersen demonstrates the branching cost: Implementing a cache-hit check (`if` hit return value, else query backing store) as a sender expression rather than a coroutine requires `just`, `let_value`, `decltype`, and a `variant_sender` sum type because the two branches have distinct C++ types. Placing that sublanguage inside `<execution>` also increased header compile times enough that [P4470R1](https://isocpp.org/files/papers/P4470R1.html)<sup>[18]</sup> proposes a separate `<execution_policy>` header so C++17 parallel-algorithm callers (`std::sort(std::execution::par, ...)`) can avoid including `<execution>`.

Proponents of `std::execution` observe that sequential I/O is meant to be written with `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>) rather than raw `let_value` pipelines, yet forcing `task` to also satisfy the sender concept shifts the cost from nested closures into the per-layer frame-allocation and signature tax examined next.

## The Multi-Layer Task-as-Sender Tax

This section examines what happens when independent libraries stack five protocol layers over C++26 `std::execution::task<T, Environment>` and November 2026 sender-interface proposals versus `Boost.Capy`'s single-parameter `capy::task<T>`.

Within WG21's sender baseline, `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>) provides direct participation in sender pipelines, automatic scheduler affinity across `co_await` ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)<sup>[19]</sup>), and non-exception `set_error` and `set_stopped` completion reporting, while Ian Petersen's `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>) provides implementation-hiding declarations, `connect()`-time frame allocation (`get_frame_allocator`), and `noexcept` connection under `-fno-exceptions`. Outside the committee room, across 16.3 million active C++ developers in 2025 growing to 19.4 million in 2026 ([SlashData-2025](https://www.slashdata.co/blog/global-developer-population-trends-2025-how-many-developers-are-there)<sup>[20]</sup>, [SlashData-2026](https://www.slashdata.co/research/sizing-programming-language-communities-q1-2026)<sup>[21]</sup>, with 65.87% of surveyed projects in [CppDevSurvey-2024](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf)<sup>[22]</sup> not yet planning production C++20 coroutine use amid missing standard library support) and thirteen of fourteen peer ecosystems in Section 1, sequential functions returning a single-parameter task remain the target ergonomics. Synchronous functions bump a stack pointer in one instruction without naming a stack in their signature; an uncustomized C++20 coroutine instead invokes `promise_type::operator new` on every non-elided call unless frames are recycled through a pool as in `Boost.Asio`'s [`recycling_allocator`](https://www.boost.org/doc/libs/release/doc/html/boost_asio/reference/recycling_allocator.html)<sup>[23]</sup> or [`Boost.Capy`](https://github.com/cppalliance/capy). Petersen states the stack-frame requirement in [P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup> Section 4, item 5b (citing [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf)<sup>[24]</sup>, [P4088R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4088r1.pdf)<sup>[25]</sup>, [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup>, and [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)<sup>[27]</sup>): "By analogy, the caller must choose the frame allocator, the choice must not require any signature to name it, and it must reach every frame that the operation allocates without the functions in between passing it on."

Forcing `task` to also be a sender runs straight into C++20 evaluation order: the compiler invokes `promise_type::operator new` when the coroutine function is called, before `task` is constructed and before `connect(rcvr)` supplies a receiver environment. [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup> Section 6 proves that the C++20 design space is closed: A runtime frame allocator reaches `operator new` only through the coroutine's parameter list (`std::allocator_arg_t`) or through ambient thread-local storage (TLS) state. [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)<sup>[27]</sup> Section 8.3 and [`Boost.Capy`](https://github.com/cppalliance/capy) show that a temporary TLS pointer is deterministic and non-preemptible: `await_resume` writes the active chain's `std::pmr::memory_resource*` upon resumption, the child's `operator new` reads that slot synchronously on the same thread before any suspension point, `safe_resume` saves and restores the pointer across nested resumptions, and `operator delete` reads the allocator pointer from the frame footer rather than TLS. Stacking five protocol layers (`read_chunk` -> `read_header` -> `read_frame` -> `read_response` -> `fetch_resource`) under C++26 `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>, [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)<sup>[5]</sup> following LEWG approval of its initial revision in [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html)<sup>[28]</sup>) versus [`Boost.Capy`](https://github.com/cppalliance/capy) shows how that cost compounds up the abstraction tower:

```cpp
// A. C++26 std::execution::task across a 5-layer stack (P3552R3 + P3980R1)
using pmr_alloc = std::pmr::polymorphic_allocator<std::byte>;

struct custom_env {
    using allocator_type       = pmr_alloc;
    using start_scheduler_type = ex::inline_scheduler;
};

// Layer 1 (Transport) & Layer 2 (Framing)
ex::task<void, custom_env>
read_chunk(std::allocator_arg_t, pmr_alloc alloc, any_read_sender_stream& s, std::span<std::byte> b);
ex::task<std::uint32_t, custom_env>
read_header(std::allocator_arg_t, pmr_alloc alloc, any_read_sender_stream& s);

// Layer 3 (Message)
ex::task<std::vector<std::byte>, custom_env>
read_frame(std::allocator_arg_t, pmr_alloc alloc, any_read_sender_stream& s)
{
    auto const n = co_await read_header(std::allocator_arg, alloc, s);
    std::vector<std::byte> buf(n);
    co_await read_chunk(std::allocator_arg, alloc, s, buf);
    co_return buf;
}

// Layer 4 (Protocol) & Layer 5 (Application SDK)
ex::task<response, custom_env>
read_response(std::allocator_arg_t, pmr_alloc alloc, any_read_sender_stream& s)
{
    co_return parse_response(co_await read_frame(std::allocator_arg, alloc, s));
}
ex::task<resource, custom_env>
fetch_resource(std::allocator_arg_t, pmr_alloc alloc, any_read_sender_stream& s)
{
    co_return decode_resource(co_await read_response(std::allocator_arg, alloc, s));
}
```

```cpp
// B. C++20 boost::capy::task across the same 5-layer stack (cppalliance/capy)
inline void safe_resume(std::coroutine_handle<> h) noexcept
{
    auto* saved = capy::get_current_frame_allocator();
    h.resume();
    capy::set_current_frame_allocator(saved);
}

// Layers 1-5: zero Environment parameters, zero allocator_arg_t parameters
capy::task<void> read_chunk(capy::any_read_stream& s, capy::mutable_buffer b);
capy::task<std::uint32_t> read_header(capy::any_read_stream& s);

capy::task<std::vector<std::byte>> read_frame(capy::any_read_stream& s)
{
    auto const n = co_await read_header(s);
    std::vector<std::byte> buf(n);
    co_await read_chunk(s, capy::make_buffer(buf));
    co_return buf;
}
capy::task<response> read_response(capy::any_read_stream& s)
{
    co_return parse_response(co_await read_frame(s));
}
capy::task<resource> fetch_resource(capy::any_read_stream& s)
{
    co_return decode_resource(co_await read_response(s));
}
```

Every library author in that five-layer stack faces four costly sender options:

- **Default `ex::task<T>` (`env<>`):** Omitting `std::allocator_arg_t` calls `std::allocator<std::byte>` on every unelided layer, alongside post-adoption revisions to open `task` issues ([P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html)<sup>[29]</sup>, [P4007R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r3.pdf)<sup>[30]</sup>), scheduler affinity ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)<sup>[19]</sup>), `co_yield` error reporting ([P4282R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4282r2.pdf)<sup>[31]</sup>), and hidden default-allocator use inside `task_scheduler` documented by Irish National Body comment `IE-133` ([P4453R0](https://isocpp.org/files/papers/P4453R0.html)<sup>[32]</sup>).
- **Explicit `allocator_arg_t` and `Environment` ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)<sup>[5]</sup>):** Pooling frames even on `ex::task<T>` requires `std::allocator_arg_t, alloc` at every layer - which Petersen notes "needs a parameter that every override must accept and every caller must supply, though the parameter has nothing to do with looking up a key" ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>, Section 5.1) - while overriding child-sender `allocator_type`, `start_scheduler_type`, `stop_source_type`, or `error_types` produces `ex::task<T, custom_env>` and splits cross-library interfaces ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[33]</sup>).
- **Type-erased `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>):** Deferring allocation until `connect()` executes 2,484 x86-64 instructions versus 732 synchronous instructions on a two-call GCC 13.3 cache miss (2,010 vs. 589 on Clang 18.1) in Petersen's callgrind benchmarks ([D4481R0](https://isocpp.org/files/papers/D4481R0.html)<sup>[6]</sup>, Section 3.1) even with zero heap allocations.
- **Unbuilt C++29 language and ABI overhaul ([D4482R0](https://isocpp.org/files/papers/D4482R0.html)<sup>[7]</sup>, [D4471R0](https://isocpp.org/files/papers/D4471R0.html)<sup>[34]</sup>):** Steps 2 through 11 (`function<sender_tag(...), completion_signatures<...>>` coroutines, an `operation_handle` C ABI, `async_stack_cursor`, `stopped` blocks, and async destructors) have zero shipping compiler implementations.

By contrast, `capy::task<T>` adds zero template or function parameters as layers stack: it pays a measured two-pointer `executor_ref` dispatch ([P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)<sup>[27]</sup>, Section 6.2) and a lock-free pool pop/push plus footer `memcpy` when compiler heap-allocation elision (HALO) does not fire, enforces last-in, first-out (LIFO) child frame lifetimes with bounded symmetric-transfer stack depth on shipping C++20 compilers, bridges to `std::execution` parallel and GPU graphs via `await_sender` and `as_sender` ([P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf)<sup>[35]</sup>, [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf)<sup>[36]</sup>), and supports hybrid `allocator_arg_t` overloads alongside TLS fallback ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup>, Section 8).

Forcing a coroutine `task` to also be a sender propagates allocation or signature costs across every layer of a protocol stack, whereas three lines of `safe_resume` around a single-parameter `task<T>` keep five-layer interfaces clean in standard C++20 today.

## Expected Objections

This section addresses four objections to single-parameter C++20 coroutines and temporary thread-local frame-allocator propagation.

### "Thread-local storage is non-portable or slow"

In static x86-64 Linux builds, the zero-initialized `std::pmr::memory_resource*` slot ([P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)<sup>[27]</sup>, Section 8.3) compiles to one segment-relative load, while shared libraries (`BOOST_CAPY_DYN_LINK`) and MSVC (`noinline`) add one single-digit-nanosecond call so modules share a single slot without caching stale TLS addresses across suspension ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup>, Section 9.2). If external code or a stackful fiber resumes a handle without `safe_resume`, memory safety still holds because `operator delete` reads the allocator pointer from the frame footer ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup>, Sections 9.3-9.4). Every hosted target in [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup> Section 9.1 that provides C++20 coroutines, `<memory_resource>`, and a heap worth pooling provides `thread_local`; GPU device code supports neither C++20 coroutines nor hosted `<memory_resource>` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>); and freestanding targets without `thread_local` can use [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup> Section 8's hybrid `allocator_arg_t` overload on the same task type.

### "HALO eliminates per-call frame allocations"

Heap-allocation elision fires only when the callee body is visible to the optimizer and frame lifetimes are statically provable. Separate compilation across translation units, virtual interface overrides (`kv_store::get` in [P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup> Section 3.3), type-erased byte streams ([P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)<sup>[37]</sup>), and recursion prevent HALO, leaving uncustomized `std::execution::task<T>` on `std::allocator<std::byte>` per layer while a thread-local recycling pool amortizes non-elided frames in constant time without altering signatures.

### "Default template arguments hide Environment"

Writing `std::execution::task<int>` defaults `Environment` to `env<>`, which uses `std::allocator<std::byte>` when `std::allocator_arg_t` is omitted and type-erased `task_scheduler` for per-`co_await` affinity ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>), including the hidden default-allocator conversion inside `task::state::start()` (`IE-133`, [P4453R0](https://isocpp.org/files/papers/P4453R0.html)<sup>[32]</sup>). Pooling frames on `ex::task<int>` under [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)<sup>[5]</sup> still injects `std::allocator_arg_t, alloc` into every coroutine signature in the stack, whereas customizing child-sender `allocator_type`, `start_scheduler_type`, `stop_source_type`, or `error_types` produces `ex::task<int, custom_env>` and breaks binary interoperability with `ex::task<int>` ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[33]</sup>).

### "C++29 sender coroutines will close the gap"

[P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>'s `std::execution::function` defers frame allocation until `connect()`, yet Petersen's callgrind benchmarks ([D4481R0](https://isocpp.org/files/papers/D4481R0.html)<sup>[6]</sup>, Section 3.1) record 2,484 instructions on GCC 13.3 versus 732 synchronous instructions and 23 key/value moves (versus 1 on GCC 13.3 and 0 on Clang 18.1) on a two-call inline cache miss with zero heap allocations. Removing that overhead without `promise_type` or `thread_local` requires Steps 2 through 11 of [D4482R0](https://isocpp.org/files/papers/D4482R0.html)<sup>[7]</sup> and [D4471R0](https://isocpp.org/files/papers/D4471R0.html)<sup>[34]</sup> - a new coroutine lowering, an `operation_handle` C ABI, `async_stack_cursor`, `stopped` blocks, and async destructors - none of which exist in shipping compilers. Single-parameter C++20 `capy::task<T>` with `safe_resume` works on GCC, Clang, and MSVC today with zero language changes; if WG21 places C++29 language or ABI modifications on the table at all, the proportionate change is not a ten-step sender-coroutine and C-ABI overhaul to prop up multi-parameter sender signatures, but a compiler-managed implicit frame-allocator context across `coroutine_handle::resume()` modeled directly on the `safe_resume` pointer handoff into `promise_type::operator new` so single-parameter `task<T>` works unchanged on hosted and freestanding targets alike.

Neither compiler heap-allocation elision, default template arguments on `std::execution::task`, embedded TLS objections, nor unbuilt C++29 sender-coroutine steps remove the multi-layer tax documented in Sections 2 and 3.

## Conclusion

Out of fifteen surveyed networked languages, thirteen peer ecosystems converged on sequential functions backed by stackful runtime scheduling or stackless `async`/`await` returning a single-parameter task, while Scala's three-parameter `ZIO[R, E, A]` triggered a virtual-thread counter-movement (`Ox`). C++26 `std::execution` stands alone in forcing its coroutine `task` to also model a sender whose `connect()` arrives after `promise_type::operator new`, taxing every layer of a protocol stack with per-call heap allocations, `std::allocator_arg_t` parameter threading, `task<T, Environment>` return-type splits, `std::execution::function` instruction overhead, or ten unbuilt steps of a C++29 language and C-ABI redesign. No public ecosystem will build a five-layer networking and protocol stack on top of `task<T, Environment>` and `std::allocator_arg_t`. `std::execution` and `async_scope` solve a genuine problem where static DAGs and GPU device code lack C++20 coroutines; user-space C++20 coroutine stacks built on single-parameter `task<T>` with `safe_resume` recycled frames can build multi-layer networking on shipping compilers today without waiting for WG21 networking or C++29 ABI extensions, bridging to `std::execution` at the parallel and GPU boundary via `await_sender` and `as_sender`.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, Boost.Capy, and Boost.Corosio.

This paper is an informational report comparing asynchronous network I/O designs, start semantics, and coroutine frame-allocation mechanisms across fifteen programming languages.

Competing and complementary approaches exist in WG21, including `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[10]</sup>), `async_scope` ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)<sup>[17]</sup>), `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[4]</sup>), and `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)<sup>[3]</sup>).

One limitation of this comparison is that developer-experience summaries condense public survey series and engineering reports into brief qualitative portraits, and the pure-sender socket snippet models a hypothetical byte-stream sender because C++26 includes no standard networking library.

This paper accompanies [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf)<sup>[24]</sup>, [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf)<sup>[2]</sup>, [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf)<sup>[1]</sup>, [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)<sup>[26]</sup>, [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)<sup>[27]</sup>, and related papers in the series.

Methodology: Official language specifications, standard-library documentation, public developer surveys, open-source runtime repositories, and published and draft WG21 papers were inspected and verified on November 29, 2026.

The author used AI-assisted tooling to gather, verify, and structure the cross-language code examples, citations, and prose in this report.

This paper asks for nothing

## References

[1] [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf) - "Async, Networking, and Package Ecosystems: Empirical Library Velocity Across Fifteen Languages" (Vinnie Falco, 2026).

[2] [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf) - "The Sender Sub-Language For Beginners" (Vinnie Falco, Mungo Gill, 2026).

[3] [P4223R2](https://isocpp.org/files/papers/P4223R2.html) - "Towards Senders in Interfaces" (Ian Petersen, 2026).

[4] [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) - "Add a Coroutine Task Type" (Dietmar K&uuml;hl, Maikel Nadolski, 2025).

[5] [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) - "Task's Allocator Use" (Dietmar K&uuml;hl, 2026).

[6] [D4481R0](https://isocpp.org/files/papers/D4481R0.html) - "operation_handle: A Calling Convention for Senders" (Ian Petersen, 2026).

[7] [D4482R0](https://isocpp.org/files/papers/D4482R0.html) - "Direct-Style Asynchronous C++ with the Cost Model of Senders" (Ian Petersen, 2026).

[8] [JEP 444](https://openjdk.org/jeps/444) - "Virtual Threads" (Ron Pressler, Alan Bateman, 2023).

[9] [RFC 2394](https://rust-lang.github.io/rfcs/2394-async_await.html) - "async_await" (Withoutboats, 2018).

[10] [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) - "std::execution" (Micha&lstrok; Dominiak, Georgy Evtushenko, Lewis Baker, Lucian Radu Teodorescu, Lee Howes, Kirk Shoop, Michael Garland, Eric Niebler, Bryce Adelstein Lelbach, 2024).

[11] [Zig 0.16.0](https://ziglang.org/download/0.16.0/release-notes.html) - "Zig 0.16.0 Release Notes" (Andrew Kelley, Zig Software Foundation, 2026).

[12] [StateOfJS-2025](https://2025.stateofjs.com/en-US/usage/) - "State of JavaScript 2025" (Devographics, 2026).

[13] [StateOfRust-2025](https://blog.rust-lang.org/2026/03/02/2025-State-Of-Rust-Survey-results/) - "2025 State of Rust Survey Results" (The Rust Survey Team, 2026).

[14] [Dart-2.0](https://github.com/dart-lang/sdk/blob/main/CHANGELOG.md#200---2018-08-07) - "Dart SDK Changelog 2.0.0" (Dart Team, 2018).

[15] [Python-3.12](https://docs.python.org/3/whatsnew/3.12.html) - "What's New In Python 3.12" (Adam Turner, Python Software Foundation, 2023).

[16] [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html) - "Add lazy coroutine (coroutine task) type" (Lewis Baker, Gor Nishanov, 2018).

[17] [P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html) - "async_scope - Creating scopes for non-sequential concurrency" (Ian Petersen, Jessica Wong, 2025).

[18] [P4470R1](https://isocpp.org/files/papers/P4470R1.html) - "A dedicated header for execution policies" (Ruslan Arutyunyan, 2026).

[19] [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html) - "Scheduler Affinity" (Dietmar K&uuml;hl, 2026).

[20] [SlashData-2025](https://www.slashdata.co/blog/global-developer-population-trends-2025-how-many-developers-are-there) - "There are 47.2 million developers in the world - Global developer population trends 2025" (Kostas Korakitis, SlashData, 2025).

[21] [SlashData-2026](https://www.slashdata.co/research/sizing-programming-language-communities-q1-2026) - "Sizing programming language communities - Q1 2026" (SlashData, 2026).

[22] [CppDevSurvey-2024](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf) - "2024 Annual C++ Developer Survey 'Lite'" (Standard C++ Foundation, 2024).

[23] [Boost.Asio-Alloc](https://www.boost.org/doc/libs/release/doc/html/boost_asio/reference/recycling_allocator.html) - "recycling_allocator" (Christopher M. Kohlhoff, 2026).

[24] [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) - "A Minimal Coroutine Execution Model" (Vinnie Falco, Steve Gerbino, Mungo Gill, 2026).

[25] [P4088R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4088r1.pdf) - "What C++20 Coroutines Already Buy The Standard" (Vinnie Falco, 2026).

[26] [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) - "The Coroutine Frame Allocator Timing Problem" (Vinnie Falco, 2026).

[27] [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf) - "IoAwaitable for Coroutine-Native Byte-Oriented I/O" (Vinnie Falco, Steve Gerbino, Mungo Gill, 2026).

[28] [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html) - "2026-02 Library Evolution Poll Outcomes" (Inbal Levi, Fabio Fracassi, Andreas Weis, Corentin Jabot, 2026).

[29] [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) - "Coroutine Task Issues" (Dietmar K&uuml;hl, 2025).

[30] [P4007R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r3.pdf) - "Open Issues in `std::execution::task`" (Vinnie Falco, Mungo Gill, 2026).

[31] [P4282R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4282r2.pdf) - "Away From co_yield For std::execution::task" (Robert Leahy, 2026).

[32] [P4453R0](https://isocpp.org/files/papers/P4453R0.html) - "Memory allocation with senders/receivers; a response to IE-133" (Dietmar K&uuml;hl, Lucian Radu Teodorescu, 2026).

[33] [P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf) - "On the Diversity of Coroutine Task Types" (Vinnie Falco, 2026).

[34] [D4471R0](https://isocpp.org/files/papers/D4471R0.html) - "Asynchronous Functions: Coroutines That Return std::execution::function" (Ian Petersen, 2026).

[35] [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf) - "Consuming Senders from Coroutine-Native Code" (Vinnie Falco, Steve Gerbino, 2026).

[36] [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) - "Producing Senders from Coroutine-Native Code" (Vinnie Falco, Steve Gerbino, 2026).

[37] [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf) - "The Cost of Senders for Coroutine I/O" (Vinnie Falco, 2026).

