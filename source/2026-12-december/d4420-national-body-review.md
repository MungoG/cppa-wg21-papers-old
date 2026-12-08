---
title: "How National Body Review Protects ISO C++"
document: P4420R0
date: 2026-12-05
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

WG21 serves at the pleasure of the National Bodies.

Under the International Organization for Standardization, nations establish WG21, confirm an international Convenor, and cast one vote per country on every Draft International Standard and Final Draft International Standard. Even the United States national body groups all member companies under one national vote. Inside WG21 rooms, however, one US company fee seats unlimited voting employees.

When a large employer forbids edits to its precompiled C++03 codebase, room votes can invert ISO's hierarchy and turn a corporate standard into a C++ rule. Public repositories trace that inversion across polymorphic allocators, module metadata, coroutine tasks, trivial relocation, C++29 reflection, and C++26 Contracts. Requiring C++ to satisfy diverse nations on ISO ballots keeps the language serving users worldwide.

## Revision History

### R0: December 2026

- Initial version.

## Introduction

In October 2026, National Bodies in [ISO/IEC JTC 1/SC 22](https://www.iso.org/committee/45202.html) disapproved the first C++26 Draft International Standard (DIS), returning a Contracts feature shaped around [`bloomberg/bde`](https://github.com/bloomberg/bde). One month later at B&uacute;zios, WG21 adopted [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf) for a second DIS. Meanwhile, Herb Sutter's [P4454R0](https://isocpp.org/files/papers/P4454R0.pdf) asked how WG21 should respond when SC 22 rejects a draft that passed Croydon plenary 114 to 12. Public papers and repositories trace four causes of that split:

1. ISO places WG21 under SC 22's one-country-one-vote oversight, whereas one INCITS fee seats unlimited single-company voters alongside Bloomberg's rule against editing `/opt/bb` C++03 packages (P0678R0, P1487R0).
2. Across `std::pmr`, SG15 modules, `std::execution::task`, C++29 reflection, and P2786R13 relocation (removed at Kona after National Body comments), BDE rules steered designs away from caller edits.
3. C++26 Contracts (P2900R14) models BDE's `bsls_assert.h`, `bsls_review.h`, and `bsls_asserttest.h` headers, and P4451R2 leaves all five first-DIS concerns unresolved.
4. Options E and F in P4454R0 invert ISO's hierarchy by proposing national forks or fee-based seats in place of equal national votes at SC 22.

## Every Layer of ISO Marks C++ as an International Standard

Every rule governing ISO/IEC 14882 marks C++ as an international standard. In [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/), Foreword 0.2 safeguards World Trade Organization principles for *International* Standards, and Clause 1.3.1.3 sets the "one member/country, one vote principle" at SC 22. Clause 1.12.1 establishes WG21 to report to SC 22 under a Convenor acting "in a purely international capacity." SC 22 comprises thirty-one P-members and twenty-one O-members, and Clause 1.7.1 opens each *Draft International Standard* (DIS, Clause 2.6) and *Final Draft International Standard* (FDIS, Clause 2.7) ballot to all National Bodies. Even in the United States, ANSI and INCITS group all member firms into one US vote at SC 22.

Inside WG21 rooms, voting works differently. Under Clause 1.12.1, members act in a personal capacity, and [every registered attendee votes individually (N4957)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/n4957.pdf). One US company fee in INCITS seats unlimited engineers in WG21 rooms, outnumbering smaller countries that accredit university, ministry, and independent specialists. At SC 22, Clause 2.6.3 balances room headcounts: a DIS needs two-thirds of counted P-member votes in favor and at most one-quarter of total counted votes against, excluding Abstain and unreasoned negatives ([P4183R0](https://isocpp.org/files/papers/P4183R0.pdf)). In [October 2026](https://www.linkedin.com/posts/robertseacord_balloting-has-completed-for-c26-unfortunately-activity-7519795140887035918-5PWL), the first C++26 DIS missed both bars: 12 of 20 P-members in favor and 9 of 22 total votes against.

From C++11 through C++23, room tallies matched FDIS and DIS ballots with every counted vote in favor because BDE facilities stayed in `<memory_resource>` and large employers balanced one another. That balance shifted after WG21 grew past [250 experts across parallel rooms (P2274R0)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2274r0.pdf):

- **Google left core-language work.** After the [February 2020 Prague ABI vote (N4870)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/n4870.pdf), Google ended its delegation, [published its reasons](https://github.com/carbon-language/carbon-lang/blob/ab5fb18a5d5c9711e58574947c1c89889ef41670/docs/project/difficulties_improving_cpp.md#L25-L63), and built Carbon.
- **Meta and NVIDIA focused on `std::` libraries.** Both worked mainly on parallel headers such as [`std::execution` (P2300R10)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) and `mdspan`.
- **Compiler teams reached capacity limits.** Twenty-nine compiler and library implementers described heavy maintenance loads in [P3962R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3962r0.pdf).

Bloomberg LP filled that gap with major engineering work. Backed by [over nine thousand engineers](https://cppnow.org/announcements/sponsor/bloomberg-engineering/) and an internal [C++ Guild](https://www.bloomberg.com/company/stories/meet-the-c-guild/), Bloomberg engineers have authored over three hundred WG21 paper families since 2014. They chair SG16, vice-chair LWG, funded five engineers on [`bloomberg/clang-p2996`](https://github.com/bloomberg/clang-p2996), and sponsor Kitware's CMake module work, delivering shared wins like [`std::optional<T&>` (P2988R12)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2988r12.pdf), Unicode identifiers, and Annex D cleanups.

Like any firm running decades-old critical systems, Bloomberg also protects its existing code. Chief Technology Officer Shawn Edwards stated that rule in [*Embracing Modern C++ Safely*](https://ptgmedia.pearsoncmg.com/images/9780137380350/samplepages/9780137380350_Sample.pdf) as "protecting our Software Capital asset from undue risk." Global Head of Application Frameworks Yan Meng stated the [standardization goal](https://www.bloomberg.com/company/stories/innovating-a-modern-icon-how-bloomberg-keeps-the-terminal-cutting-edge/): "The strategy is to embrace, to participate, to influence, and to lead." Even as David Sankel, Mungo Gill, Pablo Halpern, and John Lakos moved on between 2021 and 2026, those corporate rules guided Bloomberg's delegation.

Precompiled `/opt/bb` Debian packages and C++03 header rules set those internal limits. [`bloomberg/bde`](https://github.com/bloomberg/bde) spans [1.7 million non-comment lines (P2748R5)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2748r5.html) - [3.46 million raw lines alongside 2.04 million lines in four internal libraries (P3336R0)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3336r0.pdf) - across [`bloomberg/bde-tools`](https://github.com/bloomberg/bde-tools), [`bloomberg/bde_verify`](https://github.com/bloomberg/bde_verify), [`bloomberg/ntf-core`](https://github.com/bloomberg/ntf-core), and [forty thousand internal packages](https://schedule.cppnow.org/session/2024/building_consensus/).

Bloomberg ships precompiled `dpkg` binaries under `/opt/bb` ([`bde/debian/rules`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/debian/rules#L1-L4)). Its `bsl`, `bdl`, and `ntf-core` headers compile from C++03 through C++23 across [Unix and Windows platforms](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_platform.h#L896-L919) via [`bsls_compilerfeatures.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_compilerfeatures.h#L2231-L2348) and [`ufid.py`](https://github.com/bloomberg/bde-tools/blob/7e382028ab231c698082064d97ce67799042430a/lib/python/bbs/ufid/ufid.py#L26-L60). Small library removals block company-wide upgrades ([P1881R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p1881r1.html)), reinforcing Sutter's link-compatibility rule ([P3466R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3466r1.pdf)).

Inside Bloomberg, forbidding caller edits across `/opt/bb` is sensible release engineering; role inversion begins when room votes turn that corporate standard into a WG21 constraint. In [P0678R0 *Business Requirements for Modules*](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2017/p0678r0.pdf), John Lakos wrote that a feature must "not require that code to be modified (in any way whatsoever)":

> For companies, like Bloomberg, that have an enormous sprawling code base along with numerous disparate clients at every level of the software's physical hierarchy, any approach that requires transforming the entire codebase along with all the clients is a non-starter.

In [P1487R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1487r0.txt), Lakos recorded that Bloomberg appointed an internal lead "responsible for reviewing all module-related functionality proposed for incorporation into the C++ language and, in particular, verifying that it satisfies p0678r0, 'Business Requirements for Modules'."

## Five Tracks Show What Happens When a Corporate Standard Steers WG21

Five tracks from C++17 through C++29, followed by C++26 Contracts in the next section, show what happens when internal BDE rules steer designs away from general-purpose C++:

| Track | BDE or `/opt/bb` Corporate Rule | Effect on International C++ or Ballot Outcome |
|---|---|---|
| `std::pmr` (C++17) | Non-propagating `bslma` arena pointers | Split container types, throwing moves, UB cross-arena `swap` |
| SG15 modules (C++20+) | Precompiled `/opt/bb` `dpkg` binary snapshots | Unsettled `import std;` and source-package builds |
| `std::execution::task` (C++26) | C++03 `ntf-core` callbacks and `allocator_arg_t` | Split allocation paths and `task<T, Env>` types |
| Reflection (C++26 / C++29) | Retiring `bas_codegen.pl` XML and `bdlar` vtables | Shared C++26 win; heavy C++29 statement-AST queue |
| Relocation P2786R13 (C++26) | Non-replaceable `pmr` and `bsl` containers | Removed at Kona after National Body CD comments |

### Object-Scoped `bslma` Arenas Split Container Types in `std::pmr`

In [`bslma_allocator.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bslma/bslma_allocator.h#L487-L620), each allocating object stores a fixed runtime pointer to a virtual allocator. Subsystems place nested containers into monotonic arenas and free whole object graphs at once via [`bdlma::ManagedAllocator::release()`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bdl/bdlma/bdlma_managedallocator.h#L345-L357), skipping destructors on arena release ("winking out" in [P2126R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2126r0.pdf)). Pablo Halpern brought that corporate model into C++11 in [N2554](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2008/n2554.pdf) and C++17 in [N3916](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n3916.pdf). In BDE 4.0, [`bsl::allocator` inherits from `polymorphic_allocator`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bslma/bslma_bslallocator.h#L535-L550) per [P2127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2127r0.pdf), and [`bde_verify` check `AR01`](https://github.com/bloomberg/bde_verify/blob/a03bd7b4aa88bdbd2620be4b840ed3792ae4bcdf/groups/csa/csabbg/csabbg_allocatorforward.cpp#L2741-L2742) warns against returning allocating types by value.

Both [`bslma_bslallocator.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bslma/bslma_bslallocator.h#L917-L924) and `<memory_resource>`'s `std::pmr::polymorphic_allocator` in [P3002R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3002r1.html) set `propagate_on_container_move_assignment` and `propagate_on_container_swap` to `false_type`. Outside BDE, `std::pmr` splits `std::string` from `std::pmr::string` across APIs, turns `noexcept` move assignment into a throwing linear copy across unequal arenas, and makes cross-arena `std::swap` undefined behavior. Writing allocator-aware classes under those rules takes seven manual constructors and assignment operators, adding four to seventeen percent more code in [P2035R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2035r0.pdf).

### Precompiled `/opt/bb` Packages Focused SG15 on Binary Snapshots

After Bloomberg appointed a module lead in August 2018 (P1487R0) to review proposals against P0678R0, Daniel Ruoso wrote twelve SG15 papers starting with [P2409R0 *Requirements for Usage of C++ Modules at Bloomberg*](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p2409r0.pdf). Working with Kitware, he specified [built module interface rules in P2581R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2581r2.pdf) and [JSON build metadata in P2977R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2977r2.html) for `/opt/bb` Debian archives across mixed GCC and Clang versions.

Prebuilt module metadata also helps Linux distributions. Still, six years of SG15 work on precompiled binary trees left source builds waiting. Six years after C++20, `import std;` and manifest-based source packages like Rust's Cargo or Go Modules remain unsettled.

### C++03 Callback Rules in `ntf-core` Reshaped `std::execution::task`

Adopting C++20 coroutines requires callers above an `async` read to return `task<T>`. That signature change conflicts with Bloomberg's synchronous [RPC framework in P2024R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2024r0.pdf), `/opt/bb` binary rules, and `ntf-core`'s [`README.md` C++03 standard](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/README.md#L356-L381). In production, [`bdlmt_threadpool.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bdl/bdlmt/bdlmt_threadpool.h#L659-L674) runs `bsl::function<void()>` jobs, and [`bloomberg/blazingmq`](https://github.com/bloomberg/blazingmq)'s [`bmqex_executor.h`](https://github.com/bloomberg/blazingmq/blob/129f3536c432ef5c5d8985d7e7417b64b8014ab3/src/groups/bmq/bmqex/bmqex_executor.h#L399-L520) uses a C++03 `bslma::Allocator` executor. Likewise, `ntf-core` drives [`epoll`, `io_uring`, `kqueue`, and IOCP](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/README.md#L20-L22) via virtual callbacks in [`ntci_receiver.h`](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/groups/ntc/ntci/ntci_receiver.h#L39-L138) and defaults `NTF_BUILD_WITH_COROUTINES` to `FALSE` in [`variables.cmake`](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/variables.cmake#L604-L614).

NVIDIA and Meta built [`std::execution` in P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) for GPU kernels and structured parallelism, where static sender graphs size state at compile time and read receiver allocators after `connect()`. Bridging C++20 coroutines onto senders while matching `-fno-exceptions` `ntsa::Error` callbacks in [`ntci_concurrent.cpp`](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/groups/ntc/ntci/ntci_concurrent.cpp#L490-L520) and explicit `allocator_arg_t` arena hooks in [`ntsa_coroutine.h`](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/groups/nts/ntsa/ntsa_coroutine.h#L3960-L4004) shaped [`std::execution::task` (P3552R3)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) around call-site `std::allocator_arg_t` injection and `Environment` policy parameters.

Because `promise_type::operator new` runs before `connect()` supplies a receiver allocator, [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) and [P4453R1](https://isocpp.org/files/papers/P4453R1.html) (resolving Ireland's IE-133 ballot comment on that mismatch) had to split task and scheduler allocation across `std::allocator_arg_t`, receiver environments, and `get_scheduler_allocator`. Coroutine callers inherit extra `std::allocator_arg_t` arguments, [per-layer allocations (P4123R0)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf), and split `task<T, Environment>` types across APIs.

### Retiring `bas_codegen.pl` Delivered C++26 Reflection and Queued C++29 AST Scope

Where retiring an internal tool matched international C++ needs, Bloomberg's [`bloomberg/clang-p2996`](https://github.com/bloomberg/clang-p2996) team helped deliver [C++26 Reflection in P2996R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2996r13.html) cleanly. Reflection replaces BDE's Perl generator `bas_codegen.pl`, which expands an 18-line XML schema in [`s_baltst_sqrt.xsd`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/standalones/s_baltst/s_baltst_sqrt.xsd#L1-L18) into 440 lines of C++ across [`s_baltst_sqrt.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/standalones/s_baltst/s_baltst_sqrt.h#L211-L327) and [`s_baltst_sqrt.cpp`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/standalones/s_baltst/s_baltst_sqrt.cpp#L34-L113). BDE also maintains [45 runtime vtable components](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bdl/bdlar/doc/bdlar.txt#L11) (such as [`bdlar_anyref.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bdl/bdlar/bdlar_anyref.h#L45-L86)) to cap template memory in [`baljsn.txt`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bal/baljsn/doc/baljsn.txt#L27-L38) alongside an internal ROB JavaScript-binding language in [P3010R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/p3010r0.pdf).

Retiring the rest of `bas_codegen.pl` and `bdlar` in C++29 now queues major compiler work. Bloomberg engineers authored or co-authored [`define_enum` in P4033R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4033r1.html) for FIX financial dictionaries, [`protocol` structural subtyping in P4148R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4148r2.pdf), and [function-body statement-AST reflection in P4395R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4395r0.pdf). While GCC, Clang, EDG, and MSVC teams are still building C++26's `consteval` `std::meta::info` engine, adding statement-AST reflection to C++29 compounds the compiler workload described in P3962R0.

### National Body Comments at Kona Removed P2786R13 Without Delaying C++26

For nearly twenty years, BDE optimized single-arena `bsl::vector` growth via [`bslmf_isbitwisemoveable.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bslmf/bslmf_isbitwisemoveable.h#L15-L49) and [`IsBitwiseMoveable` on `bsl::vector`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bslstl/bslstl_vector.h#L5313-L5316). Across outside libraries, Google's Abseil, Meta's Folly, Qt, and Thrust converged on Arthur O'Dwyer's [P1144R13 `std::is_trivially_relocatable`](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p1144r13.html). Because `std::memcpy` cannot overwrite a non-propagating arena pointer, P1144R13's assignment rule excluded `std::pmr` and `bsl` containers, prompting Bloomberg's [P2786R13 *Trivial Relocatability For C++26*](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2786r13.html).

WG21 rooms advanced P2786R13 over warnings in [P3236R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3236r1.html) and [P1144R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p1144r13.html) that its contextual keywords separated relocation from `replaceable_if_eligible`, broke `memcpy` composition, omitted conditional `bool` forms, and risked ARM64e pointer-authentication faults. At SC 22's CD stage, National Bodies exercised their review role and requested removal. At Kona in November 2025, WG21 [pulled P2786R13 from C++26 via P3920R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3920r0.html) and deferred follow-up papers such as [P3858R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3858r1.pdf) to C++29 without delaying C++26.

## C++26 Contracts Encodes BDE's Assertion Headers Across Two DIS Drafts

[C++26 Contracts in P2900R14](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2900r14.pdf) grew out of a ten-year effort to bring BDE's assertion macros into C++. In [P1487R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1487r0.txt), John Lakos recorded that WG21 declined Bloomberg's macro paper N4075 in June 2014. Bloomberg's follow-up N4135 ("conceived solely from Bloomberg's (library-based) usage experience") gained support after adding "the potential for compiler optimization as an additional carrot to attract users." C++20 Contracts (P0542R5) then hit two BDE rules (P1487R0): "the ability to install a returning violation handler is an absolute requirement," yet continuing past old checks caused a major 2015 Bloomberg outage.

In July 2018, Joshua Berne resolved that BDE conflict across three headers that map onto P2900R14:

- **Aborting on established checks ([`bsls_assert.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_assert.h#L311-L337)).** Non-returning [`BSLS_ASSERT` macros](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_assert.h#L1883-L1899) abort on failed preconditions (*enforce*) with [`#ifdef BSLS_ASSERT_USE_CONTRACTS` hooks](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_assert.h#L1692-L1702).
- **Logging and continuing on staged checks ([`bsls_review.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_review.h#L290-L311)).** Continuing [`BSLS_REVIEW` macros](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_review.h#L356-L403) run in the same file (*observe*) with [`#ifdef BSLS_ASSERT_USE_CONTRACTS` hooks](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_review.h#L806-L815).
- **Throwing exceptions in unit tests ([`bsls_asserttest.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_asserttest.h#L66-L82)).** Across BDE, [2.14 million lines of `.t.cpp` tests (P3336R0)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3336r0.pdf) catch `AssertTestException` via [`BSLS_ASSERTTEST_BRUTE_FORCE_IMP`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_asserttest.h#L540-L554), requiring throwing handlers and forbidding `noexcept` on narrow contracts.

Inside BDE, those headers fit together cleanly; freezing `bsls_review` continuation and `bsls_asserttest` exceptions into ISO/IEC 14882 creates four costs outside BDE:

- **Source-level guaranteed checks declined.** National Bodies backed [Romania's RO 2-056 (P3911R2)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3911r2.html) for guaranteed checks; EWG voted 8 to 25 against it in January 2026 (P4454R0 Footnote 6).
- **Mixed-flag link hazards.** Projects outside `/opt/bb` face [cross-file ODR and link risks (P4334R0)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf).
- **Lost `noexcept` hardening.** Reconfirming [the Lakos Rule (P3155R1)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3155r1.pdf) from [N3279](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2011/n3279.pdf) and [P2861R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/p2861r0.pdf) drops `noexcept` even where GCC, Clang, and MSVC STL terminate.
- **Deferred C++29 dependencies.** Replacing BDE macros still awaits Bloomberg's [C++29 roadmap (P3850R1)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3850r1.pdf): [`labels::review` (P3400R5)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3400r5.pdf), [macro hooks (P3290R6)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3290r6.pdf), and [implicit UB checks (P3100R9)](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3100r9.pdf) ([P4306R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4306r1.pdf), [P4318R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4318r1.pdf)).

### B&uacute;zios Adopted P4451R2 While Preserving Every BDE Constraint

After the October 2026 DIS failed, ten National Bodies submitted eleven comments asking to remove Contracts, and six experts across five countries proposed removal in [P4443R0](https://isocpp.org/files/papers/P4443R0.pdf). On November 17 at B&uacute;zios, WG21 plenary voted against those eleven removal comments in [issue #2948](https://github.com/cplusplus/papers/issues/2948) (41 for removal to 90 against), then voted 89 to 15 in [issue #2950](https://github.com/cplusplus/papers/issues/2950) to pursue a subset of Berne's [P4451R0](https://isocpp.org/files/papers/P4451R0.pdf) for France's FR03-052.

Subgroups rewrote that subset into [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf), adding `pre<std::contracts::controls::enforced>(x)`. In Section 2.9, Berne wrote that "if the committee is going to decide to do what we have actual consensus for, this paper should not be adopted." In Section 6, he called pulling part of C++29 P3400R5 forward for "questionable reasons" "a better option than holding up the entire Contracts facility." On Friday, EWG and LEWG voted 27 to 71 against Ville Voutilainen's [D4489R0](https://isocpp.org/files/papers/D4489R0.html) ([issue #2959](https://github.com/cplusplus/papers/issues/2959)), and plenary adopted P4451R2 for the second DIS:

| First-DIS Technical Concern | Normative Effect of [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf) in the Second C++26 DIS |
|---|---|
| *observe* continues past failed checks into UB ([P4043R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4043r0.html), [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf)) | **Unchanged.** Plain `pre(x)` stays implementation-defined and continues past failures under *observe* (`BSLS_REVIEW`). |
| Core-language non-ignorable syntax ([P3911R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3911r2.html), FR03-052) | **Ties core grammar to `<contracts>`.** Rejects `pre!` (Sec. 2.1) and binds core syntax to C++29 [P3400R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3400r5.pdf) library controls before C++29 review (Secs. 2.4, 5). |
| Hard termination and `noexcept` hardening ([P3155R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3155r1.pdf)) | **Unresolved.** `enforced` still lets a custom handler throw an exception (Sec. 2.2), preserving `bsls_asserttest` and preventing guaranteed termination. |
| Cross-TU ABI safety and duplicate checks ([P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf)) | **Adds edge cases.** Runs `enforced` checks **twice** across caller and callee (Secs. 2.8, 4), and recommends "doing nothing" on an ODR-relink hazard (Sec. 2.3). |
| Implementation and wording maturity ([P4443R0](https://isocpp.org/files/papers/P4443R0.pdf)) | **Rushed draft and partial compiler support.** Rewritten in two days from P4451R0; caller-side checks run only in GCC, while Clang and EDG's C backend omit them (Sec. 4). |

## Options E and F Invert the Relationship Between WG21 and SC 22

Where Kona deferred P2786R13 after SC 22 comments, [SD-4](https://isocpp.org/std/standing-documents/sd-4-wg21-practices-and-procedures) and [P4454R0](https://isocpp.org/files/papers/P4454R0.pdf) treat SC 22 as subordinate to WG21 room polls ([P4184R0](https://isocpp.org/files/papers/P4184R0.pdf)). SD-4 calls ballot comments revisiting WG21 polls "out of harmony with the ISO Code of Conduct's commitment to 'accept group decisions'" and left [over twenty 2025 CD (N5028) Contracts comments](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5028.pdf) in [P4043R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4043r0.html) unresolved before October 2026.

P4454R0 attributes the DIS failure to Bjarne Stroustrup's dissent from WG21's "steward body." It calls single-company concentration "Company X" (Sec. 1.1), notes single-employer counts in SG21 and EWG's three-to-one overturn bar (Sec. 2.1), and lists Options E and F (Sec. 4.2, table formatted inline, Footnote 7 omitted):

> **E. Ballot post-B&uacute;zios draft as national C++ standard(s):** Let NBs who want C++26 adopt it as a national standard (e.g., ANSI C++, BSI C++, all the same) (NBs already take published ISO standards and print them as identical national standards; we had ISO C++98 and also ANSI C++98 and BSI C++98, with some of those publishing less pricey printed copies). *What it really means:* The "if ISO can't publish it, let the NBs who do want it publish it" plan. *Precondition:* Clear copyright permission with ISO. *Principal risk:* NBs that voted Disapprove might see it as an attempt to bypass their vote.
>
> **F. Option E + investigate making all experts equal by moving into an open NB (ANSI) or LF:** Option E + investigate continuing work within one NB (ANSI/INCITS) or Linux Foundation (LF) - ANSI/INCITS and LF allow international participation, so our membership & structure can be unchanged - but all experts would be equal, with no individuals made more powerful by membership in smaller voting blocs. *What it really means:* + The "we want to reduce the power asymmetry of small groups of individuals being able to veto consensus and distract from doing our technical work" plan. ...

Option E conflicts with ISO copyright rules and splits the International Standard into national dialects. Those "smaller voting blocs" in P4454R0 are the National Bodies of SC 22 that commissioned WG21. Under Clause 2.10 of the Directives, copyright for all drafts and International Standards belongs to ISO and IEC. Publishing an unapproved draft country by country breaks C++ into competing national standards.

Option F replaces international parity with fee-based membership when ISO already supports governance updates inside JTC 1. When SC 29/WG 11 (MPEG) outgrew single-room rules in 2020, National Bodies converted its subgroups into formal ISO working groups inside ISO. By contrast, P4454R0 Footnote 7 recalls ANSI H2 reminding ISO SQL that work could continue inside ANSI H2 alone. Moving C++ into ANSI/INCITS or a corporate-dues foundation replaces one-country-one-vote parity with corporate seat counts.

## Conclusion

Bloomberg LP acted reasonably for its own estate under INCITS and SD-4 rules. It funded shared wins like C++26 Reflection (P2996R13) where goals matched, and defended BDE's C++03 and `/opt/bb` rules (P0678R0, P1487R0) where source edits were costly internally. Across `std::pmr`, SG15 modules, `std::execution::task`, P2786R13 relocation, and C++26 Contracts, distortion arose when uncapped room headcounts let a corporate standard steer WG21.

WG21 reports to SC 22, and SC 22 belongs to the National Bodies. At Kona, National Body comments removed P2786R13 while keeping static reflection and `std::execution` on schedule. Requiring every Draft International Standard to satisfy diverse countries is how ISO keeps ISO/IEC 14882 an international standard serving all C++ users worldwide.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). The C++ Alliance employs Mungo Gill, whose earlier Bloomberg LP work through early 2025 appears in cited public papers.

The author co-authored coroutine I/O proposals ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4100R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4100r1.pdf)) and contract-checking papers ([P4306R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4306r1.pdf), [P4318R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4318r1.pdf), [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf)). The author also co-authored [P2469R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p2469r0.pdf) defending the Networking TS in 2021 and built Boost.Beast on Boost.Asio's completion-token model; after C++20 coroutines shipped, the author agreed with retiring the pre-coroutine Networking TS.

One limitation of this analysis is that internal Bloomberg figures come solely from published WG21 papers and public talks, and National Body mirror-committee discussions remain private.

This paper accompanies [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf) and [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf).

Methodology: Source checks cover Bloomberg's public GitHub repositories fetched in November and December 2026 (`426e7581` in `bloomberg/bde`, `7e382028` in `bloomberg/bde-tools`, `a03bd7b4` in `bloomberg/bde_verify`, `2a547cbc` in `bloomberg/ntf-core`, and `129f3536` in `bloomberg/blazingmq`), and ISO and WG21 texts were verified on December 5, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

