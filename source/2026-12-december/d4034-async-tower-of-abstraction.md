---
title: "The Tower of Abstraction: What Lets Libraries Build on One Another"
document: P4034R0
date: 2026-11-30
intent: info
audience: WG21
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Across fifteen programming languages, public library ecosystems grow fast only when three pieces work together: standard networking, one shared async interface, and standard package tooling.

C++ has a large developer base, yet most teams still compile third-party source inside their own builds or manage Git submodules, growth in `vcpkg` and `Conan Center` is slowing, and C++ is absent from major 2026 AI SDK rosters. Registry records from Rust, JavaScript, TypeScript, Java, Zig, and five control languages show that adding `async` syntax alone does not speed up library growth when networking and package tools are missing or separated. For third-party libraries to install easily and compose with `co_await`, C++ needs standard networking, one shared coroutine task interface, and standard manifest-based package tooling.

## Revision History

### R0: December 2026

- Initial empirical report covering fifteen programming language ecosystems and their async, networking, and package distribution trajectories.

## 1. Introduction

This report places public survey and package registry data from fifteen programming languages into the WG21 record, using observations verified on November 29, 2026. The cross-language record points to one clear result: C++ needs three things working together before third-party libraries can be installed easily and combined across an application:

1. **Standard networking.** Built-in sockets, HTTP, and TLS interfaces so libraries share common network types instead of wrapping different operating-system or third-party stacks.
2. **One shared async interface.** A single coroutine task and awaitable contract so libraries from different authors work together through `co_await`.
3. **Standard package tooling.** One manifest format and dependency manager so developers declare a dependency in one place instead of copying source files or maintaining custom build scripts.

Because package registries count different units (from raw source repositories to curated binary ports), Table 1 records what each source measures and what external shifts affect its totals.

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
| PHP | `Packagist` package totals at dated milestones | Composer 2.0, Laravel, and Symfony were already established |
| Dart | Packages on `pub.dev`, Flutter packages, and survey share | Flutter 1.0 created demand for cross-platform UI libraries |
| Swift | Packages listed by the Swift Package Index | Migration from CocoaPods and existing `URLSession` / GCD APIs |
| Scala | GitHub and Maven projects listed by `Scaladex` | Java interoperability and the Scala 2-to-3 binary transition |
| Go | New module paths and the subset another module imported | The pull-through proxy also picks up forks and scanner traffic |
| Zig | Repositories with a `build.zig.zon` manifest, then indexed packages and programs | The two indexes cover different kinds of projects |
| C++ | `vcpkg` ports and `Conan Center` recipes | Private monorepos and direct source builds fall outside the catalogs |

*Table 1: Registry units and comparison caveats across the fifteen surveyed languages.*

## 2. C++ Developers Still Wire Dependencies by Hand

C++ has a large user base, yet most C++ developers still integrate third-party libraries manually. C++ accounted for 24.3% of respondents in the [2026 Stack Overflow Developer Survey](https://survey.stackoverflow.co/2026/technology/data/languages-timeseries) (up from 23.0% in 2024 and 23.5% in 2025) and 1,701,552 repositories in [GitHub Octoverse 2025](https://github.blog/news-insights/octoverse/octoverse-a-new-developer-joins-github-every-second-as-ai-leads-typescript-to-1/). Even so, in the [2024 ISO C++ Developer Survey](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf), 81.9% of respondents reported managing library dependencies as a major (45.43%) or minor (36.44%) pain point. Two years later, in the [2026 ISO C++ Developer Survey](https://isocpp.org/files/papers/CppDevSurvey-2026-summary.pdf), 56.5% compile third-party source code directly inside their own build and 33.3% use Git submodules. Even a header-only library forces teams to align versions and compiler flags by hand.

Curated C++ package catalogs are slowing down rather than catching up. After C++20 standardized coroutines, `vcpkg` additions slowed from roughly 274 ports per year (November 2020 to September 2022) to roughly 220 per year (2022 to 2025) and roughly 168 per year across the first ten months of 2026. Over the same span, `Conan Center` slowed from roughly 199 recipes per year (December 2021 to October 2024) to roughly 105 per year (2024 to 2026). Both catalogs leave out source libraries unless a volunteer writes and maintains a port or recipe.

| Observation | `vcpkg` ports | Change since prior count | `Conan Center` recipes | Change since prior count |
| :--- | ---: | :--- | ---: | :--- |
| Aug / Dec 2019 | 1,169 to 1,268 | - | 1 | Index launched in Aug |
| Nov 2020 | 1,519 | +251 in 11 months | - | - |
| Dec 2021 | - | - | 1,200 | +1,199 in 28 months |
| Sep 2022 | 2,022 | +503 in 22 months (~274/yr) | - | - |
| Oct / Dec 2024 | 2,516 (Dec) | +494 in 27 months (~220/yr) | 1,765 (Oct) | +565 in 34 months (~199/yr) |
| Dec 2025 | 2,737 | +221 in 12 months | - | - |
| Oct / Nov 2026 | 2,877 (Oct) | +140 in 10 months (~168/yr) | 1,983 (Nov) | +218 in ~25 months (~105/yr) |

*Table 2: Curated C++ package catalog growth, with a single dash (-) marking missing or inapplicable observations. Sources: [vcpkg 2022](https://devblogs.microsoft.com/cppblog/vcpkg-september-2022-release-is-now-available-celebrating-6-years-with-over-2000-libraries/), [vcpkg 2026.10](https://github.com/microsoft/vcpkg/releases/tag/2026.10.16), [Conan 2021](https://blog.conan.io/2022/01/04/conan-stats-2021.html), and [Conan live](https://conan.io/center/recipes).*

Without standard networking and standard package tooling, independent C++ libraries do not combine cleanly at the application level. In the November 2026 snapshot, [Model Context Protocol](https://modelcontextprotocol.io/docs/sdk) listed 10 official first-party SDKs, [OpenAI](https://platform.openai.com/docs/libraries) listed 6, and [Anthropic](https://docs.anthropic.com/en/api/client-sdks) listed 7. Languages with built-in HTTP/TLS support and easy package installation appear across those lists, while C++ is missing from all three rosters.

## 3. Other Languages Accelerated When All Three Pieces Were Present

Registry timelines across fourteen peer languages show how standard networking, one shared async interface, and standard package tooling depend on each other.

### Rust Built Fast Ecosystem Growth on Networking, Cargo, and One `Future` Trait

Rust already had `std::net` (May 2015) and `crates.io` (November 2014) when it stabilized `async`/`.await` in [Rust 1.39.0](https://blog.rust-lang.org/2019/11/07/Rust-1.39.0/) (November 2019) and [Tokio 1.0](https://tokio.rs/blog/2020-12-tokio-1-0) shipped in December 2020. Libraries return distinct types that implement one shared `Future` trait, so callers can write `TcpStream::connect(addr).await` and combine libraries from different authors on top of shared core crates. Annual crate additions rose nearly seven times higher, from an average of 4,928 per year in 2015-2018 to 34,424 per year in 2021-2025, though those totals include crates outside networking.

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

*Table 3: Annual new crates on `crates.io`. By November 29, 2026, the [`crates.io` summary](https://crates.io/api/v1/summary) listed 391,365 crates and 589.03 billion downloads, anchored by `serde` (1.81B downloads, 145,933 reverse dependencies), `tokio` (1.26B, 85,556), and `http` (1.33B, 9,576). Additional sources: [Annual counts CSV](https://raw.githubusercontent.com/shinaoka/rust_crate_count/main/output/crates_io_yearly_crate_counts.csv) and [Zheng et al. (2023)](https://dl.acm.org/doi/full/10.1145/3624738).*

### TypeScript, JavaScript, Java, and Three Peer Ecosystems

TypeScript, JavaScript, and Java also combined standard or de facto networking, one async model, and accessible package registries. TypeScript added `@types` definitions on `npm` (September 2016) alongside `async`/`await` (December 2016), letting developers install typed wrappers for JavaScript libraries with one command; its Stack Overflow survey share grew from 0.47% in 2016 to 9.5% in 2017, 17.4% in 2018, and 43.6% in 2025. JavaScript's `npm` was already scaling before Promises and `async`/`await` arrived, and Java gained standard `HttpClient` in Java 11 (2018) while `Maven Central` absorbed projects from JCenter's closure. Package totals alone cannot isolate how much growth came from async versus broader web or enterprise demand, yet all three pieces operated together in each language.

| Language and milestone | Earlier observations | Later observations |
| :--- | :--- | :--- |
| TypeScript introduced `@types` (Sep 2016) and `async`/`await` (Dec 2016). | ~500 `@types` definitions in 2014 | 4,413 definitions in May 2018 and 8,006 in April 2022 |
| JavaScript gained Promises (Jun 2015) and `async`/`await` (Jun 2017). | 115,194 `npm` packages in Dec 2014 and 379,000+ in Dec 2016 | 3.53M active packages in Jul 2025; 5.59M cumulative components in 2026 |
| Java gained `CompletableFuture` (2014), `HttpClient` (2018), and Virtual Threads (2023). | Over 11M `GAV` releases on Maven Central across 2011-2023 | 557,000 distinct `GA` artifacts in 2023 and 808,600 in 2025 |

*Table 4: Ecosystem scale in TypeScript, JavaScript, and Java. Sources: [npm 2014](https://blog.npmjs.org/post/106746762635/npms-year-in-numbers-2014.html), [npm 2016](https://blog.npmjs.org/post/154387331670/the-right-tool-for-the-job-why-not-to-use-version.html), [npm active (2025)](https://blog.kevinroleke.com/npm), [Maven Central study](https://resolver.tudelft.nl/uuid:038ba3fe-f235-467e-9d14-251e7c57d068), and [Sonatype 2026](https://www.sonatype.com/state-of-the-software-supply-chain/2026/software-infrastructure-growth).*

The three remaining managed languages in Table 1 operate on the same foundation using different registry units: `NuGet` for C# reached 589,266 unique packages by November 2026 ([NuGet stats](https://api.sh/docs/nuget-stats)), [`klibs.io`](https://klibs.io/) indexed over 5,000 Kotlin multiplatform projects alongside Java libraries, and `Scaladex` grew from over 3,000 Scala projects in 2016 to over 7,000 in 2022 ([Scala blog](https://www.scala-lang.org/blog/2022/03/08/finding-awesome-libraries.html)).

### Adding Async Syntax Alone Did Not Speed Up Five Other Languages

Five control languages show that adding `async` syntax or fibers alone does not cause an immediate jump in package growth when standard networking and package managers are already present. Python's percentage growth slowed when `asyncio` (2014) and `async`/`await` (2015) shipped during the Python 2-to-3 migration, surging only later on ML demand in 2017 (29,905 new packages), 2020 (76,802), and 2025 (142,498). Dart already had `dart:io` and `async`/`await` for nearly four years before Flutter 1.0 created mobile library demand. Ruby, PHP, and Swift saw flat or slowing registry growth after adding `Fiber::Scheduler`, Fibers, and `async`/`await` on top of existing networking and package managers.

| Language and change | Earlier observations | Later observations |
| :--- | :--- | :--- |
| Ruby added `Fiber::Scheduler` in Dec 2020. | Stack Overflow share was 10.1% in 2018 and 7.1% in 2020. | Survey share was 6.8% in 2021 and 5.8% in 2026; 199,276 live gems in Nov 2026. |
| PHP added Fibers in Nov 2021. | `Packagist` grew from 120k+ in Dec 2016 to 300k in Feb 2021 (~43k/yr). | 400k in Sep 2024 (~28.4k/yr) and 484,466 in Nov 2026. |
| Dart gained `async`/`await` in Mar 2015; Flutter 1.0 shipped in Dec 2018. | ~1,000 packages supported Flutter at its 1.0 release. | ~10,000 packages on `pub.dev` in May 2020; >20,000 Flutter packages in Dec 2021. |
| Swift gained `async`/`await` in Sep 2021. | ~2,500 packages in Jun 2020 and 4,600+ in Jun 2022 (~1,050/yr). | 9,000+ in Jun 2025 (~1,467/yr) and 11,000+ in Jun 2026 (with CocoaPods migrations). |
| Python gained `asyncio` (Mar 2014) and `async`/`await` (Sep 2015). | `PyPI` added 4,840 packages (2011), 7,235 (2012, +49.5%), 10,438 (2013, +44.3%). | `PyPI` added 13,352 (2014, +27.9%), 17,355 (2015, +30.0%), 21,849 (2016, +25.9%). |

*Table 5: Registry growth before and after async additions in Ruby, PHP, Dart, Swift, and Python. The second PHP interval and first Swift interval span dates before and after the feature shipped. Sources: [PyPI study](https://www.arxiv.org/pdf/1907.11073v1), [Exmergo PyPI (2026)](https://www.exmergo.com/open-research/open-research-pypi), [RubyGems stats](https://rubygems.org/stats), [Packagist stats](https://packagist.org/statistics), [Flutter 1.12](https://flutter.dev/blog/announcing-flutter-1-12-what-a-year), and [Swift Package Index](https://swiftpackageindex.com/blog/five-years-of-the-swift-package-index).*

### Zig and Go Separate Package Tooling From Raw Path Counts

Zig separated package tooling from async syntax entirely. In August 2023, [Zig 0.11.0](https://ziglang.org/download/0.11.0/release-notes.html) removed `async`/`await` and introduced `build.zig.zon` manifests in the same release. Within a year, [`Ziglist`](https://pixqc.com/ziglist) counted 2,772 repositories with a manifest (August 2024), and by May 2025 [`Zigistry`](https://huggingface.co/datasets/Zigistry/Zigistry-complete-dataset) listed 3,422 packages and programs combined, including 840 libraries. Because `Ziglist` and `Zigistry` scan GitHub manifests rather than curated binary-tested ports, those counts are not directly comparable to `vcpkg` or `Conan Center`, yet they show that manifest tooling alone leads to rapid publishing. Meanwhile, Go's module proxy shows why raw path counts need filtering: in 2024, new Go module paths spiked to 867,456 (97.5% unimported), while new modules actually imported by at least one other module stayed steady near 20,000 per year.

| Year | New Go module paths | Of those, ever imported | Zig observation |
| ---: | ---: | ---: | :--- |
| 2019 (Apr-Dec) | 90,655 | 29,588 | Zig 0.5.0 introduced revised `async`/`await` in Sep. |
| 2020 | 196,506 | 22,639 | - |
| 2021 | 274,242 | 19,944 | - |
| 2022 | 194,530 | 19,995 | - |
| 2023 | 213,826 | 21,862 | Aug baseline of 0 at launch of `build.zig.zon` (Zig 0.11.0 drops `async`/`await`). |
| 2024 | 867,456 | 21,965 | `Ziglist` found 2,772 repositories with a manifest in Aug. |
| 2025 | 450,788 | 17,906 | In May, `Zigistry` listed 3,422 packages and programs combined, including 840 libraries. |

*Table 6: Go module paths imported by at least one other module alongside Zig manifest milestones. Sources: [The Shape of Go](https://luislsousa.com/blog/the-shape-of-go/), [Zig 0.11.0](https://ziglang.org/download/0.11.0/release-notes.html), [Ziglist](https://pixqc.com/ziglist), and [Zigistry dataset](https://huggingface.co/datasets/Zigistry/Zigistry-complete-dataset).*

Cross-language evidence separates syntax from infrastructure: adding `async` syntax on its own adds little growth, standard manifests alone spur publishing, and cross-library composition happens only when networking, one shared async interface, and standard package tools all exist together.

## 4. Why C++20 and C++26 Still Leave Three Gaps Open

C++20 and the C++26 draft do not yet supply any of the three pieces needed for cross-library composition:

1. **Standard networking is still absent.** WG21 published the Networking TS in [N4771](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/n4771.pdf), polled weak consensus for sender-based networking in October 2021 ([P2453R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2453r0.html) Poll 4, 17-11-10-4-6), and withdrew the Networking TS in February 2025 ([N5007](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/n5007.pdf)). Both C++20 and the C++26 draft omit standard sockets, HTTP, and TLS, so an HTTP library still gets sockets from the operating system or a third-party dependency.
2. **C++ still lacks one shared async interface.** C++20 introduced stackless coroutines and `co_await` without a standard task type or scheduler, and in the 2024 ISO C++ survey 65.9% of respondents reported no plans to adopt C++20 coroutines within twelve months. The C++26 draft adds `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)), `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)), and [`std::execution::parallel_scheduler`](https://timsong-cpp.github.io/cppwp/exec.par.scheduler), while binding coroutines to senders in ways that hinder library composition. Supporting frame allocators requires passing `std::allocator_arg` through every coroutine signature in a call chain ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) vs. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)), encoding an environment policy in `task<T, Environment>` creates incompatible return types across independent libraries ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)), and bridging through sender machinery adds 40 extra sender operations per five-coroutine HTTP turn ([P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)). Meanwhile, 18 implementers warned WG21 about the pace of adding large specifications in [P3962R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3962r0.pdf).
3. **Standard package tooling is still absent.** Without a standard manifest format and resolver, teams cannot depend on external C++ libraries uniformly and continue compiling third-party source trees by hand or waiting on voluntary `vcpkg` and `Conan Center` ports.

Compiled library headers also require an agreed return type or awaitable contract. When a compiled HTTP client declares only `auto fetch();` in its header without the function definition, calling code fails to compile because the compiler cannot deduce the return type across translation units ([`[dcl.spec.auto#13]`](https://eel.is/c++draft/dcl.spec.auto#13)). A fixed, single-parameter task or shared awaitable contract lets callers compile against a header while the library hides its implementation.

## 5. Expected Objections

- **"C++ has 1.7 million GitHub repositories per year, so `vcpkg` and `Conan Center` undercount C++ libraries."** Raw repositories and curated cross-platform ports measure different things. In ISO C++'s 2026 survey, 56.5% of developers compile third-party source directly because C++ lacks a single package manifest format, which also explains why C++ is missing from the MCP, OpenAI, and Anthropic official SDK rosters.
- **"Header-only libraries and monorepos do not need central registries."** Both serve isolated teams well without creating a shared public ecosystem. On `crates.io`, 145,933 crates depend on `serde` and 85,556 depend on `tokio` because independent authors share a single package manifest format and one `Future` trait; in C++, `libcurl`, `Boost.Asio`, and `Qt` cannot `co_await` one another or share an HTTP request type.
- **"Async syntax did not accelerate Ruby, PHP, or Dart, so omitting networking or a single task type is not C++'s bottleneck."** Ruby, PHP, Swift, and Dart already had standard sockets, HTTP libraries, and package managers before adding async syntax or fibers. C++ is the only top-six language in this study that lacks standard networking, one shared async interface, and standard package tooling at the same time.
- **"C++26 `std::execution` supplies the missing async contract."** `std::execution` ships without standard networking, without a standard thread pool, and with a `task` whose environment template parameter and `std::allocator_arg` rules break compatibility with existing single-parameter C++20 coroutine libraries ([P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf), [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf)), while leaving networking and package distribution unaddressed.

## 6. Conclusion

Empirical data across fifteen programming languages shows that standard networking, one shared async interface, and standard package tooling must work together to support a composable public library ecosystem. Adding `async` syntax on its own fails to raise library growth, whereas standard manifests spur publishing and all three foundations together allow independent authors to build on shared protocol libraries. C++ remains the outlier among major languages: networking was withdrawn, C++20 and C++26 leave coroutine libraries without one interoperable task interface, and 56.5% of surveyed C++ developers still compile third-party source directly in their own builds. Closing those three gaps - standard networking, one shared coroutine task interface that crosses compiled headers cleanly, and unified manifest-based package tooling - gives library and toolchain authors the common base needed for C++ application libraries to compose.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, Boost.Capy, and Boost.Corosio.

This paper is an informational report placing empirical cross-language registry and survey data into the WG21 record.

Competing approaches exist in WG21, including `std::execution` ([P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html)) and `std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html)).

One limitation of this study is that snapshots from the historical package tracker `modulecounts.com` could not be re-verified from live endpoints during November 2026 verification and were excluded from primary claims, while C++ library reuse outside `vcpkg` and `Conan Center` occurs in private monorepos and direct source builds not captured by public registries.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf), and [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf).

Methodology: primary registry APIs, official release notes, peer-reviewed empirical studies, Sonatype supply-chain reports, Stack Overflow Developer Surveys, GitHub Octoverse reports, ISO C++ Developer Surveys, and published WG21 papers were queried and verified on November 29, 2026.

The author used AI-assisted tooling to gather, verify, and structure the empirical tables and prose in this report.

This paper asks for nothing.
