---
title: "Boundary Constraints and Normative Defects in P4451R2"
document: P4510R0
date: 2026-12-09
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

In October 2026, sovereign National Bodies at ISO/IEC JTC 1/SC 22 disapproved the first C++26 Draft International Standard (DIS). One month later at B&uacute;zios, WG21 merged [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf) via [`cplusplus/draft#9418`](https://github.com/cplusplus/draft/pull/9418) to prepare a second C++26 DIS.

`P4451R2` had to answer France's `FR03-052` request for source-level guaranteed checks inside three fixed design boundaries: keeping unlabeled `pre(x)` implementation-defined for continuing `observe` checks, keeping violation handlers able to throw exceptions during enforcement, and borrowing angle-bracket label syntax ahead of C++29 [P3400R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3400r5.pdf). Landing inside all four boundaries at once introduced seven concrete specification and toolchain defects across `[basic.contract.control]`, `[basic.contract.eval]`, `[contracts.syn]`, and `[cpp.predefined]`. Under ISO/IEC Directives, Part 1 Clause 2.6.4, National Body review on a revised DIS protects `ISO/IEC 14882` from locking unfinished core grammar and ABI compromises into C++26 while keeping mature C++26 features on schedule.

## Revision History

### R0: December 2026

- Initial version.

## 1. Venue, Historical Baseline, and Four Simultaneous Boundaries

In October 2026, National Bodies in [ISO/IEC JTC 1/SC 22](https://www.iso.org/committee/45202.html) rejected the first C++26 DIS under [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/) Clause 2.6.3, which requires at least two-thirds approval among counted P-member Yes-or-No votes and at most one-quarter negative votes overall. On that first DIS ballot, [12 of 20 counted P-members voted Yes and 9 of 22 total counted votes were negative](https://www.linkedin.com/posts/robertseacord_balloting-has-completed-for-c26-unfortunately-activity-7519795140887035918-5PWL), while other P-members exercised their sovereign right under Foreword 0.7(c) to cast `Abstain` outside the counted Yes-or-No denominators ([P4183R0](https://isocpp.org/files/papers/P4183R0.pdf)). Following three negative votes on the 2025 Committee Draft in [N5028](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5028.pdf), ten National Bodies submitted eleven comments requesting removal of Contracts (`DK-134`, `DK-135`, `IT-001`, `FR01-060`, `SE-061`, `ES-072`, `FI-073`, `IE-074`, `LU 01-075`, `RO-076`, and Iran), accompanied by six experts from five countries in [P4443R0](https://isocpp.org/files/papers/P4443R0.pdf). Inside WG21 rooms, every registered attendee casts an individual vote under [N4957](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/n4957.pdf), so one organizational fee in INCITS seats unlimited corporate voters outnumbering nations that accredit universities, ministries, and independent specialists. At SC 22, Clause 1.3.1.3 restores parity with one equal vote per country. On November 17, 2026 at B&uacute;zios, WG21 plenary voted 41 in favor, 90 opposed, and 20 abstaining against the eleven removal comments in [`cplusplus/papers#2948`](https://github.com/cplusplus/papers/issues/2948). Plenary then voted 89 in favor, 15 opposed, and 23 abstaining in [`cplusplus/papers#2950`](https://github.com/cplusplus/papers/issues/2950) to pursue a restricted subset of [P4451R0](https://isocpp.org/files/papers/P4451R0.pdf), merged as `P4451R2` for SC 22's second C++26 DIS ballot under Clause 2.6.4.

From C++11 through C++23, every C++ DIS and FDIS ballot passed unanimously because WG21 staged contested designs in Technical Specifications first ([SD-4](https://isocpp.org/std/standing-documents/sd-4-wg21-practices-and-procedures)) and kept corporate-specific interfaces inside optional library headers such as `<memory_resource>` ([P4420R0](https://isocpp.org/files/papers/P4420R0.pdf), [P4509R0](https://isocpp.org/files/papers/P4509R0.pdf)). That buffer vanished after WG21 grew past 250 attendees ([P2274R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2274r0.pdf)) and [P2900R14](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2900r14.pdf) placed core-language contract syntax directly into the C++26 Working Draft without a Technical Specification.

To revise `P2900R14` at B&uacute;zios while preserving existing deployment models in Bloomberg LP's Basic Development Environment (`bloomberg/bde`), `P4451R2` had to satisfy four constraints at the same time:

1. **Unlabeled `pre(x)` stays implementation-defined to support continuing `observe` checks.** In [`bsls_review.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_review.h#L356-L403) (`#ifdef BSLS_ASSERT_USE_CONTRACTS`, [P1487R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1487r0.txt)), staged checks log violations and continue execution in production. On November 20, 2026, a joint Evolution and Library Evolution session preserved that unlabeled default by voting 16-11-5-20-51 against requiring explicit labels on every assertion in Ville Voutilainen's [D4489R0](https://isocpp.org/files/papers/D4489R0.html) ([`cplusplus/papers#2959`](https://github.com/cplusplus/papers/issues/2959)).
2. **Enforced checks retain exception-throwing violation handlers.** Across 2.14 million lines of BDE unit tests reported in [P3336R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3336r0.pdf), [`bsls_asserttest.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_asserttest.h#L540-L554) verifies preconditions in-process by throwing `AssertTestException` from a custom handler, matching the narrow-contract `noexcept` policy from [N3279](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2011/n3279.pdf) and [P3155R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3155r1.pdf).
3. **Guaranteed checks use C++29 label syntax rather than dedicated core tokens.** Aborting production checks in [`bsls_assert.h`](https://github.com/bloomberg/bde/blob/426e75819cbb4d974e0a002a5269f2d9e66d94ba/groups/bsl/bsls/bsls_assert.h#L1692-L1702) (`#ifdef BSLS_ASSERT_USE_CONTRACTS`) align with C++29 `P3400R5` labels on [P3850R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3850r1.pdf)'s roadmap. Earlier in January 2026, Evolution rejected Romania's `RO 2-056` core `pre!` syntax in [P3911R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3911r2.html) by 8 to 25 ([`cplusplus/papers#2536`](https://github.com/cplusplus/papers/issues/2536)), and `P4451R2` Section 2.1 likewise rejected `pre!(x)`.
4. **B&uacute;zios plenary barred unqualified label lookup.** After `P4451R0` failed to gain plenary consensus with unqualified lookup at 74-26-26 in `cplusplus/papers#2950`, Evolution forwarded `P4451R0` using ordinary C++ name lookup alone by 20-29-10-1-0 to address France's `FR03-052` within two days.

Inside `P4451R2`, the paper's author documented the strain of those combined constraints with direct candor. In Section 2.9, `P4451R2` states that *"if the committee is going to decide to do what we have actual consensus for, this paper should not be adopted."* In Section 6, `P4451R2` describes pulling a piece of C++29 `P3400R5` forward for *"questionable reasons"* as *"a better option than holding up the entire Contracts facility."* Examining the normative diff merged in `cplusplus/draft#9418` shows that every one of the seven resulting specification defects follows directly from those four constraints.

## 2. Core Grammar Coupling and Template Restrictions

Merging `P4451R2` in `cplusplus/draft#9418` added subclause `[basic.contract.control]` alongside grammar updates in `[dcl.contract.func]` and `[stmt.contract.assert]`:

```cpp
// Added in [basic.contract.control] and [contracts.syn] (cplusplus/draft#9418):
// assertion-control-specifier: < id-expression >
#include <contracts>

int clamp_index(int i, int bound)
    pre<std::contracts::controls::enforced>(i >= 0 && i < bound);
```

Because Constraint 1 preserved `ignore` and `observe` on plain `pre(x)` in `[basic.contract.eval]`, every unlabeled assertion in C++26 still permits execution to continue past a failed precondition into undefined behavior ([P4043R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4043r0.html), [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf)). Meanwhile, adding `<id-expression>` under Constraints 3 and 4 created two immediate core-language defects:

- **Defect 1: Core function declarations now depend on a standard library header.** Under `[basic.contract.control]` paragraph 2, the `id-expression` is resolved by ordinary name lookup and must denote `std::contracts::controls::enforced` declared in `<contracts>`. Whereas `noexcept`, `constexpr`, and plain `pre(x)` parse as standalone core language constructs, every header file that declares an `enforced` precondition or postcondition must `#include <contracts>` or `import std;` (`D4489R0`). Low-level and freestanding headers must parse library declarations solely to write a core precondition.
- **Defect 2: Generic templates are restricted to non-dependent enforcement.** `[basic.contract.control]` paragraph 2 specifies: *"The id-expression shall not be type-dependent or value-dependent and shall denote `std::contracts::controls::enforced`."* In C++11 and C++20, `noexcept(expr)` and `explicit(expr)` accept value-dependent constant expressions so generic library templates can compute guarantees from template traits. `P4451R2` rejects template policy parameters inside `pre<...>`:

```cpp
template<class T, class Policy>
void process(T const& x)
    noexcept(Policy::is_nothrow)              // valid C++11: value-dependent bool
    pre<Policy::contract_mode>(x.is_valid()); // ill-formed in C++26: dependent id-expression
```

Supporting both enforced and implementation-defined modes in a generic library forces authors to duplicate entire function declarations behind preprocessor macros or mutually exclusive `requires` clauses.

## 3. Throwing Enforcement, Duplicate Checks, and Inline-Namespace ABI Drift

Tracing `P4451R2` from parsing into evaluation and linking exposes three further defects across `[basic.contract.eval]`, `[dcl.contract.func]`, and `[contracts.syn]`:

- **Defect 3: `"Terminating"` assertions still throw exceptions across callers.** `[basic.contract.control]` defines an `enforced` assertion as a *"terminating contract assertion"*, and `[basic.contract.eval]` requires a *"terminating semantic"* (`enforce` or `quick_enforce`). Under `P2900R14` and `P4451R2` Section 2.2, however, `enforce` terminates only when the installed contract-violation handler returns normally. On any function not marked `noexcept`, a custom violation handler can throw an exception to satisfy Constraint 2's in-process unit-test harness (`bsls_asserttest.h`). Callers and optimizers still face stack unwinding from failed `enforced` preconditions, leaving narrow-contract `noexcept` hardening unresolved across standard library APIs (`P3155R1`).
- **Defect 4: Caller-side emission evaluates predicates twice and leaves ODR relink hazards open.** Because C++26 omits contract evaluation modes from mangled function names, guaranteeing `enforced` checks when a callee translation unit is compiled with ignore flags pushes compilers toward caller-side check emission (`P4451R2` Sec. 4). When both caller and callee translation units check contracts, a single call evaluates an `enforced` precondition twice (`P4451R2` Secs. 2.8, 4; `P4334R0`), doubling predicate runtime cost and observable side effects. For mixed-flag relinking across precompiled objects, `P4451R2` Section 2.3 recommends *"doing nothing"* rather than diagnosing the One-Definition Rule mismatch.
- **Defect 5: `[contracts.syn]` omits the inline namespace needed for C++29 ABI compatibility.** As documented in `D4489R0`, `P4451R2` Section 2.4 stated that the placeholder declaration for `enforced` should reside inside an unspecified inline namespace within `std::contracts::controls` so replacing that placeholder type with a concrete C++29 `P3400R5` label class would avoid cross-translation-unit ODR collisions. Yet the `<contracts>` synopsis merged in `cplusplus/draft#9418` (approved 9-0-0 by Library Working Group in `cplusplus/papers#2950`) places `enforced` directly inside `namespace controls`:

```cpp
// Merged in [contracts.syn] (cplusplus/draft#9418):
namespace std::contracts {
  namespace controls {
    inline constexpr /* unspecified */ enforced = /* unspecified */;
  }
}
```

Freezing `std::contracts::controls::enforced` without an inline namespace locks its symbol scope into C++26 ABIs before `P3400R5` settles label types for C++29.

## 4. Feature-Test Macro Inversion and Unimplemented Compiler Backends

Two final defects in `P4451R2` affect preprocessor feature detection (`[cpp.predefined]`) and toolchain readiness:

- **Defect 6: Post-DIS `__cpp_contracts` values collide with C++29 feature ordering.** Before B&uacute;zios, C++29 virtual-function contracts ([P3097R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3097r3.pdf)) had already raised `__cpp_contracts` to `202606L` in the Working Draft. Merging `P4451R2` raised `__cpp_contracts` to `202612L` (`202611L` in `__cpp_lib_contracts`), placing a C++26 macro above both C++26 `__cplusplus` (`202603L`) and C++29 `P3097R3`. In the public [`cplusplus/draft#9418` review thread](https://github.com/cplusplus/draft/pull/9418#discussion_r4659916927), `P4451R2`'s author noted that *"we didn't discuss the point that this c++26 feature would be moved after a c++29 feature"* and *"we also have never bumped a feature test macro after the dis"*, while the Core Working Group chair confirmed *"The issue was not mentioned in CWG."*
- **Defect 7: Core grammar and caller-side checks ship ahead of Clang, EDG, and MSVC.** Rewritten from `P4451R0` to `P4451R2` between November 17 and November 19, 2026, caller-side `enforced` checking runs only in an experimental GCC branch (`P4451R2` Sec. 4). As `P4451R2` Section 4 notes, Clang and EDG's C-generating backend check assertions only inside the callee, and MSVC has yet to implement `P4451R2`, adding late core-language work to the maintenance load reported by twenty-nine compiler and library maintainers in [P3962R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3962r0.pdf).

| Defect | C++26 Draft Location (`#9418`) | Governing Constraint | Technical Review Question Under Directives Clause 2.6.2 |
|---|---|---|---|
| 1. Header coupling | `[basic.contract.control]` p2 | Ordinary lookup (`#2950`) | Should a core precondition declaration require including `<contracts>` or `import std;`? |
| 2. Fixed template mode | `[basic.contract.control]` p2 | Pre-`P3400R5` placeholder | Should C++26 ship `pre<...>` while rejecting dependent template policy parameters? |
| 3. Throwing enforcement | `[basic.contract.eval]` p3 | `bsls_review.h` and `bsls_asserttest.h` | Does `enforced` resolve safety and `noexcept` concerns while custom handlers still throw and plain `pre(x)` still continues? |
| 4. Duplicate evaluation | `[dcl.contract.func]` | Unmangled function symbols | Are duplicate caller-callee evaluations and undiagnosed mixed-flag relinks acceptable in C++26? |
| 5. Unscoped ABI symbol | `[contracts.syn]` | Rapid library wording pass | Does declaring `enforced` outside an inline namespace block `P3400R5` ABI evolution in C++29? |
| 6. Macro version order | `[cpp.predefined]` | Post-DIS insertion after `P3097R3` | Should C++26 ship a `__cpp_contracts` value higher than both C++26 `__cplusplus` and C++29 virtual contracts? |
| 7. Toolchain coverage | Implementation (`P4451R2` Sec. 4) | Two-day B&uacute;zios specification | Should `ISO/IEC 14882` freeze caller-side enforcement before Clang, EDG's C backend, and MSVC implement it? |

## 5. Subtractive Ballot Review Protects Mature C++26 Features

Under [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/) Clauses 1.3.1.3 and 1.12.1, WG21 reports to SC 22, and sovereign National Bodies hold ultimate responsibility for `ISO/IEC 14882`. At the DIS enquiry stage (Clauses 2.6.2 through 2.6.5), National Body review operates as a subtractive quality gate: comment resolution narrows or removes contested text rather than designing new C++29 architectures, so pulling an unready facility prevents permanent ABI and grammar lock-in.

WG21 proved at Kona in November 2025 that removing a contested feature protects the C++26 schedule rather than delaying it. After six National Bodies requested removing [P2786R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2786r13.html) trivial relocation on `N5028` and major compiler implementers reported in [N5031](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5031.pdf) that they could not support that specification, Kona plenary adopted [P3920R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3920r0.html) by 80-5-28 to defer relocation to C++29. Pulling that unready feature kept C++26 static reflection ([P2996R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2996r13.html)), linear algebra ([P1673R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/p1673r13.html)), core `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)), and `async_scope` ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)) on track ([P4184R0](https://isocpp.org/files/papers/P4184R0.pdf)).

`SD-4` states the underlying engineering principle directly: *"Once a feature is in an IS, it is essentially cast in stone and much more difficult to update with breaking changes. WG21 has never adopted a TS or white paper into the IS without significant change."* Although `SD-4` elsewhere labels revisited ballot comments *"out of harmony"*, Directives Clause 2.6.4 explicitly tasks every National Body with verifying whether a revised DIS resolved first-DIS technical objections, backed by the three-level appeal chain to SC 22, JTC 1, and the Technical Management Board. Deferring an unfinished facility preserves mature consensus work on schedule, whereas publishing an unimplemented, ABI-constrained grammar locks its defects into `ISO/IEC 14882` permanently.

## Conclusion

The seven defects in `P4451R2` follow directly from an over-constrained design space rather than editorial oversight. Answering `FR03-052` in forty-eight hours had to preserve continuable `pre(x)` (`bsls_review.h`), throwing violation handlers (`bsls_asserttest.h`), and partial angle-bracket lookup ahead of C++29 `P3400R5`. That combination coupled core declarations to `<contracts>`, rejected dependent template policies, retained stack unwinding and duplicate evaluations, dropped `P4451R2`'s inline-namespace ABI guard, inverted `__cpp_contracts` macro ordering, and outpaced Clang, EDG, and MSVC implementations. Following Kona's `P3920R0` precedent lets `P2900`, `P3400`, and non-throwing enforcement mature together with multi-compiler experience for C++29 while C++26 ships its proven consensus features on one international standard.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). The C++ Alliance employs Mungo Gill, whose earlier Bloomberg LP work through early 2025 appears in cited public papers.

The author co-authored contract-checking papers [P4306R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4306r1.pdf), [P4308R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4308r1.pdf), [P4318R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4318r1.pdf), and [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf), and authored WG21 governance and historical analyses in [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf), [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf), [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf), and [P4509R0](https://isocpp.org/files/papers/P4509R0.pdf).

One limitation of this analysis is that National Body mirror-committee deliberations and internal corporate discussions are private; every technical and procedural claim in this paper rests strictly on public working-draft pull requests, public issue trackers, published WG21 papers, and public source repositories.

This paper accompanies [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf), [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf), [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf), and [P4509R0](https://isocpp.org/files/papers/P4509R0.pdf).

Methodology: Normative wording changes in [`cplusplus/draft#9418`](https://github.com/cplusplus/draft/pull/9418), issue records in [`cplusplus/papers#2948`](https://github.com/cplusplus/papers/issues/2948), [`#2950`](https://github.com/cplusplus/papers/issues/2950), and [`#2959`](https://github.com/cplusplus/papers/issues/2959), [D4489R0](https://isocpp.org/files/papers/D4489R0.html), pinned commit `426e7581` in [`bloomberg/bde`](https://github.com/bloomberg/bde), and linked ISO Directives and WG21 papers were inspected and verified on December 9, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

