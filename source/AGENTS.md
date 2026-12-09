# WG21 Paper Style Rules

Rules for drafting and revising papers in `source/`.

## Formatting and Boundaries

- **ASCII only:** Represent diacritics in personal names with HTML character references, preferring named entities (e.g., `Dietmar K&uuml;hl`, `Micha&lstrok; Dominiak`) over numeric ones.
- **Single dashes only:** Use single hyphens (`-`) for dashes. Never use em dashes, en dashes, or double hyphens (`--`) in prose.
- **URLs with parentheses:** Wrap any markdown link URL containing literal `(` or `)` characters in angle brackets: `[text](<url>)`.
- **No git operations:** Leave all git commands to the user.
- **Keep out of `archive/`:** Do not read, write, or modify any file in `archive/`.

## Front Matter

Begin every paper with these six YAML fields and do not invent extra fields:

```yaml
---
title: "Paper Title"
document: P0000R0
date: YYYY-MM-DD
intent: info
audience: SG1, LEWG
reply-to:
  - "Author Name <author@example.com>"
---
```

- `title`: double-quoted string.
- `document`: unquoted paper number (`PxxxxRx`, or `DxxxxRx` for unpublished drafts).
- `date`: unquoted ISO 8601 date.
- `intent`: unquoted, `info` or `ask`.
- `audience`: unquoted comma-separated target audience.
- `reply-to`: YAML list of double-quoted `"Name <email>"` entries.

## Structure and Abstract

Follow the December paper layout: `## Abstract`, optional `## Revision History`, `## Introduction` (or `## 1. Introduction`), body sections, `## Conclusion`, `## Disclosure` at the end, and optional `## Acknowledgments`. Do not include a `## References` section.

- **Abstract:** Open with one standalone sentence - the brutal summary - without citations, paper numbers, or hedging. Follow it after a blank line with one short paragraph framing the context and finding (or the specific request for `ask` papers). Keep bullet lists and rhetorical questions out of the abstract.
- **Disclosure:** Place `## Disclosure` after the conclusion. For `info` papers, open with `"The author provides information and serves at the pleasure of the committee."` (or plural `"The authors..."`) and close with `"This paper asks for nothing."` on its own line.

## Citations and Links

- **Inline hyperlinks only:** Cite WG21 papers, working draft sections, issues, and external sources with inline markdown links directly in prose (e.g., `[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)`). Do not use `<sup>[N]</sup>` footnotes or a separate `References` section.
- **Revision suffixes:** Include the revision suffix on paper numbers in prose (`P2300R10`), except when referring to a paper series generically (`P2300`).
- **Canonical URLs:** Prefer canonical `open-std.org` URLs for published WG21 papers and `isocpp.org` for pre-mailing drafts over `wg21.link` shorteners. Verify paper numbers, titles, authors, and dates against each linked document's own front matter.

## Prose and Tone

- **American English by default:** Preserve British or Irish English only when a file already uses it consistently (such as sole-author papers by Mungo Gill).
- **Clear, formal prose:** Write in plain, direct English accessible to ESL readers - no contractions, no filler transitions, no missing objects on transitive verbs, and no ambiguous prepositional attachments.
- **Colon capitalization (CMOS 18th ed.):** Capitalize the first word after a colon only when a complete sentence follows (except C++ identifiers and verbatim quotes); keep fragments, lists, and label bullets lowercase.
- **Neutral committee tone:** Present options as choices rather than predetermined outcomes, and avoid politically charged or structurally mismatched analogies.

## Code Examples

- Keep fenced code blocks at or under 90 characters per line (except Mermaid diagrams, which are never rewrapped). Break long C++ signatures, template lists, and chained pipes (`|`) at natural boundaries with 4-space continuation indent.
- Use one comment style per block (all sentences or all lowercase fragments), and align consecutive trailing `//` comment columns.
