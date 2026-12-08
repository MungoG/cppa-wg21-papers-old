---
title: "Thread-Locked Pointer Slots for Coroutine Frame Allocation"
document: P4506R0
date: 2026-12-07
intent: info
audience: EWG, LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Passing a frame allocator to coroutine `operator new` while keeping function signatures clean requires one pointer on the current thread during a synchronous call, whereas C++ `thread_local` duplicates slots across shared libraries, caches stale addresses across suspension points, and persists past raw resumptions.

This paper explores `std::thread_slot<Tag, T>`, a minimal compiler-backed facility that gives each library tag one process-wide, zero-initialized, pointer-sized slot per thread. Public access is restricted to by-value `get()`, an RAII `scope` guard for synchronous launchers, and an optional `promise_type::bind_thread_slot()` hook that binds and restores the slot across each synchronous coroutine slice. Because the slot has value-only semantics and trivial lifetime, compilers coalesce it across ELF, Mach-O, and Windows PE/COFF dynamic libraries, enforce suspension-point migration barriers in compiler IR, and delete dead slot writes when Heap Allocation eLision Optimization (HALO) elides `operator new`.

---

## Revision History

### R0: December 2026

- Initial version.

---

## 1. Coroutine `operator new` Needs One Synchronous Pointer on the Current Thread

This section reviews why coroutine frame allocation requires out-of-band state, shows how [Boost.Capy](https://github.com/cppalliance/capy) uses that state, and lists six problems caused by implementing it on top of C++ `thread_local`.

When a C++20 coroutine is called, the compiler invokes `promise_type::operator new` inside the ramp function before constructing `promise_type`, before running `initial_suspend`, and before returning the task object to the caller's `await_transform`. [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) enumerates every C++20 customization point and shows that only two runtime channels reach `operator new`: placing `std::allocator_arg_t` into every coroutine parameter list, or reading per-thread state.

The _ContextAwaitable_ protocol in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) chooses per-thread state so coroutine signatures stay focused on domain parameters, separate compilation, and virtual or type-erased interfaces. That protocol ships on C++20 compilers today using `thread_local` and `safe_resume`; `std::thread_slot` is an additive C++29 refinement that removes the underlying `thread_local` workarounds while keeping coroutine frame layout and function signatures unchanged. In Boost.Capy, [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_allocator.hpp#L113) and [`frame_alloc_mixin.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_alloc_mixin.hpp#L90) use per-thread state in a narrow pattern:

```cpp
// Launcher or resuming coroutine establishes the resource on this thread:
set_current_frame_allocator(mr);

// Child ramp runs immediately on the same thread:
static void* operator new(std::size_t size)
{
    auto* mr = get_current_frame_allocator();
    if (!mr)
        mr = std::pmr::get_default_resource();

    auto total = size + sizeof(std::pmr::memory_resource*);
    void* raw = mr->allocate(total, frame_alignment);
    std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
    return raw;
}
```

Three properties bound what Capy needs from the language:

- **One pointer-sized word, zero-initialized:** Capy stores a single `std::pmr::memory_resource*` whose initial value is `nullptr`. Deallocation in `frame_alloc_mixin::operator delete` reads the trailing pointer stored at `static_cast<char*>(ptr) + size`, so freeing a frame on another thread uses the allocating resource directly.
- **Synchronous, single-thread lifetime:** The pointer only bridges the synchronous call stack on the current OS thread from a launcher (`run_async`, `run`) or active coroutine slice down to a child ramp's `operator new`. Across suspension points, the allocator pointer lives inside `await_context::frame_allocator`.
- **Library-private ownership:** Only Capy's launchers, resume machinery, and `frame_alloc_mixin::operator new` read or write Capy's slot.

Implementing that narrow bridge with C++ `thread_local` exposes six mismatches:

1. **Windows DLL and hidden-visibility shared-library duplication:** On Windows PE/COFF, each `.exe` and `.dll` allocates its own implicit `.tls` section. On ELF and Mach-O builds compiled with `-fvisibility=hidden` (whereas `-fvisibility-inlines-hidden` only affects inline functions per `useInlineVisibilityHidden` in [`clang/lib/AST/Decl.cpp`](https://github.com/llvm/llvm-project/blob/main/clang/lib/AST/Decl.cpp)), weak inline `thread_local` variables become hidden per shared object. A launcher in one shared library and a coroutine in another then touch distinct slots. Capy works around this under `BOOST_CAPY_DYN_LINK` by moving the `thread_local` into [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/frame_allocator.cpp#L20), which forces a compiled library target and turns a one-instruction read into a cross-module function call.
2. **Coroutine thread-migration address caching:** Because a `thread_local` variable is an addressable C++ object, compilers have repeatedly spilled or cached Thread A's TLS address across `co_await` and dereferenced it after resuming on Thread B. Clang prior to version 16 lowered `thread_local` to a constant `GlobalVariable` ([`llvm/llvm-project#47179`](https://github.com/llvm/llvm-project/issues/47179)), and Clang 16 through 18 still hoisted `@llvm.threadlocal.address` out of `co_await` loops in `LICM` ([`#63022`](https://github.com/llvm/llvm-project/issues/63022)) and `LoopRotate` ([`#81937`](https://github.com/llvm/llvm-project/pull/81937)). GCC (`flatten_await_stmt` in [`gcc/cp/coroutines.cc`](https://github.com/gcc-mirror/gcc/blob/master/gcc/cp/coroutines.cc)) and MSVC spill `&mr` into the coroutine frame whenever an lvalue-reference temporary from `T&` spans `co_await`, and legacy MSVC `c2.dll` cached `_tls_array` unless compiled with [`/GT`](https://learn.microsoft.com/en-us/cpp/build/reference/gt-support-fiber-safe-thread-local-storage). Capy applies `BOOST_CAPY_TLS_NOINLINE` in [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_allocator.hpp#L62-L68) to block inline caching and GCC interprocedural hoisting.
3. **Dynamic initialization guards and destructor hooks:** General `thread_local` supports user constructors and `__cxa_thread_atexit` destructors, pulling in `_ZTW` wrapper symbols, guard checks, and general dynamic TLS models where a constant-zero pointer word suffices.
4. **Unscoped, leaky writes across resumes and teardowns:** `set_current_frame_allocator` mutates global per-thread state until another call overwrites it:
   - Resuming a raw `std::coroutine_handle<>` directly instead of calling `safe_resume(h)` (for example in non-coroutine [`root_work_base`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/root_promise_base.hpp#L246) bridges) leaves the coroutine's allocator pointer in the caller thread's TLS after `resume()` returns.
   - Every `co_await` completion in [`context_awaiter.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/detail/context_awaiter.hpp#L125) rewrites TLS even when `await_ready()` returns `true` on buffered I/O and the coroutine body performs pure computation.
   - Wrapper temporaries in [`run.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/run.hpp#L510-L517) must track a manual `restored_` flag so destroying a suspended parent frame during teardown on another thread preserves that thread's active slot.
5. **Opaque barriers defeat HALO dead-store elimination:** Because `BOOST_CAPY_TLS_NOINLINE` and shared-library exports hide the TLS access behind an opaque call, the compiler must emit every TLS save, write, and restore even when HALO elides `operator new`.
6. **Clobbering risk in untyped runtime slots:** Exposing a single untyped `void*` slot in the runtime would cause independent libraries to overwrite one another during nested calls.

Hardware per-thread addressing (`fs:` and `gs:` on x86-64, `tpidr_el0` and `tpidrro_el0` on AArch64) already reads a pointer in one to three instructions; the six problems above come from C++ `thread_local` object semantics rather than from the hardware.

---

## 2. `std::thread_slot<Tag, T>` and `promise_type::bind_thread_slot` Scope Every Write

This section specifies the `std::thread_slot<Tag, T>` class template, its lexical `scope` guard, and the `promise_type::bind_thread_slot()` coroutine slice hook.

The facility depends only on `<cstdint>` and `<type_traits>` and can live in `<memory>` alongside `std::allocator_arg_t` (which is already freestanding):

```cpp
namespace std {

template<class Tag, class T = void*>
    requires (sizeof(T) == sizeof(void*)) &&
             (alignof(T) == alignof(void*)) &&
             (is_pointer_v<T> ||
              is_same_v<T, uintptr_t> ||
              is_same_v<T, intptr_t>)
class thread_slot
{
public:
    thread_slot() = delete;

    struct binding
    {
        T value;
    };

    [[nodiscard]] static T get() noexcept;

    [[nodiscard]] static constexpr binding bind(T val) noexcept
    {
        return {val};
    }

    class [[nodiscard]] scope
    {
        T prev_;
        bool active_ = true;

    public:
        explicit scope(T val) noexcept;
        void release() noexcept;
        ~scope() noexcept;

        scope(scope const&) = delete;
        scope& operator=(scope const&) = delete;
    };
};

} // namespace std
```

### 2.1 Type-Keyed Isolation, Shared PMR Tag, and Value-Only Reads

Each instantiation `std::thread_slot<Tag, T>` names one process-wide per-thread word keyed by the type `Tag`:

- **Private incomplete tags and shared `<memory_resource>` tag:** `Tag` may be an incomplete type declared inside a library's private namespace (`struct frame_alloc_tag;`) so unrelated facilities keep separate slots. For cross-library PMR coroutine interoperability, hosted `<memory_resource>` can additionally provide one shared tag and alias:

```cpp
namespace std::pmr {
struct frame_allocator_slot_tag {};
using frame_allocator_slot =
    thread_slot<frame_allocator_slot_tag, memory_resource*>;
} // namespace std::pmr
```

  Independent coroutine libraries that adopt `std::pmr::frame_allocator_slot` propagate one caller-selected pool across library boundaries automatically, while libraries with custom allocator types keep private tags.
- **Word-sized trivial representation:** `T` is a pointer or pointer-sized integer (`void*`, `U*`, `std::uintptr_t`, or `std::intptr_t`) matching `sizeof(void*)` and `alignof(void*)`. On every thread, the slot starts zero-initialized (`nullptr` or `0`) and stays valid through thread exit as raw zero-initialized storage.
- **Value-only access:** `get()` returns `T` by value rather than `T&` or `T*`, preventing callers or optimizers from taking the address of a thread's slot. Public unscoped `set(T)` is omitted so every modification is paired with restoration.

### 2.2 Lexical Launching With `scope` and `release()`

Launchers establish a slot value for the synchronous window in which a root coroutine frame is allocated:

- `scope(T val)` saves the calling thread's current slot value in `prev_`, writes `val` into the slot, and sets `active_ = true`.
- `release()` writes `prev_` back into the slot if `active_` is `true` and sets `active_ = false`.
- `~scope()` calls `release()`.

Providing `release()` directly supports C++17 postfix evaluation order (`[expr.call]`) in two-call expressions such as `co_await run(ex, alloc)(my_task())`:

```cpp
namespace detail { struct frame_alloc_tag; }

using frame_slot = std::thread_slot<
    detail::frame_alloc_tag,
    std::pmr::memory_resource*>;

template<class Ex, class Alloc>
class [[nodiscard]] run_wrapper
{
    Ex ex_;
    frame_memory_resource<Alloc> resource_;
    frame_slot::scope slot_scope_{&resource_};

public:
    run_wrapper(Ex ex, Alloc alloc)
        : ex_(std::move(ex))
        , resource_(std::move(alloc))
    {
    }

    template<ContextRunnable Task>
    auto operator()(Task t) &&
    {
        slot_scope_.release(); // task frame exists; restore caller slot now
        return run_awaitable<Task, Ex, Alloc>{
            std::move(ex_), std::move(t)};
    }
};
```

In `co_await run(ex, alloc)(my_task())`, `run(ex, alloc)` constructs `run_wrapper` and installs `&resource_`, `my_task()` allocates its frame via `frame_slot::get()`, and `operator()` calls `slot_scope_.release()` before `co_await` suspends. If evaluating `my_task()` throws before `operator()` is entered, `~run_wrapper()` restores `prev_` on the calling thread during stack unwinding. Once `release()` has run, `run_wrapper` stays alive until the end of the `co_await` full-expression so `resource_` outlives `my_task()`, and destroying a suspended frame on another thread during shutdown leaves `slot_scope_` inert.

### 2.3 Coroutine Slice Binding via `promise_type::bind_thread_slot()`

Once a coroutine suspends and resumes later (possibly on another worker thread or through a raw `std::coroutine_handle<>::resume()` call), the launcher's `scope` has already exited. To propagate the allocator to child coroutines created inside the resumed body, `promise_type` can define a `noexcept` member function `bind_thread_slot()`:

```cpp
template<class Derived>
class context_awaitable_promise_base : public frame_alloc_mixin
{
    await_context const* env_ = nullptr;

public:
    frame_slot::binding bind_thread_slot() const noexcept
    {
        return frame_slot::bind(
            env_ ? env_->frame_allocator : nullptr);
    }
    // ...
};
```

When `promise_type` declares `bind_thread_slot()` returning `std::thread_slot<Tag, T>::binding` (or a `std::tuple` of `binding` specializations when binding multiple slots; calling `bind_thread_slot()` is ill-formed unless it is `noexcept`), the compiler wraps each synchronous resumption slice of that coroutine:

1. **Slice entry:** At the start of the coroutine's resume body, the compiler reads the current thread's `thread_slot<Tag, T>` into a local CPU stack variable, calls `promise.bind_thread_slot()`, and writes the returned `value` into the slot.
2. **Synchronous body execution:** Every child coroutine ramp invoked before the next suspension reads that slot through `get()`, including across `co_await` expressions where `await_ready()` returns `true` or `await_suspend` returns `false`.
3. **Slice exit:** Right before the resume function returns to its caller or tail-calls a symmetric-transfer target handle, the compiler restores the saved value to the current thread's slot.
4. **Frame destruction (`h.destroy()`):** The coroutine's destroy function skips `bind_thread_slot()`, leaving the destroying thread's slot unchanged when an unstarted or abandoned chain is torn down.

Deducing `Tag` and `T` from the return type of `promise.bind_thread_slot()` lets the compiler discover bound slots through ordinary member lookup on `promise_type`, while keeping `detail::frame_alloc_tag` private to the library. Together, `get()`, `scope`, and `bind_thread_slot()` preserve clean function signatures and `operator new(std::size_t)` while ensuring that every write to a thread slot is restored when its synchronous call or coroutine slice ends.

---

## 3. Binary Layout, Dynamic Linking, and Compiler IR Lowering

This section specifies how `std::thread_slot<Tag, T>` and `promise_type::bind_thread_slot()` lower to object files, dynamic linkers, thread control blocks, coroutine frames, and optimizer passes across ELF, Mach-O, and Windows PE/COFF targets.

| Target Format | Per-Tag Symbol / Metadata | Cross-Library Coalescing | Steady-State `get()` Cost |
|---|---|---|---|
| ELF (Linux, BSD) | COMDAT `.tbss.<sym>`, forced `STV_DEFAULT`, `STT_TLS` | `ld.so` merges weak/unique TLS symbols onto one `(mod, offset)` | 1-2 loads (`local-exec` / `initial-exec`) or 5-9 insns (`TLSDESC`) |
| Mach-O (macOS, iOS) | `N_WEAK_DEF \| N_EXT` `tlv_descriptor` in `__thread_vars` | `dyld` coalesces weak descriptors onto one key + offset | 12-13 insns via `_tlv_get_addr` (`tpidrro_el0` / `%gs`) |
| PE/COFF (Windows) | `.CRT$XCC` tag registration + COMDAT `uint64_t` `(idx, teb_off)` | Runtime interns mangled `Tag` name to 1-based index | 2 loads (cold thread) or 4 loads via `TEB->TlsSlots[K]` |

### 3.1 ELF Targets (Linux, FreeBSD, NetBSD)

Following Ulrich Drepper's [*ELF Handling For Thread-Local Storage*](https://akkadia.org/drepper/tls.pdf), for each instantiated `std::thread_slot<Tag, T>` the compiler emits an 8-byte (or 4-byte on ILP32) zero-initialized `STT_TLS` symbol `__cxx_tslot_<mangled_Tag>` in a COMDAT `.tbss.__cxx_tslot_<mangled_Tag>` section (`SHT_NOBITS`, flags `SHF_TLS | SHF_WRITE | SHF_ALLOC | SHF_GROUP`, binding `STB_WEAK`, visibility `STV_DEFAULT`).

Two deviations from ordinary C++ `thread_local` lowering remove dynamic-library splitting and guard overhead:

1. **Forced `STV_DEFAULT` visibility and `RTLD_LOCAL` scope:** Under `-fvisibility=hidden`, ordinary inline `thread_local` variables receive `STV_HIDDEN`, giving each `.so` its own private slot. Forcing `STV_DEFAULT` on `__cxx_tslot_<mangled_Tag>` causes `ld.so` to resolve relocations across the main executable, `DT_NEEDED` libraries, and `RTLD_GLOBAL` modules to one `(module_id, tpoff)` pair while leaving user classes and functions hidden. If a `Tag` is instantiated exclusively inside isolated `dlopen(..., RTLD_LOCAL)` plugins, `STB_WEAK` stays local to each plugin; emitting `STB_GNU_UNIQUE` on glibc Linux (`do_lookup_unique` in [`elf/dl-lookup.c`](https://github.com/bminor/glibc/blob/master/elf/dl-lookup.c)) coalesces across `RTLD_LOCAL` scopes as well, at the cost of `ELFOSABI_GNU` and `DF_1_NODELETE` module pinning.
2. **Direct `.tbss` access:** Under the [Itanium C++ ABI](https://itanium-cxx-abi.github.io/cxx-abi/abi.html), constant-zero initialization and trivial destruction across all translation units let the compiler reference `__cxx_tslot_<mangled_Tag>` directly instead of generating a `_ZTW` wrapper, guard variable, or `__cxa_thread_atexit` registration.

Because an `STB_WEAK` COMDAT definition inside an executable remains `dso_local`, `get()` on x86-64 compiles to one segment-relative load in executables (`local-exec`) and two loads in `initial-exec` builds:

```asm
; local-exec (executable with COMDAT definition, dso_local): 1 load
mov rax, qword ptr fs:[__cxx_tslot_Tag@TPOFF]

; initial-exec (-ftls-model=initial-exec): 2 loads
mov rax, qword ptr [rip + __cxx_tslot_Tag@GOTTPOFF]
mov rax, qword ptr fs:[rax]
```

On AArch64, `local-exec` executes 3 instructions (`mrs x8, tpidr_el0`, `add`, `ldr`) and `initial-exec` executes 4 instructions. For `-fPIC` shared libraries, AArch64 defaults to TLSDESC (`R_AARCH64_TLSDESC`, 8 to 9 instructions across an indirect `blr` to `_dl_tlsdesc_return`), and x86-64 uses GNU2 TLSDESC (`R_X86_64_TLSDESC`, 5 to 6 instructions via `_dl_tlsdesc_return` in [`dl-tlsdesc.S`](https://github.com/bminor/glibc/blob/master/sysdeps/x86_64/dl-tlsdesc.S), supported on Linux and on FreeBSD amd64 since commit [`76f5fccc5fbd`](https://cgit.freebsd.org/src/commit/?id=76f5fccc5fbdf2a7b42f1e4aa71fe625be32fa13)) when `-mtls-dialect=gnu2` is enabled; default x86-64 Clang builds and NetBSD amd64 call `__tls_get_addr`. When a `dlopen`ed object's `PT_TLS` segment exceeds glibc's 512-byte `optional_static_tls` budget in [`elf/dl-tls.c`](https://github.com/bminor/glibc/blob/master/elf/dl-tls.c), TLSDESC falls back to `_dl_tlsdesc_dynamic` and allocates that module's TLS block on first per-thread access.

### 3.2 Mach-O Targets (macOS, iOS)

In XNU [`mach-o/loader.h`](https://github.com/apple-oss-distributions/xnu/blob/main/EXTERNAL_HEADERS/mach-o/loader.h) (`S_THREAD_LOCAL_VARIABLES`), Mach-O represents each thread-local variable with a 3-word `tlv_descriptor` (`{ void* (*thunk)(tlv_descriptor*), unsigned long key, unsigned long offset }`) in `__DATA,__thread_vars` backed by zero-filled storage in `__DATA,__thread_bss`.

Under `-fvisibility=hidden`, ordinary inline `thread_local` descriptors are marked `N_PEXT` (private external), splitting slots across `.dylib` boundaries. For `std::thread_slot<Tag, T>`, the compiler emits the `__thread_vars` descriptor as weak external (`N_WEAK_DEF | N_EXT`, default visibility) directly over `__thread_bss`.

At image load time, `dyld` coalesces all `N_WEAK_DEF` descriptors for `Tag` across the executable, linked `.dylib`s, and default `RTLD_GLOBAL` `dlopen` images onto one canonical descriptor (explicit `dlopen(..., RTLD_LOCAL)` isolates plugins if no global image defines `Tag`) and eagerly rewrites `thunk` to `&_tlv_get_addr` (`TLV_Thunkv2` in [`ThreadLocalVariables.cpp`](https://github.com/apple-oss-distributions/dyld/blob/main/libdyld/ThreadLocalVariables.cpp)). Because weak definitions disable `ld64`'s local `TLVPLoadNowLea` relaxation in [`tlvp.cpp`](https://github.com/apple-oss-distributions/ld64/blob/main/src/ld/passes/tlvp.cpp), `get()` loads the coalesced `tlv_descriptor*` from `__DATA_CONST,__got` (or `__DATA,__thread_ptrs`) and makes a register-preserving indirect call to `_tlv_get_addr` in [`threadLocalHelpers.s`](https://github.com/apple-oss-distributions/dyld/blob/main/libdyld/threadLocalHelpers.s), executing 13 instructions via `tpidrro_el0` on arm64 and 12 instructions via `%gs` on x86-64. On a thread's first access to any TLV in the winning image, `_tlv_get_addr` allocates that image's TLV template once via `calloc` or `malloc`, and each `.dylib` containing `__thread_vars` consumes one `pthread_key_t` out of Darwin's 512-key `PTHREAD_KEYS_MAX` table at load time.

### 3.3 Windows PE/COFF Targets (x64, ARM64, x86)

Implicit PE/COFF TLS (`__declspec(thread)` / `.tls`) cannot coalesce header-only templates across DLLs. MSVC rejects `dllimport` and `dllexport` on thread-local variables ([Compiler Error C2492](https://learn.microsoft.com/en-us/cpp/error-messages/compiler-errors-1/compiler-error-c2492)), and the Windows loader assigns a distinct `_tls_index` to each `.exe` and `.dll`, resolving `ThreadLocalStoragePointer` (`gs:[0x58]` on x64, `[x18 + 0x58]` on ARM64 and ARM64EC per the [ARM64 Windows ABI conventions](https://learn.microsoft.com/en-us/cpp/build/arm64-windows-abi-conventions), and `fs:[0x2C]` on x86) per module. Two DLLs instantiating the same inline `thread_local` therefore index separate module arrays unless one DLL exports an accessor function and every consumer links against it.

To support header-only `std::thread_slot<Tag, T>` across `.exe`, `.dll`, and `LoadLibrary` boundaries using a single OS slot, a shared runtime DLL (`vcruntime` or an ABI-compatible STL satellite DLL such as `msvcp140_thread_slot.dll`, following `msvcp140_atomic_wait.dll` in [`microsoft/STL`](https://github.com/microsoft/STL/blob/main/stl/CMakeLists.txt)) multiplexes all `Tag` types through one `TlsAlloc` index `K`:

1. **One process-wide `TlsAlloc` slot and `DLL_THREAD_DETACH` cleanup:** At runtime startup, the shared runtime calls `TlsAlloc()` once to reserve one OS-thread slot `K` (`0 <= K < 1088`) storing the current thread's `uintptr_t*` slot slab (initially `nullptr`), allocated from the OS process heap via `HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, ...)`. Element `0` of an allocated slab holds `max_idx` (the highest valid 1-based index in that slab); element `idx` (`idx >= 1`) holds the word for `idx`. When `K < 64` (the normal case when the runtime loads near startup), `TEB->TlsSlots[K]` sits at byte offset `teb_off = 0x1480 + 8 * K` on x64 and ARM64 (`0xE10 + 4 * K` on x86). When a thread exits, the runtime's `DllMain(DLL_THREAD_DETACH)` frees any non-null slab via `HeapFree(GetProcessHeap(), 0, slab)`. Pairing `TlsAlloc` with `DLL_THREAD_DETACH` rather than `FlsAlloc` (`TEB->FlsData` at `0x17C8`) keeps reads to a direct TEB load, keeps runtime DLLs free of static `.tls` sections ([`microsoft/STL#823`](https://github.com/microsoft/STL/issues/823)) so `DisableThreadLibraryCalls` keeps working, and binds slab lifetime to the OS thread rather than Win32 `DeleteFiber` events.
2. **Compiler-phase tag interning (`.CRT$XCC`) with 1-based lazy sentinel:** Following MSVC's [CRT Initialization](https://learn.microsoft.com/en-us/cpp/c-runtime-library/crt-initialization) ordering, for each referenced `Tag` the compiler emits a non-exported `IMAGE_COMDAT_SELECT_ANY` descriptor `__tslot_desc_<mangled_Tag>` zero-initialized in `.bss`, paired with an `IMAGE_COMDAT_SELECT_ASSOCIATIVE` initializer pointer in `.CRT$XCC` ([`microsoft/STL#2311`](https://github.com/microsoft/STL/issues/2311)). Because `.CRT$XCC` executes before `.CRT$XCL` library initializers and `.CRT$XCU` user constructors, the descriptor is initialized before user global constructors run, coalesces across `.obj` files in the PE image, and is dead-stripped by `/OPT:REF` when HALO removes all references to `__tslot_desc_<mangled_Tag>`:

```cpp
// Coalesced once per (PE image, Tag) via COMDAT and associative .CRT$XCC.
// High 32 bits: 1-based idx (0 means unregistered).
// Low 32 bits:  teb_off = 0x1480 + 8 * K when K < 64, else 0.
uint64_t __tslot_desc_Tag = 0;

static void __cdecl __init_tslot_Tag() noexcept
{
    __cxx_thread_slot_register(&__tslot_desc_Tag, "?AUframe_alloc_tag@...");
}
```

   `__cxx_thread_slot_register` copies the mangled `Tag` string onto `GetProcessHeap()` (so `FreeLibrary` leaves valid keys in the table), interns it in a process-wide hash table, assigns a dense 1-based index (`1, 2, ...`), and atomically stores `(uint64_t(idx) << 32) | teb_off` (with `teb_off = 0` when `K >= 64` or under Application Verifier). On 32-bit x86, the descriptor packs `(idx << 12) | teb_off` into a 32-bit word (`teb_off = 0xE10 + 4 * K` when `K < 64` and `idx < 2^20`, else `0`).
3. **Inline `get()` and `set()` sequence:** Using the packed descriptor, `get()` executes inline in every DLL across x64 (`gs:[teb_off]`) and ARM64 (`[x18 + teb_off]`):

```cpp
// Equivalent inline lowering of thread_slot<Tag, void*>::get() on Win64.
uint64_t const desc = __iso_volatile_load64(
    reinterpret_cast<__int64 const*>(&__tslot_desc_Tag));
uint32_t const teb_off = static_cast<uint32_t>(desc);
if (teb_off == 0) [[unlikely]]
    return __cxx_thread_slot_get_slow(
        &__tslot_desc_Tag, "?AUframe_alloc_tag@...");

#if defined(_M_ARM64) || defined(_M_ARM64EC)
auto const* slab =
    *reinterpret_cast<uintptr_t const* const*>(__getReg(18) + teb_off);
#else
auto const* slab =
    reinterpret_cast<uintptr_t const*>(__readgsqword(teb_off));
#endif

uint32_t const idx = static_cast<uint32_t>(desc >> 32);
if (!slab || idx > slab[0])
    return nullptr;
return reinterpret_cast<void*>(slab[idx]);
```

   The single `teb_off == 0` branch handles pre-`.CRT$XCC` calls (such as `.CRT$XL*` TLS callbacks or `.CRT$XIC` C initializers, lazily registering `Tag` without aliasing slot `1`), `TEB->TlsExpansionSlots` (`64 <= K < 1088` on late `LoadLibrary`), and Application Verifier via [`TlsGetValue2`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-tlsgetvalue2) (Windows 11 24H2+) or `TlsGetValue` with `TEB->LastErrorValue` preserved. Threads whose slots remain at `nullptr` observe `slab == nullptr` in two loads; active threads read `slab[idx]` in four loads. On `set(val)`, writing `0` when `slab == nullptr` is a no-op; the first non-zero write (or `idx > slab[0]`) calls `__cxx_thread_slot_set_slow` to allocate or double the zeroed `GetProcessHeap()` slab, and subsequent reads and writes index `slab[idx]` directly.
4. **Bounded OS resource usage vs. direct-slot tradeoff:** Win32 limits a process to 1,088 `TlsAlloc` indices (`64` in `TEB->TlsSlots` plus `1,024` in `TEB->TlsExpansionSlots`) and 4,080 `FlsAlloc` indices (`FLS_MAXIMUM_AVAILABLE` since Windows 10 19H1; `128` on earlier releases). Multiplexing all `Tag` words through one runtime-managed slab consumes a single `TlsAlloc` index for any number of `Tag` instantiations, trading four loads on active threads, one per-thread `GetProcessHeap()` allocation on first non-zero write, and `DLL_THREAD_DETACH` cleanup. Alternatively, assigning a dedicated `TlsAlloc` index per `Tag` stores `T` directly in `TEB->TlsSlots[K]`, cutting active reads to two loads and eliminating heap slabs and `DLL_THREAD_DETACH` at the cost of consuming one slot per `Tag` from the 1,088-slot `TlsAlloc` pool (comparable to Mach-O's 512-key `pthread_key_t` budget in Section 3.2).

### 3.4 Compiler IR Intrinsics and Suspension Barriers

Before Clang 16, Clang lowered `thread_local` variables directly to `llvm::Constant` `GlobalVariable` references ([`llvm/llvm-project#47179`](https://github.com/llvm/llvm-project/issues/47179)), allowing Common Subexpression Elimination (CSE) and coroutine frame layout to spill Thread A's TLS address across `@llvm.coro.suspend` and dereference it on Thread B. Clang 16 introduced [`@llvm.threadlocal.address`](https://llvm.org/docs/LangRef.html#llvm-threadlocal-address-intrinsic) marked `memory(none)` alongside `isPresplitCoroutine()` guards in `EarlyCSE` and `GVN`, yet `LICM` ([`#63022`](https://github.com/llvm/llvm-project/issues/63022)) and `LoopRotate` ([`#81937`](https://github.com/llvm/llvm-project/pull/81937)) still hoisted `@llvm.threadlocal.address` across `co_await` loops because `memory(none)` lacked a suspension-clobbered memory location.

`std::thread_slot<Tag, T>` lowers instead to two **value-only** compiler intrinsics (`nounwind willreturn`, `memory(inaccessiblemem: read)` and `memory(inaccessiblemem: write)` under LLVM [`memory(...)`](https://llvm.org/docs/LangRef.html#function-attributes)) that remain intact until after `CoroSplit` and `CoroElide`:

```llvm
%val = call ptr @llvm.cxx.thread_slot.get(metadata !"mangled_Tag")
call void @llvm.cxx.thread_slot.set(metadata !"mangled_Tag", ptr %val)
```

Because the IR exposes only by-value `get` and `set` intrinsics, every read and write operates directly on the abstract slot rather than on an addressable pointer:

- **Out-of-the-box disjointness and suspension barriers:** In [`BasicAliasAnalysis.cpp`](https://github.com/llvm/llvm-project/blob/main/llvm/lib/Analysis/BasicAliasAnalysis.cpp), LLVM strips `IRMemLocation::InaccessibleMem` when querying pointer-backed `MemoryLocation`s, so `get` and `set` report `NoModRef` against all heap allocations, stack `alloca`s, coroutine frames, and globals automatically. In `Intrinsics.td`, `@llvm.coro.suspend` defaults to `memory(readwrite)`, clobbering `inaccessiblemem` across every suspension point while keeping `get()` inline.
- **15-line `Tag` alias rule:** Standard LLVM `MemoryEffects` groups all inaccessible-memory calls into one `InaccessibleMem` bucket. Compilers add a ~15-line check in `BasicAAResult::getModRefInfo(Call1, Call2)` comparing metadata operand `0` on `thread_slot` intrinsics so distinct `Tag` strings report `NoModRef` against one another.

### 3.5 Coroutine Slice Lowering, Symmetric Transfer, and Concurrent Destruction

When [`CoroSplit.cpp`](https://github.com/llvm/llvm-project/blob/main/llvm/lib/Transforms/Coroutines/CoroSplit.cpp) splits a coroutine into its ramp, `Coro.resume(Frame*)`, and `Coro.destroy(Frame*)` functions, and `Promise` defines `bind_thread_slot()`, `CoroSplit` wraps `Coro.resume(Frame* f)` as follows:

```cpp
void Coro_resume(Frame* f)
{
    void* __saved = __builtin_thread_slot_get<Tag>();
    void* __bound = f->promise.bind_thread_slot().value;
    __builtin_thread_slot_set<Tag>(__bound);

    // Execute synchronous slice of coroutine body.
    // If await_ready() == true or await_suspend(h) == false, stay in slice.
    // Restore __saved at all three CoroSplit slice exits:
    // 1. Fallthrough suspend exit: coro.end(false) -> ret void.
    // 2. Symmetric transfer: before musttail call to next->resume_fn.
    // 3. Unwind exit (unhandled_exception rethrow): coro.end(true).
}
```

Four low-level properties govern this lowering:

1. **Stack-resident `__saved` (`!coro.outside.frame`) avoids use-after-free on cross-thread completion:** Inside `await_suspend(h)`, an awaitable commonly posts `h` to another worker thread, which can immediately resume `h`, run the coroutine to completion, and free `*f` before `Coro_resume` on the first thread finishes its epilogue. Attaching [`!coro.outside.frame`](https://llvm.org/docs/Coroutines.html#coro-outside-frame-metadata) to `__saved` (or materializing `%saved` inside `ResumeClone` after frame construction) keeps `__saved` in a native CPU stack slot or callee-saved register of `Coro_resume` rather than inside `*f`, so restoring `__saved` touches only the first thread's own CPU stack and thread slot.
2. **Straight-line entry store and three-exit restoration:** Emitting `__builtin_thread_slot_set<Tag>(__bound)` unconditionally on entry avoids a branch diamond so single-block dead-store folding applies cleanly. In [`CoroSplit.cpp`](https://github.com/llvm/llvm-project/blob/main/llvm/lib/Transforms/Coroutines/CoroSplit.cpp), symmetric transfer splits the basic block at `ResumeCall` (`Shape.SymmetricTransfers`) before `@llvm.coro.end`, while C++20 [`[dcl.fct.def.coroutine]`](https://eel.is/c++draft/dcl.fct.def.coroutine#14) allows `promise.unhandled_exception()` to rethrow out of `Coro_resume` through `replaceUnwindCoroEnd` (`coro.end(true)`). Inserting the `__saved` restore at fallthrough `coro.end(false)`, immediately before each `Shape.SymmetricTransfers` call, and at unwind `coro.end(true)` balances the slot across every normal and exceptional exit.
3. **`O(1)`-stack `musttail` symmetric transfer:** LLVM's [`musttail`](https://llvm.org/docs/LangRef.html#id335) verifier requires `musttail call` to immediately precede `ret void`, while allowing arbitrary instructions *before* `musttail call`. Placing `thread_slot.set(Tag, __saved)` right before `musttail call fastcc void %resume_fn(ptr %next)` preserves pure tail-call codegen (`jmp`). Across a chain `A -> B -> C -> noop_coroutine()` started on a thread whose initial slot is `S0`, each coroutine saves `S0`, binds its own allocator, and restores `S0` before jumping to the next handle, keeping stack depth constant across separately compiled libraries and returning `S0` to raw `h.resume()` callers.
4. **Lazy tasks, eager coroutines, `final_suspend`, and `Coro.destroy`:**
   - When `initial_suspend()` suspends (as in `capy::task<T>`), the ramp allocates the frame (`operator new` reads the caller's slot), constructs `promise_type`, suspends at suspend point `0`, and returns the task object before `Coro_resume` is entered. When the parent calls `task::await_suspend(cont, env)`, `set_environment(env)` populates `env_` before transferring into `Coro_resume`, so the first `bind_thread_slot()` call sees `env_->frame_allocator`.
   - When `initial_suspend()` continues inline (eager coroutine), the ramp wraps the initial pre-suspension body slice in the same save, `bind_thread_slot()`, and restore sequence after `initial_suspend` completes.
   - Under [`[coroutine.handle.resumption]`](https://eel.is/c++draft/coroutine.handle.resumption#2), resuming a coroutine suspended at `final_suspend` is undefined behavior (`CoroSplit` omits `final_suspend` from `Coro_resume`'s entry switch), and `Coro_destroy(Frame* f)` (`h.destroy()`) skips `bind_thread_slot()`, leaving the destroying thread's slot unchanged during teardown.

### 3.6 HALO (`CoroElide`) and Intrinsic Store Folding

When a child coroutine body is visible in the same translation unit (or under LTO) and [`CoroElide`](https://llvm.org/docs/Coroutines.html#coroelide) elides its heap allocation, keeping `thread_slot.get` and `thread_slot.set` as IR intrinsics lets the middle-end fold away the surrounding slot writes as well:

```llvm
; before CoroElide, after inlining ramp and scope
%saved = call ptr @llvm.cxx.thread_slot.get(metadata !"Tag")
call void @llvm.cxx.thread_slot.set(metadata !"Tag", ptr %arena)
%mr    = call ptr @llvm.cxx.thread_slot.get(metadata !"Tag") ; in operator new
%frame = call ptr @allocate_from(ptr %mr, i64 64)
; inline synchronous body of compute() with zero opaque calls
call void @deallocate_from(ptr %frame, i64 64)
call void @llvm.cxx.thread_slot.set(metadata !"Tag", ptr %saved)
```

1. **`CoroElide` and `SimplifyCFG` remove `operator new`:** Folding `@llvm.coro.alloc` to `false` replaces the heap frame with a caller `alloca` and deletes the unreachable allocation block containing `%mr = call ptr @llvm.cxx.thread_slot.get(metadata !"Tag")`.
2. **35-line intrinsic combine folds overwritten and identity `set` calls:** Standard LLVM `DSEPass` in [`DeadStoreElimination.cpp`](https://github.com/llvm/llvm-project/blob/main/llvm/lib/Transforms/Scalar/DeadStoreElimination.cpp) skips `inaccessiblemem` calls because `MemoryLocation::getForDest` requires an `argmem` pointer operand. Compilers therefore add a ~35-line intrinsic combine in `InstCombine` or `CoroCleanup` with two rules:
   - `set(Tag, v1)` followed by `set(Tag, v2)` with zero intervening reads or clobbers of `(InaccessibleMem: Tag)` erases `set(Tag, v1)`.
   - `set(Tag, %v)` where `%v` is `get(Tag)` with zero intervening writes or clobbers to `(InaccessibleMem: Tag)` erases `set(Tag, %v)`.
3. **Trivial dead-instruction cleanup removes `get`:** Once both `set` calls are erased, `%saved = call ptr @llvm.cxx.thread_slot.get(metadata !"Tag")` (`nounwind willreturn` with zero uses) is erased automatically by `isInstructionTriviallyDead`, leaving zero machine instructions. Separately compiled `.cpp` coroutines whose bodies are opaque to `CoroElide` execute the normal 1-to-4-load heap-allocation path.

Delaying target-specific TLS/TEB expansion until after `CoroSplit`, inlining, `CoroElide`, and `InstCombine` gives coroutines direct per-thread reads when frames allocate on the heap and zero instructions when HALO elides them inline.

---

## 4. Applying `std::thread_slot` to Boost.Capy, Implementation Scope, and Limits

This section shows what `std::thread_slot` and `bind_thread_slot()` replace in [Boost.Capy](https://github.com/cppalliance/capy), summarizes the two-layer compiler implementation cost, and states the cases where `std::thread_slot` does not apply.

### 4.1 Effect on Boost.Capy

Replacing Capy's `thread_local` frame-allocator plumbing with `frame_slot` simplifies five areas across the library:

| Capy Mechanism Today | Role Under `thread_local` | Replacement With `std::thread_slot` |
|---|---|---|
| [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/src/ex/frame_allocator.cpp) + `BOOST_CAPY_DYN_LINK` | Single slot across DLLs and `.so`s via exported call | Removed; `frame_slot::get()` coalesces header-only |
| `BOOST_CAPY_TLS_NOINLINE` in [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/frame_allocator.hpp#L62-L68) | Stops `&mr` caching across `co_await` | Removed; `@llvm.coro.suspend` clobbers `inaccessiblemem` |
| [`safe_resume`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/coro_chain.hpp#L58) + [`chain_state::resume`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/coro_chain.hpp#L371) guard | Saves and restores caller TLS around `.resume()` | Removed; `Coro.resume` saves and restores on the CPU stack |
| `set_current_frame_allocator` in `task`, `context_awaiter`, `root_awaiter`, `when_all`, `when_any`, `write_now` | Rewrites TLS on every `initial_suspend` and `await_resume` | Replaced by `bind_thread_slot()` on the promise; `await_ready()` loops pay zero slot writes |
| `saved_tls_` + `restored_` in `run_async`, `run`, `run_blocking` | Restores caller TLS before suspension or on throw | Replaced by `frame_slot::scope` and `release()` |

Non-coroutine bridges based on [`root_work_base`](https://github.com/cppalliance/capy/blob/ccb7fc312991ea738f6c1e77bce5d1729884d70e/include/boost/capy/ex/root_promise_base.hpp#L246) - including the `std::execution` sender bridges in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and the Bloomberg BDE callback bridges in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) - also become safe under raw `next.resume()` calls directly, because `Coro.resume` restores the caller's slot before returning.

### 4.2 Decoupled Implementation Scope

The proposal separates cleanly into two small, independent compiler layers that preserve existing C++ syntax, coroutine frame layout, and function calling conventions:

- **Layer 1 (`std::thread_slot<Tag, T>` and `scope`):** Two value-only intrinsics, ~15 lines in `BasicAA`, ~35 lines in `InstCombine`, existing `STV_DEFAULT` and `N_WEAK_DEF` symbol flags on ELF and Mach-O, and ~150 lines of `TlsAlloc` + `.CRT$XCC` support in a shared Windows runtime or satellite DLL. Shipping Layer 1 alone removes `BOOST_CAPY_DYN_LINK`, `BOOST_CAPY_TLS_NOINLINE`, and HALO barriers for all C++ callers.
- **Layer 2 (`promise_type::bind_thread_slot()`):** ~60 lines across frontend promise lookup and `CoroSplit` inserting stack-saved slot swaps at slice entry and the three slice exits around standard `{resume, destroy}` frames, removing manual `safe_resume` wrappers and per-awaiter slot writes.

### 4.3 Scope Limits

Three boundaries remain explicit:

1. **Preconstructed tasks and suspension inside task arguments:** Constructing a task in an earlier statement (`auto t = my_task(); run_async(ex, &mr)(std::move(t));`) or suspending while evaluating a task argument (`co_await run(&mr)(make_task(co_await read_arg()))`) runs `make_task`'s `operator new` outside the launcher's active `scope`. In the preconstructed case, `my_task()` reads whatever slot was active at the earlier statement; in the `co_await`-in-argument case, `read_arg()` suspends the outer coroutine, and resuming the outer coroutine binds the outer coroutine's `bind_thread_slot()` value before `make_task` executes.
2. **Windows static CRTs (`/MT`):** Under `/MT`, MSVC embeds private copies of the CRT and STL into each PE image (`libcpmt.lib`), including `std::pmr::get_default_resource()` in [`memory_resource.cpp`](https://github.com/microsoft/STL/blob/main/stl/src/memory_resource.cpp) and `std::osyncstream`'s mutex table in [`syncstream.cpp`](https://github.com/microsoft/STL/blob/main/stl/src/syncstream.cpp); passing C++ or CRT objects across `/MT` DLL boundaries falls outside MSVC's supported contract ([Microsoft Learn](https://learn.microsoft.com/en-us/cpp/c-runtime-library/potential-errors-passing-crt-objects-across-dll-boundaries), [`microsoft/STL#6166`](https://github.com/microsoft/STL/discussions/6166)). Compiling the tag table into `libcpmt.lib` serves self-contained `/MT` executables and `extern "C"` plugin DLLs directly, while separate `/MT` DLLs in one process keep module-local registries on downlevel Windows. On newer Windows releases, exporting the cold registration and slab helpers from `kernelbase.dll` (mirroring how C++20 `std::atomic::wait` shares its process-wide wait table across `/MT` DLLs via [`WaitOnAddress`](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitonaddress) in `API-MS-Win-Core-Synch-l1-2-0.dll`, with `ntdll` freeing per-thread slabs at thread exit) unifies `/MT` and `/MD` modules alike, while `libcpmt.lib` and `msvcp140_thread_slot.dll` serve downlevel Windows builds.
3. **Freestanding interrupt handlers without thread registers:** Single-core freestanding targets without an OS thread register can lower `std::thread_slot` to a static word, which is unsafe if an interrupt handler preempts an active `scope` and allocates coroutines under the same `Tag`. Freestanding codebases that require interrupt-reentrant custom allocation continue to use the `std::allocator_arg_t` `operator new` overloads described in [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) Section 8.

Within hosted coroutine libraries, `std::thread_slot` replaces manual `thread_local` management while leaving explicit `std::allocator_arg_t` overloads intact for callers that want parameter-list control.

---

## 5. Conclusion

Coroutine `operator new` needs one pointer on the current thread during a synchronous call stack, whereas C++ `thread_local` brings shared-library slot duplication, cross-suspension address caching, initialization guards, unscoped writes across raw `resume()`, and opaque barriers that block HALO dead-store elimination. Restricting a compiler-backed `std::thread_slot<Tag, T>` to a zero-initialized, non-addressable word keyed by `Tag`, paired with `scope` for launchers and `promise_type::bind_thread_slot()` for coroutine slices, resolves all six issues across ELF, Mach-O, and Windows PE/COFF while keeping coroutine signatures and `operator new(std::size_t)` unchanged.

---

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author developed and maintains [Capy](https://github.com/cppalliance/capy) and [Corosio](https://github.com/cppalliance/corosio) and believes coroutine-native I/O is a practical foundation for networking in C++.

Coroutine-native I/O and `std::execution` are complementary. Each serves the domain where its design choices pay off.

This paper uses AI.

`std::thread_slot` and `promise_type::bind_thread_slot()` are a design exploration specified from published ELF, Mach-O, Windows PE/COFF, and LLVM sources rather than a shipped compiler prototype; [Boost.Capy](https://github.com/cppalliance/capy) and [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) run today on C++20 compilers using `thread_local` and `safe_resume`.

This paper asks for nothing.
