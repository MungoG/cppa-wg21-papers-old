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

The _ContextAwaitable_ protocol in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) chooses per-thread state so coroutine signatures stay focused on domain parameters, separate compilation, and virtual or type-erased interfaces. In Boost.Capy, [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/frame_allocator.hpp#L117) and [`frame_alloc_mixin.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/frame_alloc_mixin.hpp#L90) use that per-thread state in a narrow pattern:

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

1. **Windows DLL and hidden-visibility shared-library duplication:** On Windows PE/COFF, each `.exe` and `.dll` allocates its own implicit `.tls` section. On ELF and Mach-O builds compiled with `-fvisibility=hidden -fvisibility-inlines-hidden`, weak inline `thread_local` variables become hidden per shared object. A launcher in one shared library and a coroutine in another then touch distinct slots. Capy works around this under `BOOST_CAPY_DYN_LINK` by moving the `thread_local` into [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/src/ex/frame_allocator.cpp#L20), which forces a compiled library target and turns a one-instruction read into a cross-module function call.
2. **Coroutine thread-migration address caching:** A `thread_local` variable is an addressable C++ object whose address is invariant within an ordinary function. When an inline accessor is called on both sides of a `co_await`, MSVC, GCC, and Clang prior to version 16 can compute `&mr` before suspension, spill that raw address into the coroutine frame, and dereference the first thread's TLS memory after the coroutine resumes on a second thread. Capy applies `BOOST_CAPY_NOINLINE` in [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/frame_allocator.hpp#L62-L66) to block this optimization.
3. **Dynamic initialization guards and destructor hooks:** General `thread_local` supports user constructors and `__cxa_thread_atexit` destructors, pulling in `_ZTW` wrapper symbols, guard checks, and general dynamic TLS models where a constant-zero pointer word suffices.
4. **Unscoped, leaky writes across resumes and teardowns:** `set_current_frame_allocator` mutates global per-thread state until another call overwrites it:
   - Resuming a raw `std::coroutine_handle<>` directly instead of calling `safe_resume(h)` (for example in non-coroutine [`root_work_base`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/root_promise_base.hpp#L244) bridges) leaves the coroutine's allocator pointer in the caller thread's TLS after `resume()` returns.
   - Every `co_await` completion in [`context_awaiter.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/detail/context_awaiter.hpp#L125) rewrites TLS even when `await_ready()` returns `true` on buffered I/O and the coroutine body performs pure computation.
   - Wrapper temporaries in [`run.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/run.hpp#L510-L517) must track a manual `restored_` flag so destroying a suspended parent frame during teardown on another thread preserves that thread's active slot.
5. **Opaque barriers defeat HALO dead-store elimination:** Because `BOOST_CAPY_NOINLINE` and shared-library exports hide the TLS access behind an opaque call, the compiler must emit every TLS save, write, and restore even when HALO elides `operator new`.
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

### 2.1 Type-Keyed Isolation and Value-Only Reads

Each instantiation `std::thread_slot<Tag, T>` names one process-wide per-thread word keyed by the type `Tag`:

- **Private incomplete tags:** `Tag` may be an incomplete type declared inside a library's private namespace (`struct frame_alloc_tag;`). Distinct `Tag` types map to distinct slots across the entire process, so independent libraries never collide during nested calls.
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
| ELF (Linux, BSD) | Weak `.tbss` word, forced `STV_DEFAULT` | `ld.so` merges weak TLS symbols onto one `(mod, offset)` | 1-2 loads (`local-exec` / `initial-exec`) or 3-insn TLSDESC |
| Mach-O (macOS, iOS) | `N_WEAK_DEF \| N_EXT` `tlv_descriptor` in `__thread_vars` | `dyld` coalesces weak descriptors onto one key + offset | 3-4 insns via `_tlv_get_addr` (`tpidrro_el0` / `%gs`) |
| PE/COFF (Windows) | `.CRT$XCU` tag registration + cached `uint32_t` index | Shared CRT interns mangled `Tag` name to one dense index | 2-3 loads via `TEB->TlsSlots[K]` (`gs:[0x1480 + 8*K]`) |

### 3.1 ELF Targets (Linux, FreeBSD, NetBSD)

For each instantiated `std::thread_slot<Tag, T>`, the compiler emits an 8-byte (or 4-byte on ILP32) zero-initialized TLS symbol `__cxx_tslot_<mangled_Tag>` in a COMDAT `.tbss` section (`SHT_NOBITS`, flags `SHF_TLS | SHF_WRITE | SHF_ALLOC`, binding `STB_WEAK`, visibility `STV_DEFAULT`).

Two deviations from ordinary C++ `thread_local` lowering remove dynamic-library splitting and guard overhead:

1. **Forced `STV_DEFAULT` visibility:** Under `-fvisibility=hidden` or `-fvisibility-inlines-hidden`, ordinary inline `thread_local` variables receive `STV_HIDDEN`, giving each `.so` its own private slot. Forcing `STV_DEFAULT` on `__cxx_tslot_<mangled_Tag>` causes `ld.so` to resolve relocations across the main executable and all loaded shared objects to one process-wide `(module_id, tpoff)` pair, while keeping all user classes and functions hidden.
2. **Direct `.tbss` access:** Because `T` is constant-zero initialized and trivially destructible, the compiler references the `.tbss` symbol directly instead of generating an Itanium C++ ABI `_ZTW` wrapper, guard variable, or `__cxa_thread_atexit` registration.

On x86-64, `get()` compiles to one segment-relative load in `local-exec` executables and two loads in `initial-exec` builds:

```asm
mov rax, qword ptr [rip + __cxx_tslot_Tag@GOTTPOFF] ; load TP offset from GOT
mov rax, qword ptr fs:[rax]                         ; 1 load in local-exec
```

On AArch64, `initial-exec` reads `tpidr_el0` and loads `[x8, x9]`. In position-independent shared libraries (`-fPIC`) built for `dlopen`, modern toolchains use GNU2 / ARM64 TLSDESC (`R_X86_64_TLSDESC` / `R_AARCH64_TLSDESC`), whose descriptor resolver executes an inline 3-instruction fast path whenever the dynamic linker places `.tbss` in static TLS surplus.

### 3.2 Mach-O Targets (macOS, iOS)

Mach-O represents each thread-local variable with a 3-word `tlv_descriptor` (`{ void* (*thunk)(tlv_descriptor*), unsigned long key, unsigned long offset }`) in `__DATA,__thread_vars` backed by zero-filled storage in `__DATA,__thread_bss`.

Under `-fvisibility=hidden -fvisibility-inlines-hidden`, ordinary inline `thread_local` descriptors are marked `N_PEXT` (private external), splitting slots across `.dylib` boundaries. For `std::thread_slot<Tag, T>`, the compiler emits the `__thread_vars` descriptor as weak external (`N_WEAK_DEF | N_EXT`, default visibility) directly over `__thread_bss`.

At load time, `dyld` coalesces all `N_WEAK_DEF` descriptors for `Tag` across the executable and loaded `.dylib` images onto one canonical descriptor. After the first call runs `_tlv_bootstrap`, `thunk` points to `_tlv_get_addr`, which reads the per-thread vector from `tpidrro_el0` on arm64 (or `%gs` on x86-64) and indexes `key` and `offset` in three to four register-and-memory instructions.

### 3.3 Windows PE/COFF Targets (x64, ARM64, x86)

Implicit PE/COFF TLS (`__declspec(thread)` / `.tls`) cannot coalesce header-only templates across DLLs. The Windows loader assigns a distinct `_tls_index` to each `.exe` and `.dll` and resolves `gs:[58h]` (`ThreadLocalStoragePointer` on x64, `[x18 + 58h]` on ARM64) per module. Two DLLs instantiating the same inline `thread_local` therefore index separate module arrays unless one DLL exports an owner function and every consumer DLL links against it.

To support header-only `std::thread_slot<Tag, T>` across `.exe`, `.dll`, and `LoadLibrary` boundaries using a single OS slot, the C++ runtime (`vcruntime` or equivalent shared runtime) multiplexes all `Tag` types through one CRT-owned TEB slot `K < 64`:

1. **One process-wide TEB slot:** At CRT startup, the runtime reserves one FLS/TLS slot `K` (`K < 64`) and registers one `FlsAlloc` cleanup callback for the entire process. On Windows x64, `TEB->TlsSlots[K]` sits at a fixed offset `gs:[0x1480 + 8*K]` (`[x18 + 0x1480 + 8*K]` on ARM64) and stores a pointer to the current thread's `uintptr_t*` slot slab (initially `nullptr`). Element `0` of an allocated slab holds the slab length `cap`; element `idx + 1` holds the word for index `idx`.
2. **Load-time tag interning (`.CRT$XCU`):** Each PE image referencing `std::thread_slot<Tag, T>` emits a module-local `uint32_t __tslot_idx_<Tag>` in `.bss` and a `.CRT$XCU` initializer stub:

```cpp
// Emitted once per (PE module, Tag) in .CRT$XCU.
static uint32_t __tslot_idx_Tag;

static void __cdecl __init_tslot_Tag() noexcept
{
    __tslot_idx_Tag = __cxx_thread_slot_register("?AUframe_alloc_tag@...");
}
```

   `__cxx_thread_slot_register` interns the mangled `Tag` string in a process-wide hash table inside the shared CRT and returns a dense zero-based integer (`0, 1, 2, ...`). Every `.exe` and `.dll` naming `Tag` receives the identical `uint32_t` index at module load time before `main()` or after `LoadLibrary` runs `.CRT$XCU` initializers.
3. **Inline `get()` and `set()` sequence:** Using the cached index, `get()` executes inline in every DLL:

```cpp
// Equivalent inline lowering of thread_slot<Tag, void*>::get() on Win64.
uintptr_t const* slab =
    reinterpret_cast<uintptr_t const*>(__readgsqword(0x1480 + 8 * K));
uint32_t const idx = __tslot_idx_Tag;
if (!slab || idx >= slab[0])
    return nullptr;
return reinterpret_cast<void*>(slab[idx + 1]);
```

   Threads whose slots remain at their initial `nullptr` value observe `slab == nullptr` and return `nullptr` directly. On `set(val)`, writing `0` when `slab == nullptr` is a no-op; the first non-zero write on a thread (or an `idx >= slab[0]` write after a late `LoadLibrary`) calls cold helper `__cxx_thread_slot_grow(idx)` to allocate or double the zero-initialized slab, and every subsequent read and write is a direct indexed memory access `slab[idx + 1]`. When the thread exits, the CRT's single `FlsAlloc` callback frees `slab`.
4. **Bounded OS resource usage:** Win32 limits a process to 1,088 `TlsAlloc` indices and 4,096 `FlsAlloc` indices. Storing all `Tag` words in one CRT-managed slab consumes one OS slot for the entire process for any number of libraries instantiating `std::thread_slot`.

### 3.4 Compiler IR Intrinsics and Suspension Barriers

`thread_local` miscompiles across suspension points when the frontend lowers a TLS variable to an address expression (such as `@llvm.threadlocal.address`) before coroutine frame splitting (`CoroSplit`). Standard Common Subexpression Elimination (CSE) and Global Value Numbering (GVN) treat that address as invariant within the function, hoist it above `@llvm.coro.suspend`, spill the raw pointer into the coroutine frame, and dereference the old thread's TLS block after resumption on a new thread.

`std::thread_slot<Tag, T>` lowers instead to two **value-only** compiler intrinsics that survive intact until after `CoroSplit` and `CoroElide`:

```llvm
%val = call ptr @llvm.cxx.thread_slot.get(metadata !"mangled_Tag")
call void @llvm.cxx.thread_slot.set(metadata !"mangled_Tag", ptr %val)
```

Because the IR exposes only by-value `get` and `set` intrinsics, every read and write operates directly on the abstract slot rather than on an addressable pointer. In the compiler's alias and effect model (`MemoryEffects` in LLVM, `ipa-reference` / `tree-ssa-alias` in GCC):

- `thread_slot.get(Tag)` reads only abstract memory location `(InaccessibleMem: Tag)`.
- `thread_slot.set(Tag, v)` writes only abstract memory location `(InaccessibleMem: Tag)`.
- Distinct `Tag` metadata strings map to disjoint abstract locations and stay disjoint from heap memory, stack allocas, coroutine frames, and ordinary globals.
- Every `@llvm.coro.suspend` intrinsic (and any call that may suspend the current fiber or coroutine) clobbers `(InaccessibleMem: *)`.

Marking `@llvm.coro.suspend` as a clobber on `(InaccessibleMem: *)` forces every `get(Tag)` after a suspension point to reload from the resuming thread's hardware register while keeping `get()` inline.

### 3.5 Coroutine Slice Lowering, Symmetric Transfer, and Concurrent Destruction

When `CoroSplit` splits a coroutine into its ramp, `Coro.resume(Frame*)`, and `Coro.destroy(Frame*)` functions, and `Promise` defines `bind_thread_slot()`, the compiler wraps `Coro.resume(Frame* f)` as follows:

```cpp
void Coro_resume(Frame* f) noexcept
{
    void* __saved = __builtin_thread_slot_get<Tag>();
    void* __bound = f->promise.bind_thread_slot().value;
    if (__saved != __bound)
        __builtin_thread_slot_set<Tag>(__bound);

    // Execute synchronous slice of coroutine body.
    // If await_ready() == true or await_suspend(h) == false, stay in slice.
    // At suspension or final_suspend, obtain target handle `next`
    // (std::noop_coroutine() on void/true suspend, or transfer target).

    __builtin_thread_slot_set<Tag>(__saved);
    return __coro_tailcall_resume(next); // Tail-jump via *(next->resume_fn)(next).
}
```

Four low-level properties govern this lowering:

1. **Stack-resident `__saved` avoids use-after-free on cross-thread completion:** Inside `await_suspend(h)`, an awaitable commonly posts `h` to another worker thread, which can immediately resume `h`, run the coroutine to completion, and free `*f` before `Coro_resume` on the first thread executes its epilogue. Storing `__saved` in a native CPU stack slot or callee-saved register of `Coro_resume` (rather than in `*f`) means the epilogue write `__builtin_thread_slot_set<Tag>(__saved)` accesses only the first thread's own CPU stack and thread slot, never `*f`.
2. **Unconditional epilogue restore:** Even when `__saved == __bound` on entry, user code inside the slice might invoke a foreign callback; writing `__saved` unconditionally on exit guarantees the caller observes its exact pre-call slot value.
3. **`O(1)`-stack symmetric transfer:** Restoring `__saved` happens immediately *before* the tail call `jmp *(next->resume_fn)(next)`. Across a symmetric-transfer chain `A -> B -> C -> noop_coroutine()` started from a thread whose initial slot is `S0`, `A` saves `S0`, installs `M_A`, restores `S0`, and tail-jumps to `B`; `B` saves `S0`, installs `M_B`, restores `S0`, and tail-jumps to `C`; `C` saves `S0`, installs `M_C`, restores `S0`, and returns to the caller. Native stack depth stays constant, `A`, `B`, and `C` can live in separately compiled libraries with unrelated promise types, and a raw `h.resume()` caller always gets `S0` back.
4. **Lazy tasks, eager coroutines, and `Coro.destroy`:**
   - When `initial_suspend()` suspends (as in `capy::task<T>`), the ramp allocates the frame (`operator new` reads the caller's slot), constructs `promise_type`, suspends at suspend point `0`, and returns the task object before `Coro_resume` is ever entered. When the awaiting parent calls `task::await_suspend(cont, env)`, `set_environment(env)` populates `env_` before transferring into `Coro_resume`, so the very first `bind_thread_slot()` call reads the valid `env_->frame_allocator`.
   - When `initial_suspend()` continues inline (eager coroutine), the ramp wraps the initial pre-suspension body slice in the same save, `bind_thread_slot()`, and restore sequence after `initial_suspend` finishes.
   - `Coro_destroy(Frame* f)` (`h.destroy()`) skips `bind_thread_slot()`. Destroying an unstarted task or unwinding an abandoned coroutine chain during context shutdown leaves the destroying thread's slot unchanged.

### 3.6 HALO (`CoroElide`) and Dead-Store Elimination

Keeping `@llvm.cxx.thread_slot.get` and `.set` visible as pure `(InaccessibleMem: Tag)` intrinsics through the middle-end pipeline lets HALO eliminate slot manipulation alongside frame allocation. Consider a launcher or `run(&arena)` scope invoking a short-lived child coroutine `compute()` whose allocation is elided by `CoroElide`:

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

1. **`CoroElide` removes `operator new` and `operator delete`:** Frame storage becomes a local `alloca` in the caller, deleting `%mr = call ptr @llvm.cxx.thread_slot.get(metadata !"Tag")`.
2. **Dead Store Elimination (DSE) removes the inner `set`:** With zero intervening reads of `(InaccessibleMem: Tag)` and zero opaque external calls between `set(!"Tag", %arena)` and `set(!"Tag", %saved)`, the first `set` is a dead store and is deleted.
3. **Redundant-store folding removes the restore and load:** `set(!"Tag", %saved)` now writes back the exact SSA value `%saved` just read from `get(!"Tag")` with zero intervening writes to `(InaccessibleMem: Tag)`. Both `set(!"Tag", %saved)` and `%saved = get(!"Tag")` fold away, leaving zero instructions.

Delaying target-specific TLS/TEB lowering until after `CoroSplit`, inlining, `CoroElide`, and DSE gives coroutines one-instruction hardware reads when frames allocate on the heap and zero instructions when HALO elides them.

---

## 4. Applying `std::thread_slot` to Boost.Capy and Scope Limits

This section shows what `std::thread_slot` and `bind_thread_slot()` replace in [Boost.Capy](https://github.com/cppalliance/capy) and states the concrete cases where `std::thread_slot` does not apply.

### 4.1 Effect on Boost.Capy

Replacing Capy's `thread_local` frame-allocator plumbing with `frame_slot` simplifies five areas across the library:

| Capy Mechanism Today | Role Under `thread_local` | Replacement With `std::thread_slot` |
|---|---|---|
| [`src/ex/frame_allocator.cpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/src/ex/frame_allocator.cpp) + `BOOST_CAPY_DYN_LINK` | Single slot across DLLs and `.so`s via exported call | Removed; `frame_slot::get()` coalesces header-only |
| `BOOST_CAPY_NOINLINE` in [`frame_allocator.hpp`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/frame_allocator.hpp#L62-L66) | Stops `&mr` caching across `co_await` | Removed; `@llvm.coro.suspend` clobbers `(InaccessibleMem: *)` |
| [`safe_resume`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/coro_chain.hpp#L79) + [`chain_state::resume`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/coro_chain.hpp#L392) guard | Saves and restores caller TLS around `.resume()` | Removed; `Coro.resume` saves and restores on the CPU stack |
| `set_current_frame_allocator` in `task`, `context_awaiter`, `root_awaiter`, `when_all`, `when_any`, `write_now` | Rewrites TLS on every `initial_suspend` and `await_resume` | Replaced by `bind_thread_slot()` on the promise; `await_ready()` loops pay zero slot writes |
| `saved_tls_` + `restored_` in `run_async`, `run`, `run_blocking` | Restores caller TLS before suspension or on throw | Replaced by `frame_slot::scope` and `release()` |

Non-coroutine bridges based on [`root_work_base`](https://github.com/cppalliance/capy/blob/192aa40b362c6958061cf44e1761efdc9d9b52c8/include/boost/capy/ex/root_promise_base.hpp#L244) - including the `std::execution` sender bridges in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) and the Bloomberg BDE callback bridges in [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf) - also become safe under raw `next.resume()` calls directly, because `Coro.resume` restores the caller's slot before returning.

### 4.2 Scope Limits

Three boundaries remain explicit:

1. **Preconstructed tasks and suspension inside task arguments:** Constructing a task in an earlier statement (`auto t = my_task(); run_async(ex, &mr)(std::move(t));`) or suspending while evaluating a task argument (`co_await run(&mr)(make_task(co_await read_arg()))`) runs `make_task`'s `operator new` outside the launcher's active `scope`. In the preconstructed case, `my_task()` reads whatever slot was active at the earlier statement; in the `co_await`-in-argument case, `read_arg()` suspends the outer coroutine, and resuming the outer coroutine binds the outer coroutine's `bind_thread_slot()` value before `make_task` executes.
2. **Windows multi-DLL processes with separate static CRTs (`/MT`):** The PE/COFF `.CRT$XCU` registration table in Section 3.3 unifies `Tag` indices across all modules sharing the dynamic C++ runtime (`/MD`). A process that loads multiple DLLs each linking a private static CRT (`/MT`) creates one registry per static CRT unless the runtime anchors the tag-to-index table in an OS-wide per-process resource.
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

This paper asks for nothing.



