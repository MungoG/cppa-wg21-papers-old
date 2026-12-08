---
title: "Per-Thread Frame Allocator Propagation Without New Language Primitives"
document: P4506R0
date: 2026-12-07
intent: info
audience: EWG, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Standardizing one per-thread pointer slot and a scope-restore guard in `<memory_resource>` gives C++20 coroutines cross-library frame pooling without new compiler intrinsics, signature changes, or binary-interface breaks.

C++20 invokes `promise_type::operator new` before a coroutine returns a task object or receives a caller environment. Committee designs either pass `std::allocator_arg_t` in parameter lists (`std::execution::task`), defer frame allocation to `connect` (`std::execution::function`), or read a per-thread slot (`get_current_frame_allocator` and `set_current_frame_allocator`). Across build modes, static executables and Unix shared libraries coalesce `constinit thread_local` directly via default symbol visibility, while Windows dynamic builds need one `TlsAlloc` index inside a standard-library satellite dynamic-link library (DLL) - matching `std::pmr::get_default_resource()` with zero new language machinery.

---

## Revision History

### R0: December 2026

- Initial version evaluating standardized per-thread frame-allocator propagation (`get_current_frame_allocator`, `set_current_frame_allocator`, and `frame_allocator_guard`) alongside `std::allocator_arg_t` on `std::execution::task` and `connect`-time deferred allocation on `std::execution::function`.

---

## 1. Introduction

This analysis evaluates placing `get_current_frame_allocator()`, `set_current_frame_allocator()`, and a Resource Acquisition Is Initialization (RAII) guard `frame_allocator_guard` in `namespace std::pmr` inside `<memory_resource>`, refining the unqualified accessors sketched in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf).

[P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) proves that only two C++20 channels reach `promise_type::operator new`: passing `std::allocator_arg_t` in the parameter list or reading per-thread state. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) adopt per-thread state in [Boost.Capy](https://github.com/cppalliance/capy) so coroutine signatures stay independent of allocators. In `std::execution`, [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), and [P4453R1](https://isocpp.org/files/papers/P4453R1.html) specify `std::allocator_arg_t` and `Environment` for `std::execution::task`. Meanwhile, Ian Petersen's [P4223R2](https://isocpp.org/files/papers/P4223R2.html) defers frame allocation to `connect()` behind `std::execution::function`, and [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), and [D4482R0](https://isocpp.org/files/papers/D4482R0.html) sketch compiler-lowered bodies and an `operation_handle` calling convention.

The evaluation establishes four results:

1. An audit of Boost.Capy's `thread_local` plumbing showing which limits come from Windows DLL rules and which disappeared in Clang 17 and Clang 19.
2. A platform matrix across static executables, Executable and Linkable Format (ELF) and Mach-O shared libraries, and Windows `/MD` and `/MT` DLLs showing how one `<memory_resource>` slot handles cross-library sharing.
3. A specification-level comparison against Dietmar K&uuml;hl's `std::allocator_arg_t` design on `std::execution::task`.
4. A design and measurement comparison against Ian Petersen's `connect`-time deferred allocation in `std::execution::function` and `D4471R0` / `D4481R0`.

This analysis rests on three scope assumptions:

- The per-thread pointer bridges only the synchronous call from a launcher or resumed coroutine to a child coroutine's `operator new`. Across suspension points, `await_context` carries the pointer for child propagation, while each frame footer stores it strictly for `operator delete`.
- Hosted environments provide C++20 coroutines, `<memory_resource>`, and per-thread storage (`thread_local` or Win32 `TlsAlloc`). Freestanding targets without per-thread storage use the hybrid `std::allocator_arg_t` overload from [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8.
- Multi-DLL Windows deployments share one dynamic C Runtime (CRT) mode (`/MD` or `/MDd`). Passing C++ standard-library objects across static-CRT (`/MT` or `/MTd`) DLL boundaries falls outside Microsoft's supported contract.

---

## 2. Standardizing One `<memory_resource>` Slot Removes Library-Specific Workarounds

This section examines how Boost.Capy propagates frame allocators today and presents a three-symbol `<memory_resource>` surface that eliminates library-private builds. Subsection 2.1 inspects Capy's compiled DLL export and inline macros, and Subsection 2.2 specifies the value-only accessors and RAII guard.

### 2.1 Why Boost.Capy Compiles `src/ex/frame_allocator.cpp` Today

Understanding where Capy pays function-call overhead requires checking how `frame_allocator.hpp` compiles across toolchains and shared-library builds. C++ `thread_local` provides automatic per-thread lifetime, support for arbitrary object sizes and destructors, addressable object identity under `[basic.stc.thread]`, and zero dynamic-initialization overhead when declared `constinit` with constant zero. Boost.Capy stores one non-owning `std::pmr::memory_resource*` initialized to `nullptr` and writes that pointer into a trailing frame footer inside [`frame_alloc_mixin.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_alloc_mixin.hpp#L90-L141). Because `operator delete` reads the footer pointer, freeing a frame on another thread never touches Thread-Local Storage (TLS).

The simplified excerpt below adapts Boost.Capy's existing [`frame_alloc_mixin.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_alloc_mixin.hpp#L90-L114) (omitting overflow checks and fast-path recycling branches):

```cpp
// Launcher sets the thread slot before invoking the child coroutine:
void launch(std::pmr::memory_resource* mr) {
    set_current_frame_allocator(mr);
    run_child();
}

// Promise operator new reads the slot and records mr in the frame footer:
void* promise_base::operator new(std::size_t size) {
    auto* mr = get_current_frame_allocator();
    if (!mr)
        mr = std::pmr::get_default_resource();

    auto total = size + sizeof(std::pmr::memory_resource*);
    void* raw = mr->allocate(total, alignof(std::max_align_t));
    std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
    return raw;
}
```

In [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_allocator.hpp#L39-L70) and [`config.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/detail/config.hpp#L269-L287), Capy wraps `static thread_local std::pmr::memory_resource* mr = nullptr;` inside `current_frame_allocator_ref()` and switches lowering by build mode:

- **Shared builds (`BOOST_CAPY_DYN_LINK`):** [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/frame_allocator.cpp#L20) defines `current_frame_allocator_ref()` out of line in a compiled target. Every shared library reaches one slot, at the cost of a cross-module function call on every `get` and `set`.
- **Static builds (`BOOST_CAPY_STATIC_LINK`):** `BOOST_CAPY_TLS_NOINLINE` expands to `__declspec(noinline)` on MSVC, `__attribute__((noipa))` on GCC, `__attribute__((noinline))` on Clang older than version 16, and empty on Clang 16 and newer.

Today, only Clang 16+ static builds inline `get_current_frame_allocator()` and `set_current_frame_allocator()`, while GCC, MSVC, and all shared-library builds emit a function call per frame allocation and `co_await` resume.

### 2.2 A Minimal Value-Only `<memory_resource>` Surface

Exposing this three-symbol interface directly in `<memory_resource>` gives separately authored coroutine libraries one shared channel without Boost linkage. Passing `memory_resource*` by value instead of returning `memory_resource*&` also prevents callers from capturing `&mr` across `co_await`.

The candidate `<memory_resource>` surface below adapts [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.5 to `namespace std::pmr` and includes `frame_allocator_guard`:

```cpp
// candidate <memory_resource> surface evaluated in this paper
namespace std::pmr {

[[nodiscard]] memory_resource* get_current_frame_allocator() noexcept;
void set_current_frame_allocator(memory_resource* mr) noexcept;

class [[nodiscard]] frame_allocator_guard
{
    memory_resource* prev_; // exposition only
    bool active_ = true;    // exposition only

public:
    frame_allocator_guard() noexcept;
    explicit frame_allocator_guard(memory_resource* mr) noexcept;
    void restore() noexcept;
    ~frame_allocator_guard() noexcept;

    frame_allocator_guard(frame_allocator_guard const&) = delete;
    frame_allocator_guard& operator=(frame_allocator_guard const&) = delete;
};

} // namespace std::pmr
```

`frame_allocator_guard(mr)` saves the current thread slot in `prev_` and writes `mr`. The default constructor saves `prev_` without modifying the slot (`safe_resume` pattern). Calling `restore()` writes `prev_` back once and sets `active_ = false`. When invoking two-phase launchers such as `run(ex, alloc)(my_task())` in [`run.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/run.hpp#L644-L745), calling `restore()` immediately after `my_task()` constructs its frame restores the caller's slot before suspension. `~frame_allocator_guard()` restores on exception unwind and does nothing after `restore()`. Callers must not leave `frame_allocator_guard` active across a `co_await` suspension point, and [`chain_state::resume`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/coro_chain.hpp#L371-L391) retains explicit `try`/`catch` around `leaf_.resume()` because MSVC `/O2` treats `__builtin_coro_resume` as non-throwing and omits unwind tables for automatic destructors (affecting any RAII guard around throwing `.resume()` calls under MSVC `/O2`).

Standardizing this interface removes Capy's compiled [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/frame_allocator.cpp#L20) target and eliminates manual `saved_tls_` and `restored_` fields in `run`, `run_async`, and `run_blocking`, as well as the local `saved` restore in `noexcept` `safe_resume`.

---

## 3. Unix Shared Libraries Coalesce Inline TLS While Windows /MD DLLs Need One `TlsAlloc` Slot

This section evaluates how `<memory_resource>` implements the three-symbol slot across static and dynamic targets. Subsections 3.1 through 3.4 examine Unix happy cases, Windows `/MD` and `/MT` DLL rules, compiler Quality-of-Implementation (QoI) bugs, and explicit scope limits.

| Build Configuration | Implementation Mechanism | Cross-Library Sharing | Steady-State Read Cost | Limiting Boundary |
|---|---|---|---|---|
| Static executable (ELF static, Windows `/MT` `.exe`) | Inline `constinit thread_local` | Single binary | 1 load (`fs:` x86-64), 4 insns (AArch64), or `_tls_index` (Windows) | GCC and MSVC `noinline` until compiler fixes |
| Unix `.so` / `.dylib` (`-fvisibility=hidden`) | Inline `constinit thread_local` + `visibility("default")` | Coalesced by `ld.so` / `dyld` | `__tls_get_addr`, `TLSDESC` (5-9 insns), or `_tlv_get_addr` (12-13) | Isolated `dlopen(..., RTLD_LOCAL)` plugins |
| Windows `/MD` DLLs | One `TlsAlloc` index `K` in STL satellite DLL | Shared via satellite DLL (1 slot) | 1 DLL import call (`TlsGetValue` or `TlsGetValue2`) | Opaque to Heap Allocation eLision Optimization (HALO) |
| Windows `/MT` Multi-DLL | Private `libcpmt.lib` copy per binary image | Shared within each binary image | Direct static `TlsAlloc` or `_tls_index` | Cross-DLL `/MT` STL unsupported |

*Table 1: Implementation mechanism, cross-library sharing, read cost, and boundary limits across four build modes, showing that only Windows dynamic builds require an out-of-line standard-library slot.*

### 3.1 Happy Cases: Static Binaries and Unix Shared Libraries

Unix toolchains already provide every building block needed to coalesce an inline `thread_local` pointer without a compiled runtime library. On ELF (Linux, FreeBSD, NetBSD) and Mach-O (macOS, iOS), an inline `constinit thread_local memory_resource*` initialized to `nullptr` lowers per Ulrich Drepper's [`tls.pdf`](https://akkadia.org/drepper/tls.pdf) to zero-initialized static TLS (`.tbss` on ELF, `__DATA,__thread_bss` on Mach-O), omitting `_ZTW` lazy-initialization wrappers and `__cxa_thread_atexit` thread-exit destructor hooks. On Linux x86-64 static executables (`local-exec`), reading the slot takes one segment load (`mov rax, qword ptr fs:[sym@TPOFF]`). On 64-bit ARM (`AArch64`), default `-mtls-size=24` uses four instructions ([`arm64-tls-local-exec.ll`](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/llvm/test/CodeGen/AArch64/arm64-tls-local-exec.ll); three under `-mtls-size=12`). On macOS, executables still resolve thread-local variables dynamically through `dyld` and `_tlv_get_addr` ([`threadLocalHelpers.s`](https://github.com/apple-oss-distributions/dyld/blob/fd8d0c4d52320ebf64db34f3cb280310d905c5ae/libdyld/threadLocalHelpers.s): 12 total instructions on x86-64, 13 on arm64 including caller loads).

In Unix shared libraries compiled with `-fvisibility=hidden`, inline variables default to hidden visibility (`STV_HIDDEN` on ELF, `N_PEXT` on Mach-O), as shown in [`clang/lib/AST/Decl.cpp`](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/clang/lib/AST/Decl.cpp#L548-L556). Marking the inline `constinit thread_local` pointer `__attribute__((visibility("default")))` (already `BOOST_CAPY_SYMBOL_VISIBLE` in [`config.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/detail/config.hpp#L187)) lets `ld.so` and `dyld` coalesce definitions across the executable, `DT_NEEDED` libraries, `.dylib` images, and `RTLD_GLOBAL` plugins without a compiled `.cpp` target. Standard x86-64 `-fPIC` shared objects default to `global-dynamic` (`__tls_get_addr`), whereas `-mtls-dialect=gnu2` (`TLSDESC`, 5-9 instructions) and `-ftls-model=initial-exec` (2-4 instructions, constrained by `dlopen` static-TLS surplus) offer faster paths. Two dynamic-linker boundaries apply:

- **Dynamic symbol export from executables:** When an executable defines the variable with no `DT_NEEDED` consumer at link time and later loads an `RTLD_GLOBAL` plugin via `dlopen`, the executable must export the symbol into `.dynsym` (for example via `--export-dynamic-symbol`) so `dlopen` resolves to the executable's slot.
- **Isolated `RTLD_LOCAL` plugins:** Plugins loaded with `dlopen(..., RTLD_LOCAL)` keep separate weak definitions unless a global image already defines the slot (or `STB_GNU_UNIQUE` is emitted on glibc Linux, which pins the module with `DF_1_NODELETE` so `dlclose` cannot unload it).

Clang 16 introduced `@llvm.threadlocal.address` so `EarlyCSE` and `GVN` stop caching TLS addresses across `@llvm.coro.suspend` ([`#47179`](https://github.com/llvm/llvm-project/issues/47179)). Remaining loop hoisting in `LICM` ([`#63022`](https://github.com/llvm/llvm-project/issues/63022)) and `LoopRotate` ([`#81937`](https://github.com/llvm/llvm-project/pull/81937)) was fixed in Clang 17 and Clang 19 respectively, so modern Clang inlines `constinit thread_local` safely across suspension points.

Unix static and shared builds therefore achieve header-driven, cross-library frame pooling on Clang 19+ using existing visibility attributes and zero new language primitives.

### 3.2 The Windows Portable Executable / Common Object File Format (PE/COFF) DLL Boundary (`/MD` vs. `/MT`)

Unlike Unix linkers, Windows PE/COFF cannot coalesce an inline `thread_local` variable across DLL boundaries. MSVC rejects `dllexport` and `dllimport` on `thread_local` ([Compiler Error C2492](https://learn.microsoft.com/en-us/cpp/error-messages/compiler-errors-1/compiler-error-c2492)), and the Windows loader assigns each `.exe` and `.dll` a distinct `_tls_index` inside `ThreadLocalStoragePointer` (`gs:[0x58]` on 64-bit x86, `[x18 + 0x58]` on ARM64 per the [ARM64 Windows Application Binary Interface (ABI) conventions](https://learn.microsoft.com/en-us/cpp/build/arm64-windows-abi-conventions), and `fs:[0x2C]` on 32-bit x86). Because inline definitions split across DLLs, Boost.Capy compiles [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/frame_allocator.cpp#L20) under `BOOST_CAPY_DYN_LINK`.

Standardizing the slot inside the C++ Standard Template Library (STL) solves `/MD` and `/MDd` sharing using Microsoft STL's existing satellite-DLL pattern documented in [`docs/import_library.md`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/docs/import_library.md) and [`stl/src/memory_resource.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/memory_resource.cpp):

- **How a `/MD` STL satellite DLL shares one slot without `.tls`:** In [`stl/src/memory_resource.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/memory_resource.cpp), `std::pmr::get_default_resource()` already shares one process-wide atomic pointer across every `/MD` binary through `msvcp140_1.dll`. Because [`docs/import_library.md`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/docs/import_library.md) forbids adding new shared global state to existing DLL export surfaces, adding `get_current_frame_allocator()` requires a new STL satellite DLL (following `msvcp140_1.dll` and `msvcp140_atomic_wait.dll` in [`stl/CMakeLists.txt`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/CMakeLists.txt)), which updates `vc_redist` deployment. Because satellite DLLs call [`DisableThreadLibraryCalls`](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-disablethreadlibrarycalls) in [`stl/src/dllmain_satellite.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/dllmain_satellite.cpp) (`microsoft/STL#1085`, [`#1142`](https://github.com/microsoft/STL/pull/1142)) - an optimization Microsoft Learn states does not run when static TLS is enabled - the satellite DLL avoids static `.tls`. Instead, it calls [`TlsAlloc`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-tlsalloc) once on `DLL_PROCESS_ATTACH` to reserve one opaque Operating System (OS) index `K` (`0 <= K < 1088`), keeping `set_current_frame_allocator()` as a no-op and returning `nullptr` from `get_current_frame_allocator()` if `TlsAlloc` returns `TLS_OUT_OF_INDEXES` so process startup never fails. `get_current_frame_allocator()` invokes [`TlsGetValue2`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-tlsgetvalue2) via dynamic `GetProcAddress` lookup on Windows 11 24H2+ (which leaves `LastErrorValue` unmodified and skips validation for indices `0..63`, like `TlsGetValue`) or falls back to `TlsGetValue` saving and restoring `GetLastError()`; `set_current_frame_allocator()` calls `TlsSetValue`. On `DLL_PROCESS_DETACH`, `TlsFree(K)` runs when dynamically unloaded (`lpvReserved == nullptr` and `K != TLS_OUT_OF_INDEXES`), while process exit leaves `K` valid until teardown finishes. Because the slot holds only a non-owning `memory_resource*`, no per-thread heap slab, `DLL_THREAD_DETACH` cleanup, or type-interning table is needed.
- **Why multi-DLL `/MT` is out of scope:** Under static CRT linkage (`/MT` and `/MTd`), each DLL links a private copy of `libcpmt.lib`, duplicating `std::pmr::get_default_resource()` and `std::osyncstream` mutex tables ([`stl/src/syncstream.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/syncstream.cpp)). Passing `std::pmr::memory_resource*`, `std::error_code`, or `task<T>` across `/MT` DLL boundaries falls outside MSVC's supported contract ([Microsoft Learn](https://learn.microsoft.com/en-us/cpp/c-runtime-library/potential-errors-passing-crt-objects-across-dll-boundaries), [`microsoft/STL#6166`](https://github.com/microsoft/STL/discussions/6166)). Self-contained `/MT` executables share the slot normally within the single image.

One opaque `TlsAlloc` index in an STL satellite DLL thus solves Windows `/MD` cross-library sharing cleanly, matching `std::pmr::get_default_resource()` with zero new language machinery.

### 3.3 Remaining Compiler Quality-of-Implementation Items

Two optimizer gaps remain outside Windows DLL boundaries, and both are compiler fixes on standard `constinit thread_local`:

1. **GCC and MSVC coroutine TLS caching:** Returning `memory_resource*&` lets callers hold a reference across `co_await`, triggering frame spills in GCC (`build_co_await` and `flatten_await_stmt` in [`gcc/cp/coroutines.cc`](https://github.com/gcc-mirror/gcc/blob/f5315379033acba59395ee5ddcb8f5ddc9a8482e/gcc/cp/coroutines.cc#L1324)) and MSVC. Switching Capy's internal `detail::current_frame_allocator_ref()` helper to value-only `get()` and `set()` would eliminate caller reference spills. GCC's remaining interprocedural hoisting of pure TLS reads and MSVC's coroutine `noinline` workaround (distinct from fiber-safety [`/GT`](https://learn.microsoft.com/en-us/cpp/build/reference/gt-support-fiber-safe-thread-local-storage)) require compiler bugfixes analogous to Clang `#47179`, `#63022`, and `#81937`.
2. **Dead-store elimination (DSE) after HALO (`CoroElide`):** In LLVM's [`PassBuilderPipelines.cpp`](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/llvm/lib/Passes/PassBuilderPipelines.cpp#L692-L700), `DSEPass` (line 692) runs before `CoroElidePass` (line 700), while `CoroSplitPass` ([line 939](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/llvm/lib/Passes/PassBuilderPipelines.cpp#L939)) clears `isPresplitCoroutine()` afterward in [`CoroSplit.cpp`](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/llvm/lib/Transforms/Coroutines/CoroSplit.cpp#L2358). Once `CoroElide` removes `operator new` (including under `[[clang::coro_await_elidable]]` from Clang 20+ [`#99282`](https://github.com/llvm/llvm-project/pull/99282), detected in Capy's [`config.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/detail/config.hpp#L236-L244)), running post-split `DSE` folds adjacent `@llvm.threadlocal.address` stores for every `constinit thread_local` pointer without new Intermediate Representation (IR) intrinsics.

Fixing compiler TLS caching and post-`CoroElide` DSE improves all C++ `thread_local` code rather than adding a coroutine-only slot template.

### 3.4 Scope Boundaries of Ambient Propagation

Five boundaries define the exact safety contract of any per-thread frame-allocator slot:

1. **Preconstructed tasks and argument suspension:** Calling `auto t = my_task(); run_async(ex, &mr)(std::move(t));` or `co_await run(&mr)(make_task(co_await read_arg()))` runs `operator new` outside the guard window, so `my_task()` reads the allocator active at construction time.
2. **Direct `std::coroutine_handle<>::resume()`:** Calling `.resume()` directly without `safe_resume`, `chain_state::resume()`, or `frame_allocator_guard` leaves any inner slot write active on the calling thread after `.resume()` returns. Frame deallocation stays memory-safe because `operator delete` reads the footer pointer.
3. **Active guards across `co_await`:** Leaving a `frame_allocator_guard` active across `co_await` risks restoring Thread A's saved pointer onto Thread B upon resumption or teardown.
4. **Dynamically unloaded plugin resources (`FreeLibrary` / `dlclose`):** A `std::pmr::memory_resource` whose virtual-function table resides in a dynamically loaded plugin must stay mapped until every coroutine frame carrying its pointer in a frame footer has been destroyed.
5. **User-space fibers and freestanding targets:** Switching Win32 fibers (`SwitchToFiber`) within an active guard moves execution across fiber stacks unless the Windows STL backs the slot with `FlsAlloc` (`4,080` indices since Windows 10 19H1 per [`ntpebteb.h`](https://github.com/winsiderss/phnt/blob/master/ntpebteb.h)) instead of `TlsAlloc` (`1,088` indices). Freestanding interrupt handlers without TLS use `std::allocator_arg_t` ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8).

Stating these five contracts explicitly prevents silent misuse across thread migration, plugin unloading, and freestanding builds.

---

## 4. Per-Thread Propagation Keeps C++20 Signatures Clean Where Senders Thread Parameters or Defer to `connect`

This section compares the three-symbol `<memory_resource>` model against `std::allocator_arg_t` on `std::execution::task` (Subsection 4.1) and against `connect`-time deferred allocation on `std::execution::function` (Subsection 4.2).

| Property | `std::pmr::get_current_frame_allocator` (adapted from [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) | `std::allocator_arg_t` on `std::execution::task` ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)) | `std::execution::function` + `get_frame_allocator` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)) |
|---|---|---|---|
| Allocation timing | At coroutine call (`operator new`) | At coroutine call (`operator new`) | At `connect()` via receiver environment |
| Signature impact | None (`task<T>`) | `allocator_arg_t, Alloc` on pooled coroutines | None (`function<Sig, Ts...>`) |
| Separate `.cpp` and virtuals | Yes (8-byte `task<T>`) | Split `task<T, Env>` if `Environment` varies | Yes (`function` erases sender factory) |
| Preconstructed objects | Uses call-time slot | Explicit at call site | Allocates at `connect()` |
| GPU device code (`CUDA` / `HIP`) | Not supported (coroutines) | Not supported (coroutines) | Intended (`P4223R2` Section 13.1; not yet run on device) |
| Toolchain readiness | C++20 (`Clang` / `GCC` / `MSVC`) | C++26 (`task`) | C++26 library (`exec::function`); `D4471R0`/`D4481R0` not yet in compilers |

*Table 2: Structural and toolchain trade-offs across the three frame-allocator models, clarifying how call-time `task<T>` signatures, `allocator_arg_t`, and `connect`-time senders divide the design space.*

### 4.1 Comparison With Dietmar K&uuml;hl's `allocator_arg_t` on `std::execution::task` (`P3552R3`, `P3980R1`, `P4453R1`)

`std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) by Dietmar K&uuml;hl and Maikel Nadolski) and its allocator specifications ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) by Dietmar K&uuml;hl; [P4453R1](https://isocpp.org/files/papers/P4453R1.html) by Dietmar K&uuml;hl and Lucian Radu Teodorescu) provide three properties: zero reliance on ambient per-thread state, explicit per-call allocator selection usable in freestanding or interrupt-driven contexts, and separation between coroutine frame allocation (`operator new`) and child-environment allocation (`get_allocator` and `get_scheduler_allocator` on the receiver).

In [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) (Wording Change A, addressing United States National Body comments `US 254-385`, `US 253-386`, `US 255-384`, and `US 261-391`), `promise_type::operator new` checks the first parameter (or second parameter after `const This&` on member functions) for `std::allocator_arg_t`. When present, `P3980R1` accepts any allocator type `Alloc` directly and rebinds it via `allocator_traits<Alloc>::rebind_alloc<U>` rather than requiring conversion to `Environment::allocator_type`. When `std::allocator_arg_t` is omitted, `operator new(size_t)` constructs `allocator_type()` (`std::allocator<std::byte>` under the default `env<>` parameter in [`[exec.task]`](https://eel.is/c++draft/exec.task)). [P4453R1](https://isocpp.org/files/papers/P4453R1.html) (responding to Ireland comment `IE-133`) adds `get_scheduler_allocator` so `task_scheduler` allocates type-erased schedulers from the receiver environment at `start()`, leaving frame `operator new` controlled by `allocator_arg_t`.

To route a caller-chosen pool through nested coroutines without falling back to `allocator_type()`, every pooled coroutine in the chain accepts and forwards `(std::allocator_arg, alloc)`, shown side-by-side below:

```cpp
// A. std::execution::task passing allocator_arg_t (P3980R1 Wording Change A)
using pmr_alloc = std::pmr::polymorphic_allocator<std::byte>;

ex::task<int, custom_env> read_frame(
    std::allocator_arg_t, pmr_alloc alloc, stream& s) {
    int hdr = co_await read_header(std::allocator_arg, alloc, s);
    co_return hdr + 1;
}

// B. ContextAwaitable task reading the per-thread slot (P4003R4)
capy::task<int> read_frame(stream& s) {
    int hdr = co_await read_header(s);
    co_return hdr + 1;
}
```

Both designs are valid trade-offs: `allocator_arg_t` keeps allocation explicit in every signature (at the cost of updating signatures and splitting `task<T, Environment>` types when `Environment` varies across libraries, per [P4089R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4089r1.pdf)), whereas `get_current_frame_allocator()` keeps one `task<T>` interface across libraries while relying on synchronous per-thread propagation.

### 4.2 Comparison With Ian Petersen's Deferred-Allocation Model (`P4223R2`, `D4471R0`, `D4481R0`, `D4482R0`)

In [P4223R2](https://isocpp.org/files/papers/P4223R2.html), Ian Petersen diagnoses the same interface goal: Virtual and separately compiled asynchronous functions must hide implementation structure while letting callers choose where frames live. His `std::execution::function` and `std::execution::get_frame_allocator` query (implemented in [`NVIDIA/stdexec#2040`](https://github.com/NVIDIA/stdexec/pull/2040) and crediting [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) and [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)) solve the timing problem inside the sender model by deferring allocation from call time to `connect()`:

- **Zero ambient state and preconstructed safety:** Constructing `std::execution::function<Sig, Ts...>` stores only curried arguments and a stateless factory. Connecting it queries `get_frame_allocator` on the receiver environment, so stored or moved objects allocate cleanly from the caller's pool with zero TLS.
- **Noexcept `connect` contracts and coroutine-free design:** `std::execution::function` derives `connect` exception guarantees from the caller's allocator and avoids C++20 coroutine frames, targeting future GPU execution (`CUDA` and `HIP`, though `P4223R2` Section 13.1 notes `exec::function` has not yet run in device code).
- **A forward C++29 roadmap for compiler-lowered bodies:** Petersen's companion drafts [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), and [D4482R0](https://isocpp.org/files/papers/D4482R0.html) outline direct-style coroutine-less functions returning `std::execution::function`, typed-error `catch` blocks without exceptions, and an `operation_handle` calling convention with an async frame stack.

Deferring allocation until `connect()` trades two engineering properties against C++20 coroutine propagation:

1. **Current sender overhead vs. future compiler lowering:** Under C++26 `std::execution::function`, storing curried arguments and connecting type-erased operation states adds moves and indirect branches. In `D4481R0` Section 3.1, an inline-completing two-call cache miss executes `2,484` instructions on GCC 13.3 (`2,010` on Clang 18.1) versus `732` synchronous instructions (`589` on Clang). In companion report `P4240R0`, [`demo_4_allocators_and_telemetry.cpp`](https://github.com/cppalliance/corosio/blob/5eb259f64974d9de9290e36d2f1e6480b5f9f494/example/execution/demo_4_allocators_and_telemetry.cpp#L944-L1042) measures 6,400 loopback socket reads on Windows Release builds (Clang 22.1, WinLibs GCC 16.2, and MSVC 14.51 with `capy::get_recycling_memory_resource()`). The connected operation state (`sizeof(op_r)`) takes `208-216` bytes with default `std::allocator` and `232-240` bytes with polymorphic-memory-resource (PMR) `get_frame_allocator`, compared with an `8`-byte `capy::task` handle (plus its separately allocated frame and 8-byte footer). `exec::function` executes `1,934-2,098` ns/op when erased per batch (`1,954.1` ns/op on MSVC vs. `1,970.6` ns/op for `capy::task`) and `1,973-2,215` ns/op when erased per operation, while `capy::task` runs in `1,912-2,030` ns/op. `D4481R0`'s `operation_handle` prototype cuts that GCC miss count to `779` instructions (`684` on Clang), pending compiler support across GCC, Clang, and MSVC.
2. **Existing C++20 `coroutine_handle` compatibility and direct bridging:** `D4471R0` defines a coroutine-less lowering without `promise_type` or `std::coroutine_handle`. Meanwhile, [`corosio_exec.hpp`](https://github.com/cppalliance/corosio/blob/5eb259f64974d9de9290e36d2f1e6480b5f9f494/example/execution/corosio_exec.hpp#L943-L982) already bridges both worlds bidirectionally: It reads `exec::get_frame_allocator` into `set_current_frame_allocator()` via an RAII `tls_guard` before calling socket coroutines, and `await_sender` exports the coroutine's `frame_allocator` back through `exec::get_frame_allocator` so awaited `exec::function` operations reuse the same stack arena with zero global allocations.

Standardizing `get_current_frame_allocator()` and `set_current_frame_allocator()` serves C++20 coroutine ecosystems on shipping compilers today while aligning with `std::execution::get_frame_allocator` across mixed pipelines.

---

## 5. Expected Objections

This section addresses five committee questions using the platform mechanics and benchmarks presented above.

### "Why not reuse `std::pmr::get_default_resource()` instead of adding a new slot?"

As Section 3.2 notes, `std::pmr::get_default_resource()` stores one process-wide atomic pointer (`stl/src/memory_resource.cpp`). Coroutine pools (`monotonic_buffer_resource`, recycling pools) are unsynchronized or thread-scoped and apply only during short launch windows (`run`, `run_async`). Mutating the global default resource would hijack unrelated `std::pmr::vector` or `std::pmr::string` allocations on every thread, whereas `get_current_frame_allocator()` isolates coroutine frame pooling per thread.

### "Does this three-symbol `<memory_resource>` facility depend on adopting the rest of `P4003R4`?"

No. Any C++20 coroutine task type, third-party launcher, or `corosio_exec` bridge can adopt `std::pmr::get_current_frame_allocator()`, `std::pmr::set_current_frame_allocator()`, and `std::pmr::frame_allocator_guard` standalone. `P4003R4` builds its `await_context` propagation on top of this shared slot.

### "A standard thread-local slot leaks if someone calls `std::coroutine_handle<>::resume()` directly."

Yes. Calling raw `.resume()` without a save/restore wrapper leaves inner slot writes active on the calling thread (Section 3.4). Frame deallocation stays memory-safe via the footer pointer, and compliant launchers and bridges enforce save/restore around `.resume()`.

### "Adding a global thread-local slot in `<memory_resource>` burdens freestanding or embedded platforms."

`std::pmr` is already part of the hosted library surface alongside `std::pmr::get_default_resource()`. Freestanding or interrupt-reentrant coroutines never link `<memory_resource>` and use `std::allocator_arg_t` ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8) without touching per-thread storage.

### "Windows `/MD` DLL calls are slow, and `/MT` DLLs will not share the slot."

Under `/MD`, one `TlsGetValue` / `TlsGetValue2` call in a satellite DLL reads a single Thread Environment Block (`TEB`) slot, matching `std::pmr::get_default_resource()`'s cost model with zero heap slabs or `DllMain` thread-detach hooks. Cross-DLL `/MT` builds already isolate `std::pmr::new_delete_resource()`, `std::pmr::get_default_resource()`, and `std::error_category`, making cross-DLL `/MT` C++ object sharing invalid independent of frame allocators.

---

## 6. Conclusion

Cross-library coroutine frame pooling does not need generic template slot registries, dynamic initializer tables, per-thread heap blocks, or custom IR intrinsics. On static executables and Unix shared libraries marked with default symbol visibility, `constinit thread_local` already coalesces across shared-library boundaries, and Clang 17 and Clang 19 resolved coroutine TLS hoisting. Only Windows DLLs split inline `thread_local` (`C2492`), and one opaque `TlsAlloc` index inside a standard-library `/MD` satellite DLL solves `/MD` sharing using the binary-compatibility model shipped for `std::pmr::get_default_resource()`.

Two complementary models occupy adjacent parts of the design space. `std::allocator_arg_t` on `std::execution::task` keeps allocators explicit at every call site while threading parameters and splitting `Environment` types, and `connect`-time deferred allocation handles preconstructed operations and future GPU execution for `std::execution::function` as compiler support matures. Standardizing `std::pmr::get_current_frame_allocator()`, `std::pmr::set_current_frame_allocator()`, and `std::pmr::frame_allocator_guard` alongside [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) or standalone in `<memory_resource>` gives C++20 coroutine libraries portable frame pooling on shipping toolchains while bridging to `std::execution::get_frame_allocator`, and leaves GCC, MSVC, and LLVM free to close remaining inline-TLS caching and post-`CoroElide` DSE gaps on standard `constinit thread_local`.

---

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author developed and maintains [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) and believes coroutine-native I/O is a practical foundation for networking in C++.

Coroutine-native I/O and `std::execution` are complementary. Each serves the domain where its design choices pay off.

The author has published Boost libraries and has a stake in the project's success.

This paper uses AI.

This analysis relies on published WG21 papers, compiler issue trackers and source trees (LLVM, Clang, GCC, Microsoft STL), [Boost.Capy](https://github.com/cppalliance/capy) commit `ccb7fc312991ea738f6c1e77bce5d1729884d70e`, and [Boost.Corosio](https://github.com/cppalliance/corosio) commit `5eb259f64974d9de9290e36d2f1e6480b5f9f494` rather than a patched standard-library prototype.

This paper asks for nothing.
