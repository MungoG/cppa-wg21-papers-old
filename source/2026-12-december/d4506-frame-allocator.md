---
title: "Coroutine Frame Allocator Customization Without Parameter Pollution"
document: P4506R0
date: 2026-12-08
intent: info
audience: EWG, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

One per-thread pointer in `<memory_resource>` lets callers customize C++20 coroutine frame allocators across libraries without `std::allocator_arg_t` parameters or new language rules.

In C++20, `promise_type::operator new` runs before a coroutine returns a task or connects to a receiver. Providing `get_current_frame_allocator()`, `set_current_frame_allocator()`, and `frame_allocator_guard` in `<memory_resource>` keeps coroutine signatures clean while remaining compatible with hybrid `std::allocator_arg_t` overloads and `std::execution::get_frame_allocator` adapters. Static executables and Unix shared libraries can either inline this slot as a `constinit thread_local` pointer with default symbol visibility or export it out-of-line from the C++ runtime library (as demonstrated in a GCC/libstdc++ prototype), while Windows dynamic builds can store it in one fiber-local storage index inside a shared standard-library dynamic-link library matching `std::pmr::get_default_resource()`.

## Revision History

### R0: December 2026

- Initial draft evaluating standardized per-thread frame-allocator customization (`get_current_frame_allocator`, `set_current_frame_allocator`, and `frame_allocator_guard`) against `std::allocator_arg_t` on `std::execution::task` and deferred allocation on `std::execution::function`.
- Tightened `frame_allocator_guard` specification (constructors marked `[[nodiscard]]`, `active_` always armed on construction so inner mutations are still restored when `prev_ == mr`, direct write on restore without an extra read-before-write call); clarified single-hop propagation limits, raw-`.resume()` dangling-pointer risk, `promise_type::operator new` alignment parameters, HALO/fiber/`FLS_OUT_OF_INDEXES` boundaries, and ambient-state trade-offs; added GCC/libstdc++ prototype implementation experience and Compiler Explorer demo.

## 1. Introduction

When a caller invokes a C++20 coroutine, the compiler calls `promise_type::operator new` before constructing the return object or running the coroutine body. [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) examines every C++20 customization point and shows that only two channels reach `operator new`: passing `std::allocator_arg_t` in the parameter list ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)), or reading per-thread state as explored in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf). Requiring `std::allocator_arg_t` makes every coroutine signature and `co_await` expression in a call chain take an allocator argument unrelated to the operation, and prevents uniform virtual signatures when callers only want ordinary parameter lists.

This analysis evaluates adding `get_current_frame_allocator()`, `set_current_frame_allocator()`, and a Resource Acquisition Is Initialization (RAII) `frame_allocator_guard` to `namespace std::pmr` in `<memory_resource>`, alongside `std::allocator_arg_t` on `std::execution::task` and deferred `connect()` allocation on `std::execution::function` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)). The evaluation establishes three results:

1. Defining two value-only functions and a guard in `<memory_resource>` enables cross-library coroutine frame customization across hosted platforms while leaving freestanding targets on [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8's hybrid `std::allocator_arg_t` overload.
2. Static executables and Unix shared libraries can inline `constinit thread_local` with default visibility or export the slot out-of-line from the C++ runtime library (immune to `RTLD_LOCAL`, `-Bsymbolic`, and version-script splits), whereas Windows dynamic-link libraries (DLLs) share one `FlsAlloc` index inside a standard-library extension DLL with fallback to the default allocator.
3. Per-thread propagation serves C++20 coroutine libraries on shipping compilers today while coexisting with explicit `std::allocator_arg_t` (`P3980R1`) and Ian Petersen's `connect()`-time `get_frame_allocator` model (`P4223R2`).

This analysis assumes hosted platforms that provide C++20 coroutines, `<memory_resource>`, and per-thread storage ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 9.1), assumes callers do not pass standard-library objects across Windows static-runtime DLLs, and assumes callers invoke launch wrappers or resume guards so per-thread state bridges only synchronous call windows.

## 2. A Three-Symbol `<memory_resource>` Interface Solves the Timing Problem

Standardizing one concrete frame-allocator slot in `<memory_resource>` lets separately authored task types and launch wrappers share a caller-chosen allocator without library-specific compiled dependencies. Extending [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.5, the interface places two value-only functions and an RAII guard in `namespace std::pmr`:

```cpp
// candidate <memory_resource> additions
namespace std::pmr {

[[nodiscard]] memory_resource* get_current_frame_allocator() noexcept;
void set_current_frame_allocator(memory_resource* mr) noexcept;

class [[nodiscard]] frame_allocator_guard
{
    memory_resource* prev_; // exposition only
    bool active_ = true;    // exposition only

public:
    [[nodiscard]] frame_allocator_guard() noexcept;
    [[nodiscard]] explicit frame_allocator_guard(memory_resource* mr) noexcept;
    void restore() noexcept;
    ~frame_allocator_guard() noexcept;

    frame_allocator_guard(frame_allocator_guard const&) = delete;
    frame_allocator_guard& operator=(frame_allocator_guard const&) = delete;
};

} // namespace std::pmr
```

Three design choices govern this surface:

- **Value-only access:** `get_current_frame_allocator()` and `set_current_frame_allocator()` pass `memory_resource*` by value instead of returning `memory_resource*&`. Avoiding reference returns stops caller expressions from holding an address into Thread-Local Storage (TLS) across `co_await`.
- **Scoped guard with redundant-write skip on entry:** `frame_allocator_guard(mr)` saves the active slot in `prev_`, arms restoration (`active_ = true`) unconditionally, and calls `set_current_frame_allocator(mr)` only when `prev_ != mr`, skipping a redundant write when nested callers keep the same allocator. Keeping `active_ = true` even when `prev_ == mr` ensures that inner mutations to the slot (via `set_current_frame_allocator` or an unguarded `.resume()`) are still undone on exit. Calling `restore()` or destroying the guard checks `active_`, sets `active_ = false`, and writes `prev_` back directly rather than issuing a read-before-write check (`get_current_frame_allocator() != prev_`), avoiding an extra cross-library call on every normal teardown where `prev_ != mr` and an unnecessary branch on thread-private TLS. Both constructors carry `[[nodiscard]]` (matching `std::scoped_lock`) because `class [[nodiscard]]` alone warns only on function return values and not on discarded temporaries such as `frame_allocator_guard{mr};`. A default-constructed guard saves `prev_` without modifying the slot (`active_ = true`) for `noexcept` resume wrappers (while throwing `.resume()` calls on MSVC `/O2` require `try`/`catch` calling `restore()`).
- **Default `nullptr` contract and footer deallocation:** `get_current_frame_allocator()` returns `nullptr` when no guard is active. A coroutine's `operator new` falls back to `std::pmr::get_default_resource()` (or `std::pmr::new_delete_resource()`) on `nullptr`, and writes the allocating pointer into a trailing frame footer so `operator delete` never reads TLS when freeing a frame on another thread.

The illustrative C++20 snippet below shows a caller wrapping a child coroutine creation (`guard` covers the child's `operator new`), followed by a promise storing the resource pointer in a footer for thread-independent `operator delete` (standard C++20/23/26 `[dcl.fct.def.coroutine]` passes only `std::size_t`, not `std::align_val_t`, to `promise_type::operator new`, so frames allocate at `alignof(std::max_align_t)`):

```cpp
// Hypothetical C++20 usage showing call-time slot propagation and footer cleanup:
task<int> run_with_allocator(std::pmr::memory_resource* mr)
{
    std::pmr::frame_allocator_guard guard(mr);
    auto t = child_task(); // child operator new reads mr from slot
    guard.restore();       // restore caller slot before co_await suspends
    co_return co_await set_allocator_env(std::move(t), mr);
}

void* promise_base::operator new(std::size_t size)
{
    auto* mr = std::pmr::get_current_frame_allocator();
    if (!mr)
        mr = std::pmr::get_default_resource();

    auto total = size + sizeof(std::pmr::memory_resource*);
    void* raw = mr->allocate(total, alignof(std::max_align_t));
    std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
    return raw;
}

void promise_base::operator delete(void* ptr, std::size_t size) noexcept
{
    std::pmr::memory_resource* mr = nullptr;
    std::memcpy(&mr, static_cast<char*>(ptr) + size, sizeof(mr));
    mr->deallocate(ptr, size + sizeof(std::pmr::memory_resource*),
        alignof(std::max_align_t));
}
```

By themselves, these three `<memory_resource>` symbols govern only the immediate synchronous call hop (`operator new` of a child constructed while a guard is active). Propagating `mr` past a `co_await` across independently authored task types still requires a shared cross-suspension protocol: in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) Section 4.1, `mr` travels inside `await_context` through two-argument `await_suspend`, and each coroutine's `initial_suspend` or `await_resume()` writes its own `await_context` allocator back into the slot so nested child coroutines and symmetric transfers stay under the active chain's allocator. A third-party task type that reads `get_current_frame_allocator()` in `operator new` without storing and re-establishing `mr` across suspension points will still lose the caller's allocator after its first `co_await`. Standardizing these three `<memory_resource>` primitives therefore decouples synchronous `operator new` lookup from cross-suspension state while allowing cross-thread frame destruction, but relies on a shared resumption protocol for multi-hop propagation.

## 3. Static and Unix Builds Inline Thread-Local Storage While Windows Uses One `FlsAlloc` Slot

Standard libraries implement this three-symbol interface using native per-thread or per-fiber storage with no compiler language extensions. Subsection 3.1 covers static executables and Unix shared libraries, and Subsection 3.2 covers Windows DLLs and static runtime builds.

| Build Configuration | Implementation Mechanism | Cross-Library Sharing | Steady-State Read Cost | Key Boundary |
|---|---|---|---|---|
| Static executable (Linux/Berkeley Software Distribution (BSD) static, Windows `/MT` `.exe`) | Inline `constinit thread_local` | Single binary | Direct static TLS load | Requires non-hoisted TLS reads across `co_await`; per-thread only (not Win32/user-space fiber isolated) |
| Unix shared library (`.so` / `.dylib`, `-fvisibility=hidden`) | Inline `constinit thread_local` + `visibility("default")`, or runtime-library export (`libstdc++.so` / `libc++.dylib`) | Merged by `ld.so` / `dyld`, or single runtime-library slot | Indirect TLS lookup, TLS descriptor, `_tlv_get_addr`, or 1 runtime-library call | Inline form splits under `RTLD_LOCAL`, `-Bsymbolic`, or version scripts; runtime export avoids splits (subject to Apple `libc++.dylib` deployment-target gates) |
| Windows `/MD` DLLs (shared dynamic C Runtime) | One `FlsAlloc` index in shared standard-library DLL | Shared across `.exe` and `/MD` DLLs (1 slot) | 1 runtime DLL call (`FlsGetValue` / `FlsGetValue2`) | Cross-DLL call plus pre-24H2 `GetLastError()` save/restore overhead (virtual `memory_resource::allocate()` already defeats HALO across platforms) |
| Windows `/MT` multi-DLL (static C Runtime) | Private static library copy per binary | Per binary image only | Static `FlsAlloc` or `_tls_index` | Cross-DLL `/MT` standard library unsupported; static `thread_local` is not Win32 fiber isolated |

*Table 1: Platform lowering, cross-library sharing, read path, and operational boundaries across four build modes, showing why only Windows `/MD` dynamic libraries require a shared runtime DLL slot.*

### 3.1 Static Executables and Unix Shared Libraries Coalesce Inline Storage

Unix toolchains and static Windows executables can implement `get_current_frame_allocator()` and `set_current_frame_allocator()` inline in `<memory_resource>` with no extra runtime binary. An inline `constinit thread_local std::pmr::memory_resource*` initialized to `nullptr` lowers to zero-filled static storage (`.tbss` on Executable and Linkable Format (ELF) targets per Ulrich Drepper's [`tls.pdf`](https://akkadia.org/drepper/tls.pdf), `__DATA,__thread_bss` on Mach-O) without lazy-initialization wrappers or thread-exit destructor hooks. On static non-position-independent Linux x86-64 executables, reading the slot takes one segment-relative load; on macOS, `dyld` resolves `_tlv_get_addr` ([`threadLocalHelpers.s`](https://github.com/apple-oss-distributions/dyld/blob/fd8d0c4d52320ebf64db34f3cb280310d905c5ae/libdyld/threadLocalHelpers.s)) even inside executables.

Under `-fvisibility=hidden`, inline variables receive hidden visibility (`getLVForNamespaceScopeDecl` in [`clang/lib/AST/Decl.cpp`](https://github.com/llvm/llvm-project/blob/0b62994ac9b85722bb6b1e85d11b3f592533cdb8/clang/lib/AST/Decl.cpp#L722-L728)). Marking the inline `constinit thread_local` variable `__attribute__((visibility("default")))` lets `ld.so` and `dyld` merge definitions across the executable, linked shared libraries, `.dylib` files, and `RTLD_GLOBAL` plugins with no compiled library file. Three standard dynamic-linker rules still apply. Executables that load `RTLD_GLOBAL` plugins via `dlopen` later must export the symbol into `.dynsym` (for example via `--export-dynamic-symbol`). Linker version scripts (`local: *;`) or `-Bsymbolic` must not hide the symbol, and plugins loaded with `dlopen(..., RTLD_LOCAL)` isolate weak symbols unless a global image already defines the slot.

On the compiler side, Clang 16 introduced `@llvm.threadlocal.address` to resolve [`#47179`](https://github.com/llvm/llvm-project/issues/47179), and Clang 17 ([`#63022`](https://github.com/llvm/llvm-project/issues/63022)) and Clang 19 ([`#81937`](https://github.com/llvm/llvm-project/pull/81937)) closed follow-up TLS hoisting bugs across coroutine suspension points. GCC lowers coroutines in the C++ front end before GIMPLE optimization (`gcc/cp/coroutines.cc`), so every `co_await` returns from the actor function and every resumption re-enters it from the top, re-evaluating TLS addresses rather than hoisting them across suspension points. Toolchains that still hoist or cache inline `thread_local` addresses across `co_await` require non-inlined accessors until fixed, or can export the slot from `libstdc++.so` or `libc++.dylib` alongside `std::pmr::get_default_resource()` (trading a cross-library call for immunity to `RTLD_LOCAL`, `-Bsymbolic`, and version-script splits, while noting that adding an exported symbol to Apple's OS-bundled `libc++.dylib` introduces deployment-target availability constraints). Note also that Unix `thread_local` storage is per OS thread rather than per user-space fiber (`ucontext` or Boost.Context), unlike Windows `/MD` `FlsAlloc`.

A GCC/libstdc++ prototype ([`067c2e8`](https://github.com/villevoutilainen/gcc/commit/067c2e875ec0c9cc8517a67d502c337d7e59ffa8)) implements this surface by exporting `get_current_frame_allocator()` and `set_current_frame_allocator()` out-of-line from `libstdc++.so` (`libstdc++-v3/src/c++17/memory_resource.cc`, versioned under `GLIBCXX_3.4.37` alongside `get_default_resource()`), defining `frame_allocator_guard` inline in `<memory_resource>` with `[[nodiscard]]` constructors and unconditional restore-arming, and exporting all three names from the `std` module (`src/c++23/std.cc.in`). Its tests pass across C++17–C++26, `abi.exp`, `std-module-exports`, multi-threaded `-O2` coroutine suspension/resumption and cross-thread footer deallocation, and `dlopen(..., RTLD_LOCAL)` plugins built with `-fvisibility=hidden`, `-Wl,-Bsymbolic`, and `local: *;` linker version scripts. A runnable example on Compiler Explorer, built from that prototype, is at [godbolt.org/z/Grbnx9vv5](https://godbolt.org/z/Grbnx9vv5).

### 3.2 Windows Dynamic Libraries Share One `FlsAlloc` Index

Windows Portable Executable / Common Object File Format (PE/COFF) cannot merge inline `thread_local` variables across DLL boundaries. MSVC rejects `dllexport` and `dllimport` on `thread_local` ([Compiler Error C2492](https://learn.microsoft.com/en-us/cpp/error-messages/compiler-errors-1/compiler-error-c2492)), and the Windows loader assigns each `.exe` and `.dll` a distinct `_tls_index`. Dynamic builds therefore require one runtime-managed slot in the C++ Standard Template Library (STL) under dynamic C Runtime (CRT) linkage (`/MD` and `/MDd`).

In Microsoft STL, `std::pmr::get_default_resource()` already shares one process-wide atomic pointer across `/MD` binaries ([`stl/src/memory_resource.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/memory_resource.cpp)). Following [`docs/import_library.md`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/docs/import_library.md) (`msvcp140_1.dll`, `msvcp140_atomic_wait.dll` in [`stl/CMakeLists.txt`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/CMakeLists.txt)), adding new shared global state while preserving binary compatibility uses a runtime-extension ("satellite") DLL, which updates `vc_redist` deployment.

Because STL satellite DLLs call [`DisableThreadLibraryCalls`](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-disablethreadlibrarycalls) in [`stl/src/dllmain_satellite.cpp`](https://github.com/microsoft/STL/blob/0cabaf3c7e0a73fe3040aabce40cd8833e80392b/stl/src/dllmain_satellite.cpp) ([`microsoft/STL#1085`](https://github.com/microsoft/STL/issues/1085), [`#1142`](https://github.com/microsoft/STL/pull/1142)) - which skips optimization if static TLS is enabled - the satellite DLL avoids `.tls` and reserves one Fiber-Local Storage (FLS) index instead:

- **Why `FlsAlloc` beats `TlsAlloc`:** Calling [`FlsAlloc`](https://learn.microsoft.com/en-us/windows/win32/api/fibersapi/nf-fibersapi-flsalloc) with `nullptr` once on `DLL_PROCESS_ATTACH` avoids static `.tls` and needs no per-thread heap slab or `DLL_THREAD_DETACH` cleanup. It provides `4,080` slots per process since Windows 10 19H1 ([`ntpebteb.h`](https://github.com/winsiderss/phnt/blob/53fbbdc5b5d2b08761db1c7b26bfa8c820924356/ntpebteb.h#L340)) versus `1,088` [`TlsAlloc`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-tlsalloc) slots ([`ntpebteb.h`](https://github.com/winsiderss/phnt/blob/53fbbdc5b5d2b08761db1c7b26bfa8c820924356/ntpebteb.h#L1285)), and keeps slots isolated per Win32 fiber while behaving like TLS when no fibers exist. `get_current_frame_allocator()` reads the slot via [`FlsGetValue`](https://learn.microsoft.com/en-us/windows/win32/api/fibersapi/nf-fibersapi-flsgetvalue), saving and restoring `GetLastError()` because `FlsGetValue` resets last-error to `ERROR_SUCCESS` on return (or calls `FlsGetValue2`, resolved once via `GetProcAddress` at `DLL_PROCESS_ATTACH` on Windows 11 24H2+, which leaves `LastErrorValue` unmodified). `set_current_frame_allocator()` calls `FlsSetValue`, and `DLL_PROCESS_DETACH` calls `FlsFree` on dynamic unload (`lpvReserved == nullptr` when the index is valid).
- **Graceful `FLS_OUT_OF_INDEXES` fallback:** If `FlsAlloc` returns `FLS_OUT_OF_INDEXES`, process load still succeeds: `get_current_frame_allocator()` returns `nullptr` and `set_current_frame_allocator()` becomes a no-op, so `operator new` falls back to the default allocator. That preserves allocation validity for typical programs, though callers relying on a custom `memory_resource` as a hard invariant (bounded per-connection quotas, lock-free real-time arenas, or strict no-global-heap regions) must note that FLS exhaustion silently substitutes the default resource.
- **Cost, HALO, and `/MT` boundaries:** Dispatching frame allocation through a virtual `std::pmr::memory_resource::allocate()` call (with a mutable `get_default_resource()` fallback) already defeats Heap Allocation eLision Optimization (HALO) across platforms regardless of whether the slot lookup is inlined. On Windows `/MD`, `get_current_frame_allocator()` and `set_current_frame_allocator()` additionally cross a DLL import call on each get and set, with `GetLastError()` save/restore overhead on pre-24H2 releases. Static CRT builds (`/MT` and `/MTd`) differ in two respects: cross-DLL `/MT` sharing remains out of scope because each binary image embeds its own `libcpmt.lib` copy and passing `std::pmr::memory_resource*`, `std::error_code`, or `task<T>` across `/MT` DLLs falls outside Microsoft's supported contract ([Microsoft Learn](https://learn.microsoft.com/en-us/cpp/c-runtime-library/potential-errors-passing-crt-objects-across-dll-boundaries), [`microsoft/STL#6166`](https://github.com/microsoft/STL/discussions/6166)), and an inline `thread_local` slot in a single `/MT` `.exe` is per-thread rather than isolated per Win32 fiber like `/MD`'s `FlsAlloc`.

One `FlsAlloc` index inside a shared STL DLL therefore solves Windows `/MD` cross-library sharing with fiber safety and safe out-of-slots fallback.

## 4. Call-Time Propagation Bridges C++20 Tasks and `std::execution`

The three-symbol `<memory_resource>` slot solves C++20 call-time frame customization alongside two distinct designs in `std::execution`: explicit `std::allocator_arg_t` propagation on `std::execution::task` (Subsection 4.1) and deferred `connect()`-time allocation in Ian Petersen's `std::execution::function` model (Subsection 4.2).

| Property | Per-Thread `<memory_resource>` Slot ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) + this design) | `std::allocator_arg_t` on `std::execution::task` ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)) | `std::execution::function` + `get_frame_allocator` ([P4223R2](https://isocpp.org/files/papers/P4223R2.html)) |
|---|---|---|---|
| Allocation timing | At coroutine call (`operator new`) | At coroutine call (`operator new`) | At `connect()` via receiver environment |
| Signature impact | None (`task<T>`) | `std::allocator_arg_t, Alloc` on customized coroutines | None (`function<Sig, Ts...>`) |
| Separate `.cpp` and virtuals | Yes (`task<T>` stays one type) | Requires fixed `Alloc`; splits `task<T, Env>` if `Env` varies | Yes (`function` erases sender factory) |
| Preconstructed objects | Fixed at call time (cannot rebind at launch) | Explicit at call site | Allocates at `connect()` |
| Graphics device code (Compute Unified Device Architecture (`CUDA`) / Heterogeneous-Compute Interface for Portability (`HIP`)) | Not supported (coroutines) | Not supported (coroutines) | Intended ([P4223R2](https://isocpp.org/files/papers/P4223R2.html) Sec. 13.1; not yet run on device) |
| Toolchain readiness | C++20 (`Clang` / `GCC` / `MSVC`) | C++26 (`task`) | C++26 library (`exec::function`); [D4471R0](https://isocpp.org/files/papers/D4471R0.html)/[D4481R0](https://isocpp.org/files/papers/D4481R0.html) not yet in compilers |

*Table 2: Architectural trade-offs across the three frame-allocator approaches, showing where call-time C++20 `task<T>`, explicit `std::allocator_arg_t`, and `connect()`-time senders apply.*

### 4.1 Dietmar K&uuml;hl's `std::allocator_arg_t` Model Keeps Allocations Explicit on Every Signature

`std::execution::task` ([P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) by Dietmar K&uuml;hl and Maikel Nadolski) and its allocator refinements ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) by Dietmar K&uuml;hl; [P4453R1](https://isocpp.org/files/papers/P4453R1.html) by Dietmar K&uuml;hl and Lucian Radu Teodorescu) avoid ambient thread state and work in freestanding or interrupt-driven contexts without TLS. They also separate coroutine frame allocation (`operator new`) from child-environment allocation (`get_allocator` and `get_scheduler_allocator`).

Under [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) Wording Change A, `promise_type::operator new` inspects the first coroutine parameter (its second parameter after `size_t size`, or third after `const This&` on member coroutines) for `std::allocator_arg_t` and rebinds any supplied allocator `Alloc` via `allocator_traits<Alloc>::rebind_alloc<U>`, while omitting `std::allocator_arg_t` constructs `allocator_type()` (`std::allocator<std::byte>` under default `env<>` in [`[exec.task]`](https://eel.is/c++draft/exec.task)). [P4453R1](https://isocpp.org/files/papers/P4453R1.html) initializes the task's `start_scheduler_type` (defaulting to `task_scheduler`) with `get_scheduler_allocator(ev)` at `start()` so the type-erased scheduler allocates its internal storage from the receiver environment, leaving coroutine frame allocation on `std::allocator_arg_t`.

Passing a caller allocator down nested coroutines therefore adds `(std::allocator_arg, alloc)` to each coroutine parameter list, whereas per-thread `<memory_resource>` state leaves signatures unchanged:

```cpp
// A. std::execution::task with explicit std::allocator_arg_t (P3980R1)
ex::task<int> read_frame(std::allocator_arg_t, pmr_alloc alloc, stream& s) {
    int hdr = co_await read_header(std::allocator_arg, alloc, s);
    co_return hdr + 1;
}

// B. C++20 task using <memory_resource> slot (launched via frame_allocator_guard)
task<int> read_frame(stream& s) {
    int hdr = co_await read_header(s);
    co_return hdr + 1;
}
```

Both models represent clear trade-offs: `std::allocator_arg_t` makes allocation explicit per call while updating coroutine signatures (and splitting `task<T, Environment>` types when `Environment` varies across libraries per [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf)), whereas `get_current_frame_allocator()` preserves uniform signatures on hosted platforms.

### 4.2 Ian Petersen's Deferred Model Allocates at `connect()` Without Ambient State

In [P4223R2](https://isocpp.org/files/papers/P4223R2.html), Ian Petersen targets the exact same signature goal for asynchronous interfaces and solves the timing problem inside `std::execution` by moving allocation from call time to `connect()`. His `std::execution::function` and `std::execution::get_frame_allocator` query (implemented in [`NVIDIA/stdexec#2040`](https://github.com/NVIDIA/stdexec/pull/2040) and crediting [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) and [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)) delay frame allocation until the caller connects a receiver. This handles preconstructed `function` objects cleanly, derives `noexcept` `connect()` contracts, and avoids C++20 coroutine frames for future graphics device targets ([P4223R2](https://isocpp.org/files/papers/P4223R2.html) Section 13.1 notes `exec::function` has not yet run in device code).

Petersen's companion drafts [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), and [D4482R0](https://isocpp.org/files/papers/D4482R0.html) outline compiler-lowered direct-style coroutines without `promise_type` or `std::coroutine_handle` (Section 6.3 of `D4471R0`), typed-error `catch` blocks without exceptions, and an `operation_handle` calling convention. In hand-written GCC 13.3 experiments, `operation_handle` cuts an inline-completing two-call cache miss from `2,484` instructions in `P4223R2` (`2,057` for a hand-written sender) to `779` instructions ([D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1). Because those compiler extensions are not yet in GCC, Clang, or MSVC and apply to `std::execution::function` rather than C++20 `coroutine_handle` code, `<memory_resource>`'s slot serves C++20 coroutines today while sender-awaitable adapters bridge cleanly by reading `get_frame_allocator` into `set_current_frame_allocator()` before calling child coroutines.

## 5. Call-Time Propagation Bounds Synchronous Windows, Raw Resumption, and Unloaded Plugins

Six practical limits bound per-thread `<memory_resource>` customization:

1. **Preconstructed tasks and argument suspension:** Calling `auto t = my_task();` before installing a guard (or suspending inside an argument via `co_await run(alloc)(make_task(co_await read_arg()))`) runs `operator new` outside the guard window and reads whatever slot was active at construction time.
2. **Direct `std::coroutine_handle<>::resume()`:** Resuming a raw handle without saving and restoring the slot leaves any inner `set_current_frame_allocator()` write (such as `await_resume()` re-establishing a coroutine's `await_context` allocator) active on the thread after suspension or completion. Deallocation of already-allocated frames stays safe because `operator delete` reads the frame footer, but if the leaked pointer refers to a scoped or arena `memory_resource` whose lifetime subsequently ends, the next unrelated coroutine created on that thread dereferences a dangling `memory_resource*`. Every non-participating executor or raw `.resume()` call site must therefore wrap resumption in a default-constructed `frame_allocator_guard` to prevent cross-library use-after-free.
3. **Active guards across `co_await`:** Leaving a `frame_allocator_guard` active across a suspension point risks restoring Thread A's saved pointer onto Thread B (forcing callers to invoke `guard.restore()` manually before `co_await` rather than relying purely on lexical scope), and wrapping throwing `.resume()` calls on MSVC optimization level `/O2` requires `try`/`catch` because MSVC treats `__builtin_coro_resume` as non-throwing ([`coro_chain.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L379-L381)).
4. **Dynamically unloaded plugin resources (`FreeLibrary` / `dlclose`):** Any `std::pmr::memory_resource` whose virtual-function table sits in a loaded plugin must remain mapped until every coroutine frame referencing it in its footer is destroyed.
5. **`FlsAlloc` exhaustion and freestanding targets:** Exhausting all `4,080` Windows FLS indices silently substitutes the default allocator (`nullptr`), which is unacceptable where a custom resource enforces a hard memory budget or real-time lock-freedom invariant; freestanding interrupt handlers without per-thread storage use `std::allocator_arg_t` ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8).
6. **Dynamic-scope blast radius and fiber boundaries:** Because the slot is dynamically scoped ambient state, an active `frame_allocator_guard` affects every coroutine synchronously constructed within its dynamic extent (including inside argument evaluations, callbacks, or unrelated helpers), and `thread_local` implementations are not isolated across user-space fibers (`ucontext` / Boost.Context) or Win32 fibers under `/MT`.

Documenting these six rules establishes the exact safety boundary for callers and library authors.

## 6. Conclusion

Keeping `std::allocator_arg_t` out of C++20 coroutine signatures does not require new compiler intrinsics or core-language changes. Adding `get_current_frame_allocator()`, `set_current_frame_allocator()`, and `frame_allocator_guard` to `<memory_resource>` separates synchronous call-time `operator new` lookup from cross-suspension `await_context` storage, letting Unix implementations either coalesce an inline variable or export the slot from the C++ runtime library alongside `get_default_resource()` (avoiding `RTLD_LOCAL`, `-Bsymbolic`, and version-script splits, as demonstrated in the GCC/libstdc++ prototype), while Windows `/MD` isolates one `FlsAlloc` index with fallback to the default allocator.

Standard-library implementers can ship the three-symbol `<memory_resource>` surface alongside [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) for immediate C++20 coroutine library interoperation, though standardizing a second ambient mutable `std::pmr` slot carries real design trade-offs (runtime virtual dispatch, a per-frame footer pointer, dynamic-scoping hazards, and the same ambient-state concerns LEWG has raised about `std::pmr::get_default_resource()`). Meanwhile, `std::allocator_arg_t` ([P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html)) serves explicit call sites and freestanding code, and Ian Petersen's `connect`-time deferral ([P4223R2](https://isocpp.org/files/papers/P4223R2.html), [D4471R0](https://isocpp.org/files/papers/D4471R0.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html)) provides an ambient-state-free path for `std::execution` senders and adapters bridging `get_frame_allocator`.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author believes coroutine-native I/O is a practical foundation for networking in C++ and has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

A GCC/libstdc++ prototype (`067c2e8`, [godbolt.org/z/Grbnx9vv5](https://godbolt.org/z/Grbnx9vv5)) validates the `<memory_resource>` API, C++20 coroutine usage, `std` module exports, and Unix `RTLD_LOCAL`/`-Bsymbolic` cross-DSO sharing; Windows Microsoft STL satellite-DLL (`FlsAlloc`) and `libc++` implementations remain unprototyped and rely on published documentation and compiler source analysis.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4007R4](https://isocpp.org/files/papers/P4007R4.pdf), [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf), and [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf).

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.
