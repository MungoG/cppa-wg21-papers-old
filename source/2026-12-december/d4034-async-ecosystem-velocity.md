---
title: "Async, Networking, and Package Ecosystems: Empirical Library Velocity Across Fifteen Languages"
document: P4034R0
date: 2026-11-30
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
page-break-before:
  - evidence-and-references
  - table-2-new-rust-crates-by-year
  - table-4-async-features-in-five-other-languages
  - table-6-c-package-catalogues
---

## Abstract

Across fifteen programming languages, library ecosystems accelerate only when standard networking, one settled async contract, and low-friction package distribution operate together - a three-substrate floor that C++ lacks while its curated registries decelerate.[*](#table-1-what-each-registry-counts) Can a C++ developer install an HTTP client and `co_await` a reply without a custom build script or callback adapter?

## Revision History

### R0: December 2026

- Initial empirical report covering fifteen programming language ecosystems and their async, networking, and package distribution trajectories.

## Getting a library into a C++ build

C++ accounts for 24.3% of respondents in the 2026 Stack Overflow Developer Survey and 1,701,552 repositories in GitHub Octoverse 2025, yet 56.5% of respondents in the 2026 ISO C++ Developer Survey compile third-party source directly inside their own build and 33.3% use Git submodules, after 81.9% cited managing library dependencies as a pain point in 2024.[*](#developer-surveys) Even a header-only library can leave a team chasing compatible versions and build flags.

`vcpkg` (2,877 ports) and `Conan Center` (1,983 recipes) kept growing after C++20 standardized coroutines, but at a decelerating pace - from roughly 274 to 220 ports per year in `vcpkg` and from roughly 199 to 105 recipes per year in `Conan Center`. Their catalogues miss libraries shared as source unless someone maintains a port or recipe.[*](#table-6-c-package-catalogues) Without a shared networking and dependency floor, strangers' libraries do not compose at the application layer: across 2026 official AI and protocol SDK rosters from Model Context Protocol, OpenAI, and Anthropic, C++ is absent while languages with standard HTTP/TLS and low-friction package tooling appear across the board.[*](#table-3-typescript-javascript-and-java)

## What changed in other languages

Rust already had `std::net` and `crates.io` when `async`/`.await` stabilized in November 2019 and `tokio` 1.0 shipped in December 2020. Libraries return distinct types implementing one `Future` trait, so callers can write `TcpStream::connect(addr).await` and compose atop shared vocabulary crates such as `serde` (145,933 reverse dependencies), `tokio` (85,556), and `http` (9,576). Annual crate additions rose nearly sevenfold from a 2015-2018 average of 4,928/year to 34,424/year in 2021-2025, though those counts include crates unrelated to networking.[*](#table-2-new-rust-crates-by-year)

TypeScript made type definitions for JavaScript libraries easy to install via `@types` on `npm` alongside `async`/`await`. `npm` itself was already scaling before JavaScript gained `await`, and Maven Central gained an async `HttpClient` in Java 11 while also absorbing projects from JCenter's closure. Package counts alone cannot isolate how much growth came from async, yet in each case standard or de facto networking, one async contract, and accessible package tooling operated together.[*](#table-3-typescript-javascript-and-java)

Five falsification cases show that async syntax alone produces zero immediate velocity surge when no missing substrate is unlocked. PyPI's percentage growth cooled when `asyncio` (2014) and `async`/`await` (2015) shipped during the Python 2-to-3 split, surging only later on ML/AI demand; Dart had `dart:io` and `async`/`await` for nearly four years before Flutter 1.0 created mobile library demand; and Ruby (`Fiber::Scheduler`), PHP (8.1 Fibers), and Swift (`async`/`await` atop `URLSession` and GCD) saw flat or slowing registry additions afterward.[*](#table-4-async-features-in-five-other-languages)

Zig isolated package tooling from async syntax by shipping `build.zig.zon` manifests in Zig 0.11.0 (August 2023) in the same release that removed `async`/`await`, reaching 2,772 manifest repositories by August 2024 and 3,422 indexed packages and programs (including 840 libraries) by May 2025. Because `Ziglist` and `Zigistry` scan GitHub manifests rather than curated binary-tested ports, those counts are not directly comparable to `vcpkg` or `Conan Center`, yet they show manifest tooling alone unlocks rapid package publishing. Meanwhile, Go's `index.golang.org` shows that raw module paths can spike (867,456 in 2024) while genuinely imported cohorts stay steady near 20,000 per year.[*](#table-5-go-modules-and-zig-packages)

## What C++ still needs

C++20 introduced stackless coroutines and `co_await` without a standard task type, scheduler, or standard networking, after WG21 published and later withdrew the Networking TS ([N4771](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/n4771.pdf)<sup>[4]</sup>, [N5007](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5007.pdf)<sup>[6]</sup>). In the 2024 ISO C++ Developer Survey, 65.9% of respondents reported no plans to adopt C++20 coroutines within twelve months.[*](#developer-surveys)

The C++26 draft adds `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[1]</sup>), `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[7]</sup>), and `std::execution::parallel_scheduler`, still without standard networking. An HTTP library still obtains sockets from the operating system or another library, and if its interface takes a callback, the caller needs an adapter to await the reply. Furthermore, `std::execution::task`'s dual sender-and-coroutine design introduces viral `std::allocator_arg` forwarding ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)<sup>[8]</sup> vs. [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf)<sup>[9]</sup>), non-interoperable `task<T, Environment>` types ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[10]</sup>), and 40 extra sender operations per five-coroutine HTTP turn ([P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)<sup>[11]</sup>), while 18 implementers warned WG21 about specification throughput in [P3962R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3962r0.pdf)<sup>[12]</sup>.[*](#networking-and-execution)

There is also a header-boundary constraint: a binary HTTP client whose header declares only `auto fetch();` gives callers no way to deduce the return type (`[dcl.spec.auto#13]`). A fixed public return type or shared awaitable contract lets callers compile against the header while the library chooses its own implementation.[*](#networking-and-execution)

C++ needs standard networking, one interoperable coroutine task contract, and unified manifest-driven dependency resolution. Compiler teams can finish coroutine optimization while library and toolchain authors converge on those interfaces so application-layer protocols compose across third-party libraries.

## Expected Objections

- **C++ has 1.7 million GitHub repositories per year, so `vcpkg` and `Conan Center` undercount C++ libraries.** Raw repositories and curated cross-platform ports measure different layers. In ISO C++'s 2026 survey, 56.5% of developers compile third-party source directly because manifest integration remains fragmented, which is why C++ is absent from the MCP, OpenAI, and Anthropic official SDK rosters.
- **Header-only libraries and monorepos do not need central registries.** Both serve isolated teams well without building a shared public ecosystem. On `crates.io`, 145,933 crates depend on `serde` and 85,556 depend on `tokio` because strangers share binary-independent manifests and one `Future` trait; in C++, `libcurl`, `Boost.Asio`, and `Qt` cannot `co_await` one another or share an HTTP request type.
- **Async syntax did not accelerate Ruby, PHP, or Dart, so C++ omitting networking or a single task type is not the bottleneck.** Ruby, PHP, Swift, and Dart already possessed standard sockets, HTTP libraries, and package managers before adding async syntax or fibers. C++ is the only top-six language in the dataset that lacks standard networking, unified package tooling, and one settled coroutine runtime simultaneously.
- **C++26 `std::execution` supplies the missing async contract.** `std::execution` ships without standard networking, without a standard thread pool, and with a `task` whose environment template parameter and allocator rules diverge from existing C++20 coroutine libraries ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[10]</sup>, [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)<sup>[11]</sup>), leaving the networking and distribution gaps unaddressed.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, Boost.Capy, and Boost.Corosio.

This paper is an informational report placing empirical cross-language registry and survey data into the WG21 record.

Competing approaches exist in WG21, including `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[1]</sup>) and `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[7]</sup>).

One limitation of this study is that historical `modulecounts.com` snapshots could not be re-verified from live primary endpoints during November 2026 verification and were excluded from primary claims, while C++ library reuse outside `vcpkg` and `Conan Center` occurs in private monorepos and direct source builds not captured by public registries.

This paper accompanies [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf)<sup>[9]</sup>, [P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[10]</sup>, and [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)<sup>[11]</sup>.

Methodology: primary registry APIs, official release notes, peer-reviewed empirical studies, Sonatype supply-chain reports, Stack Overflow Developer Surveys, GitHub Octoverse reports, ISO C++ Developer Surveys, and published WG21 papers were queried and verified on November 29, 2026.

The author used AI-assisted tooling to gather, verify, and structure the empirical tables and prose in this report.

This paper asks for nothing

## Evidence and references

All tables use figures collected and verified on November 29, 2026. A dash (`-`) marks a missing or inapplicable observation.

### Developer surveys

In the 2026 ISO C++ Developer Survey, 56.5% of respondents reported compiling third-party source in their own build and 33.3% reported using Git submodules. In the 2024 survey, 81.9% called managing dependencies a major (45.43%) or minor (36.44%) pain point, and 65.9% reported no plans to adopt C++20 coroutines within twelve months. [2026 ISO C++ Developer Survey](https://isocpp.org/files/papers/CppDevSurvey-2026-summary.pdf)<sup>[3]</sup> · [2024 ISO C++ Developer Survey](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf)<sup>[2]</sup>

### Table 1. What each registry counts

| Language | What the source counted | What affects the comparison |
| :--- | :--- | :--- |
| Rust | New crates on `crates.io` each year | Automated publishing and a growing base of crates |
| TypeScript | `DefinitelyTyped` definitions and developer survey share | Libraries can also ship their own `.d.ts` definitions |
| JavaScript | Active and cumulative `npm` packages | Frontend build tools moved into `npm` |
| Java | `Maven Central` artifacts (`GA`) and versioned releases (`GAV`) | Other JVM languages (Kotlin) and the closure of JCenter |
| C# | Unique `NuGet` packages | .NET Core split framework components into granular `Microsoft.*` packages |
| Kotlin | Gradle metadata and multiplatform projects on `klibs.io` | Android "Kotlin-first" adoption and access to Java libraries |
| Python | New `PyPI` packages each year | The Python 2-to-3 migration and demand for ML/data science tools |
| Ruby | Live `RubyGems` total and developer survey share | Rails and Bundler predate `Fiber::Scheduler` |
| PHP | `Packagist` package totals at dated milestones | Composer 2.0, Laravel, and Symfony were already widely used |
| Dart | Packages on `pub.dev`, Flutter packages, and survey share | Flutter 1.0 created demand for cross-platform UI libraries |
| Swift | Packages listed by the Swift Package Index | Migration from CocoaPods and existing `URLSession` / GCD APIs |
| Scala | GitHub and Maven projects listed by `Scaladex` | Java interoperability and the Scala 2-to-3 binary transition |
| Go | New module paths and the subset another module imported | The pull-through proxy also picks up forks and scanner traffic |
| Zig | Repositories with a `build.zig.zon` manifest, then indexed packages and programs | The two indexes cover different kinds of projects |
| C++ | `vcpkg` ports and `Conan Center` recipes | Private monorepos and direct source builds fall outside the catalogues |

Additional context languages use different units: `NuGet` reached 589,266 unique packages by November 2026 ([NuGet stats](https://api.sh/docs/nuget-stats)), `klibs.io` indexed over 5,000 Kotlin multiplatform projects ([klibs.io](https://klibs.io/)), and `Scaladex` grew from over 3,000 projects in 2016 to over 7,000 in 2022 ([Scala blog](https://www.scala-lang.org/blog/2022/03/08/finding-awesome-libraries.html)).

### Table 2. New Rust crates by year

| Year | New crates | Change in annual additions | Release |
| ---: | ---: | ---: | :--- |
| 2014 | 602 | - | `crates.io` launched in November |
| 2015 | 2,629 | +336.7% | Rust 1.0 included `std::net` in May |
| 2016 | 3,648 | +38.8% | Pre-`async`/`.await` baseline |
| 2017 | 5,572 | +52.7% | Pre-`async`/`.await` baseline |
| 2018 | 7,862 | +41.1% | Pre-`async`/`.await` baseline (2015-2018 avg: 4,928/yr) |
| 2019 | 11,716 | +49.0% | Rust stabilized `async`/`.await` in November |
| 2020 | 17,620 | +50.4% | `tokio` 1.0 shipped in December |
| 2021 | 20,384 | +15.7% | Post-`tokio` 1.0 |
| 2022 | 26,218 | +28.6% | Post-`tokio` 1.0 |
| 2023 | 33,665 | +28.4% | Post-`tokio` 1.0 |
| 2024 | 37,339 | +10.9% | Post-`tokio` 1.0 |
| 2025 | 54,515 | +46.0% | 2021-2025 avg: 34,424/yr (6.99x pre-2019 average) |

Annual additions rose from an average of 4,928 in 2015-2018 to 34,424 in 2021-2025 (6.99x), though the counts include crates unrelated to networking. By November 29, 2026, `crates.io` reached 391,365 crates and 589.03 billion downloads, anchored by `serde` (1.81B downloads, 145,933 reverse dependencies), `tokio` (1.26B, 85,556), and `http` (1.33B, 9,576). [Annual counts CSV](https://raw.githubusercontent.com/shinaoka/rust_crate_count/main/output/crates_io_yearly_crate_counts.csv) · [Rust 1.39.0](https://blog.rust-lang.org/2019/11/07/Rust-1.39.0/) · [Tokio 1.0](https://tokio.rs/blog/2020-12-tokio-1-0) · [crates.io summary](https://crates.io/api/v1/summary) · [Zheng et al. (2023)](https://dl.acm.org/doi/full/10.1145/3624738)

### Table 3. TypeScript, JavaScript, and Java

| Language and milestone | Earlier observations | Later observations |
| :--- | :--- | :--- |
| TypeScript introduced `@types` (Sep 2016) and `async`/`await` (Dec 2016). | ~500 `@types` definitions in 2014 | 4,413 definitions in May 2018 and 8,006 in April 2022 |
| JavaScript gained Promises (Jun 2015) and `async`/`await` (Jun 2017). | 115,194 `npm` packages in Dec 2014 and 379,000+ in Dec 2016 | 3.53M active packages in Jul 2025; 5.59M cumulative components in 2026 |
| Java gained `CompletableFuture` (2014), `HttpClient` (2018), and Virtual Threads (2023). | Over 11M `GAV` releases on Maven Central across 2011-2023 | 557,000 distinct `GA` artifacts in 2023 and 808,600 in 2025 |

TypeScript's share of Stack Overflow survey respondents rose from 0.47% in 2016 to 9.5% in 2017, 17.4% in 2018, and 43.6% in 2025. In the November 2026 snapshot, Model Context Protocol listed 10 first-party SDKs, OpenAI listed 6, and Anthropic listed 7, with no C++ entry on any of the three rosters. [npm 2014](https://blog.npmjs.org/post/106746762635/npms-year-in-numbers-2014.html) · [npm 2016](https://blog.npmjs.org/post/154387331670/the-right-tool-for-the-job-why-not-to-use-version.html) · [npm active (2025)](https://blog.kevinroleke.com/npm) · [Maven Central study](https://resolver.tudelft.nl/uuid:038ba3fe-f235-467e-9d14-251e7c57d068) · [Sonatype 2026](https://www.sonatype.com/state-of-the-software-supply-chain/2026/software-infrastructure-growth) · [MCP SDKs](https://modelcontextprotocol.io/docs/sdk) · [OpenAI libraries](https://platform.openai.com/docs/libraries) · [Anthropic SDKs](https://docs.anthropic.com/en/api/client-sdks)

### Table 4. Async features in five other languages

| Language and change | Earlier observations | Later observations |
| :--- | :--- | :--- |
| Ruby added `Fiber::Scheduler` in Dec 2020. | Stack Overflow share was 10.1% in 2018 and 7.1% in 2020. | Survey share was 6.8% in 2021 and 5.8% in 2026; 199,276 live gems in Nov 2026. |
| PHP added Fibers in Nov 2021. | `Packagist` grew from 120k+ in Dec 2016 to 300k in Feb 2021 (~43k/yr). | 400k in Sep 2024 (~28.4k/yr) and 484,466 in Nov 2026. |
| Dart gained `async`/`await` in Mar 2015; Flutter 1.0 shipped in Dec 2018. | ~1,000 packages supported Flutter at its 1.0 release. | ~10,000 packages on `pub.dev` in May 2020; >20,000 Flutter packages in Dec 2021. |
| Swift gained `async`/`await` in Sep 2021. | ~2,500 packages in Jun 2020 and 4,600+ in Jun 2022 (~1,050/yr). | 9,000+ in Jun 2025 (~1,467/yr) and 11,000+ in Jun 2026 (with CocoaPods migrations). |
| Python gained `asyncio` (Mar 2014) and `async`/`await` (Sep 2015). | `PyPI` added 4,840 packages (2011), 7,235 (2012, +49.5%), 10,438 (2013, +44.3%). | `PyPI` added 13,352 (2014, +27.9%), 17,355 (2015, +30.0%), 21,849 (2016, +25.9%). |

Python's annual additions cooled in percentage terms as Python 3.4 and 3.5 shipped, before ML demand drove surges in 2017 (29,905), 2020 (76,802), and 2025 (142,498). The second PHP interval and the first Swift interval each span dates before and after the feature shipped. [PyPI study](https://www.arxiv.org/pdf/1907.11073v1) · [Exmergo PyPI (2026)](https://www.exmergo.com/open-research/open-research-pypi) · [RubyGems stats](https://rubygems.org/stats) · [Packagist stats](https://packagist.org/statistics) · [Flutter 1.12](https://flutter.dev/blog/announcing-flutter-1-12-what-a-year) · [Swift Package Index](https://swiftpackageindex.com/blog/five-years-of-the-swift-package-index)

### Table 5. Go modules and Zig packages

| Year | New Go module paths | Of those, ever imported | Zig observation |
| ---: | ---: | ---: | :--- |
| 2019 (Apr-Dec) | 90,655 | 29,588 | Zig 0.5.0 introduced revised `async`/`await` in Sep. |
| 2020 | 196,506 | 22,639 | - |
| 2021 | 274,242 | 19,944 | - |
| 2022 | 194,530 | 19,995 | - |
| 2023 | 213,826 | 21,862 | Aug baseline of 0 at launch of `build.zig.zon` (Zig 0.11.0 drops `async`/`await`). |
| 2024 | 867,456 | 21,965 | `Ziglist` found 2,772 repositories with a manifest in Aug. |
| 2025 | 450,788 | 17,906 | In May, `Zigistry` listed 3,422 packages and programs combined, including 840 libraries. |

The Go subset counts new module paths imported by at least one other module by the time of the study (the 2024 raw spike is 97.5% unimported). The two Zig scans count different things, so the 3,422 combined total cannot be read as a library count or equated to curated `vcpkg`/`Conan Center` ports. [The Shape of Go](https://luislsousa.com/blog/the-shape-of-go/) · [Zig 0.11.0](https://ziglang.org/download/0.11.0/release-notes.html) · [Ziglist](https://pixqc.com/ziglist) · [Zigistry dataset](https://huggingface.co/datasets/Zigistry/Zigistry-complete-dataset)

### Table 6. C++ package catalogues

| Observation | `vcpkg` ports | Change since prior count | `Conan Center` recipes | Change since prior count |
| :--- | ---: | :--- | ---: | :--- |
| Aug / Dec 2019 | 1,169 -> 1,268 | - | 1 | Index launched in Aug |
| Nov 2020 | 1,519 | +251 in 11 months | - | - |
| Dec 2021 | - | - | 1,200 | +1,199 in 28 months |
| Sep 2022 | 2,022 | +503 in 22 months (~274/yr) | - | - |
| Oct / Dec 2024 | 2,516 (Dec) | +494 in 27 months (~220/yr) | 1,765 (Oct) | +565 in 34 months (~199/yr) |
| Dec 2025 | 2,737 | +221 in 12 months | - | - |
| Oct / Nov 2026 | 2,877 (Oct) | +140 in 10 months | 1,983 (Nov) | +218 in ~25 months (~105/yr) |

For comparison, C++ accounted for 24.3% of Stack Overflow survey respondents in 2026 (up from 23.0% in 2024 and 23.5% in 2025) and 1,701,552 repositories in GitHub Octoverse 2025. [vcpkg 2022](https://devblogs.microsoft.com/cppblog/vcpkg-september-2022-release-is-now-available-celebrating-6-years-with-over-2000-libraries/) · [vcpkg 2026.10](https://github.com/microsoft/vcpkg/releases/tag/2026.10.16) · [Conan 2021](https://blog.conan.io/2022/01/04/conan-stats-2021.html) · [Conan live](https://conan.io/center/recipes) · [Stack Overflow 2026](https://survey.stackoverflow.co/2026/technology/data/languages-timeseries) · [GitHub Octoverse 2025](https://github.blog/news-insights/octoverse/octoverse-a-new-developer-joins-github-every-second-as-ai-leads-typescript-to-1/)

### Networking and execution

WG21 published the Networking TS in [N4771](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/n4771.pdf)<sup>[4]</sup>, polled weak consensus for sender-based networking in October 2021 ([P2453R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2453r0.html)<sup>[5]</sup> Poll 4, 17-11-10-4-6), and withdrew the Networking TS in February 2025 ([N5007](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5007.pdf)<sup>[6]</sup>). The C++26 draft includes `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)<sup>[1]</sup>), `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)<sup>[7]</sup>), and `std::execution::parallel_scheduler` ([exec.par.scheduler](https://timsong-cpp.github.io/cppwp/exec.par.scheduler)). Code calling a function with a deduced return type (`auto fetch();`) requires the definition to establish that type ([dcl.spec.auto#13](https://eel.is/c++draft/dcl.spec.auto#13)). Companion papers examine coroutine task interoperability ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)<sup>[10]</sup>) and measure 40 extra sender operations in a five-coroutine HTTP example ([P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)<sup>[11]</sup>).

## References

[1] [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) - "std::execution" (Micha&lstrok; Dominiak, Georgy Evtushenko, Lewis Baker, Lucian Radu Teodorescu, Lee Howes, Kirk Shoop, Michael Garland, Eric Niebler, Bryce Adelstein Lelbach, 2024)

[2] [CppDevSurvey-2024](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf) - "2024 Annual C++ Developer Survey Summary" (Standard C++ Foundation, 2024)

[3] [CppDevSurvey-2026](https://isocpp.org/files/papers/CppDevSurvey-2026-summary.pdf) - "2026 Annual C++ Developer Survey Summary" (Standard C++ Foundation, 2026)

[4] [N4771](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/n4771.pdf) - "Working Draft, C++ Extensions for Networking" (Jonathan Wakely, 2018)

[5] [P2453R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2453r0.html) - "2021 October Library Evolution Poll Outcomes" (Bryce Adelstein Lelbach, Fabio Fracassi, Ben Craig, 2022)

[6] [N5007](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5007.pdf) - "WG21 02/2025 Hagenberg Minutes of Meeting" (Nina Ranns, 2025)

[7] [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) - "Add a Coroutine Task Type" (Dietmar K&uuml;hl, Maikel Nadolski, 2025)

[8] [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) - "Task's Allocator Use" (Dietmar K&uuml;hl, 2026)

[9] [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) - "A Minimal Coroutine Execution Model" (Vinnie Falco, Steve Gerbino, Mungo Gill, 2026)

[10] [P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf) - "On the Diversity of Coroutine Task Types" (Vinnie Falco, 2026)

[11] [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf) - "The Cost of Senders for Coroutine I/O" (Vinnie Falco, 2026)

[12] [P3962R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3962r0.pdf) - "Implementation reality of WG21 standardization" (Nina Ranns, Erich Keane, Vlad Serebrennikov, Aaron Ballman, Iain Sandoe, Jonathan Caves, Cameron DaCamara, Gabriel Dos Reis, Gonzalo Brito, Christof Meerwald, Chuanqi Xu, Shafik Yaghmour, Cody Miller, Wyatt Childers, Waffl3x (Alex), Bruno Cardoso Lopes, Hubert Tong, Louis Dionne, 2026)
