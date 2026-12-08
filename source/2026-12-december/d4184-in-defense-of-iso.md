---
title: "In Defense of ISO"
document: P4184R0
date: 2026-12-06
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

In October 2026, National Bodies disapproved the first C++26 Draft International Standard (DIS). In response, [P4454R0](https://isocpp.org/files/papers/P4454R0.pdf) proposed investigating an exit from ISO (Section 4.2, three of five columns, footnote omitted):

| Option | What WG21 does | What it really means |
|---|---|---|
| F. Option E + investigate making all experts equal by moving into an open NB (ANSI) or LF | Option E + investigate continuing work within one NB (ANSI/INCITS) or Linux Foundation (LF) - ANSI/INCITS and LF allow international participation, so our membership & structure can be unchanged - but all experts would be equal, with no individuals made more powerful by membership in smaller voting blocs | + The "we want to reduce the power asymmetry of small groups of individuals being able to veto consensus and distract from doing our technical work" plan |

Those "smaller voting blocs" are the sovereign National Bodies of [ISO/IEC JTC 1/SC 22](https://www.iso.org/committee/45202.html), which oversees WG21. One vote per country at SC 22 balances unlimited single-employer seats inside WG21 rooms.

Leaving ISO harms C++ and fractures one global standard. Disapproving an unfinished draft reflects ISO rules working as designed. Updating [SD-4](https://isocpp.org/std/standing-documents/sd-4-wg21-practices-and-procedures) inside ISO protects multi-year consensus work such as `std::linalg` and core `std::execution`.

## Revision History

### R0: December 2026

- Initial version.

## Introduction

National Bodies are the constitutional principals of ISO, and WG21 serves SC 22 under [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/). Companion papers [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf) and [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf) examine mirror-committee unanimity and corporate codebase constraints.

From C++98 through C++23, standards passed publication ballots when WG21 was smaller and disputed major features matured in Technical Specifications first. Once WG21 grew past 250 attendees across parallel rooms, informal procedures written for 20-person working groups strained National Body oversight.

## The ISO Ballot Worked as Designed

P4454R0 Section 1.2 states that objections never led anyone to campaign against a DIS, and Section 2.3 credits one founder's outreach with reversing the ballot. Yet P4454R0 Footnote 4 records that unlobbied WG21-participating National Bodies cast the first negative DIS votes on their own. Under Directives Clauses 2.6.1 through 2.6.5 and 2.7.1, every National Body may vote Approve or Disapprove with technical reasons. Under Foreword 0.7(c), casting Abstain fulfills a P-member's participation duty when national consensus or expert input is absent.

P4454R0 Section 2.1 tests WG21 polls by counting one vote per company. That test projects US corporate membership onto nations that accredit universities, ministries, and independent specialists. P4454R0 Section 2.3 also questions votes from non-attending National Bodies, yet Clause 1.7.1 grants every National Body an enquiry vote regardless of WG21 status. Under Clause 2.6.4, disapproving a revised DIS when technical objections remain unresolved is ISO's intended safeguard.

SD-4 omits the three-level appeal chain to SC 22, JTC 1, and the Technical Management Board in Directives Clause 6. It labels revisited ballot comments "out of harmony" with the ISO Code and warns that regular escalation "erodes their credibility." It cuts off plenary objections at 5pm the evening before closing plenary and quotes "Accept group decisions" without the Directives' consensus definition (2.5.7) or appeal rights.

SD-4 itself explains why disputed features belong in a Technical Specification or white paper first: "Once a feature is in an IS, it is essentially cast in stone and much more difficult to update with breaking changes. WG21 has never adopted a TS or white paper into the IS without significant change." Deferring an unready feature costs nothing, while publishing an ABI-locked defect is permanent. Option D in P4454R0 also calls [P3911R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3911r2.html) low-risk in Footnote 6 despite an 8 to 25 EWG rejection (9 neutral). It cites "Darius Nea&#x021B;u et al." without noting shared co-authorship.

Options E and F trade WTO Technical Barriers to Trade safeguards (Foreword 0.2) and ISO copyright (Clause 2.10) for fee-based control. P4454R0 Section 3.2 warns that splitting into a "Creator's C++" and a "Committee's C++" is the worst outcome. Leaving ISO invites that exact split.

## Case Study: Mature Infrastructure vs. Late Additions

Multi-year library and concurrency infrastructure shows how WG21 consensus succeeds when designs earn stability before feature freeze.

| C++26 Feature | Design & Implementation Base | Post-Adoption & DIS Record |
|---|---|---|
| `std::linalg` ([P1673R13](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/p1673r13.html)) | `mdspan` and multi-decade BLAS history ([P1417R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1417r0.pdf)); R0-R13, adopted Nov 2023 | Routine cleanups ([P3050R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3050r3.html), [P3222R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3222r1.html), [P3371R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3371r5.html)); zero B&uacute;zios removal comments |
| Core `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) | Four-concept zero-allocation model; [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec) and `libunifex`; R0-R10, adopted Jun 2024 | Focused fixes ([P3564R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3564r0.html), [P3481R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3481r5.html), [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html)); zero B&uacute;zios removal comments |
| `async_scope` ([P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html)) | Structured concurrency lifetimes; R0-R11, adopted Jun 2025; `libunifex` and `stdexec` | Integrated cleanly as scope infrastructure; zero B&uacute;zios removal comments |
| `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)) | Missed C++26 freeze; forwarded via April/May telecons and adopted Jun 2025 | 29 issue subsections ([P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html)), [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), and ballot allocator patch ([P4453R1](https://isocpp.org/files/papers/P4453R1.html)) |
| Contracts ([P2900R14](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2900r14.pdf), [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf)) | Skipped TS or whitepaper staging (`SD-4`) | Unresolved CD and DIS removal comments (audited in [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf)) |

In [P4453R1](https://isocpp.org/files/papers/P4453R1.html), Ireland's IE-133 comment states directly: "The earlier version, P2300R10, had none of these issues." Its lead author documented remaining issues transparently in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) and [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html). Even so, ongoing DIS-stage rewrites show `task` has not matched the maturity of `P1673R13`, `P2300R10`, or `P3149R11`. Portable GPU and library primitives require one global `ISO/IEC 14882` standard, not an all-or-nothing ballot holding finished work behind unready additions.

## Aligning SD-4 Within ISO

When ISO/IEC JTC 1/SC 29/WG 11 (MPEG) outgrew informal single-room procedures in 2020, ISO modernized its working groups inside JTC 1 instead of leaving ISO. SD-4 still appoints subgroup chairs with "no fixed term" and forms a "by-invitation" Direction Group. Those customs depart from Directives 1.12.1 on fixed terms and 1.13 on committee-authorized advisory terms of reference. Four updates inside WG21's own remit align SD-4 with ISO rules without touching domestic National Body governance:

1. **Align *Ballots and comments* and *Consensus* with ISO Directives.** Remove "out of harmony" labels, credibility penalties, and the 5pm plenary cutoff, and note Clause 6 appeal rights alongside Foreword 0.7(c).
2. **Allow unattributed trade-off summaries under *Other topics*.** Update *Protected materials* exception (a) to include concise pros and cons beside poll tallies. Wikis, reflectors, and minutes stay password-protected.
3. **Require co-authorship disclosure in *Proposals and papers*.** Require options and summary papers to disclose when their author co-authors a cited option.
4. **Enforce maturity staging for contested designs.** Apply SD-4's Technical Specification or whitepaper gate when major features draw sustained objections or arrive past feature freeze.

## Conclusion

ISO's DIS ballot protects global portability and stops permanent ABI defects before publication. Staying inside ISO keeps `std::linalg`, core `std::execution`, and `async_scope` on one international standard while Clause 2.6.4 resolves unfinished work. Aligning SD-4 with ISO Directives preserves both technical quality and national parity.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author co-authored [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf) on C++26 Contracts and authored or co-authored WG21 governance analyses in [P4130R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4130r0.pdf) and [P4195R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4195r1.pdf).

One limitation of this analysis is that only public ISO Directives, WG21 papers, and published ballot summaries are cited, whereas National Body mirror-committee deliberations remain private.

This paper accompanies [P4183R0](https://isocpp.org/files/papers/P4183R0.pdf) and [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf).

Methodology: Linked ISO Directives and WG21 documents were inspected and verified on December 6, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.
