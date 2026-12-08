---
title: "Fourteen Languages, One Task Shape: Evaluating C++26 std::execution::task"
document: P4045R0
date: 2026-12-07
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

No deployed networking stack uses two-parameter std::execution::task, while fourteen peer languages and shipping C++20 code show single-parameter tasks compose cleanly.

WG21 is taking a major design risk by standardizing a two-parameter coroutine task bound to std::execution in C++26. Across fourteen peer languages, thirteen preserve sequential control flow behind colorless functions or a single-parameter task, and Scala added virtual-thread library Ox in response to three-parameter ZIO. In C++26, tying coroutine tasks to senders runs promise_type::operator new before connect supplies a receiver environment. Stacking five protocol layers under that model requires per-call heap allocations, std::allocator_arg_t parameters, split task types, wrapper instruction overhead, or an unbuilt C++29 ABI overhaul. Measured results from Boost.Capy and Boost.Corosio show that a single-parameter C++20 task recycles frames across translation units without steady-state heap allocations and bridges directly to std::execution graphs.

## Revision History

### R0: December 2026

- Initial cross-language comparison and measured evaluation of `std::execution::task` against single-parameter C++20 coroutines.

## 1. Introduction

WG21 is taking a serious risk with C++26 `std::execution::task<T, Environment>` from [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) and [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html). No public networking library validates a two-parameter task type across layered protocols. By contrast, evidence from peer languages, formal specification counts, and measured C++20 coroutine benchmarks argues against that shape.

Companion report [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf) tracks library growth across fifteen language ecosystems where C++ remains split across incompatible async types. [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf) maps C++26's thirty sender algorithms to monadic combinators. [P4223R2](https://isocpp.org/files/papers/P4223R2.html) analyzes type-erased sender interfaces and frame allocation. Socket interoperability benchmarks between [Boost.Corosio](https://github.com/cppalliance/corosio) and `std::execution` appear in full in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and are summarized here.

This paper tests the two-parameter `task` design across four parts:

1. A fifteen-language comparison implementing the same length-prefixed socket read across fourteen peer languages and C++.
2. A pure-sender implementation of that frame read showing why sequential byte-stream code moves onto coroutine tasks.
3. A five-layer protocol stack comparing C++26 `std::execution::task<T, Environment>` against [Boost.Capy](https://github.com/cppalliance/capy)'s single-parameter `capy::task<T>`.
4. A summary of measured allocator, instruction-count, and real-socket results from [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), and [D4481R0](https://isocpp.org/files/papers/D4481R0.html).

Three assumptions bound this comparison:

- Length-prefixed reads across transport, framing, message, protocol, and SDK layers test sequential networking.
- Code examples use each language's primary networking abstraction instead of raw OS system calls.
- Multi-library call chains cross separate translation units and virtual boundaries, so compiler heap-allocation elision cannot be assumed.

## 2. Thirteen of Fourteen Peer Languages Use One Task Parameter or None

This section compares asynchronous socket code across fourteen peer languages and C++, dividing C++ between C++20 coroutines and C++26 senders. Function coloring marks whether callers must adopt a distinct keyword or return wrapper to await an async operation.

| Language | Primary Syntax | Execution Model | Stack | Coloring | Start | Runtime |
|---|---|---|---|---|---|---|
| Go | `go`, `chan`, `io.Reader` | M:N goroutines + `netpoller` | Stackful | Colorless | Eager-scheduled | Built-in |
| Java 21+ | `Thread.ofVirtual`, `InputStream` | M:N JVM continuations | Stackful | Colorless | Eager-scheduled | Built-in |
| Elixir | `spawn`, `Task.async`, `receive` | Preemptive BEAM actors | Stackful | Colorless | Eager-scheduled | Built-in |
| Ruby 3+ | `Fiber::Scheduler`, `Async` | Cooperative fibers over OS poller | Stackful | Colorless | Eager-inline | External |
| PHP 8.1+ | `Fiber`, `Amp\async` | Cooperative fibers over Revolt loop | Stackful | Colorless | Eager-queued | External |
| Zig 0.16 | `std.Io`, `io.async` | Pluggable `Io.Threaded` or `Io.Evented` | Stackful | Colorless | Eager | Stdlib |
| JS / TS | `async` / `await`, `Promise<T>` | Event loop + microtasks | Stackless | Colored | Eager-inline | Built-in |
| Python | `async def` / `await`, `asyncio` | Event loop stepping frames | Stackless | Colored | Lazy or eager opt-in | Built-in |
| Dart 2+ | `async` / `await`, `Future<T>` | Per-Isolate event loop | Stackless | Colored | Eager-inline | Built-in |
| C# | `async` / `await`, `Task<T>` | State machine on `ThreadPool` | Stackless | Colored | Eager-inline | Built-in |
| Kotlin | `suspend fun`, `launch` / `async` | Continuation-passing machine | Stackless | Colored | Eager launch | Hybrid |
| Swift 6+ | `async` / `await`, `Task`, `actor` | Split frames on cooperative pool | Stackless | Colored | Eager task | Built-in |
| Rust | `async fn`, `.await`, `Future` | Poll-driven state machine | Stackless | Colored | Cold lazy | External |
| Scala 3 | `IO[A]`, `ZIO[R, E, A]`, `Ox` | Effect fibers or JVM virtual threads | Stackless or stackful | Colored `IO`, colorless `Ox` | Lazy `ZIO`, eager `Ox` | External |
| C++20 Coro | `co_await`, `co_return`, `task<T>` | Compiler state-machine frame | Stackless | Colored | Library-defined | External |
| C++26 Senders | `std::execution`, `task<T, Env>` | Nested `operation_state` graph | None or stackless | Colored | Cold lazy | External |

*Table 1: Asynchronous execution models across fifteen networked languages. Thirteen of fourteen peer languages use uncolored calls or a single result-type parameter, leaving Scala's `ZIO[R, E, A]` and C++26's `std::execution::task<T, Environment>` as the only multi-parameter task types.*

To compare user code directly, each snippet below reads a four-byte big-endian length prefix, reads that payload size, and propagates premature end-of-stream errors.

### 2.1 Stackful Runtimes

Six peer languages suspend inside ordinary functions by switching lightweight stacks or runtime continuations instead of rewriting return types.

The Go implementation uses plain synchronous control flow over an `io.Reader`:

```go
func readFrame(r io.Reader) ([]byte, error) {
    var hdr [4]byte
    if _, err := io.ReadFull(r, hdr[:]); err != nil {
        return nil, err
    }
    buf := make([]byte, binary.BigEndian.Uint32(hdr[:]))
    _, err := io.ReadFull(r, buf)
    return buf, err
}
```

Go, Java 21+ Virtual Threads from [JEP 444](https://openjdk.org/jeps/444), Elixir BEAM processes, Ruby `Fiber::Scheduler`, and PHP `Fiber` all avoid function coloring across libraries. Their operational trade-offs sit in runtime management:

- Go teams prevent unscoped goroutine leaks.
- Java operators size downstream connection pools and inspect virtual-thread dumps.
- Elixir services balance supervision-tree isolation against single-mailbox bottlenecks.
- Ruby libraries manage thread-bound ORM pools and `Ractor` sharing rules.
- Long-lived PHP workers clean up resident state between requests.

Zig deleted its `async` and `await` keywords in [Zig 0.16.0](https://ziglang.org/download/0.16.0/release-notes.html) in favor of an explicit `std.Io` interface. Functions pass I/O and allocator handles as parameters and keep return types uncolored:

```zig
fn readFrame(r: *std.Io.Reader, gpa: std.mem.Allocator) ![]u8 {
    const n = try r.takeInt(u32, .big);
    return r.readAlloc(gpa, n);
}
```

### 2.2 Single-Parameter Stackless Tasks

Eight peer ecosystems compile asynchronous functions into stackless state machines or trampolined effect fibers. Seven expose at most one result parameter.

The C# implementation preserves standard control flow behind `Task<byte[]>`:

```csharp
static async Task<byte[]> ReadFrameAsync(
    Stream s, CancellationToken ct) {
    byte[] hdr = new byte[4];
    await s.ReadExactlyAsync(hdr, ct);
    byte[] buf = new byte[BinaryPrimitives.ReadUInt32BigEndian(hdr)];
    await s.ReadExactlyAsync(buf, ct);
    return buf;
}
```

C# `Task<T>` and `ValueTask<T>`, JavaScript and TypeScript `Promise<T>`, Python `asyncio`, Dart `Future<T>`, Kotlin `suspend`, and Swift `async throws` all allow standard loops, branches, and `try` blocks behind one result type. In [State of JavaScript 2025](https://2025.stateofjs.com/en-US/usage/), only 11.0% of respondents list async code among their main struggles. Remaining friction in these ecosystems involves cancellation tokens, sync-vs-async package splits, UI lifecycle checks, and data-race isolation.

Scala 3 is the sole exception among peer ecosystems. Pure functional libraries such as `Cats Effect IO[A]` and three-parameter `ZIO[R, E, A]` replace sequential control flow with monadic `flatMap` chains and environment type parameters. That API weight directly motivated `Ox`, a direct-style library running on JDK 21+ virtual threads.

Rust compiles `async fn` into cold state machines via `Future<Output = T>` as defined in [RFC 2394](https://rust-lang.github.io/rfcs/2394-async_await.html), while keeping sequential `.await?` control flow:

```rust
async fn read_frame<R: AsyncRead + Unpin>(
    s: &mut R) -> io::Result<Vec<u8>> {
    let n = s.read_u32().await? as usize;
    let mut buf = vec![0u8; n];
    s.read_exact(&mut buf).await?;
    Ok(buf)
}
```

In the [2025 State of Rust Survey](https://blog.rust-lang.org/2026/03/02/2025-State-Of-Rust-Survey-results/), 17.62% of respondents rated executor-agnostic async code a big problem, nearly double borrow-checker rejections at 9.45%. That friction comes from `'static` and `Send` spawn bounds, `Pin` projections, silent drop cancellation, and incompatible runtimes, yet library interfaces still compose over a single output type.

### 2.3 Eager Versus Cold-Lazy Start

Eleven of the fourteen peer ecosystems start concurrent work eagerly. Managed runtimes favor eager execution because a garbage collector owns in-flight state and synchronous cache hits skip scheduler turns. [Dart 2.0.0](https://github.com/dart-lang/sdk/blob/main/CHANGELOG.md#200---2018-08-07) made a breaking change so `async` functions run synchronously until their first `await`, and Python 3.12 added `asyncio.eager_task_factory` in [What's New In Python 3.12](https://docs.python.org/3/whatsnew/3.12.html) so synchronous completions run "2x to 5x faster". Zig's `io.async` also executes inline or schedules eagerly before returning.

Systems languages without garbage collection face an ownership constraint on eager handles. As [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html) documents, an eager `std::future` must heap-allocate shared state, reference-count ownership atomically, and lock a mutex to synchronize continuation attachment against concurrent completion. Cold laziness solves that constraint in Rust [RFC 2394](https://rust-lang.github.io/rfcs/2394-async_await.html), C++26 [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html), `Boost.Asio`, and `Boost.Capy`. Returning an unstarted object lets the caller attach the continuation, executor, and stop token before work starts, eliminating synchronization and preserving RAII destruction.

Peer languages establish that sequential control flow with at most one task type parameter is the cross-ecosystem norm. Twelve of those fourteen peers rely on garbage collection or reference counting, and Zig passes an explicit allocator handle. C++ frame-allocation mechanics must therefore be evaluated directly on C++ code.

## 3. Pure Senders Turn Sequential I/O Into Nested Closures

This section states what `std::execution` provides for parallel and accelerator work, then expresses the Section 2 frame read in pure senders to inspect its effect on sequential I/O.

In [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) and [P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html), passing a receiver to `connect(sndr, rcvr)` before starting work provides three capabilities:

- `connect` builds static directed acyclic graphs into one nested `operation_state` without composition-path heap allocations.
- Receivers route value, error, and stop signals through `set_value`, `set_error`, and `set_stopped` without requiring C++ exceptions.
- Schedulers and `async_scope` dispatch structured parallel work across CPU thread pools and GPU device code where CUDA and HIP do not support C++20 coroutines, as [P4223R2](https://isocpp.org/files/papers/P4223R2.html) notes.

C++26 includes no standard socket type. Expressing the Section 2 frame read over a hypothetical `async_read_exact` byte-stream sender produces this pipeline:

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

Because a sender pipeline constructs a static type tree before execution starts, caller-owned byte buffers cannot live on a normal stack frame across suspension points. Each buffer moves into `ex::just` and `ex::let_value` so it sits inside the resulting `operation_state`. [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf) maps how C++26's thirty sender algorithms form a monadic sublanguage replacing local variables, `if` statements, loops, and `try` blocks. In [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 5.2, Ian Petersen tests a cache-hit branch in pure senders. The two branches have distinct C++ types, so the branch requires `just`, `let_value`, `decltype`, and a `variant_sender` sum type. Including that machinery in `<execution>` also increased header compile times enough that [P4470R1](https://isocpp.org/files/papers/P4470R1.html) splits out `<execution_policy>` for C++17 parallel algorithms.

Pure sender pipelines trade ordinary C++ control flow for nested closures and static sum types, which pushes sequential network I/O onto `std::execution::task`.

## 4. Binding Coroutine Tasks to Senders Breaks Layer Composition

This section tests a five-layer protocol stack on C++26 `std::execution::task<T, Environment>` against `Boost.Capy`'s single-parameter `capy::task<T>`.

Within WG21's sender design, `std::execution::task` from [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) and [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html) gives coroutines direct participation in sender pipelines, automatic scheduler affinity across `co_await`, and non-exception `set_error` and `set_stopped` reporting. Ian Petersen's `std::execution::function` in [P4223R2](https://isocpp.org/files/papers/P4223R2.html) adds type-erased declarations, `connect`-time frame allocation via `get_frame_allocator`, and `noexcept` connection under `-fno-exceptions`.

Outside the committee, C++ grew from 16.3 million active developers in 2025 to 19.4 million in 2026 according to [SlashData 2025](https://www.slashdata.co/blog/global-developer-population-trends-2025-how-many-developers-are-there) and [SlashData Q1 2026](https://www.slashdata.co/research/sizing-programming-language-communities-q1-2026). In the [2024 ISO C++ Developer Survey](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf), 65.87% of respondents reported no plans to adopt C++20 coroutines amid missing standard library support. As Ian Petersen states in [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 4, a practical protocol stack needs the caller to choose the frame allocator without any intermediate signature naming or manually forwarding it.

Making `task` also model a sender runs straight into C++20 evaluation order. The compiler calls `promise_type::operator new` when the coroutine function is invoked, before `task` is constructed and before `connect` supplies a receiver environment. [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 6 proves that C++20 provides only two ways for a runtime frame allocator to reach `operator new`: the coroutine parameter list via `std::allocator_arg_t`, or out-of-band thread-local storage.

As [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Sections 8.2 through 8.4 and [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.5 show, temporary thread-local propagation is deterministic on a single thread. Upon resumption, `await_resume` writes the chain's `std::pmr::memory_resource*` slot. The child's `operator new` reads that slot synchronously before any suspension point and records the pointer in the frame footer so `operator delete` never touches thread-local storage. Wrapping `.resume()` in `safe_resume` saves and restores the slot across interleaved coroutines.

The two code listings below stack five layers from `read_chunk` through `fetch_resource` under `std::execution::task` from [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) and [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), followed by [Boost.Capy](https://github.com/cppalliance/capy)'s `capy::task<T>`.

```cpp
// A. C++26 std::execution::task across a 5-layer stack
using pmr_alloc = std::pmr::polymorphic_allocator<std::byte>;

struct custom_env {
    using allocator_type       = pmr_alloc;
    using start_scheduler_type = ex::inline_scheduler;
};

ex::task<void, custom_env>
read_chunk(
    std::allocator_arg_t, pmr_alloc alloc,
    any_read_sender_stream& s, std::span<std::byte> b);

ex::task<std::uint32_t, custom_env>
read_header(
    std::allocator_arg_t, pmr_alloc alloc,
    any_read_sender_stream& s);

ex::task<std::vector<std::byte>, custom_env>
read_frame(
    std::allocator_arg_t, pmr_alloc alloc,
    any_read_sender_stream& s)
{
    auto const n = co_await read_header(std::allocator_arg, alloc, s);
    std::vector<std::byte> buf(n);
    co_await read_chunk(std::allocator_arg, alloc, s, buf);
    co_return buf;
}

ex::task<response, custom_env>
read_response(
    std::allocator_arg_t, pmr_alloc alloc,
    any_read_sender_stream& s)
{
    auto f = co_await read_frame(std::allocator_arg, alloc, s);
    co_return parse_response(std::move(f));
}

ex::task<resource, custom_env>
fetch_resource(
    std::allocator_arg_t, pmr_alloc alloc,
    any_read_sender_stream& s)
{
    auto r = co_await read_response(std::allocator_arg, alloc, s);
    co_return decode_resource(std::move(r));
}
```

```cpp
// B. C++20 boost::capy::task across the same 5-layer stack
inline void safe_resume(std::coroutine_handle<> h) noexcept
{
    auto* saved = capy::get_current_frame_allocator();
    h.resume();
    capy::set_current_frame_allocator(saved);
}

capy::task<void>
read_chunk(capy::any_read_stream& s, capy::mutable_buffer b);

capy::task<std::uint32_t>
read_header(capy::any_read_stream& s);

capy::task<std::vector<std::byte>>
read_frame(capy::any_read_stream& s)
{
    auto const n = co_await read_header(s);
    std::vector<std::byte> buf(n);
    co_await read_chunk(s, capy::make_buffer(buf));
    co_return buf;
}

capy::task<response>
read_response(capy::any_read_stream& s)
{
    co_return parse_response(co_await read_frame(s));
}

capy::task<resource>
fetch_resource(capy::any_read_stream& s)
{
    co_return decode_resource(co_await read_response(s));
}
```

Library authors building on `std::execution::task` face four distinct costs:

- **Default `ex::task<T>` heap allocations and `task_scheduler` patches:** Omitting `std::allocator_arg_t` allocates frames from `std::allocator<std::byte>` whenever elision fails. Remaining permanent ABI and API issues are tracked in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) and [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf), while [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) and [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) address `co_return with_error` for C++29 after C++26 retains `co_yield` compatibility. After Ireland's ballot comment IE-133, [P4453R1](https://isocpp.org/files/papers/P4453R1.html) added `get_scheduler_allocator` on the receiver environment because `task_scheduler` still ignored the frame allocator passed to `task`.
- **Signature pollution and split return types:** Following [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html) polls, [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) requires `std::allocator_arg_t` and an allocator on every pooled coroutine signature and `co_await` call site. Petersen notes in [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 5.1 that every override must accept and every caller must supply a parameter unrelated to the operation. Overriding environment queries also creates incompatible `ex::task<T, custom_env>` return types across libraries, whereas [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) documents that 7 of 9 surveyed C++ coroutine libraries use a single template parameter.
- **Missing symmetric transfer and spec-mandated operations:** Sender completion functions return `void`, so arbitrary sender boundaries cannot perform symmetric transfer, and Croydon declined US 246-373 for C++26, leaving [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) for C++29. Loops over synchronous completions risk stack growth as [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) warns. Even granting every proposed engineering fix, [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf) counts 40 extra spec-mandated sender operations in a five-coroutine, ten-read HTTP session.
- **Wrapper instruction overhead and unbuilt C++29 redesigns:** Deferring frame allocation until `connect` with `std::execution::function` eliminates heap allocations. However, it executes 2,484 x86-64 instructions versus 732 synchronous instructions on a two-call GCC 13.3 cache miss in [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1, and 2,010 versus 589 on Clang 18.1. Removing that instruction tax requires Steps 2 through 11 of [D4482R0](https://isocpp.org/files/papers/D4482R0.html) and [D4471R0](https://isocpp.org/files/papers/D4471R0.html), including a new coroutine lowering, an `operation_handle` C ABI, and async destructors. GCC, Clang, and MSVC do not ship those changes yet.

Binding a coroutine task to `std::execution` leaves multi-layer networking code choosing between signature changes, runtime overhead, or unbuilt language extensions.

## 5. Measured Results Show Single-Parameter Tasks Work Today

While no deployed networking stack validates `std::execution::task<T, Environment>`, shipping C++20 code proves that single-parameter `task<T>` works across translation units and bridges to `std::execution`. Table 2 summarizes verified benchmarks from [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), applying the thread-local recycling pattern proven in [Boost.Asio](https://www.boost.org/doc/libs/release/doc/html/boost_asio/reference/recycling_allocator.html).

| Benchmark | Setup | Measured Result | Source |
|---|---|---|---|
| 4-deep chain, 2M runs, MSVC | Recycling pool, `mimalloc`, `std::allocator` | 1,265.2 ms vs. 1,622.2 ms vs. 3,926.9 ms, 3.10x faster | [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Sec. 3.5 |
| 4-deep chain, 2M runs, Apple Clang | Recycling pool, `std::allocator` | 2,297.08 ms vs. 3,565.49 ms, 1.55x faster | [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Sec. 3.5 |
| 6,400 loopback reads, Clang / GCC / MSVC | Warmed `capy::task` across `.cpp` boundary | 8B handle, 0 allocs, 1,911.8 / 2,029.8 / 1,970.6 ns | [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Sec. 4 |
| 6,400 loopback reads, Clang / GCC / MSVC | Inline `stdexec` `repeat_until` pipeline | 904B / 1,016B / 904B state, 1,910.8 / 2,100.7 / 2,146.2 ns | [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Sec. 4 |
| Cross-`.cpp` `read_some`, 3 compilers | Type-erased `exec::any_sender` | 192B / 200B / 192B state, 2 global `new` calls | [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Sec. 4 |
| Nested socket reads in `stdexec` | `defer_awaitable`, 8 KB stack PMR buffer | 0 global `new` calls, 0 leaks on teardown | [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Sec. 4 |
| Precompiled C++17 BDE integration | `capy::task<T>` linked to `bsl::function` and `bdlma` | `sizeof(void*)` task, 0 overflow allocs, clean unwind | [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) Sec. 4 |

*Table 2: Measured performance and allocation counts for single-parameter `capy::task<T>` against `std::allocator`, `stdexec` pipelines, and `exec::any_sender`.*

Single-parameter tasks also remove the rationale for building a second networking stack on senders. [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) demonstrates an opaque `frame_cb` bridge header that lets `std::execution` pipelines drive [Boost.Corosio](https://github.com/cppalliance/corosio) sockets, timers, DNS resolution, and timeouts without heap allocations or coroutine frames. Inside `capy::task`, `await_sender` from [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf) and `as_sender` from [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf) invoke parallel `stdexec::bulk` work on the same reactor queue.

`Boost.Capy` and `Boost.Corosio` confirm on shipping compilers that single-parameter `task<T>` provides separate compilation, steady-state frame reuse without heap calls, legacy C++17 compatibility, and low-overhead `std::execution` interoperability today.

## 6. Expected Objections

This section answers four objections to single-parameter C++20 coroutines and temporary thread-local frame-allocator propagation.

### "Thread-local storage is non-portable, slow, or fragile"

In static x86-64 Linux builds, the `std::pmr::memory_resource*` pointer slot in [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) Sections 8.2 through 8.3 compiles to a single segment-relative load. Shared libraries and MSVC add one single-digit-nanosecond call so modules share one slot without caching stale addresses across suspension, documented in [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 9.2.

There is a real trade-off if external code calls `std::coroutine_handle::resume()` directly instead of using `safe_resume` or `coro_chain::resume()`. In that case, child allocations miss the caller's pool, though `operator delete` remains memory-safe because the allocator pointer is stored in the frame footer. Every hosted platform in [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 9.1 that provides C++20 coroutines, `<memory_resource>`, and a heap worth pooling also provides `thread_local`. GPU device code supports neither C++20 coroutines nor hosted `<memory_resource>` as [P4223R2](https://isocpp.org/files/papers/P4223R2.html) notes, and freestanding targets without `thread_local` can use the hybrid `std::allocator_arg_t` overload from [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8.

### "Compiler HALO eliminates per-call frame allocations"

Heap-allocation elision triggers only when the optimizer sees the callee body and can prove nested frame lifetimes statically. Separate compilation across `.cpp` files, virtual interface calls such as `kv_store::get` in [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 3.3, type-erased byte streams in [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf), and recursion all block elision. Uncustomized `std::execution::task<T>` then falls back to `std::allocator<std::byte>` on every call, whereas a recycling pool amortizes non-elided frames in constant time.

### "Default template arguments hide Environment"

Writing `std::execution::task<int>` selects `env<>`, which leaves frame allocation on `std::allocator<std::byte>` and scheduler affinity on type-erased `task_scheduler`. Even after [P4453R1](https://isocpp.org/files/papers/P4453R1.html), `task_scheduler` does not use `task`'s `allocator_arg_t` allocator and constructs `start_scheduler_type` without an allocator when the receiver environment omits both `get_scheduler_allocator` and `get_allocator`. Pooling frames on `ex::task<int>` still injects `std::allocator_arg_t` into every coroutine signature, while customizing environment queries yields `ex::task<int, custom_env>` and breaks binary compatibility with `ex::task<int>` as [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) shows.

### "C++29 sender coroutines will close the gap"

`std::execution::function` defers frame allocation until `connect`, yet [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1 measures more than three times as many instructions as synchronous code on a cache miss alongside 23 key/value moves on GCC 13.3. Removing that overhead without `promise_type` or thread-local storage requires Steps 2 through 11 of [D4482R0](https://isocpp.org/files/papers/D4482R0.html) and [D4471R0](https://isocpp.org/files/papers/D4471R0.html). GCC, Clang, and MSVC do not ship those features yet. Single-parameter `capy::task<T>` runs on GCC, Clang, and MSVC today without language changes.

## 7. Conclusion

WG21 is accepting an unvalidated design risk with C++26 `std::execution::task<T, Environment>`. Across fourteen peer languages, thirteen ecosystems converge on sequential control flow behind colorless functions or a single-parameter task, and Scala added virtual-thread library `Ox` alongside three-parameter `ZIO[R, E, A]`. No public networking library demonstrates that multi-layer protocols compose cleanly over `std::execution::task<T, Environment>`.

Testing a five-layer protocol stack shows the cost of coupling coroutine tasks to senders. Callers pay per-layer `std::allocator` calls, per-layer `std::allocator_arg_t` parameters, split return types, 40 extra spec-mandated sender operations per HTTP session, or `std::execution::function` instruction overhead while C++29 ABI proposals remain unbuilt. Meanwhile, measured benchmarks from `Boost.Capy` and `Boost.Corosio` prove that single-parameter `task<T>` composes across `.cpp` boundaries and legacy C++17 codebases without steady-state heap allocations on shipping compilers. The same task model bridges directly to `std::execution` parallel and GPU graphs.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

This paper evaluates C++26 `std::execution::task` against fourteen peer languages, multi-layer protocol requirements, and measured C++20 coroutine implementations, and the author has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off, and competing or complementary approaches in WG21 include [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) `std::execution`, [P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html) `async_scope`, [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) `std::execution::task`, and [P4223R2](https://isocpp.org/files/papers/P4223R2.html) `std::execution::function`.

One limitation of this comparison is that developer-experience summaries condense public survey reports into brief qualitative portraits, and the pure-sender socket snippet uses a hypothetical stream sender because C++26 includes no standard networking library.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf), [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf), [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf).

Methodology: Official language specifications, standard-library documentation, public developer surveys, open-source repositories, and published and draft WG21 papers were inspected and verified on December 7, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.
