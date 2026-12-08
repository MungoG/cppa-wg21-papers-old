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

Committee fixes from Kona through B&uacute;zios resolved most early bugs in `std::execution::task` and left promise internals easy to update later. Five remaining choices sit in public templates, protocol signatures, or C++26 syntax rules that cannot change after publication without breaking existing code or compiled binaries. Three of these choices - movable tasks, void-returning completion callbacks, and keeping `co_yield` for errors - rest on explicit committee rationales with limited side effects. The other two - putting an open `Environment` parameter in the return type and requiring `std::allocator_arg` in coroutine parameter lists - split return types across libraries and force manual allocator forwarding onto callers.

## Revision History

### R4: December 2026

* Narrowed scope strictly to the five rules that become permanent in ABI or public APIs when C++26 ships, replacing the 33-issue inventory with short exclusions for resolved Kona/Croydon fixes and promise internals that remain fixable later.
* Divided the five remaining issues into choices with an explicit committee rationale (movable `task`, `void` completion and `start()` signatures, and legacy `co_yield` error retention) and severe issues across library boundaries (the open `Environment` parameter from [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) and call-site `std::allocator_arg` frame timing).
* Updated error-return and allocator coverage for Brno [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) and B&uacute;zios [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), [P4453R1](https://isocpp.org/files/papers/P4453R1.html), [P4223R2](https://isocpp.org/files/papers/P4223R2.html), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf), and removed the misplaced [LWG 4356](https://cplusplus.github.io/LWG/issue4356) citation.
* Corrected [NVIDIA/stdexec#2047](https://github.com/NVIDIA/stdexec/issues/2047) to separate an MSVC `cl 19.44` codegen bug from [LWG 4339](https://cplusplus.github.io/LWG/issue4339) and record how [PR #2059](https://github.com/NVIDIA/stdexec/pull/2059) restored symmetric transfer.
* Restructured the paper to follow `source/AGENTS.md` (`1. Introduction`, `Conclusion`, `Disclosure`, and `Acknowledgments` in American English) with inline canonical links and corrected R0 self-citations to [P4007R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r0.pdf).

### R3: May 2026 (pre-Brno mailing)

* Formatting corrections in [P4007R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r3.pdf).

### R2: April 2026 (post-Croydon mailing)

* Updated [P4007R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r2.pdf) for Croydon LWG polls 28, 29, 33, and 35 through 38, crediting [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), and [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf).

### R1: March 2026 (prior to Croydon meeting)

* Rewrote [P4007R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r1.pdf) as an informational classification of open issues.

### R0: February 2026 (pre-Croydon mailing)

* Published original structural gap analysis as [P4007R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r0.pdf), "Senders and Coroutines".

## 1. Introduction

This analysis identifies the design rules in `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) that become permanent in Application Binary Interface (ABI) or public APIs when C++26 ships. It checks the C++ working draft at [`cplusplus/draft` commit `b43bf1d2`](https://github.com/cplusplus/draft/blob/b43bf1d20967edad7773e2cb6b5f0a47a4624f09/source/exec.tex) together with B&uacute;zios 2026-11 LWG Motion 1 ([P4453R1](https://isocpp.org/files/papers/P4453R1.html), tracked in [`cplusplus/draft#9400`](https://github.com/cplusplus/draft/issues/9400) and [`PR #9416`](https://github.com/cplusplus/draft/pull/9416)).

Committee actions at Kona and Croydon ([N5040](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5040.pdf)) resolved most early bugs catalogued in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) and [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), including lazy start, default template arguments, `noexcept` cancellation hooks, lazy stop-source creation, coroutine-state cleanup before completion, and unary `affine` scheduling. Remaining promise and adaptor items - `own-env` storage in `[task.state]`, non-sender awaitables in `[task.promise]`, sender-attribute `get_completion_scheduler` on `task` (versus child-receiver queries on `task::promise_type::get_env()`), sender-unaware `operator co_await()` ([LWG 4338](https://cplusplus.github.io/LWG/issue4338), [`cplusplus/papers#2502`](https://github.com/cplusplus/papers/issues/2502)), scheduler progress queries (new issue [LWG 4635](https://cplusplus.github.io/LWG/issue4635)), `task::valueless()` ([P3813R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3813r0.pdf)), `return_slot()` ([P4304R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4304r0.html)), and C++29 `co_return with_error` ([P4282R3](https://isocpp.org/files/papers/P4282R3.pdf)) - can change inside `task::promise_type` or sender adaptors without breaking C++26 callers or binaries, so they are omitted below.

Five remaining issues sit outside `promise_type` internals in public template types, receiver protocol signatures, or C++26 call rules. Section 2 examines three choices backed by explicit committee rationales, and Section 3 examines two severe issues that break compatibility across libraries.

| Issue | Category | What Breaks If Changed | Primary Sources |
|---|---|---|---|
| Movable `task` | Committee rationale | Callers moving or storing `task` | [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), [`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405) |
| `void` completions and `start()` | Committee rationale | Sender, receiver, and opstate ABI | [LWG 4143](https://cplusplus.github.io/LWG/issue4143), [LWG 4348](https://cplusplus.github.io/LWG/issue4348), [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) |
| Legacy `co_yield with_error` | Committee rationale | C++26 `yield_value` callers | [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) |
| `Environment` template parameter | Severe issue | Return types and mangled ABI | [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) |
| Call-site `allocator_arg` timing | Severe issue | Public coroutine signatures | [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), [P4453R1](https://isocpp.org/files/papers/P4453R1.html), [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf), [P4223R2](https://isocpp.org/files/papers/P4223R2.html) |

## 2. Remaining Issues With an Explicit Committee Rationale

Three rules become permanent when C++26 ships for clear, documented reasons: keeping tasks usable as senders, avoiding overhead on non-coroutine and Graphics Processing Unit (GPU) pipelines, and preserving a source-compatible transition to C++29.

### 2.1 Movable `task` Handles

Because `task(task&&) noexcept` is move-constructible in `[task.class]`, callers can build a `task` holding reference captures, store it past temporary lifetimes, and run `co_await std::move(t)` later ([P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) Section 3.3). Restricting `task` to immovable prvalue-only awaiting, like Google's `Co<T>`, cannot happen after C++26 ships without breaking every caller that moves or stores a `task`.

That design follows from `std::execution::sender`: `[exec.snd.concepts]` requires `std::move_constructible<remove_cvref_t<Sndr>>` on every sender. Making `task` immovable would disqualify it from `sender`, preventing callers from passing tasks to `sync_wait`, `when_all`, `starts_on`, or `counting_scope::spawn` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) Section 4.3, [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) Section 4). In August 2025, LEWG polled `1-2-6-5-4` against changing this rule ([`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405)). Seven of nine C++ task libraries surveyed in [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) Section 8 (and Boost.Capy's `capy::task<T>`) are movable, `std::execution::task` already deletes move-assignment (`operator=(task&&)`), and compiler lifetime warnings (`[[clang::lifetimebound]]`) or a separate immovable task type remain compatible after C++26.

### 2.2 Void-Returning Sender Completions and Arbitrary-Sender Symmetric Transfer

[LWG 4143](https://cplusplus.github.io/LWG/issue4143) requires `set_value`, `set_error`, `set_stopped`, and `start()` to return `void` instead of `std::coroutine_handle<>`. Changing those protocol return types across shipped senders, receivers, and operation states in C++29 would break ABI.

The committee kept `void` returns for clear architectural reasons: LEWG found no consensus on `P3801R0` Section 3.1 (`4-3-5-5-1` in August 2025, [`cplusplus/papers#2405`](https://github.com/cplusplus/papers/issues/2405)) and rejected US 246-373 at Croydon ([N5040](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5040.pdf)), leaving [LWG 4348](https://cplusplus.github.io/LWG/issue4348), [`cplusplus/papers#2492`](https://github.com/cplusplus/papers/issues/2492), and [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) for C++29. Returning `coroutine_handle<>` from every completion and `start()` call adds return registers, null-handle branches, and silent-hang risk when async code forgets to resume a returned handle, taxing non-coroutine sender graphs and GPU kernels that lack `<coroutine>` (`P2583R4` Sections 11.7 and 12.8). When work queues onto another agent, asynchronous schedulers unwind the stack (`P3552R3` Section 4.10), and `[exec.snd.expos]` lets standard-library senders define `.affine()` and `.as_awaitable(p)` so `task`-to-`task` and standard leaf senders (`just`, `read_env`, `write_env`) transfer symmetrically without changing `void` completions.

Earlier reentrancy crashes in `stdexec::task` also came from a compiler bug. In April 2026, `@mika-fischer` filed [NVIDIA/stdexec#2047](https://github.com/NVIDIA/stdexec/issues/2047) against `stdexec::task`: *"Destroying the spawn state destroys the task operation, which destroys the currently executing task coroutine frame, including the sender awaiter whose `await_suspend()` has not returned yet."* The minimal reproducer used no senders, uncovering an MSVC `cl 19.44` codegen bug (fixed in `cl 19.50`) when a suspended coroutine destroys its own frame inside `await_suspend`. After an intermediate patch ([PR #2058](https://github.com/NVIDIA/stdexec/pull/2058)) disabled symmetric transfer and hit stack overflow on `co_await just()` loops, [PR #2059](https://github.com/NVIDIA/stdexec/pull/2059) restored direct symmetric transfer through thread-local trampolines and passed a 10,000-iteration `co_await ex::just()` test with constant stack depth. After C++26 ships, stack growth from `void` completions affects only arbitrary third-party synchronous senders lacking custom `.as_awaitable` opt-ins, because they resume callers on the C stack; Jonathan M&uuml;ller observed of recursive loops in [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) Section 3.1: *"Having iterative code that is actually recursive is a potential security vulnerability."* Supporting arbitrary inline senders in C++29 requires either protocol changes (`P2583R4`) or compiler guaranteed tail calls (`P3801R0` Section 3.1).

### 2.3 Legacy `co_yield with_error(e)` Source Retention

Because [N5050](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5050.pdf) froze on June 1, 2026 before Brno CWG Poll 10 accepted [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) as a Defect Report ([N5055](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5055.html), [`cplusplus/papers#2601`](https://github.com/cplusplus/papers/issues/2601)), the C++26 DIS text keeps the `[dcl.fct.def.coroutine]` ban against declaring both `return_void` and `return_value` on one promise type. C++26 callers must therefore return non-exception errors via `co_yield with_error(e)` (disallowed inside `catch` handlers under `[expr.await]` and `[expr.yield]`, per [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) Section 4) and cancel via `co_await just_stopped()`.

At B&uacute;zios in November 2026, SG1 unanimously forwarded Robert Leahy's [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) (`4-3-1-0-0`, [`cplusplus/papers#2828`](https://github.com/cplusplus/papers/issues/2828), prototyped at R1 in [`NVIDIA/stdexec#2154`](https://github.com/NVIDIA/stdexec/pull/2154)) to LEWG for C++29, adding `return_value(with_error<E>)`, `return_value(with_stopped)`, and `yield_value(with_stopped)`. C++26 leaves a narrow compatibility requirement: Standard libraries must retain `yield_value(with_error<E>)` indefinitely so C++26 code keeps compiling, `P4282R3` disables `return_value(with_error<E>)` whenever `T` is constructible from `with_error<E>` (keeping `co_yield` necessary in that case), and `Environment::error_types` remains required for non-`exception_ptr` errors.

## 3. Severe Permanent Issues

Two design choices in `std::execution::task` build incompatible types or extra arguments directly into public function signatures, so library authors cannot remove them after C++26 ships without breaking callers.

### 3.1 Open `Environment` Template Parameter Fragmentation

`std::execution::task<T, Environment = env<>>` puts an open `queryable` policy type directly in the public template signature. That design lets callers configure policies statically at compile time: Libraries can plug in `inline_scheduler` for `start_scheduler_type`, custom allocators, no-op stop sources, or typed `error_types` under `-fno-exceptions` (`P3552R3` Section 4.1). Inside coroutine bodies, callers can also `co_await` a `task<U, EnvB>` from inside `task<T, EnvA>` because `task` models `sender` and `[task.state]` forwards queries from `task<T, EnvA>::promise_type::get_env()` whenever `EnvB`'s allocator, scheduler, and environment types match or default.

Across public library boundaries, however, putting `Environment` in the template signature locks mismatched return types into headers, compiled ABI symbols, virtual functions, and containers ([P4089R2](https://isocpp.org/files/papers/P4089R2.pdf)). Two libraries that define distinct environment policies expose distinct `task` types (`LibraryA::task<int>` versus `LibraryB::task<int>`), so callers cannot convert one type to the other. Crossing compiled headers requires restricting public APIs to default `task<T>`, writing wrapper coroutines, or erasing the return type through a wrapper such as `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html), still in SG1 `needs-revision` for C++29). Once C++26 ships a two-parameter `task` template, dropping or hiding `Environment` later breaks every library header and binary interface that specializes it.

### 3.2 Call-Site `std::allocator_arg` Timing and Manual Propagation

In C++20 coroutines, `promise_type::operator new` runs when the coroutine function is called, before `task` is constructed and before `connect()` provides a receiver environment. Taking `std::allocator_arg, alloc` at the call site works in C++20 today, matches `std::generator`, runs on freestanding targets without Thread-Local Storage (TLS), lets compilers apply Heap Allocation eLision Optimization (HALO) at call sites, and supports virtual signatures when callers fix the allocator type to `std::pmr::polymorphic_allocator<std::byte>`.

Combining [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) and B&uacute;zios's [P4453R1](https://isocpp.org/files/papers/P4453R1.html) splits allocator handling across three paths in C++26:

1. **Coroutine frame:** Leading `std::allocator_arg, alloc` in the parameter list supplies `operator new` and is discarded once the frame is allocated.
2. **Child sender environments:** `get_allocator(get_env(rcvr))` is queried lazily through `task::promise_type::get_env()` for awaited child senders.
3. **Start scheduler:** `get_scheduler_allocator(get_env(rcvr))`, falling back to `get_allocator`, initializes `start_scheduler_type` in `[task.state]`, while `parallel_scheduler` backends receive `std::span<std::byte>` storage of unspecified size and allocate overflow internally through the backend (`P4453R1` Section 3.3).

Because the frame allocator passed via `std::allocator_arg` is discarded after `operator new`, passing a custom allocator through a multi-layer coroutine chain requires placing `std::allocator_arg, alloc` first (or directly after implicit `this`, per [P4028R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4028r0.html) Poll 5) on every coroutine signature and repeating it at every call expression ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)). Using a generic `auto alloc` parameter turns each coroutine into a template that blocks separate compilation and `virtual` dispatch unless erased through `std::pmr::polymorphic_allocator`, while forgetting `std::allocator_arg` at any call expression falls back silently to `allocator_type()`.

At B&uacute;zios, SG1 gave unanimous `5-4-0-0-0` direction consent (`"including: doing nothing special about domain transformations"`, [`cplusplus/papers#2785`](https://github.com/cplusplus/papers/issues/2785)) to Ian Petersen's [P4223R2](https://isocpp.org/files/papers/P4223R2.html), which introduces `std::execution::function` and `get_frame_allocator` to allocate activation frames at `connect()` time without `allocator_arg_t` signature pollution. Shipping C++26 therefore locks call-site `allocator_arg` forwarding into `task` signatures even as `std::execution` moves toward `connect()`-time frame allocation for type-erased wrappers. Per-thread propagation ([P4506R0](https://isocpp.org/files/papers/P4506R0.pdf)) still reads the allocator at call time and adds Windows Fiber-Local Storage (`FlsAlloc`) satellite-DLL constraints, whereas adding `connect()`-time frame injection to `task` itself after C++26 requires either a core-language change ([D4471R0](https://isocpp.org/files/papers/D4471R0.html), [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)) or breaking C++26 `task` signatures.

## Conclusion

When C++26 ships, five design rules in `std::execution::task` become permanent in ABI or public APIs. Three of them - movable `task` handles, `void` sender completion and `start()` signatures, and retaining `yield_value(with_error<E>)` - reflect deliberate committee decisions whose side effects are limited or addressable with additive C++29 features. The other two cause lasting problems across libraries: placing an open `Environment` parameter in `task<T, Environment>` breaks return-type compatibility between independent libraries, and requiring `std::allocator_arg` at call sites forces manual allocator forwarding down coroutine chains even as `std::execution` adopts `connect()`-time frame allocation. Separating settled choices from these two severe issues lets LEWG, LWG, and C++29 authors (`P4089R2`, `P4223R2`, `P4282R3`, `P2583R4`, and `P4506R0`) target compatibility bridges without reopening promise internals.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). The C++ Alliance employs Mungo Gill.

The authors believe coroutine-native I/O is a practical foundation for networking in C++ and have a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this analysis is that private national body ballot files and member-only straw-poll uploads are excluded; only public `open-std.org`, `isocpp.org`, `cplusplus.github.io`, and GitHub records are cited.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf), [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf), [P4007R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4007r0.pdf), [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf), and [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf).

Methodology: Working-draft wording, issue statuses, and public repository records were inspected and verified on December 8, 2026.

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The authors thank Dietmar K&uuml;hl and Maikel Nadolski for authoring [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) and Dietmar K&uuml;hl and Lucian Radu Teodorescu for [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), and [P4453R1](https://isocpp.org/files/papers/P4453R1.html). The authors thank Robert Leahy for [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf), [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf), and [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf); Eric Niebler for [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html) and [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html); Ian Petersen for [P4223R2](https://isocpp.org/files/papers/P4223R2.html); Jonathan M&uuml;ller for [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html); Michael Florian Hava for [P3813R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3813r0.pdf); Yuxuan Chen for [P4304R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4304r0.html); Tim Song, Ruslan Arutyunyan, and Arthur O'Dwyer for [P4159R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4159r0.html) and [P4154R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4154r0.html); Lewis Baker, Jan Schultke, Dawn Perchik, and Thomas K&ouml;ppe for Kona and Croydon LWG issue analysis and wording integration; and Andrzej Krzemie&nacute;ski for R1 scope feedback.
