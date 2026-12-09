---
title: "Summary of Alliance Papers in the December 2026 Mailing"
document: P4199R1
date: 2026-12-08
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Sixteen papers put C++ async and allocator designs to the test in real compilers and real codebases, shipping faster coroutines, zero-allocation socket bridges, and clear lessons from the October C++26 ISO ballot.

This paper summarizes 16 papers published in the December 2026 mailing. It is a reading guide: an executive summary that identifies the logical series within the collection, describes what each series delivers, and provides individual summaries of every paper. It asks for nothing.

## Revision History

### R1: December 2026

- Rebuilt as a reading guide to the 16 papers in the December 2026 mailing.
- Rewrote summaries into short, plain-English paragraphs with inline `isocpp.org` links, moved `## Disclosure` after `## Conclusion`, and removed the separate `## References` list.

### R0: August 2026

- Initial reading guide covering the August 2026 mailing.

## 1. Executive Summary

### Why C++26 Async Tasks Split Libraries and Slow Ecosystem Growth

Four papers - [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf), [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf), and [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf) - explain why two C++26 design choices in `std::execution::task` lock incompatible types into library APIs before a line of user code ships. Across nine surveyed C++ task libraries and fourteen peer languages, almost everyone keeps async functions simple with a single task parameter or plain sequential syntax.

C++26 does the opposite by putting an open environment parameter on the task return type and discarding custom frame allocators before connection begins. Two separate libraries using different environments end up with incompatible return types, while callers face allocator arguments across every function signature or extra wrapper instructions on every call.

Adding November 2026 ecosystem data shows why this boundary matters far beyond committee prose. While C++ developers still compile more than half of third-party dependencies in-house and miss all 23 official AI SDK rosters, Rust paired simple package tooling with one shared future contract to multiply library growth nearly sevenfold without putting HTTP or sockets into its standard library.

### A Working Coroutine Stack That Compiles and Outpaces Allocators Today

Four papers - [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf) - ship a complete, single-parameter C++20 coroutine runtime in Boost.Capy and Boost.Corosio across Linux, Windows, and macOS. Developers get a clean `co_await` interface backed by Compiler Explorer examples, an 8-byte task handle, and a recycling frame allocator that beats both standard allocation and `mimalloc` in MSVC benchmarks.

Beneath the task layer, these papers solve the hard systems problems that usually block adoption. An opaque continuation handle lets non-coroutine code drive awaitables safely across ARM64 pointer authentication and x86 calling conventions without allocating extra trampoline frames, while three standard memory helpers customize coroutine frame allocation across shared libraries and Windows DLLs without polluting function signatures.

### Plugging Senders, Live Sockets, and Legacy C++17 Code Into One Queue

Four papers - [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), [P4255R0](https://isocpp.org/files/papers/P4255R0.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) - prove in working code that teams do not have to throw away `std::execution` or rewrite C++17 codebases to adopt coroutine I/O. One CC0 beginner guide maps all 31 C++26 sender algorithms to plain C++ equivalents and compiles every example against `NVIDIA/stdexec`.

Real socket demos over Boost.Corosio and `NVIDIA/stdexec` show how one bridge header runs sender pipelines over OS sockets with zero heap allocations, while still proving that single-parameter coroutines beat erased senders in throughput and code size across Clang, GCC, and MSVC. Another four demos link directly against Bloomberg BDE libraries, letting untouched C++17 thread pools, callbacks, and memory arenas drive modern C++20 coroutines one component at a time.

### What the C++26 ISO Ballot Teaches About Standards Governance

Four papers - [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf), [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf), [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf), and [P4509R0](https://isocpp.org/files/papers/P4509R0.pdf) - examine why C++26 cleared the March plenary 114 to 12 and then failed its October 2026 ISO ballot. One paper shows how 100% unanimity customs on national mirror panels turn an 11-to-1 majority into an abstention, magnifying large corporate delegations in WG21 rooms.

A companion defense of ISO compares multi-year features such as static reflection and linear algebra against late or unstaged additions, offering four practical reforms inside ISO rules instead of leaving ISO. Two companion studies inspect millions of lines of public Bloomberg code and twenty years of ballot records to trace how C++98 arena-pointer and prebuilt C++03 rules shaped allocators, narrow-contract `noexcept`, trivial relocation, and coroutines, and why sovereign National Body votes keep C++ portable worldwide.

### Three Levels of Value Across the Collection

Each paper delivers an immediate, concrete asset on its own: a Compiler Explorer prototype, a working sender-to-socket header, a 31-algorithm C++26 tutorial, a cross-DLL allocator design, or a ballot audit backed by public data.

Each group of papers connects those pieces into a bigger answer: why C++ async libraries struggle to compose, how one 8-byte task model solves execution and allocation together, how existing C++17 and sender codebases interoperate today, and how ISO voting protects the global standard.

Together, all sixteen papers make one practical case for C++: developers and committee members can ship fast, composable coroutine I/O and clean standard boundaries today by building on small, tested interfaces instead of complex all-or-nothing frameworks.

### Reading Guide

Practitioners looking for working C++20 code to try today should start with P4003R4 and its live [Compiler Explorer example](https://godbolt.org/z/3qYWWcWs5), then explore P4240R0 for sender socket bridges or P4435R0 for incremental C++17 BDE integration.

Library designers and committee reviewers evaluating `std::execution::task` should begin with P4045R0 for the 15-language comparison and real benchmark numbers, then read P4007R4 and P4089R2 for the specific C++26 ABI issues.

National Body delegates and team leads following C++26 stabilization should open with P4184R0 for the case study on mature versus rushed features, then read P4183R0, P4420R0, and P4509R0 for the ballot math, industrial context, and three-decade allocator history.

## 2. Individual Papers

### 2.1. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) - A Minimal Coroutine Execution Model

*By Vinnie Falco, Steve Gerbino, and Mungo Gill - December 7, 2026*

C++20 shipped coroutines without a standard way to pass executors, stop requests, or frame allocators, leaving every async library trapped in its own incompatible island. This paper introduces a minimal execution model that already ships in Boost.Capy and Boost.Corosio with a live [Compiler Explorer example](https://godbolt.org/z/3qYWWcWs5).

The model passes execution context automatically across `co_await`, tears down suspended coroutine chains safely from top to bottom, and lets coroutines, `std::execution` senders, Boost.Asio callbacks, and C++17 queues share one scheduler. On MSVC, its recycling frame allocator runs 3.1x faster than `std::allocator` and beats `mimalloc`, while type-erased calls add no extra heap allocations.

C++ gets a lightweight, proven coroutine foundation that runs on real compilers today and bridges existing codebases instead of forcing a rewrite.

### 2.2. [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf) - Open Issues in std::execution::task

*By Vinnie Falco and Mungo Gill - December 8, 2026*

Once C++26 ships, five public interface rules in `std::execution::task` lock into compiled ABIs and user code forever. This paper narrows an earlier 33-issue list down to the exact five decisions that library authors will no longer be able to fix quietly later.

Three rules have clear committee rationales and small trade-offs, while two create serious friction across library boundaries. Baking an open environment template parameter into the task return type breaks binary compatibility between independent libraries, and losing the custom allocator before connection forces callers to thread allocator arguments through every signature and call site.

Separating settled choices from these two permanent ABI hazards lets C++29 authors design clean compatibility bridges without reopening settled task internals.

### 2.3. [P4014R3](https://isocpp.org/files/papers/P4014R3.pdf) - The Sender Sub-Language For Beginners

*By Vinnie Falco and Mungo Gill - December 7, 2026*

Most developers find `std::execution` senders intimidating because tutorials skip how each algorithm maps back to ordinary C++. This CC0 public-domain guide walks through every single one of the 31 C++26 sender algorithms side by side with plain C++ equivalents, all compiled against `NVIDIA/stdexec`.

The examples make the real cost clear: a simple retry loop takes 125 lines as a composed sender versus 15 lines in a coroutine, and erased sender wrappers add heavy instruction overhead on cache misses. At the same time, the closing examples show how sender graphs and coroutine socket I/O cooperate on shipping Clang, GCC, and MSVC today.

C++ educators, reviewers, and working engineers gain a free, verified reference that explains what senders do best and where coroutines stay far simpler.

### 2.4. [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf) - The Tower of Abstraction: What Lets Libraries Build on One Another

*By Vinnie Falco, Mungo Gill, Ville Voutilainen, Nina Dinka Ranns, and Harry Bott - December 8, 2026*

Five years after co-authoring a defense of the Networking TS, a committee veteran reverses course with hard registry data from 15 programming languages showing why C++ was right not to standardize sockets. Verified numbers from November 2026 show 56.5% of C++ teams still build third-party code themselves, package growth in vcpkg and Conan Center has slowed, and C++ is absent from all 23 official AI SDK rosters.

Comparing timelines across languages proves that async keywords alone do not build an ecosystem - Rust achieved nearly sevenfold package growth by pairing one-command dependency tooling with a single shared async contract, while leaving networking and HTTP to third-party crates. Zig surged after launching an easy package manifest even while removing async and await.

C++ wins by fixing two missing rungs instead of a giant standard library: one minimal coroutine boundary in headers and low-friction package tooling so libraries like libcurl, Boost.Asio, and Qt can compose directly.

### 2.5. [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf) - Fourteen Languages, One Task Shape: Evaluating C++26 std::execution::task

*By Vinnie Falco - December 7, 2026*

Out of 14 peer programming languages and nine C++ coroutine libraries, almost every deployed networking stack keeps async functions down to one task shape or simple sequential code. This paper puts C++26's two-parameter `std::execution::task` side by side with a simple length-prefixed socket read across all 15 languages.

Because C++26 ties coroutine tasks to sender connection, building a five-layer network stack forces developers to choose among default heap allocations, messy allocator parameters on every call, incompatible return types across libraries, or slow wrapper instructions. Measured runs in Boost.Capy and Boost.Corosio show that a single-parameter C++20 task already avoids those costs across separate translation units on Clang, GCC, and MSVC.

The committee and library authors get concrete cross-language proof and live benchmarks showing why simple single-parameter tasks belong at the heart of C++ async code.

### 2.6. [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) - On the Diversity of Coroutine Task Types

*By Vinnie Falco - December 8, 2026*

`std::execution::task` was meant to unify C++26 coroutines, yet two libraries that define their own custom environments produce two completely unrelated return types that refuse to convert across APIs. This paper audits the working draft and real GPU and networking code to show how an unconstrained second template parameter breaks library composition.

Surveying nine C++ coroutine libraries shows seven keep a single task type parameter, while Boost.Asio's two-parameter awaitable illustrates the daily friction developers already hit when environments infect return types. Even type-erasing wrappers planned for C++29 triple x86 instruction counts on cache misses without fixing the C++26 type split.

Validating async capabilities at `co_await` boundaries instead of baking environments into return types keeps `task` types unified and binary-compatible across independent C++ libraries.

### 2.7. [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf) - A Universal Continuation Model

*By Vinnie Falco and Klemens Morgenstern - December 8, 2026*

Today, any C++20 sender pipeline or callback wrapper that waits on an awaitable must heap-allocate an extra trampoline coroutine frame just to hold a resumable handle. Earlier attempts to fake coroutine frame layouts in user code broke under Clang optimizations, ARM64 pointer authentication, and 32-bit x86 calling conventions.

This paper proposes a tiny, opaque continuation base class in `<coroutine>` that lets senders and callbacks bind directly to awaitables while leaving internal frame layouts completely under compiler control. Prototyped in Boost.Capy across GCC, Clang, and MSVC, it drives real sockets and legacy Bloomberg callbacks with zero trampoline allocations while keeping C++17 files free of coroutine headers.

C++ gains zero-allocation interoperability between coroutines, senders, and callbacks without risking fragile compiler ABI hacks.

### 2.8. [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) - ContextAwaitable for Coroutine-Native Byte-Oriented I/O

*By Vinnie Falco, Steve Gerbino, and Mungo Gill - December 7, 2026*

Why does a minimal coroutine I/O layer need each exact piece, and what breaks when an implementation drops one? This design companion to P4003R4 documents the real-world engineering trade-offs behind Boost.Capy and Boost.Corosio across Linux, Windows, and macOS reactors.

The paper walks through full working code for structured concurrency scopes, type-erased byte streams, and frame recycling, backed by MSVC benchmarks beating `mimalloc` and an exchange engineering migration from Asio callbacks. It also logs six falsifiable predictions and commits to a public six-year retrospective.

Library authors and reviewers get the full engineering blueprint showing why simple coroutine interfaces hold up in production I/O without hidden complexity.

### 2.9. [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf) - Unanimity Rules in Mirror Committees Magnify Corporate Headcounts

*By Vinnie Falco - December 5, 2026*

Inside WG21 meeting rooms, one corporate membership fee buys seats for an entire team of engineers, whereas ISO balances that at final ballots by giving every country one vote. When a national mirror committee requires 100% agreement before recommending Yes or No, a single dissenting vote blocks an 11-to-1 majority and pushes that country to abstain.

Because ISO ignores abstentions when calculating approval percentages, mirror-committee abstentions shrink the ballot pool and amplify the weight of the remaining votes. The paper backs this math with the October 2026 C++26 ballot numbers and quotes ISO Directives showing that consensus never meant unanimity or a one-person veto.

Forwarding a mirror panel's majority view alongside written dissent gives each country back its full technical voice without changing a single ISO rule.

### 2.10. [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf) - In Defense of ISO

*By Vinnie Falco - December 6, 2026*

After National Bodies disapproved the first C++26 draft in October 2026, a post-ballot options paper floated leaving ISO for a US standards body or foundation. This paper argues that walking away from ISO would shatter C++ into competing dialects over a ballot check that worked exactly as designed.

Comparing five C++26 features reveals why some passed smoothly while others stalled: multi-year work backed by real implementations like linear algebra, core `std::execution`, and async scopes drew zero removal comments, whereas late or unstaged features triggered National Body rejections. Pointing to how MPEG reformed its own working groups inside ISO in 2020, the author proposes four clean updates to WG21 standing rules.

Keeping C++ inside ISO protects global portability for mature C++26 work while fixing committee bottlenecks without splitting the language.

### 2.11. [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) - Socket Networking With Boost.Corosio and std::execution

*By Vinnie Falco - December 8, 2026*

Many developers assume standardizing coroutine I/O locks `std::execution` users out unless the committee builds a second networking stack around senders. A single standalone header in Boost.Corosio disproves that myth across five runnable C++23 demos driving real OS sockets, DNS, and timers from `NVIDIA/stdexec` with zero heap allocations.

Side-by-side benchmarks on Clang, GCC, and MSVC also measure the cost of building protocols purely out of senders versus coroutines. Even with custom recycling arenas, type-erased sender loops run slower and expand larger than warmed 8-byte coroutine tasks across every compiler tested.

C++ avoids maintaining two duplicate networking stacks: one clean coroutine I/O foundation serves both coroutine code and `std::execution` compute graphs on the same event loop.

### 2.12. [P4255R0](https://isocpp.org/files/papers/P4255R0.pdf) - Awaitables as the Natural Leaf Protocol for Coroutine-Centric Input/Output

*By Vinnie Falco - December 8, 2026*

When buffered network data is already sitting in memory, a coroutine `co_await` should grab it immediately without suspending or touching a scheduler. Yet the generic C++26 sender-to-awaitable adapter always connects first and always reports not ready, forcing synchronous hits through extra machinery.

Inspecting `NVIDIA/stdexec` and Beman Execution alongside GCC assembly counts shows that erased sender adapters execute more than triple the instructions of a fast-path check and allocate hundreds of bytes of operation state. Recovering synchronous speed for erased senders waits on proposed C++29 compiler changes that no shipping toolchain implements yet.

Keeping I/O leaf operations as C++20 awaitables delivers zero-overhead fast paths on shipping compilers today while still bridging cleanly into sender pipelines.

### 2.13. [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf) - How National Body Review Protects ISO C++

*By Vinnie Falco - December 5, 2026*

Why did a C++26 draft that cruised through WG21 114 to 12 fail its international ISO vote months later? Auditing five public Bloomberg code repositories spanning millions of lines shows how internal rules forbidding edits to legacy C++03 packages collided with global expectations across six standard features.

Where corporate goals aligned with the community, funded compiler engineers helped land C++26 static reflection smoothly; where legacy bans blocked source edits, those constraints shaped polymorphic allocators, module builds, task allocators, and Contracts. Even the two-day B&uacute;zios Contracts revision kept throwing handlers and duplicate caller-callee checks that only GCC partially implements.

International National Body ballots remain the one check that ensures C++ stays a general-purpose standard for the whole world rather than bending around any single company's codebase.

### 2.14. [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) - Modernizing BDE With ContextAwaitable And Boost.Capy

*By Vinnie Falco - December 8, 2026*

Large enterprise C++17 codebases do not fail to adopt C++20 coroutines because engineers dislike them; they stall because nobody can afford to rewrite millions of lines of callers or change legacy build headers. Four working demos build and link directly against real open-source Bloomberg BDE libraries to prove a zero-rewrite path exists today.

Strict C++17 translation units stay completely free of `<coroutine>` headers while scheduling work onto BDE thread pools, untouched callback callers drive modern async streams with zero extra frames, and BDE stack arenas recycle coroutine frames with zero memory leaks verified even in release builds. Sender hooks, callbacks, and coroutines all execute in order on the same queue.

Enterprise C++ teams get a battle-tested migration blueprint to modernize production services one module at a time without touching legacy callers.

### 2.15. [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf) - Coroutine Frame Allocator Customization Without Parameter Pollution

*By Vinnie Falco - December 8, 2026*

Because C++20 allocates a coroutine frame the moment a function is called, custom allocators normally force ugly allocator tags into every single function signature down a call chain. This paper shows how three simple `<memory_resource>` helpers eliminate that boilerplate across static binaries, Linux shared libraries, macOS dylibs, and Windows DLLs on shipping compilers.

Drawing on LLVM, GCC, and Windows linker internals, the paper explains how Unix builds coalesce a single thread-local slot cleanly while Windows DLL builds share a fiber-local storage index with safe fallback. Comparing this design against explicit allocator parameters and C++29 deferred allocation shows how Boost.Capy already handles the tough edge cases in production.

C++ developers get clean, readable coroutine signatures and full arena control over frame memory without waiting for future compiler ABI changes.

### 2.16. [P4509R0](https://isocpp.org/files/papers/P4509R0.pdf) - Three Decades of BDE Allocator Rules in ISO C++

*By Vinnie Falco - December 8, 2026*

Returning a `std::pmr` container from a function like `parse_json` still forces the caller to own the memory arena in an outer scope, because `polymorphic_allocator` borrows a raw pointer under late-1990s Bloomberg `bslma` C++98 rules. Production code in Boost.JSON solved that lifetime problem in 2020 with `storage_ptr`, a single 8-byte smart pointer over `memory_resource` that supports both shared arena return by value and constant-time monotonic destruction.

Tracing public BDE repositories, room polls, and six admissions by Bloomberg authors from 2005 through 2026 connects those same C++98 arena and throwing-assert rules to linear-time cross-arena move assignment, `noexcept(false)` on 1,053 narrow-contract standard functions, `allocator_arg_t` tags in `std::execution::task`, and the P2786R13 trivial relocation conflict. While early C++11 removal comments were closed in committee rooms, comments from six National Bodies on the C++26 ballot led WG21 at Kona to pull P2786R13 before a broken ABI could ship.

Reviewers and library authors get a clear twenty-year map separating the sound `memory_resource` interface from legacy handle rules, alongside hard ballot proof of how equal national votes at SC 22 protect C++ worldwide.

## 3. Conclusion

This reading guide covers 16 papers from the December 2026 mailing. The author hopes it helps the reader find the papers most relevant to their work and interests.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, and Boost.URL, along with conditionally accepted Boost.Capy and Boost.Corosio. The author authored or co-authored all sixteen summarized papers in the December 2026 mailing; Mungo Gill, Steve Gerbino, Ville Voutilainen, Nina Dinka Ranns, Harry Bott, and Klemens Morgenstern appear as co-authors on individual papers where listed.

One limitation of this guide is that it summarizes pre-mailing December 2026 drafts stored in the repository on December 8, 2026 rather than post-mailing published PDFs.

Methodology: Source paper front matter, metrics, and cross-references were inspected directly from the sixteen December 2026 drafts on December 8, 2026.

The author used machine-assisted drafting to generate the individual paper summaries, compile the aggregate executive summary, verify citations, and tighten prose.

This paper asks for nothing.
