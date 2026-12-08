---
title: "Awaitables as the Natural Leaf Protocol for Coroutine-Centric Input/Output"
document: P4255R0
date: 2026-12-08
intent: info
audience: SG1, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

For coroutine-centric input/output (I/O), awaitables are the natural leaf protocol because sender-valued operations add a second composition model whose generic coroutine bridge lacks per-instance readiness.

Senders provide static composition, completion channels, operation ownership, environments, and structured concurrency for sender-native consumers. When a coroutine awaits a sender leaf through the generic bridge, translation adds connection, an operation state, receiver completion, and an awaiter that always reports not ready. Paragraph `(7.4)` of `[exec.as.awaitable]` contains no query for whether an operation object already holds a buffered result, whereas an awaitable exposes that check directly.

## Revision History

### R0: December 2026

- Initial revision.

## 1. Introduction

C++26 connects two asynchronous models at `co_await`. The core language consumes an awaiter through readiness, conditional suspension, and extraction ([`[expr.await]`](https://eel.is/c++draft/expr.await)). Meanwhile, `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) builds work graphs from senders, receivers, `connect`, and `start`. `std::execution::task` bridges them by translating an awaited sender into an awaiter ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [`[exec.task]`](https://eel.is/c++draft/exec.task)). This paper examines coroutine-centric input/output (I/O) where user-space buffers can hold a result before initiation. Sender-native graphs, direct receivers, and kernel calls that finish only during initiation stay in the comparison outside that conclusion.

In this paper, a "natural leaf protocol" meets three criteria: direct language integration, a per-instance readiness check, and one operation representation for coroutine callers. The author maintains awaitable-native libraries ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf)) and has a professional interest in that result. Even if a reader rejects those criteria, the normative finding in [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) remains: paragraph `(7.4)` connects before checking readiness and returns `false` from `await_ready` for every instance. Wording and source claims come from [N5054](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5054.pdf), [`cplusplus/draft` commit `b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex), [P4485R0](https://isocpp.org/files/papers/P4485R0.html), [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/tree/307b83c5689ea7c2e5b31561cdc428697705333e) (`307b83c5`), [`Beman.Execution`](https://github.com/bemanproject/execution/tree/9f1278aaf2b8136954db1d5c02075757698c0a75) (`9f1278aa`), and [`Boost.Capy`](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c) (`f32b0d1b`), without phase-counting cost models or benchmarks.

## 2. Sender Composition Serves Static Work Graphs

The sender/receiver model solves composition problems that remain essential for sender-native pipelines:

- **Static composition:** Adaptors such as `then`, `let_value`, and `when_all` form typed work graphs whose operation state owns every child ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)). This design avoids heap allocations on hot paths in generic sender algorithms.
- **Three completion channels:** A receiver accepts value, error, or stopped completions. Completion signatures and environments pass schedulers, allocators, stop tokens, and domains across the graph.
- **Operation-state lifetime:** Under [`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops), `connect` creates an operation state and `start` begins it. Destroying a live operation state before completion is undefined behavior, which establishes an ownership boundary for pending work.
- **Synchronous execution:** Under [`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops), an operation may complete during `start` on the calling thread. For example, `inline_scheduler` invokes `set_value` directly inside `start`.
- **Structured concurrency:** Counting scopes ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)) track spawned work and require scopes to finish before destruction, calling `terminate` if destroyed while work remains active.

The awaitable leaf protocol does not replace these facilities for sender-native pipelines.

## 3. Completion Timing and Prestart Readiness Are Distinct

Synchronous execution combines four distinct properties under one name. Table 1 separates those four properties and fixes the two protocol objects used throughout this paper.

| Term | Meaning in This Analysis |
| --- | --- |
| **Synchronous completion** | The operation executes a completion operation before `start()` returns. |
| **Inline completion** | The operation completes before `start()` returns on the execution agent that called `start()`. |
| **Per-instance prestart readiness** | This operation object already has its result before initiation, although another object of the same type may not. |
| **Coroutine fast path** | The coroutine obtains the result without being considered suspended by `[expr.await]`. |
| **Awaiter** | The language evaluates `await_ready`, `await_suspend`, and `await_resume` on this object. |
| **Operation state** | Connecting a sender and receiver produces this object, which is then passed to `start`. |

Table 1. The four completion properties and the two protocol objects used throughout the comparison. The definitions separate completion discovered during initiation from a result known before initiation.

The working draft defines synchronous completion by timing relative to `start` ([`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops)). Two instances of one sender type can finish inside `start` or later. That rule does not expose a prestart result or let a coroutine ask whether one exists.

The core language asks a different question ([`[expr.await]`](https://eel.is/c++draft/expr.await)). After promise transformation and awaiter selection, it calls `await_ready()` before suspending. A true result skips suspension and enters `await_resume()`; a false result enters `await_suspend()`. Because `await_ready()` inspects the awaiter instance, two objects of the same type can return different answers.

Completion-timing proposals classify whether receiver completion happens before `start` returns and whether it runs inline. [P2257R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2257r0.html) analyzes blocking semantics, and [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) proposes a completion-behavior attribute with static, environment-dependent, and dynamic values (including `split` after shared completion). Neither proposal adds wording, and the working draft's generic sender awaiter never queries completion behavior.

Completion timing and prestart readiness differ in both directions. A sender can guarantee inline completion by running work inside `start` even when no result exists beforehand. Conversely, a cached operation can already hold a result yet expose it only after `start` runs.

Only per-instance prestart readiness tells a coroutine whether this operation object already holds its result before initiation.

## 4. Coroutines and Senders Expose Different Leaf Surfaces

Awaitables and senders expose different protocol surfaces to a coroutine caller. Here "wording burden" means additional standardized entities and semantic obligations, not generated runtime cost.

An awaitable enters the language directly through `await_ready`, conditional `await_suspend`, and `await_resume` ([`[expr.await]`](https://eel.is/c++draft/expr.await)). Under `_ContextAwaitable_` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)), promise `await_transform` forwards `await_context const*` to `await_suspend`, supplying the executor, stop token, frame allocator, and `chain_state` while preserving the readiness boundary.

A sender crosses a second composition model before reaching the same language surface ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable), [`[exec.task]`](https://eel.is/c++draft/exec.task)). First, the sender describes completion signatures in an environment and transforms through domains. Next, `execution::task` may wrap it in `affine` ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf)) and apply an await-completion adaptor. Finally, the bridge connects the sender to a receiver, stores the operation state, starts it, receives one completion, stores the outcome, and exposes an awaiter to `[expr.await]`.

| Concern | Awaitable Leaf | Sender-Valued Leaf Awaited by `execution::task` | Sender Capability Provided |
| --- | --- | --- | --- |
| Result alternatives | `await_resume` return or throw | Completion signatures and value, error, stopped channels | Generic composition over completion alternatives |
| Consumer context | Promise and `await_context` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) | Receiver environment, sender attributes, domains, task promise | Scheduler, allocator, cancellation, and domain customization |
| Operation creation | Awaiter construction | `connect(sender, receiver)` produces an operation state | Separate graph construction from activation |
| Activation | `await_suspend` when not ready | `start(operation_state)` from the bridge's `await_suspend` | Uniform lazy start |
| Presuspension decision | `await_ready()` on this awaiter object | Custom awaiter, or fixed `false` in the generic fallback | Native sender protocol specifies completion timing instead |
| Coroutine translation | Promise `await_transform` forwards `await_context` without sender translation | `await_transform`, optional `affine`, `as_awaitable`, transformation, adaptation, then awaiter selection | Interoperation with sender-valued expressions |

Table 2. The protocol surfaces used when a coroutine consumes an awaitable leaf or a sender-valued leaf. The right column records why the sender mechanism exists; the table measures wording requirements and semantic obligations rather than generated instructions.

Sender pipelines use completion signatures, connection, and receiver channels directly, whereas coroutines must translate that surface back into an awaiter.

## 5. The Generic Bridge Connects Before Checking Readiness

The working draft defines five ordered routes from an expression to an awaiter. Because the generic bridge sits fourth, its behavior describes only senders that reach that fallback.

Inside `std::execution::task`, `await_transform` handles scheduler affinity first ([`[exec.task]`](https://eel.is/c++draft/exec.task), [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)). If `start_scheduler_type` is `inline_scheduler`, it forwards the sender directly to `as_awaitable`; otherwise, it wraps the sender in `affine`. Affinity is separate from readiness.

`as_awaitable(expr, promise)` then selects the first applicable branch in [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable):

- **(7.1)** `expr.as_awaitable(p)`, when well-formed.
- **(7.2)** `adapt-for-await-completion(transform_sender(expr, get_env(p))).as_awaitable(p)`, when well-formed for a compatible single-value sender.
- **(7.3)** `expr` itself, when it already models an awaiter.
- **(7.4)** Exposition-only `sender-awaitable` for a compatible single-value sender.
- **(7.5)** `expr` itself otherwise.

Branches `(7.1)` through `(7.3)` bypass the generic bridge. Branch `(7.2)` runs `transform_sender` before consulting `get_await_completion_adaptor`, letting a domain or attribute adaptor select one awaiter for multiple sender types.

Branch `(7.4)` constructs `sender-awaitable` with the following structure:

```cpp
variant<monostate, result-type, exception_ptr> result{};
connect_result_t<Sndr, awaitable-receiver> state;

sender-awaitable(Sndr&& sndr, Promise& p);
static constexpr bool await_ready() noexcept { return false; }
void await_suspend(coroutine_handle<Promise>) noexcept { start(state); }
value-type await_resume();
```

This structure comes from [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable). Post-B&uacute;zios updates keep this behavior unchanged: [P4485R0](https://isocpp.org/files/papers/P4485R0.html) (LWG 4547) adds a deduction guide for `sender-awaitable`, and [P4288R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4288r2.pdf) replaces `result` with `storage-type` to forward reference completions without decay. Both revisions keep `await_ready()` returning `false` unconditionally.

The constructor calls `connect` to initialize `state` before the language asks `await_ready()`. Because `await_ready()` always returns `false`, the coroutine enters `await_suspend()`, which calls `start(state)`. An `awaitable-receiver` stores the value or exception in `result` (without separate heap allocation) and calls `continuation.resume()`, or resumes `unhandled_stopped()` on cancellation.

Standard-library senders carry extra freedom under [`[exec.snd.expos]`](https://eel.is/c++draft/exec.snd.expos) paragraph 2. It is unspecified whether a standard sender defines `sndr.as_awaitable(p)`. An implementation may select branch `(7.1)` for `inline-sender`, though portable code cannot rely on it.

Paragraph `(7.4)` connects before checking readiness, returns `false` from `await_ready`, starts in `await_suspend`, and completes through a receiver.

## 6. Only User-Space Buffering Holds a Prestart Result

Three I/O shapes separate a result known before suspension from completion discovered during initiation.

### 6.1 Eager results test consumption only

The smallest fixture appends bytes before returning an awaitable or sender:

```cpp
auto write(std::string_view text)
{
    out_.append(text.data(), text.size());
    // Return an immediate awaitable or inline-completing sender.
}
```

This hypothetical fixture isolates consumption of an already-produced, value-less result. An immediate awaitable returns `true` from `await_ready`, whereas an inline sender reaching paragraph `(7.4)` still reports `false` readiness. Because the append runs even if the returned object is discarded, this eager fixture does not follow the lazy convention of standard sender adaptors.

### 6.2 Overlapped `WSARecv` discovers completion during initiation

Overlapped [`WSARecv`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsarecv) represents mixed completion discovered at initiation. Return value zero means immediate completion, while `SOCKET_ERROR` with `WSA_IO_PENDING` means deferred completion. [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) handles both outcomes inside `recv_op::start()` by assuming [`FILE_SKIP_COMPLETION_PORT_ON_SUCCESS`](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-setfilecompletionnotificationmodes), which suppresses extra completion-port entries.

Both models act at initiation here. A sender calls `WSARecv` inside `start()`, while an awaiter calls `WSARecv` inside `await_suspend()`. Neither model offers prestart readiness because the outcome does not exist before initiation. Microsoft also warns in [`WSAEventSelect`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsaeventselect) that socket readiness can still be followed by `WSAEWOULDBLOCK` on receive.

Pending reads also require equivalent storage in both models. A pending `WSARecv` needs stable buffers, overlapped state, cancellation state, and a continuation. A sender places these objects in an operation state; an awaiter places them in the coroutine frame or another stable owner.

### 6.3 User-space buffers decide readiness per instance

A buffered stream supplies the genuine prestart case. One `read_some` object may find enough bytes in a user-space buffer, while another object of the same type must suspend for an asynchronous receive.

The following illustrative projections share one operation implementation:

```cpp
struct buffered_read_awaiter {
    bool await_ready() {
        return stream.try_read(buffer, result);
    }

    bool await_suspend(std::coroutine_handle<> h) {
        return stream.start_read(buffer, result, h);
    }

    std::size_t await_resume() {
        return result;
    }
};

struct buffered_read_sender {
    template<class Receiver>
    operation_state<Receiver> connect(Receiver);
    // operation_state::start first checks the same user-space buffer,
    // and then calls set_value or starts the pending receive.
};
```

This illustrative snippet isolates `[expr.await]` mechanics with a minimal C++20 awaiter. Under [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) `_ContextAwaitable_`, `await_suspend` also accepts `await_context const*` while `await_ready` and `await_resume` stay unchanged. Both projections assume the stream guards access to its user-space buffer through extraction.

Both projections support ready and pending instances. The awaiter skips suspension on a cache hit via `await_ready()` and jumps directly to `await_resume()`. The sender reports cache hits through receiver timing after `start()`, while paragraph `(7.4)` returns `false` readiness for both instances.

## 7. Customization and Erasure Preserve Readiness Only When Declared

Current wording and published proposals provide several alternatives to paragraph `(7.4)`. Each mechanism holds only where composition rules or erased interfaces preserve it.

### 7.1 Member overrides, adaptors, domains, and completion behavior

- **Member `as_awaitable`:** Branch `(7.1)` of [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) invokes `expr.as_awaitable(p)`. On a cache hit, `buffered_read_sender` can return `buffered_read_awaiter` and avoid `sender-awaitable`. Conversely, [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 7.1 prototypes `awaitable_sender_base` so one `_ContextAwaitable_` also satisfies `sender` while rejecting compound `(error_code, payload...)` types. Both projections must agree on values, errors, cancellation, environment, affinity, and lifetime.
- **Unary adaptors:** Branch `(7.2)` runs `transform_sender` before querying `get_await_completion_adaptor` ([P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html), [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). Standard unary parents forward attributes by default, so wrapping a leaf in `then` no longer discards await customization.
- **Domain transformations:** `transform_sender` lets a domain inspect a sender expression and supply one awaitable representation across multiple leaf types. The B&uacute;zios wording cleanup in [P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf) simplifies `let_*` operation states via `impls-for::connect` without altering this step. Any domain rule over `then`, `let_value`, or multi-child nodes must preserve all channel and lifetime semantics.
- **Completion behavior:** [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) proposes static, environment-dependent, and dynamic completion-behavior queries (such as `split` after completion). Completion timing tells consumers when receiver completion runs relative to `start`. Without a custom awaiter, it does not extract a prestart value.
- **Qualifying awaitables:** Sender concepts accept qualifying awaitables as senders, and branch `(7.3)` returns an existing awaiter before selecting `sender-awaitable`.

### 7.2 Composition preserves unary forwarding queries

Attribute forwarding differs across sender combinators ([`[exec.snd.expos]`](https://eel.is/c++draft/exec.snd.expos)). A standard unary parent forwards opt-in queries such as `get_await_completion_adaptor`. Multi-child parents expose empty attributes by default because one child cannot speak for its siblings. Under [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf), `then` keeps predecessor timing, `when_all` combines children conservatively, `let_value` covers every returned sender, and `split` can update dynamically after shared completion. User-defined wrappers preserve forwarding queries only if their `get_env` participates in forwarding; nonparticipating wrappers fall back safely to paragraph `(7.4)`.

### 7.3 Declared erasure and preallocated state separate storage from readiness

Type erasure preserves only the operations and queries declared on the wrapper. [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/any_sender_of.hpp#L668) parameterizes `any_sender` with a list of erased sender queries that defaults to empty. An erased wrapper can include a fixed-signature completion-behavior query. It cannot automatically reproduce a promise-dependent `as_awaitable` member from the hidden sender.

[P4223R2](https://isocpp.org/files/papers/P4223R2.html) adds two sender-erasure designs reviewed at B&uacute;zios. First, `std::execution::function` (prototyped as [`exec::function`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/function.hpp#L329)) erases a sender factory with declared `queries` and `attrs`. It allocates frames at `connect()` through `get_frame_allocator` and keeps `function` on `connect` and `start`, leaving `task` for coroutine callers. Second, [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 15 builds a sender-based `any_read_stream` over an `erased_receiver`. That stream preallocates concrete read storage once at construction, matching [`Boost.Capy`](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c)'s [`any_read_stream`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/any_read_stream.hpp#L72) on storage. Even with zero per-read allocations, its `read_sender` exposes only `connect` and `start` and enters paragraph `(7.4)` unless the vtable adds a prestart readiness entry and custom `as_awaitable`.

Operation-state storage and prestart readiness vary independently across erased designs. [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/any_sender_of.hpp#L424-L426) configures a 64-byte inline buffer for `any_sender`'s erased operation state before falling back to heap allocation. [`Boost.Capy`](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c)'s [`any_read_stream`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/any_read_stream.hpp#L72) reserves awaiter storage once and forwards `await_ready()` through its vtable. Meanwhile, Boost.Capy's benchmark [`sndr_any_read_sender`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/bench/beman/sndr_any_read_sender.hpp#L34) exposes both `connect` and `as_awaitable`, where `as_awaitable` returns `false` from `await_ready()` because the erased sender lacks a prestart query. In the reverse direction, [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) bridges awaitable sockets to sender callers via opaque `std::frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)) with zero heap allocations. Where `std::frame_cb` is absent, [P4485R0](https://isocpp.org/files/papers/P4485R0.html) (LWG 4357) keeps `connect-awaitable` coroutine-based.

A fixed I/O stream and a general erased sender solve different storage problems. A fixed stream locks one operation family and result shape at construction. A general erased sender accepts arbitrary compatible sender expressions whose operation states can vary in size and alignment.

An interface exposing only `connect` and sender attributes provides no awaiter readiness check. When both projections exist, they require one consistent semantic contract.

## 8. Inline-Aware Bridges Optimize Transfer Without Adding Readiness

Two public implementations show that false readiness does not determine generated cost. Both retain `connect` and receiver completion while changing state lifetime and coroutine transfer.

### 8.1 `NVIDIA/stdexec` removes the atomic handshake for inline senders

At [`NVIDIA/stdexec` commit `307b83c5`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__as_awaitable.hpp), both the generic and statically inline `__sender_awaiter_base` specializations return `false` from `await_ready()`.

| Source Property | Generic `stdexec` Awaiter | Statically Inline `stdexec` Awaiter |
| --- | --- | --- |
| Selection | Completion behavior is not statically inline for every possible channel. | Every possible channel is absent or reports inline completion (`__completes_inline`). |
| Stored before `await_suspend` | Connected operation state and `std::atomic<std::thread::id>` handshake | Sender (`__sndr_`) |
| `connect` | Awaiter constructor | Local to `await_suspend` |
| `start` | `await_suspend` | `await_suspend` |
| Coordination | Atomic thread-ID exchange (`__thread_id_`) and cross-thread spin defense | No atomic handshake member |
| Transfer from `await_suspend` | `__get_continuation()` or `noop_coroutine()` | `__get_continuation()` |

Table 3. The source-level differences between `NVIDIA/stdexec`'s generic and statically inline sender awaiters at commit `307b83c5`. The table describes code structure rather than optimizer output or latency.

The inline path verifies through completion behavior that the local operation state cannot outlive `await_suspend()`. It then connects, starts, and returns `__get_continuation()`. This removes the atomic handshake without making readiness true, skipping the operation state, or bypassing receiver completion.

In [`__completion_behavior.hpp`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__completion_behavior.hpp), completion behavior is compile-time and per channel. A missing query reports `__unknown`, while `just`, `just_error`, and `just_stopped` report inline completion. That mechanism is narrower than [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf)'s dynamic `split` result.

### 8.2 `Beman.Execution` keeps one atomic-guarded path

At [`Beman.Execution` commit `9f1278aa`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/sender_awaitable.hpp), `sender_awaitable` connects in its constructor, returns `false` from `await_ready()`, and starts in `await_suspend()`. It coordinates completion with an atomic Boolean (`enable_defence{true}`). On inline completion, `await_suspend()` returns the continuation or `unhandled_stopped()`; on pending completion, it returns `noop_coroutine()` and later resumes the continuation.

Beman's [`inline_scheduler`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/inline_scheduler.hpp) calls `set_value` from `start()`, while its sender environment provides only `inline_attrs<set_value_t>`. On December 8, 2026, a case-insensitive search of the commit `9f1278aa` file tree found no paths matching `completion_behavior`, `completes_inline`, `any_sender`, `any_receiver`, or `function.hpp`. Inspecting [`execution.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/execution.hpp), [`as_awaitable.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/as_awaitable.hpp), and [`sender_awaitable.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/sender_awaitable.hpp) confirmed that inline senders use the same guarded `sender_awaitable`. This establishes token absence in the inspected files rather than semantic absence under every possible name.

Source inspection establishes where `connect` and `start` run, which state sits in the frame, which atomics appear, and which handle returns. It does not establish instruction counts, latency, cache effects, or devirtualization. Both implementations also avoid the working draft's nested `.resume()` call, which [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) flags for recursive stack growth when senders complete inline. Returning a continuation handle from `await_suspend()` provides symmetric transfer ([P0913R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0913r1.html), [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html)), while [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) examines its absence across intermediate sender receivers.

Post-B&uacute;zios direct-style proposals reflect the same boundary. [D4471R0](https://isocpp.org/files/papers/D4471R0.html) Section 7.3 avoids inline recursion with a private per-thread slot or static completion behavior, while still connecting and starting every awaited child. In [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1, a cache hit behind [P4223R2](https://isocpp.org/files/papers/P4223R2.html) `std::execution::function` still executes 1,363 instructions on GCC 13.3 (versus 408 synchronous). It also uses 304 bytes of frame storage (versus 0 bytes) because `connect` and `start` run before returning the hit. [D4481R0](https://isocpp.org/files/papers/D4481R0.html) and [D4482R0](https://isocpp.org/files/papers/D4482R0.html) recover synchronous hit parity (392 instructions, 0 bytes) only in C++29 via an unbuilt `operation_handle` calling convention. By contrast, `await_ready()` exposes per-instance hits on shipping C++20 compilers today.

## 9. Scope and Remaining Objections

The objections below test the remaining scope boundaries outside the body analysis. Each heading states a common objection rather than quoting a single source.

### "The generic bridge and P3206R0 can remove overhead without changing senders"

`stdexec`'s specialized awaiter moves `connect` into `await_suspend`, omits the atomic handshake, and returns a continuation handle ([`__as_awaitable.hpp`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__as_awaitable.hpp)). [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) adds static and dynamic completion timing, while B&uacute;zios updates in [P4453R1](https://isocpp.org/files/papers/P4453R1.html) (`get_scheduler_allocator`) and [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) (`co_return with_error`) refine `task`. None of these changes adds a query in paragraph `(7.4)` for whether a sender object already holds a result, or extracts a value without `connect` and receiver completion.

### "Every `co_await` operand becomes an awaiter"

Producing an awaiter is the required translation target, so its presence does not settle which leaf protocol an I/O API exposes. The relevant difference is whether the leaf provides `await_ready()` and `await_resume()` directly or passes through sender transformation, adaptation, connection, and receiver completion first.

### "One operation can expose both sender and awaitable projections"

Member `as_awaitable` ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)), qualifying awaitables recognized as senders ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 7.1), and fixed dual-protocol erasure all support dual projections. Meanwhile, [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 15 eliminates per-read allocations on an erased sender stream without adding an awaiter path. Any dual-projection type carries a larger semantic contract because both paths must agree on values, errors, cancellation, environment, affinity, lifetime, and concurrency.

### "Skipping every suspension can harm fairness"

A long chain of ready operations can starve other work. An executor or I/O context can enforce an inline-completion budget or scheduling yield regardless of the leaf protocol. Exposing `await_ready()` makes that readiness state visible so the execution policy can act on it.

### "Sender-native consumers never pay for sender-to-awaitable translation"

A sender pipeline, direct receiver, scope, or `sync_wait` caller never enters `as_awaitable`. Conversely, an awaitable leaf consumed by a sender pipeline requires a bridge ([P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf)). [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) builds that bridge over `std::frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)) with zero coroutine frames and zero heap allocations, while keeping `connect` and `start` on the sender side.

These bounds confine the conclusion to coroutine-centric I/O with results available before initiation. Sender-native work graphs and syscall-time completions stay outside that claim.

## 10. Conclusion

Buffered I/O relies on an object-specific readiness check before suspension. An awaiter exposes that check directly through `await_ready()`, conditional suspension, and extraction. A sender leaf constructs an operation graph first, and `std::execution::task` translates that protocol through paragraph `(7.4)` of `[exec.as.awaitable]`, which reports false readiness for every instance.

Current wording and proposals offer targeted alternatives without changing the generic fallback. Custom `as_awaitable` members, forwarding `get_await_completion_adaptor`, and `transform_sender` domains can supply custom awaiters, while `NVIDIA/stdexec`, [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf), [P4223R2](https://isocpp.org/files/papers/P4223R2.html), and [D4481R0](https://isocpp.org/files/papers/D4481R0.html) optimize handshake state, storage reuse, or future calling conventions. Even with preallocated stream state in `P4223R2` or inline sender paths in `stdexec`, a sender interface lacks per-instance prestart readiness unless it declares a custom awaiter contract.

On the stated criteria, direct language awaiters make awaitables the natural leaf protocol for coroutine-centric I/O on shipping C++20 compilers. Sender-native pipelines can consume awaitable leaves through explicit zero-allocation bridges ([P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf)) when static work graphs or GPU dispatch are required. Designers of networking libraries, domains, and erased streams can use this boundary to choose their primary leaf protocol and adapter.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

Boost.Capy and Boost.Corosio use awaitable-native I/O. The author advocates the awaitable-native model and has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this comparison is that it does not measure a complete networking framework, rank sender-native consumers, or present benchmark results, and implementation claims rely on public repository commits rather than shipping standard-library binaries.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf), and [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf).

Methodology: Working-draft claims from [N5054](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5054.pdf), `cplusplus/draft` commit `b43bf1d2`, and B&uacute;zios documents ([P4453R1](https://isocpp.org/files/papers/P4453R1.html), [P4485R0](https://isocpp.org/files/papers/P4485R0.html), [P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), [P4288R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4288r2.pdf), [P4223R2](https://isocpp.org/files/papers/P4223R2.html), [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), [D4482R0](https://isocpp.org/files/papers/D4482R0.html)), together with operating-system documentation and public commits (`NVIDIA/stdexec` `307b83c5`, `Beman.Execution` `9f1278aa`, and `Boost.Capy` `f32b0d1b`), were inspected and verified on December 8, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The author thanks Eric Niebler, Micha&lstrok; Dominiak, Lewis Baker, Kirk Shoop, Lee Howes, Michael Garland, Georgy Evtushenko, Lucian Radu Teodorescu, and Bryce Adelstein Lelbach for specifying `std::execution` in [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) and publishing the Windows `WSARecv` example. The author thanks Dietmar K&uuml;hl, Maikel Nadolski, and Lucian Radu Teodorescu for `std::execution::task`, scheduler affinity, and allocator refinements ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P4453R1](https://isocpp.org/files/papers/P4453R1.html)). The author thanks Maikel Nadolski and Dalton M. Woodard for completion-timing classifications ([P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf), [P2257R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2257r0.html)), and Fabio Fracassi for documenting the await-completion composition case ([P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html)).

The author also thanks Robert Leahy for `[exec.let]` and `as_awaitable` refinements ([P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), [P4288R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4288r2.pdf), [P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf)). Ian Petersen contributed `std::execution::function`, the erased sender stream, and direct-style instruction measurements ([P4223R2](https://isocpp.org/files/papers/P4223R2.html), [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), [D4482R0](https://isocpp.org/files/papers/D4482R0.html)). Gor Nishanov and Lewis Baker developed symmetric transfer and lazy tasks ([P0913R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0913r1.html), [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html)). Jonathan M&uuml;ller analyzed `task` design issues in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), and Mungo Gill, Steve Gerbino, and Klemens Morgenstern developed the companion coroutine and bridge analyses.
