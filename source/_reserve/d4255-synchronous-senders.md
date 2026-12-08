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

Senders provide static composition, completion channels, operation ownership, environments, and structured concurrency, which sender-native consumers use directly. When a coroutine consumes a sender-valued I/O leaf through the generic bridge, translation adds connection, operation state, receiver completion, and an awaiter that always reports not ready. Custom awaiters, await-completion adaptors, domain transformations, and declared erased interfaces can select a different coroutine path, while completion-behavior queries and implementation techniques can reduce state and synchronization after a false readiness result. Branch 7.4 of `[exec.as.awaitable]` contains no preinitiation query for whether a particular operation already holds a buffered result, whereas an awaitable exposes that decision directly.

## Revision History

### R0: December 2026

- Initial revision.

## Introduction

C++ now has two standardized composition surfaces that meet at `co_await`. The coroutine language consumes an awaiter through readiness, conditional suspension, and extraction ([`[expr.await]`](https://eel.is/c++draft/expr.await)); `std::execution` constructs asynchronous operations through senders, receivers, connection, and start ([`[exec]`](https://eel.is/c++draft/exec)). `std::execution::task` joins them by translating an awaited sender into an awaiter ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [`[exec.task]`](https://eel.is/c++draft/exec.task)).

[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) defines the sender model and its generic sender-to-awaitable bridge. [P2257R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2257r0.html) and [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) examine completion timing, with P3206R0 proposing static, environment-dependent, and dynamic completion behavior. [P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html) supplied the composition case that led to the forwarding await-completion adaptor now in the working draft. [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), and [P4485R0](https://isocpp.org/files/papers/P4485R0.html) develop task integration, stack bounding, scheduler affinity, and `sender-awaitable` deduction guides.

Coroutine control transfer has its own history. [P0913R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0913r1.html) added symmetric coroutine transfer, [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html) applied it to lazy tasks, and [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) examines its absence from intermediate sender receivers. [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) separately identifies recursive behavior when sender completions resume task coroutines inline. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) defines the _ContextAwaitable_ protocol and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) documents its design rationale, while [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) examine the reverse sender-to-awaitable bridge (`std::frame_cb`) and socket interoperability. [P4223R2](https://isocpp.org/files/papers/P4223R2.html) adds type-erased sender interfaces (`std::execution::function`) and a preallocated erased sender stream.

This paper adds five things to that record:

1. A vocabulary separating synchronous completion, inline completion, per-instance prestart readiness, and a coroutine fast path
2. A side-by-side account of the language awaiter surface and the sender-to-awaitable translation surface
3. A normative trace that includes every `as_awaitable` branch and the implementation freedom available to standard-library senders
4. Three I/O fixtures separating an already-materialized result, completion discovered during initiation, and a pending operation
5. A survey of completion behavior, await-completion adaptation, domain transformation, composition, erasure, and two public implementations

The scope is coroutine-centric I/O: operations whose primary consumer is a coroutine body and whose higher-level buffering can make a result available before initiation. Sender-native pipelines, direct receiver consumers, and system calls whose completion becomes known only during initiation remain in the comparison but are not covered by the central conclusion.

The term "natural leaf protocol" has three criteria: direct language integration, a per-instance readiness decision, and one operation representation for coroutine consumption. The criteria are the author's analytical standard and are applied to both protocols in Table 2. The author maintains awaitable-native libraries and has a professional interest in the result. If a delegate rejects the word "natural" or these criteria, the normative fallback finding remains: Branch 7.4 of [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) connects before readiness and returns `false` from `await_ready` for every instance.

"Wording burden" means additional standardized entities and semantic interactions. It does not mean generated runtime cost.

[N5054](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5054.pdf), [`cplusplus/draft` commit `b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex), the current public draft rendering, and [P4485R0](https://isocpp.org/files/papers/P4485R0.html) supply the normative basis. Source claims use immutable [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/tree/307b83c5689ea7c2e5b31561cdc428697705333e) (`307b83c5`), [`Beman.Execution`](https://github.com/bemanproject/execution/tree/9f1278aaf2b8136954db1d5c02075757698c0a75) (`9f1278aa`), and [`Capy`](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c) (`f32b0d1b`) commits inspected on December 8, 2026. Phase counts are not used as a performance model, and no benchmark result is used as evidence.

## Sender Composition Solves a Different Problem

Sender and receiver provide a general model for constructing and composing asynchronous operations. The properties that make that model useful remain relevant when its coroutine-consumption path is examined.

The sender model provides static composition. Adaptors such as `then`, `let_value`, and `when_all` form typed work graphs whose connected operation state owns the state of its children. [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) describes the performance requirement as avoiding allocations and indirections in generic asynchronous algorithms expected on hot paths. This is a property of sender-native composition rather than of one leaf operation.

The model also provides three completion channels. A receiver accepts value, error, or stopped completion, and completion signatures describe those possibilities for a sender in an environment. Environments provide schedulers, allocators, stop tokens, and domain information used to transform or execute the operation. The native protocol, therefore, describes more than suspension and resumption.

Operation states give the connected operation a lifetime. [`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops) specifies that connecting a sender and receiver creates an asynchronous operation, while `start` begins it. Destroying an operation state while its operation is still live has undefined behavior. This ownership boundary is necessary when work remains pending after initiation.

The model permits an asynchronous operation to execute synchronously. [`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops) permits an operation to complete during `start` on the starting thread, and `inline_scheduler` completes by calling `set_value` directly from `start`. Synchronous execution is, therefore, part of the sender model.

Structured concurrency is another sender-side facility. The counting-scope facilities ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)) track associated work and require the scope to reach an allowed state before destruction; premature destruction invokes `terminate` rather than preventing destruction.

Sender-native composition provides static work graphs, explicit completion channels, operation ownership, environmental customization, and structured concurrency. The awaitable leaf protocol does not replace those properties.

## Completion and Readiness Are Different Properties

Synchronous execution is not one property. Four separate properties determine what a coroutine can avoid, and using one name for all four conflates distinct protocol properties. Table 1 defines those four properties and also fixes the two protocol objects the comparison relies on, the awaiter and the operation state.

| Term | Meaning in This Analysis |
| --- | --- |
| **Synchronous completion** | The operation executes a completion operation before `start()` returns. |
| **Inline completion** | The operation completes before `start()` returns on the execution agent that called `start()`. |
| **Per-instance prestart readiness** | This operation object already has its result before initiation, although another object of the same type may not. |
| **Coroutine fast path** | The coroutine obtains the result without being considered suspended by `[expr.await]`. |
| **Awaiter** | The language evaluates `await_ready`, `await_suspend`, and `await_resume` on this object. |
| **Operation state** | Connecting a sender and receiver produces this object, which is then passed to `start`. |

Table 1. The four completion properties and the two protocol objects used throughout the comparison. The definitions separate completion discovered during initiation from a result known before initiation.

The working draft defines synchronous completion through timing relative to `start` ([`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops)). Different instances of one sender type may complete during `start` or later. The definition does not provide a prestart result or a way for a coroutine to ask whether one exists.

The coroutine language asks a different question. After promise transformation and awaiter selection, [`[expr.await]`](https://eel.is/c++draft/expr.await) evaluates `await_ready()` before deciding whether the coroutine is considered suspended. A true result proceeds to `await_resume`; a false result enters the suspension path and evaluates `await_suspend`. The result is a property of the awaiter object, so two objects of the same type can return different values.

[P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) proposes completion behavior as a sender attribute. Its categories describe whether receiver completion occurs before `start` returns and whether it occurs inline. The proposal permits static type information, environment-dependent queries, and a dynamic result for `split` after its shared operation has completed. It contains no wording, and the working draft's generic sender awaiter does not query it.

Completion behavior and prestart readiness can correlate without being equivalent. A sender may guarantee inline completion because `start` performs work immediately, even though no result exists beforehand. Conversely, a shared or cached operation may already hold a result and still expose that result through `start` and receiver completion.

Synchronous completion, inline completion, per-instance readiness, and a coroutine fast path are four distinct properties. Only the third represents whether a particular result is already available before initiation.

## Awaitables and Senders Expose Different Consumption Surfaces

The two protocols expose different surfaces to a coroutine consumer. The protocol difference concerns specification structure and semantic obligations; entity counts do not establish runtime cost.

An awaitable reaches the language through one awaiter. The language evaluates `await_ready`, conditionally evaluates `await_suspend`, and then evaluates `await_resume` ([`[expr.await]`](https://eel.is/c++draft/expr.await)). [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) extends the suspend member of `_ContextAwaitable_` with `await_context const*`, delivering executor, stop-token, frame-allocator, and `chain_state` information while retaining the same readiness and extraction boundary.

A sender reaches the same language protocol after a second composition model has been translated. A compatible sender describes completion signatures in an environment, transforms through its domains, may acquire scheduler affinity (`affine`, per [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html) and [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf)), may apply an await-completion adaptor, connects to a receiver, stores a resulting operation state, starts it, accepts one completion channel, stores the result for the coroutine, and finally presents an awaiter to `[expr.await]` ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable), [`[exec.task]`](https://eel.is/c++draft/exec.task)). Each mechanism provides a sender property; the translation is additional only for a coroutine consumer.

| Concern | Awaitable Leaf | Sender-Valued Leaf Awaited by `execution::task` | Sender Capability Provided |
| --- | --- | --- | --- |
| Result alternatives | `await_resume` return or throw | Completion signatures and value, error, stopped channels | Generic composition over completion alternatives |
| Consumer context | Promise and `await_context` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) | Receiver environment, sender attributes, domains, task promise | Scheduler, allocator, cancellation, and domain customization |
| Operation creation | Awaiter construction | `connect(sender, receiver)` produces an operation state | Separate graph construction from activation |
| Activation | `await_suspend` when not ready | `start(operation_state)` from the bridge's `await_suspend` | Uniform lazy start |
| Presuspension decision | `await_ready()` on this awaiter object | Custom awaiter, or fixed `false` in the generic fallback | Native sender protocol specifies completion timing instead |
| Coroutine translation | None after awaiter selection | `await_transform`, optional `affine`, `as_awaitable`, transformation, adaptation, then awaiter selection | Interoperation with sender-valued expressions |

Table 2. The protocol surfaces used when a coroutine consumes an awaitable leaf or a sender-valued leaf. The right column records why the sender mechanism exists; the table measures wording requirements and semantic obligations rather than generated instructions.

A sender pipeline uses completion signatures, connection, and receiver channels directly. A coroutine body already supplies sequencing, lifetime, and conditional suspension, so sender-valued I/O must cross both protocol surfaces before the language can consume it.

Awaitables expose per-instance readiness directly, while the native sender path exposes completion after an operation has been connected and started.

## The Generic Bridge Has No Per-Instance Readiness Branch

The working draft provides five routes from an expression to an awaiter. The generic sender fallback is only the last sender-specific route, and its exact placement prevents the trace from being generalized to every conforming sender.

Inside `execution::task`, `await_transform` first handles scheduler affinity. If the task's `start_scheduler_type` is `inline_scheduler`, it passes the sender directly to `as_awaitable`; otherwise, it applies `affine` first ([`[exec.task]`](https://eel.is/c++draft/exec.task), [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)). Affinity is, therefore, a separate concern from readiness.

`as_awaitable(expr, promise)` then selects among five ordered results ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)):

1. The expression's own `as_awaitable` member
2. An `as_awaitable` member on the transformed and await-completion-adapted sender
3. The original expression when it is already an awaiter
4. The exposition-only `sender-awaitable` for a compatible single-value sender
5. The original expression otherwise

The first three routes can avoid the generic bridge. The second route applies `transform_sender` before consulting the forwarding `get_await_completion_adaptor` query, so a domain or attribute adaptor can supply a common coroutine representation for more than one concrete sender type.

The fourth route constructs the exposition-only `sender-awaitable`, with the following relevant shape:

```cpp
variant<monostate, result-type, exception_ptr> result{};
connect_result_t<Sndr, awaitable-receiver> state;

sender-awaitable(Sndr&& sndr, Promise& p);
static constexpr bool await_ready() noexcept { return false; }
void await_suspend(coroutine_handle<Promise>) noexcept { start(state); }
value-type await_resume();
```

This is working-draft exposition from [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) (unchanged in readiness and suspension semantics when [P4485R0](https://isocpp.org/files/papers/P4485R0.html) adds a `sender-awaitable` deduction guide). The constructor initializes `state` with `connect`, so connection precedes the language's readiness question. `await_ready()` then returns `false` for every object. `await_suspend()` starts the operation.

Completion reaches an `awaitable-receiver`. Value or error completion emplaces a result or exception in the stored variant, and then evaluates `continuation.resume()`; stopped completion resumes the handle selected by the promise's `unhandled_stopped` operation ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). `await_resume()` rethrows the stored exception or extracts the stored value. The variant is a subobject whose alternative is emplaced; its presence does not imply heap allocation.

[`[expr.await]`](https://eel.is/c++draft/expr.await) considers the coroutine suspended before evaluating `await_suspend`. An implementation may optimize generated code when observable behavior permits, but phase counting does not establish the resulting instruction or latency cost.

Standard-library sender types have additional implementation freedom. [`[exec.snd.expos]`](https://eel.is/c++draft/exec.snd.expos) paragraph 2 makes it unspecified whether a standard-library sender provides `sndr.as_awaitable(p)` and requires any such expression to meet `as_awaitable` semantics. A conforming implementation can, therefore, give `inline-sender` a member that selects the first branch. Portable code cannot require that member.

The generic fallback connects before readiness, reports false readiness, starts from `await_suspend`, and completes through its receiver. Those statements describe only branch 7.4.

## Three I/O Cases Locate the Boundary

Three I/O shapes separate a result known before suspension from completion discovered during initiation. The distinction prevents an eager fixture from standing in for every synchronous I/O operation.

### A result produced before the operation object returns

The smallest fixture performs an in-memory append before returning its awaitable or sender:

```cpp
auto write(std::string_view text)
{
    out_.append(text.data(), text.size());
    // Return an immediate awaitable or inline-completing sender.
}
```

This is hypothetical fixture code. It isolates consumption of an already-produced, value-less result. An immediate awaitable returns `true` from `await_ready`; an inline sender reports completion from `start`. If the sender reaches the generic fallback, the language still receives false readiness.

The fixture is intentionally narrow. The append occurs even when the returned operation object is discarded, so it does not represent the lazy execution convention of standard sender adaptors. Its result concerns protocol consumption after work has already happened.

### Completion discovered during initiation

Overlapped [`WSARecv`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsarecv) supplies a sender-native mixed-completion example. Microsoft specifies that return zero means the operation completed immediately, while `SOCKET_ERROR` with `WSA_IO_PENDING` means successful initiation followed by later completion. [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) contains one `recv_sender` type, and the `start` of the `recv_op` operation state that its `connect` returns handles both outcomes.

The sender protocol directly represents this operation. The operation state's `start` calls `WSARecv`; immediate success calls `set_value`, while the operation state for a pending result persists until completion-port processing. P2300R10's immediate branch assumes [`FILE_SKIP_COMPLETION_PORT_ON_SUCCESS`](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-setfilecompletionnotificationmodes), which suppresses the completion-port entry that an immediate operation would ordinarily produce. The operation result does not exist before initiation, so true prestart readiness is unavailable.

An awaiter handles the same distinction from `await_suspend`. It initiates `WSARecv`, stores an immediate result when return zero is observed, then returns `false` or transfers directly to the continuation. For a pending result, the coroutine remains suspended. Both implementations need stable state and a race-safe handshake when completion can occur concurrently with initiation.

Socket readiness does not convert this case into prestart completion. Microsoft warns in [`WSAEventSelect`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsaeventselect) that a readiness event can be followed by a receive returning `WSAEWOULDBLOCK`. Readiness predicts whether initiation might complete; it is not the result of a particular receive.

### A user-space result ready in one instance and pending in another

A buffered stream supplies the prestart case. One `read_some` object may find enough bytes in a user-space buffer, while another object of the same type must initiate an asynchronous receive. The cache-hit result can be copied and counted before suspension is considered.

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

This is illustrative code rather than wording or a production implementation, using a minimal C++20 awaiter to isolate `[expr.await]` mechanics (under [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) `_ContextAwaitable_`, `await_suspend` also takes `await_context const*` while `await_ready` and `await_resume` keep the same signatures). It assumes the stream controls access to its user-space buffer so the readiness decision remains valid through extraction.

Both projections support ready and pending instances. The awaiter exposes the decision to `[expr.await]`; its cache-hit object proceeds directly to `await_resume`. The sender exposes the decision through the timing of receiver completion after `start`. When that sender reaches the generic bridge, `await_ready` remains false for both objects.

The three cases differ in when the result becomes available. A result produced before construction is an eager fixture, immediate system-call completion is discovered during initiation, and a user-space buffered result supports a genuine per-instance prestart decision.

## Existing Alternatives Are Available but Nonuniversal

The generic fallback is not the only coroutine path available to a sender. Current wording and published proposals provide multiple ways to select a different awaiter or describe completion behavior.

### A member can return a ready awaiter

The highest-priority `as_awaitable` branch invokes the expression's own member ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). A `buffered_read_sender` can use that member to return the awaiter above. On a cache hit, no generic connection, receiver, operation state, or result variant is constructed for coroutine consumption.

The sender exposes both interfaces explicitly. Sender consumers use `connect` and `start`; coroutine consumers use the awaiter returned by `as_awaitable`. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 7.1 prototypes the converse dual-projection pattern (`awaitable_sender_base`), where one `_ContextAwaitable_` type also satisfies `std::execution::sender` while rejecting compound `(error_code, payload...)` results at compile time. In either direction, the two projections must agree on values, errors, stopped behavior, cancellation, environment, affinity, lifetime, and concurrency.

### Await-completion adaptation is preserved by ordinary unary composition

[P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html) identified that a raw member on a leaf is unavailable after a sender adaptor changes the expression's type. The working draft's response is `get_await_completion_adaptor`, a forwarding attribute query applied after domain transformation ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). Standard unary parent senders propagate forwarding attributes by default, so an await-completion adaptor can receive the transformed pipeline rather than only the original leaf.

A claim that every `then` necessarily discards await customization is no longer correct. Multichild parents have empty attributes by default, behavior-changing adaptors may need a different policy, and user-defined wrappers preserve forwarding attributes only when their `get_env` participates in the convention.

### Domains can transform the whole expression

`transform_sender` gives completion and start domains the complete sender expression and recursively transforms the result when its type changes ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). An I/O domain can, therefore, recognize a family of sender expressions and supply a common coroutine representation. This is broader than adding one member to each leaf type.

A transformation that recognizes `then`, `let_value`, or a multichild operation must preserve the expression's value, error, stopped, environment, cancellation, affinity, and lifetime semantics. The domain centralizes that work without removing it.

### Completion behavior can be static or dynamic

[P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) proposes a sender attribute describing inline, synchronous, asynchronous, or unknown completion. The proposal gives standard adaptors explicit combination rules and gives `split` a dynamic result after its shared operation has completed. It, therefore, demonstrates that an optional runtime attribute does not require a new member on every sender type.

Completion behavior alone does not produce a result. A consumer can use it to select state lifetime, synchronization, trampoline, or coroutine-transfer strategies. A true prestart fast path still needs an awaiter or another rule that initiates the sender and stores its completion before `[expr.await]` proceeds to `await_resume`.

### Already-awaitable senders need no bridge

The sender concepts recognize qualifying awaitables as senders, and `as_awaitable` returns an expression that is already an awaiter before selecting `sender-awaitable` ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)). One type can, therefore, participate in both sets of concepts without passing through the generic fallback.

Existing customization paths can avoid the generic bridge, preserve await adaptation through ordinary unary composition, or specialize a whole domain. No current working-draft rule makes branch 7.4 itself inspect per-instance readiness.

## Capability Preservation Under Composition and Erasure

An optional capability matters only where the surrounding abstraction preserves it. Sender attributes, domain transformation, and configurable erased interfaces provide preservation mechanisms, but each boundary has a different rule.

### Composition needs semantic combination

A standard parent with one child forwards attributes whose queries opt into forwarding ([`[exec.snd.expos]`](https://eel.is/c++draft/exec.snd.expos)). This rule preserves `get_await_completion_adaptor` across ordinary unary adaptors. A parent with multiple children has empty attributes by default because selecting one child's await policy would not describe the combined operation.

[P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) specifies that `then` preserves predecessor behavior, `when_all` combines every child conservatively, `let_value` considers every sender the function may return, and `split` can change its answer after shared completion. These are semantic rules, not mechanical forwarding.

User-defined adaptors follow the same preservation rule. A wrapper that follows the standard unary-parent attribute convention preserves forwarding queries. Adding an optional query does not give an existing wrapper with unrelated `get_env` behavior that preservation. Nonparticipating senders remain valid and use the fallback, so the compatibility effect is partial optimization coverage rather than source breakage.

### Erasure preserves a declared interface

A closed erased interface preserves the operations and queries it declares. [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/any_sender_of.hpp#L668) parameterizes `any_sender` with a list of erased sender queries; the default list is empty. An erased wrapper can include a completion-behavior query with a fixed signature. It does not automatically reproduce an arbitrary promise-dependent `as_awaitable` member from the hidden sender.

[P4223R2](https://isocpp.org/files/papers/P4223R2.html) adds two sender-erasure designs that clarify this boundary. First, `std::execution::function` (prototyped as [`exec::function`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/function.hpp#L329)) erases a sender factory with declared `queries` and `attrs`, defers frame allocation until `connect()` via `get_frame_allocator`, and deliberately leaves `task` for coroutine consumers while keeping `function` on the sender `connect`/`start` surface. Second, [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 15 constructs a sender-based `any_read_stream` that erases the caller into an `erased_receiver` and preallocates the concrete stream's operation state once at stream construction, eliminating per-read allocations. Even with zero per-read allocation, its `read_sender` exposes only `connect` and `start` and enters Branch 7.4 when awaited unless the vtable and returned sender also add a prestart readiness entry and custom `as_awaitable`.

A fixed I/O eraser can expose its own outer `as_awaitable` or awaiter table. [Capy](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c)'s [`any_read_stream`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/any_read_stream.hpp#L72) reserves concrete awaiter storage once at construction and forwards `await_ready` through its vtable, whereas Capy's benchmark [`sndr_any_read_sender`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/bench/beman/sndr_any_read_sender.hpp#L34) exposes both `connect` and `as_awaitable` (with `sndr_any_read_sender::as_awaitable` returning `false` from `await_ready` because it erases a generic sender without a prestart query). Erasure itself does not erase readiness when readiness is part of the declared interface.

The fixed stream and a general erased sender solve different storage problems. A fixed stream is defined for one operation family and one result shape, with a storage policy fixed at wrapper construction. A general erased sender accepts compatible sender expressions whose receiver-dependent operation states may have different sizes and alignments.

### Operation state and allocation are independent

An operation state can be constructed in caller storage, in a coroutine frame, in an inline erasure buffer, in preallocated storage, or in storage acquired for that operation. [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/any_sender_of.hpp#L424-L426) configures a 64-byte inline buffer for `any_sender`'s erased operation state and allocates only when the concrete model does not fit its small-buffer criteria, [P4223R2](https://isocpp.org/files/papers/P4223R2.html) allocates at `connect()` via `get_frame_allocator` (or an inline buffer) and preallocates `slot_` once in its Section 15 `any_read_stream`, and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) bridges awaitable sockets to sender callers through opaque `frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)) with zero heap allocations. Constructing an operation state, therefore, does not imply allocating it per call.

An interface containing only sender connection and selected attributes cannot provide an awaiter projection that it omits. Semantic alignment is required when an interface contains both projections.

Attribute forwarding preserves compatible queries through ordinary unary boundaries, while behavior-changing composition and closed erasure require explicit semantics.

## Implementations Optimize Inline Completion Without Adding Readiness

Two public implementations show that false readiness does not determine generated cost. Their source structures retain sender connection and receiver completion while changing state lifetime and coroutine transfer.

### `stdexec` selects a statically inline awaiter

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

The specialized path relies on completion behavior that establishes that the local operation state cannot outlive `await_suspend`. It then connects, starts, and returns the continuation. This removes the generic handshake without making readiness true, without skipping the operation state, and without bypassing receiver completion.

`stdexec`'s deployed completion behavior in [`__completion_behavior.hpp`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__completion_behavior.hpp) is compile-time and per completion channel. A missing query produces `__unknown`; `just`, `just_error`, and `just_stopped` publish inline behavior. This implementation is narrower than [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf)'s dynamic `split` result.

### `Beman.Execution` uses one guarded path

At [`Beman.Execution` commit `9f1278aa`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/sender_awaitable.hpp), `sender_awaitable` connects in its constructor, returns `false` from `await_ready()`, starts in `await_suspend`, and coordinates completion with an atomic Boolean (`enable_defence{true}`). Inline completion causes `await_suspend` to return the continuation (or `unhandled_stopped()`); pending completion returns `noop_coroutine()` and later resumes the continuation.

Beman's [`inline_scheduler`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/inline_scheduler.hpp) calls `set_value` directly from `start`, while its sender environment carries only `inline_attrs<set_value_t>` with no completion-behavior query at that revision. On December 8, 2026, searching the complete repository file tree at commit `9f1278aa` case-insensitively for `completion_behavior`, `completes_inline`, `any_sender`, `any_receiver`, and `function.hpp` matched no file paths, and inspecting [`execution.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/execution.hpp), [`as_awaitable.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/as_awaitable.hpp), and [`sender_awaitable.hpp`](https://github.com/bemanproject/execution/blob/9f1278aaf2b8136954db1d5c02075757698c0a75/include/beman/execution/detail/sender_awaitable.hpp) confirmed that inline senders use the same guarded `sender_awaitable`. This establishes token absence in the inspected tree and headers, not semantic absence under every possible name elsewhere in the codebase.

### Source structure is not a performance measurement

The source establishes where connection and start occur, which state is stored, which abstract-machine atomics are present, and which coroutine handle is returned. It does not establish instruction counts, latency, cache effects, devirtualization, or whether a particular erased operation allocates.

Both implementations also avoid the working draft's direct nested `.resume()` for completion discovered during `start`. They return a continuation handle from `await_suspend`, providing symmetric transfer at the coroutine boundary. The protocol operation is symmetric transfer; a compiler may implement it as a tail transfer.

`stdexec` demonstrates a lower-state path for statically inline completion without demonstrating per-instance prestart readiness in the generic fallback.

## Objections Define the Scope

The objections below separate sender execution from prestart readiness, identify repairs the finding permits, and exclude consumers that never enter the coroutine bridge. Each heading states an objection in the form it is commonly raised; the quotation marks indicate the general objection rather than quote a source, and where an objection is attributable to a paper the heading cites it.

### "Senders already support synchronous I/O"

The working draft permits completion during `start` ([`[exec.async.ops]`](https://eel.is/c++draft/exec.async.ops)), `inline_scheduler` completes that way, and [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)'s `recv_sender` covers immediate and pending `WSARecv` outcomes with one sender type whose operation state resolves the difference in `start`. Those mechanisms expose completion timing through a receiver. They do not give branch 7.4 of [`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable) a different answer to `await_ready`.

### "Immediate I/O completion is normally discovered only after initiation"

Immediate completion of overlapped [`WSARecv`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsarecv) becomes known only during initiation. An awaiter for that operation initiates from its own `await_suspend`, while a sender initiates from the `start` of the operation state that `connect` returns. The prestart advantage applies to higher-level user-space buffering and cached results, not to every operation that might complete immediately.

### "The generic bridge can be repaired without changing the sender concept"

`stdexec`'s specialized awaiter moves connection into `await_suspend`, avoids the generic atomic handshake, and returns a continuation handle ([`__as_awaitable.hpp`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__as_awaitable.hpp)). A working-draft change could adopt that structure without changing the base sender concept.

Such a repair addresses state lifetime, coordination, and transfer after false readiness. It does not add a query to the generic bridge for whether this sender object already contains a result. The distinction is semantic rather than a claim that the current bridge cannot improve.

### "P3206R0 can return runtime completion behavior"

[P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) gives `split` a dynamic answer after shared completion and proposes combination rules for standard adaptors. An optional query would leave existing senders valid and could provide incremental optimization wherever preserved.

[P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) describes when receiver completion occurs relative to `start`; it does not specify how a coroutine obtains a value when connection and receiver completion are skipped. The proposed query is also absent from the current generic bridge. A future bridge could initiate from `await_ready` or select another awaiter, but that design would add wording beyond the adopted path.

### "Forwarding queries and domains avoid per-sender customization"

The await-completion adaptor query forwards through ordinary unary standard adaptors, and a domain can transform a complete expression before awaiter selection ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable), [P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html)). These facilities refute a claim that every concrete sender needs its own member.

Behavior-changing adaptors still need semantics for the transformed expression, multichild parents need a combination policy, and closed erasure needs an interface entry. Centralizing the policy in a domain reduces duplication while retaining the translation boundary.

### "Every `co_await` operand becomes an awaiter"

Producing an awaiter is the required translation target, so the presence of an awaiter does not establish which native protocol an I/O API ought to expose. The relevant difference is whether the leaf already implements the language-facing readiness and extraction operations or reaches them after sender transformation, adaptation, connection, and receiver completion.

### "One operation can expose both sender and awaitable projections"

The member `as_awaitable` path ([`[exec.as.awaitable]`](https://eel.is/c++draft/exec.as.awaitable)), qualifying awaitables recognized as senders ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 7.1), and fixed dual-protocol erasure all support this design, while [P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 15 shows how a sender-based erased stream avoids per-read allocation without adding an awaiter path. A dual projection can serve sender pipelines and coroutine consumers from one underlying operation implementation.

The design has a larger contract than either projection alone. Values, errors, stopped behavior, cancellation, environment, affinity, lifetime, and concurrency must remain equivalent across both public paths.

### "Protocol steps do not establish runtime overhead"

The `stdexec` specialization retains false readiness, connection, an operation state, `start`, receiver completion, and extraction while removing a synchronization protocol from its source ([`__as_awaitable.hpp`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__as_awaitable.hpp)). Runtime claims require controlled measurements and generated-code inspection for the implementation and erasure boundary being discussed.

The normative evidence establishes wording requirements and observable control-flow rules; it does not establish runtime cost.

### "Pending operations need state in either model"

A pending [`WSARecv`](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsarecv) needs stable buffers, overlapped state, cancellation state, and a continuation. A sender places those objects in an operation state; an awaiter can place equivalent objects in the coroutine frame or another stable owner. Neither model has a state advantage once the operation remains pending.

### "Skipping every suspension can harm fairness"

A long chain of ready operations can delay other work. An executor or I/O context may impose an inline-completion budget or scheduling boundary. That policy is independent of whether the leaf protocol can observe readiness; a ready path makes the decision available to the execution policy.

### "Sender-native consumers never pay for sender-to-awaitable translation"

A sender pipeline, direct receiver, scope, or `sync_wait` consumer never enters `as_awaitable`. Conversely, an awaitable leaf crossing into a sender pipeline needs an awaitable-to-sender bridge ([P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf)), and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) builds on opaque `frame_cb` ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)) so sender consumers drive awaitable sockets with zero coroutine frames and zero heap allocations while retaining `connect` and `start` on the sender side.

Only coroutine-centric I/O leaves are covered. Sender-native work graphs are outside the comparison, and no leaf protocol is claimed to minimize every consumer's cost.

The objections narrow the comparison to coroutine-centric I/O with results available before initiation. Sender-native consumers and completion discovered only during initiation remain outside that boundary.

## Conclusion

Buffered I/O needs an object-specific decision before suspension. The awaiter interface exposes that decision through readiness, conditional initiation, and extraction. A sender-valued leaf first presents a graph-construction protocol, which `execution::task` translates before the language can consume it.

The sender model's graph, completion, ownership, environment, domain, and concurrency facilities remain available to sender-native consumers. At a coroutine leaf, the generic bridge reports false readiness for every instance.

The current wording provides concrete alternatives to the generic fallback. A member, forwarding await-completion adaptor, or domain transformation can supply another awaiter; [P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf) sketches static and dynamic completion behavior; a fixed erased interface can retain either facility when it declares it, while [P4223R2](https://isocpp.org/files/papers/P4223R2.html) eliminates per-read allocations on erased sender streams without adding prestart readiness. Those mechanisms correct claims that customization is always per-leaf, that optional attributes are ineffective, or that erasure necessarily loses readiness. Behavior-changing composition needs combination rules, closed erasure needs an interface entry, and dual projections need one semantic contract.

Implementations can improve the false-ready path without adding readiness. `stdexec` moves connection and start into `await_suspend` for statically inline senders, removes its generic handshake, and returns the continuation. `Beman.Execution` uses one guarded path. These structures demonstrate that named protocol steps do not determine runtime cost.

On the stated criteria, direct implementation of the language-facing awaiter makes awaitables the natural leaf protocol for coroutine-centric I/O. A sender-valued interface introduces a second composition model before reaching the same language boundary, while its generic translation omits the object-specific prestart decision. Sender pipelines can consume awaitable leaves through an explicit bridge when static graphs or sender-native concurrency are required. Designers of future networking libraries, task implementations, domains, and erased wrappers can use the boundary documented here to choose the primary protocol and its adapter.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). Capy and Corosio use awaitable-native I/O. The author advocates the awaitable-native model and has a professional interest in its adoption. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf), and [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf).

The comparison does not measure a complete networking framework, does not rank sender-native consumers, and presents no benchmark result. One limitation is that working-draft and implementation claims rest on [N5054](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5054.pdf), `cplusplus/draft` commit `b43bf1d2`, [P4485R0](https://isocpp.org/files/papers/P4485R0.html), official operating-system documentation, and public repository commits (`NVIDIA/stdexec` `307b83c5`, `Beman.Execution` `9f1278aa`, and `Capy` `f32b0d1b`) inspected on December 8, 2026 rather than shipping standard-library binaries.

The author used AI-assisted tooling to verify working-draft wording, repository commits, and citations, and to tighten prose.

This paper asks for nothing.

## Acknowledgments

The author thanks Eric Niebler, Micha&lstrok; Dominiak, Lewis Baker, Kirk Shoop, Lee Howes, Michael Garland, Georgy Evtushenko, Lucian Radu Teodorescu, and Bryce Adelstein Lelbach for specifying `std::execution` in [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) and publishing the Windows `WSARecv` example used to distinguish completion during initiation. The author thanks Dietmar K&uuml;hl and Maikel Nadolski for `std::execution::task` and scheduler affinity ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)), and Maikel Nadolski and Dalton M. Woodard for completion-timing classifications ([P3206R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3206r0.pdf), [P2257R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2257r0.html)); Fabio Fracassi for documenting the await-completion composition case ([P3570R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3570r2.html)); Ian Petersen for `std::execution::function` and the erased sender stream in [P4223R2](https://isocpp.org/files/papers/P4223R2.html); Gor Nishanov and Lewis Baker for symmetric transfer and lazy tasks ([P0913R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0913r1.html), [P1056R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p1056r1.html)); Jonathan M&uuml;ller for [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html); and Mungo Gill, Steve Gerbino, and Klemens Morgenstern for developing the companion coroutine and bridge analyses.
