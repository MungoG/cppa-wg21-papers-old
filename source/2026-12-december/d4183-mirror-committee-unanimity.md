---
title: "Unanimity Rules in Mirror Committees Magnify Corporate Headcounts"
document: P4183R0
date: 2026-12-05
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Inside WG21, one corporate fee in INCITS seats unlimited voting engineers. At SC 22, ISO balances those room headcounts by giving every participating country one equal vote. When a national mirror committee requires internal unanimity before recommending Approve or Disapprove to its National Body, one dissenting seat blocks a clear majority recommendation and shifts the country toward Abstain, shrinking the counted ISO vote pool and magnifying the remaining votes.

## Revision History

### R0: December 2026

- Initial version.

## Introduction

After National Bodies rejected the C++26 Draft International Standard in October 2026, Herb Sutter's [P4454R0](https://isocpp.org/files/papers/P4454R0.pdf) asked why a draft that passed WG21's March 2026 Croydon plenary 114 to 12 failed at [ISO/IEC JTC 1/SC 22](https://www.iso.org/committee/45202.html). Sutter noted that National Bodies "voted Abstain even after a large majority of the NB's own technical experts asked it to Approve," and Option F proposed investigating a move into ANSI/INCITS or a foundation so "all experts would be equal." Earlier governance papers examined [standing-document rules in P4130R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4130r0.pdf) and [subgroup polling incentives in P4195R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4195r1.pdf) under [SD-4](https://isocpp.org/std/standing-documents/sd-4-wg21-practices-and-procedures). Understanding why WG21 room tallies diverge from SC 22 ballots also requires tracing how unlimited corporate representation inside WG21 interacts with unanimity customs inside national mirror technical committees.

## Corporate Headcounts in WG21 Versus Sovereign Ballots at SC 22

Representation works differently inside WG21 than it does at SC 22. Inside WG21 subgroups and Saturday plenaries, [every attendee in the global directory casts an individual vote per N4957](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/n4957.pdf). Through organizational membership in the InterNational Committee for Information Technology Standards, abbreviated INCITS, a company pays one annual fee and seats unlimited voting engineers inside WG21 rooms up to its travel and payroll budget. Even though INCITS tallies only one vote per member company on its own domestic US ballots, inside WG21 rooms one company's fifteen engineers outvote five entire smaller nations three to one.

At SC 22, [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/) equalizes that payroll gap. Regardless of the headcount a country or corporation sends to WG21 meetings, each participating National Body, abbreviated P-member, casts one sovereign ballot: positive, negative accompanied by technical comments, or abstention. Observing members, abbreviated O-members, may also vote, and their negative votes enter the overall negative ceiling. A Draft International Standard or Final Draft International Standard passes only if two ratios hold at the same time:

1. At least two-thirds of counted Yes-or-No P-member votes are positive.
2. At most one-quarter of all counted Yes-or-No votes are negative.

Abstentions are a completely valid sovereign choice: casting Abstain satisfies a P-member's obligation to participate in SC 22 ballots, and the Foreword to the Directives encourages National Bodies to abstain when national consensus or expert input is absent. When ISO computes the two approval ratios, however, "Abstentions are excluded when the votes are counted." Every P-member that casts Abstain drops out of both denominators, handing a larger share of the outcome to the countries that cast Yes or No.

| October 2026 C++26 DIS Criterion | Yes Votes | No Votes | Abstaining or Uncast P-Members | Counted Pool | Result | ISO Bar |
|---|---:|---:|---:|---:|---:|---|
| P-member approval share | 12 | 8 | 11 of 31 | 20 | 60.0% Yes | >= 66.7% Yes |
| Total negative-vote ceiling | 13 | 9 | 11 of 31 | 22 | 40.9% No | <= 25.0% No |

*Table 1: October 2026 C++26 Draft International Standard tallies from [Robert Seacord's ballot report](https://www.linkedin.com/posts/robertseacord_balloting-has-completed-for-c26-unfortunately-activity-7519795140887035918-5PWL) against the [31-P-member SC 22 roster](https://www.iso.org/committee/45202.html), following the [2025 Committee Draft consultation in N5028](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5028.pdf).*

## How Mirror-Committee Unanimity Hands Leverage Back to Large Delegations

How a country forms its ISO vote is strictly that nation's sovereign business. In most P-member countries, the C++ mirror technical committee advises the National Standards Body rather than casting the ISO ballot itself. The national secretariat and governance boards weigh that technical advice alongside industry, defense, government, and commercial stakeholders, and remain free to overrule the panel or abstain.

A distortion arises one step earlier when a mirror committee inherits an internal custom requiring **100% unanimity** before recommending Approve or Disapprove, reporting "no consensus" whenever one expert dissents. In an early panel of two or three close colleagues, unanimity kept a 1-to-1 split from appearing settled. Now that WG21 exceeds 250 attendees and multinational employers span multiple countries, eight-to-twelve-seat panels face three structural problems under unanimity:

1. **One seat cancels the rest of the mirror committee.** An organization that already cast ten or fifteen individual votes inside WG21 plenaries through INCITS needs only **one** aligned seat on another country's mirror committee to block an 11-to-1 or 7-to-1 technical recommendation. Domestic unanimity lets a single holdout neutralize that nation's other C++ specialists and shrink the active ISO vote pool.
2. **The National Body loses visibility into its own experts.** A National Standards Body weighing defense, government, and commercial interests needs to know whether its C++ specialists split 6-to-6 or 11-to-1, and why the lone dissenter objected. Reporting both 11-to-1 and 6-to-6 as "no consensus" hides the technical majority instead of forwarding both the majority recommendation and the written dissent.
3. **Refusing compromise pays off and weakens comment leverage.** Pre-vote negotiation works only when both sides prefer middle ground to the fallback. When one dissent triggers a "no consensus" report that shifts a National Body toward Abstain, holding out beats compromising whether 10 of 11 experts wanted to Disapprove or Approve. During the 2025 Committee Draft round, [over twenty National Body comments on Contracts in P4043R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4043r0.html) yielded minor API edits while requests for guaranteed checks went unadopted; by contrast, counted October 2026 negative votes required WG21 to reopen C++26 at B&uacute;zios and adopt [P4451R2](https://isocpp.org/files/papers/P4451R2.pdf) because "Every attempt shall be made to resolve negative votes."

## What ISO Consensus Means in the Directives

Each National Body sets its own mirror-committee rules outside WG21's remit. Where a mirror committee's unanimity custom grew out of reading the word *consensus* as *unanimity*, [ISO/IEC Directives, Part 1](https://www.iso.org/sites/directives/current/consolidated/) defines the term differently: adjacent to Foreword 0.7(c) on abstaining for "a lack of national consensus or Expert input," Foreword 0.7(b) points to Clause 2.5.7 and ISO/IEC Guide 2:

> "consensus": general agreement, characterized by the absence of sustained opposition to substantial issues by any important part of the concerned interests and by a process that involves seeking to take into account the views of all parties concerned and to reconcile any conflicting arguments
>
> NOTE Consensus need not imply unanimity.

Below that note, Clause 2.5.7 adds that when an objection is not sustained by an important part of the concerned interest, leadership registers the opposition in the minutes and continues the work. Even when sustained opposition exists, Clause 2.5.7 states: "However, a sustained opposition is not akin to a right to veto." Forwarding a mirror committee's majority advice alongside any written dissent gives the National Body full information without turning one seat into a veto.

## Conclusion

WG21 plenaries count corporate badges in the room; SC 22 ballots count sovereign nations. Each National Body decides for itself how to weigh its mirror committee's advice and when to cast Approve, Disapprove, or Abstain. A 100% unanimity rule inside an advisory mirror committee lets one dissenting seat erase an 11-to-1 technical signal, shrinking the SC 22 vote pool and amplifying the corporate headcounts that already dominate WG21 rooms. Recognizing that dynamic clarifies one reason WG21 polls and ISO ballots diverge, without asking WG21 or any National Body to surrender any autonomy.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author co-authored [P4334R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4334r0.pdf) arguing against shipping P2900 Contracts in C++26, and authored or co-authored WG21 governance analyses in [P4130R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4130r0.pdf) and [P4195R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4195r1.pdf), while post-DIS governance options and observations on National Body Abstain votes appear in [P4454R0](https://isocpp.org/files/papers/P4454R0.pdf).

One limitation of this analysis is that domestic mirror-committee procedures and deliberations are private to each National Body; this paper examines unanimity-or-abstain incentives conditionally rather than claiming why specific countries abstained in October 2026, and public tallies remain subject to the formal SC 22 secretariat report.

This paper accompanies [P4184R0](https://isocpp.org/files/papers/P4184R0.pdf) and [P4420R0](https://isocpp.org/files/papers/P4420R0.pdf).

Methodology: Primary ISO Directives and WG21 texts were inspected and verified on December 5, 2026.

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.
