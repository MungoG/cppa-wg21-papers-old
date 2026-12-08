---
title: "Open Issues in std::execution::task"
document: P4007R4
date: 2026-12-08
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Mungo Gill <mungo.gill@me.com>"
---

## Abstract

Shipping `std::execution::task` in C++26 makes five design rules permanent in ABI or user code, and two of them stop separate libraries from working together cleanly.

Committee fixes from Kona through B&uacute;zios resolved early task bugs in `std::execution::task`, leaving remaining defects to additive extensions. Five choices sit in public templates, protocol signatures, or retained library hooks that cannot change after publication without breaking C++26 code or binaries. While three of these rules - movable tasks, `void` completion callbacks, and retained `co_yield` error signatures - reflect explicit committee rationales with bounded effects, putting an open `Environment` parameter in the return type and requiring `std::allocator_arg` in coroutine signatures split return types across libraries and require manual allocator forwarding from callers.

## Revision History

### R4: December 2026

* Narrowed scope strictly to the five rules that become permanent in ABI or public APIs when C++26 ships, replacing the 33-issue inventory with short exclusions for resolved Kona/Croydon fixes and additive or out-of-scope items.
* Divided the five remaining issues into choices with an explicit committee rationale (movable `task`, `void` completion and `start()` signatures, and retained `co_yield` error compatibility) and cross-library issues (the open `Environment` parameter from [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) and call-site `std::allocator_arg` frame timing).
* Updated error-return and allocator coverage for Brno [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) and B&uacute;zios [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), [P4453R1](https://isocpp.org/files/papers/P4453R1.html), [P4223R2](https://isocpp.org/files/papers/P4223R2.html), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf), and removed the misplaced [LWG 4356](https://cplusplus.github.io/LWG/issue4356) citation.
* Corrected [NVIDIA/stdexec#2047](https://github.com/NVIDIA/stdexec/issues/2047) to separate an MSVC `cl 19.44` codegen bug from [LWG 4339](https://cplusplus.github.io/LWG/issue4339) and record how [PR #2059](https://github.com/NVIDIA/stdexec/pull/2059) restored symmetric transfer.
* Restructured the paper with canonical section headings (`1. Introduction`, `Conclusion`, `Disclosure`, and `Acknowledgments` in American English) with inline canonical links and corrected R0 self-citations to [P4007R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r0.pdf).

### R3: May 2026 (pre-Brno mailing)

* Formatting corrections in [P4007R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r3.pdf).

### R2: April 2026 (post-Croydon mailing)

* Updated [P4007R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r2.pdf) for Croydon LWG polls 28, 29, 33, and 35 through 38, crediting [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), and [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf).

### R1: March 2026 (prior to Croydon meeting)

* Rewrote [P4007R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r1.pdf) as an informational classification of open issues.

### R0: February 2026 (pre-Croydon mailing)

* Published original structural gap analysis as [P4007R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r0.pdf), "Senders and Coroutines".

## 1. Introduction

This analysis identifies the design rules in `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) that become permanent in Application Binary Interface (ABI) or public APIs when C++26 ships, assuming standard libraries freeze `task` ABI and signatures at publication. It checks `[exec.task]` in `source/exec.tex` at [`cplusplus/draft` commit `b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex) together with B&uacute;zios 2026-11 LWG Motion 1 ([P4453R1](https://isocpp.org/files/papers/P4453R1.html), tracked in [`cplusplus/draft#9400`](https://github.com/cplusplus/draft/issues/9400) and [`PR #9416`](https://github.com/cplusplus/draft/pull/9416)).

Committee actions at Kona (November 2025) and Croydon (March 2026) ([N5040](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5040.pdf)) resolved known promise-lifecycle and scheduling bugs in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) and [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), including lazy start, default template arguments, `noexcept` cancellation hooks, lazy stop-source creation, frame cleanup before completion, and unary `affine` (scheduler-restoring) scheduling ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf)). Five additions preserve C++26 caller signatures and can land additively: non-sender `await_transform`, `task::get_env()` attributes (versus child queries on `task::promise_type::get_env()`), `operator co_await()` ([LWG 4338](https://cplusplus.github.io/LWG/issue4338), [`cplusplus/papers#2502`](https://github.com/cplusplus/papers/issues/2502)), scheduler progress queries ([LWG 4635](https://cplusplus.github.io/LWG/issue4635)), and `task::valueless()` ([P3813R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3813r0.pdf)). Three items - `own-env` layout in `[task.state]` (since `promise_type` and `task::state` layouts freeze with C++26 binaries), core-language `return_slot()` (zero-copy `co_return`, [P4304R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4304r0.html)), and C++29 `co_return with_error` ([P4282R3](https://isocpp.org/files/papers/P4282R3.pdf)) - freeze with frame layouts or require opt-in C++29 extensions, falling outside the five rules below.

Five remaining issues lock into public template types, receiver protocol signatures, or C++26 call rules. Section 2 examines three choices backed by explicit committee rationales, and Section 3 examines two cross-library issues that break compatibility across independent libraries.

| Issue | Category | What Breaks If Changed | Primary Sources |
|---|---|---|---|
| Movable `task` | Committee rationale | Callers moving or storing `task` | [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), [`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405) |
| `void` completions and `start()` | Committee rationale | Sender, receiver, and operation-state ABI | [LWG 4143](https://cplusplus.github.io/LWG/issue4143), [LWG 4348](https://cplusplus.github.io/LWG/issue4348), [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) |
| Retained `co_yield with_error` | Committee rationale | C++26 `yield_value` callers | [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) |
| `Environment` template parameter | Cross-library issue | Return types and mangled ABI | [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) |
| Call-site `allocator_arg` timing | Cross-library issue | Public coroutine signatures | [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), [P4453R1](https://isocpp.org/files/papers/P4453R1.html), [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf), [P4223R2](https://isocpp.org/files/papers/P4223R2.html) |

*Table 1: Five permanent C++26 design rules in `std::execution::task`.*

## 2. Three Rules Rest on Explicit Committee Rationales

Three rules become permanent when C++26 ships for documented reasons: keeping tasks usable as senders, avoiding overhead on non-coroutine and Graphics Processing Unit (GPU) pipelines, and keeping C++26 error syntax compiling in C++29.

### 2.1 Move-Constructible `task` Handles Support Sender Composition

Because `task(task&&) noexcept` is move-constructible in `[task.class]`, callers can build a `task` holding reference captures, store it past temporary lifetimes, and run `co_await std::move(t)` later ([P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) Section 3.3). Restricting `task` to immovable prvalue-only awaiting, like Google's `Co<T>`, cannot happen once C++26 ships without breaking callers that move or store tasks.

Move-constructible `task` follows from `std::execution::sender`: `[exec.snd.concepts]` requires `std::move_constructible<remove_cvref_t<Sndr>>` on every sender. Making `task` immovable would disqualify it from `sender`, preventing callers from passing tasks to `sync_wait`, `when_all`, `starts_on`, or `counting_scope::spawn` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) Section 4.3, [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) Section 4). LEWG polled `1-2-6-5-4` against changing this rule in August 2025 ([`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405)). All nine task types in [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) Section 8 (including Boost.Capy's `capy::task<T>`) are move-constructible, `std::execution::task` omits move-assignment, and `[[clang::lifetimebound]]` warnings or a separate immovable task type remain compatible later.

### 2.2 Void Completions and `start()` Avoid Overhead Outside Coroutines

[LWG 4143](https://cplusplus.github.io/LWG/issue4143) requires `set_value`, `set_error`, `set_stopped`, and `start()` to return `void` instead of `std::coroutine_handle<>`. Changing those protocol return types across shipped senders, receivers, and operation states in C++29 would break ABI.

The committee kept `void` returns for architectural reasons: LEWG found no consensus on P3801R0 Section 3.1 (`4-3-5-5-1` in August 2025, [`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405)) and rejected national-body comment US 246-373 at Croydon in March 2026 ([N5040](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5040.pdf)), leaving [LWG 4348](https://cplusplus.github.io/LWG/issue4348), [`cplusplus/papers#2492`](https://github.com/cplusplus/papers/issues/2492), and [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) (handle-returning completions) for C++29. Returning `coroutine_handle<>` from completions and `start()` adds null-handle branches and silent-hang risk if handlers omit `.resume()`, adding overhead to terminal and GPU-targeted receivers (P2583R4 Sections 11.7 and 12.8). Asynchronous schedulers unwind the stack on queue transfer (P3552R3 Section 4.10), and `[exec.snd.expos]` lets standard senders define `.affine()` and `.as_awaitable(p)` so `task` and synchronous senders (`just`, `read_env`, `write_env`) transfer symmetrically.

Earlier reentrancy crashes in `stdexec::task` came from a compiler bug: In April 2026, `@mika-fischer` filed [NVIDIA/stdexec#2047](https://github.com/NVIDIA/stdexec/issues/2047) (*"Destroying the spawn state destroys the task operation, which destroys the currently executing task coroutine frame, including the sender awaiter whose `await_suspend()` has not returned yet."*), whose sender-free reproducer uncovered an MSVC `cl 19.44` bug (fixed in `cl 19.50`). After an MSVC `< 19.50` patch ([PR #2058](https://github.com/NVIDIA/stdexec/pull/2058)) disabled symmetric transfer and overflowed on `co_await ex::just()`, [PR #2059](https://github.com/NVIDIA/stdexec/pull/2059) restored direct transfer via thread-local trampolines and passed 10,000 `co_await ex::just()` iterations. After C++26 ships, stack growth from `void` completions affects synchronous pipelines and third-party senders lacking `.as_awaitable` (such as `task` chains in `then`), which resume on the C stack; Jonathan M&uuml;ller observed in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) Section 3.1: *"Having iterative code that is actually recursive is a potential security vulnerability."* Arbitrary inline senders without per-thread trampoline state (P3796R1 Section 3.2.3) require protocol changes (P2583R4) or guaranteed tail calls (P3801R0 Section 3.1).

### 2.3 C++26 Source Compatibility Retains `yield_value(with_error<E>)`

Because [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) was designed under `[dcl.fct.def.coroutine]`'s ban against declaring both `return_void` and `return_value` on one promise type, C++26 `[task.promise]` omits `return_value(with_error<E>)`. Although Brno (June 2026) CWG Poll 10 later lifted that core ban as a Defect Report via [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) ([N5055](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5055.html), [`cplusplus/papers#2601`](https://github.com/cplusplus/papers/issues/2601)) after Draft International Standard (DIS) [N5050](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5050.pdf) froze on June 1, 2026, C++26 callers still return non-exception errors via `co_yield with_error(e)` (disallowed inside `catch` handlers under `[expr.await]` and `[expr.yield]`, per [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) Section 4) and cancel via `co_await just_stopped()`.

At B&uacute;zios in November 2026, SG1 forwarded Robert Leahy's [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) (`4-3-1-0-0`, [`cplusplus/papers#2828`](https://github.com/cplusplus/papers/issues/2828), prototyped in [`NVIDIA/stdexec#2154`](https://github.com/NVIDIA/stdexec/pull/2154)) to LEWG for C++29, adding `return_value(with_error<E>)`, `return_value(with_stopped)`, and `yield_value(with_stopped)`. Standard libraries must still retain `yield_value(with_error<E>)` indefinitely for C++26 source compatibility, P4282R3 disables `return_value(with_error<E>)` when `with_error<E>` is convertible to `T`, and `Environment::error_types` remains required for non-`exception_ptr` errors.

## 3. Two Signature Rules Break Cross-Library Compatibility

Two design choices in `std::execution::task` build incompatible types or extra arguments directly into public signatures, so library authors cannot remove them without breaking existing code.

### 3.1 Open `Environment` Parameters Fragment Public Return Types

`std::execution::task<T, Environment = env<>>` puts an open `queryable` (arbitrary tag-query) policy type directly in the public template signature. That design lets callers configure policies statically at compile time: Libraries can plug in `inline_scheduler` for `start_scheduler_type`, custom allocators, no-op stop sources, or typed `error_types` under `-fno-exceptions` (P3552R3 Sections 4.1, 4.5-4.9; [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)). Inside coroutine bodies, callers can also `co_await` a `task<U, EnvB>` from inside `task<T, EnvA>` because `task` models `sender` and `[exec.as.awaitable]` forwards `task<T, EnvA>::promise_type::get_env()` queries into `[task.state]` whenever `EnvB`'s policy types construct from `EnvA`'s queries or default-construct.

Across public boundaries, putting `Environment` in the template signature locks mismatched return types into headers, ABI symbols, virtual functions, and containers ([P4089R2](https://isocpp.org/files/papers/P4089R2.pdf)). Two libraries using distinct environments expose distinct `task` types (`LibraryA::task<int>` versus `LibraryB::task<int>`), preventing in-place conversion between their `coroutine_handle<promise_type>` specializations. Crossing compiled headers requires restricting APIs to default `task<T>`, writing wrapper coroutines, or erasing through `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html), under SG1 review for C++29). Dropping `Environment` after C++26 breaks every specializing header and ABI.

### 3.2 Call-Site `std::allocator_arg` Splits Allocation From `connect()`

In C++20 coroutines, `promise_type::operator new` runs when the coroutine function is called, before `task` is constructed and before `connect()` provides a receiver environment. Taking `std::allocator_arg, alloc` at the call site works in C++20 today, matches `std::generator`, runs on freestanding targets without Thread-Local Storage (TLS), lets compilers apply Heap Allocation eLision Optimization (HALO, call-frame elision) at call sites, and supports virtual signatures when callers fix the allocator type to `std::pmr::polymorphic_allocator<std::byte>`.

Combining [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) and B&uacute;zios's [P4453R1](https://isocpp.org/files/papers/P4453R1.html) splits allocator handling across three paths in C++26:

1. **Coroutine frame:** Leading `std::allocator_arg, alloc` in the parameter list supplies `operator new` and is discarded once the frame is allocated.
2. **Child sender environments:** `get_allocator(get_env(rcvr))` is queried lazily through `task::promise_type::get_env()` for awaited child senders.
3. **Start scheduler:** `get_scheduler_allocator(get_env(rcvr))`, falling back to `get_allocator`, initializes `start_scheduler_type` in `[task.state]`, while `parallel_scheduler` backends receive `std::span<std::byte>` storage of unspecified size and allocate overflow internally through the backend (P4453R1 Section 3.3).

Because `operator new` discards the frame allocator, propagating a custom allocator down a coroutine chain requires placing `std::allocator_arg, alloc` first (or after an explicit `this` parameter, matching [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html) Poll 5) on every signature and call ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)). Using `auto alloc` turns each coroutine into a template blocking separate compilation and `virtual` dispatch unless erased through `std::pmr::polymorphic_allocator`, while omitting `std::allocator_arg` from a signature silently falls back to `allocator_type()` when default-constructible. Forwarding overloads (P3980R1 Section 3) still double public overload sets along custom-allocator chains.

At B&uacute;zios, SG1 gave unanimous `5-4-0-0-0` direction consent ([`cplusplus/papers#2785`](https://github.com/cplusplus/papers/issues/2785)) to Ian Petersen's [P4223R2](https://isocpp.org/files/papers/P4223R2.html), introducing `std::execution::function` and `get_frame_allocator` to allocate activation frames at `connect()` time without `allocator_arg_t` parameters. Shipping C++26 locks call-site `allocator_arg` forwarding into `task` signatures while SG1 pursues `connect()`-time allocation for erased wrappers. Per-thread propagation ([P4506R0](https://isocpp.org/files/papers/P4506R0.pdf)) still reads the allocator at call time, adds Windows Fiber-Local Storage (`FlsAlloc`) satellite dynamic-link library (DLL) constraints, and cannot serve default `task<T>` unless `[task.promise]` drops its `allocator_type()` fallback; deferring allocation to `connect()` ([D4471R0](https://isocpp.org/files/papers/D4471R0.html), [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)) requires storing parameters in a return type like `std::execution::function` rather than single-pointer `task`.

## Conclusion

When C++26 ships, five design rules in `std::execution::task` become permanent in ABI or public APIs. Three of them - movable `task`, `void` completion and `start()` signatures, and retaining `yield_value(with_error<E>)` - reflect deliberate committee decisions with bounded or C++29-addressable effects. The other two break cross-library composition: Placing an open `Environment` parameter in `task<T, Environment>` splits return types across libraries, and call-site `std::allocator_arg` requires manual forwarding down coroutine chains while SG1 explores `connect()`-time allocation in P4223R2. Separating settled choices from these two cross-library issues lets LEWG, LWG, and C++29 authors (P4089R2, P4223R2, P4282R3, P2583R4, and P4506R0) build compatibility bridges without breaking C++26 callers or shipped frame layouts.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). The C++ Alliance employs Mungo Gill.

The authors believe coroutine-native I/O is a practical foundation for networking in C++ and have a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices fit best.

One limitation of this analysis is that shipping C++26 standard libraries (`libstdc++`, `libc++`, and MSVC STL) have not yet frozen `<execution>` ABIs, so permanence is evaluated from working-draft wording and `NVIDIA/stdexec`.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf), [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf), [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf), and [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf).

Methodology: Working-draft wording, issue statuses, and public repository records were inspected and verified on December 8, 2026.

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The authors thank Dietmar K&uuml;hl and Maikel Nadolski for specifying `task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)), Dietmar K&uuml;hl for issues, affinity, and allocators ([P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)), and Dietmar K&uuml;hl and Lucian Radu Teodorescu for `get_scheduler_allocator` ([P4453R1](https://isocpp.org/files/papers/P4453R1.html)). They thank Robert Leahy for error returns and `affine` naming ([P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf), [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf)); Eric Niebler for bulk `task_scheduler` ([P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html)); and Ian Petersen for `execution::function` and asynchronous functions ([P4223R2](https://isocpp.org/files/papers/P4223R2.html), [D4471R0](https://isocpp.org/files/papers/D4471R0.html)). They also thank Jonathan M&uuml;ller for task critique ([P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html)), Michael Florian Hava for `valueless()` ([P3813R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3813r0.pdf)), Yuxuan Chen for zero-copy `co_return` ([P4304R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4304r0.html)), Lewis Baker, Jan Schultke, Dawn Perchik, and Thomas K&ouml;ppe for Kona 2025 and Croydon 2026 LWG wording, and Andrzej Krzemie&nacute;ski for R1 scope feedback.
