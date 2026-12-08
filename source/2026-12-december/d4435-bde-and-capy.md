---
title: "Modernizing BDE With ContextAwaitable And Boost.Capy"
document: P4435R0
date: 2026-12-08
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

Existing C++17 callback codebases can adopt C++20 coroutines one component at a time without rewriting callers, adding allocator parameters to signatures, or abandoning `std::execution`.

This paper documents four integration demos in [`example/bde`](https://github.com/cppalliance/capy/tree/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde) of [Boost.Capy](https://github.com/cppalliance/capy). The suite builds and links against real [bloomberg/bde](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2) libraries using [bloomberg/bde-tools](https://github.com/bloomberg/bde-tools). Each demo runs active checks that stay enabled even when `NDEBUG` is defined.

## 1. Introduction

[P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) specifies the _ContextAwaitable_ protocol and the coroutine-free `work` layer, and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) documents its design rationale. Large deployed codebases such as Bloomberg's Basic Development Environment (BDE) face four constraints when adopting C++20 coroutines alongside [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) `std::execution`:

| Constraint | Source | BDE and Capy Integration | Demo |
|---|---|---|---|
| Precompiled C++17 code cannot include `<coroutine>` | [P0678R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2017/p0678r0.pdf) | [`work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) and [`work_queue`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L216) linked with [`bdlmt::ThreadPool`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt/bdlmt_threadpool.h#L424) | [Demo 1](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_1_cxx17_work_queue.md) |
| Top-level callback callers cannot change signatures | [P2024R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2024r0.pdf) | [`root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246) driving [`task<T>`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/task.hpp#L126) from [`bsl::function`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslstl/bslstl_function.h#L888) | [Demo 2](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.md) |
| [`bslma`](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma) arenas must control frames without `allocator_arg_t` | [N3916](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n3916.pdf), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) | `task<T>` with [`bdlma`](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlma) arenas and [`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217) teardown | [Demo 3](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.md) |
| Callbacks, coroutines, and senders must share one queue | [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) | [`Executor::post(work_item&&)`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/concept/executor.hpp#L186) and `work_queue` | [Demo 4](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.md) |

The four demos link real [`bsl`](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl), `bslma`, [`bslmt`](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslmt), `bdlma`, and [`bdlmt`](https://github.com/bloomberg/bde/tree/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt) packages while using in-memory [`capy::test::stream`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/stream.hpp#L74) pairs instead of OS sockets.

## 2. Physical Separation and the C++17 Boundary

In [P0678R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2017/p0678r0.pdf), John Lakos states that adopting a new language feature must not force edits to existing callers and must preserve an acyclic dependency graph. Demo 1 enforces that boundary at build time in [`example/bde/CMakeLists.txt`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/CMakeLists.txt):

- [`capy_example_bde_legacy`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/CMakeLists.txt#L120-L151) compiles [`bde_legacy_tu.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.cpp) strictly as C++17 against real BDE headers.
- [`capy_example_bde_demo_1`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/CMakeLists.txt#L171) compiles [`demo_1_cxx17_work_queue.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_1_cxx17_work_queue.cpp) as C++20 and links against `capy_example_bde_legacy`.

`CMakeLists.txt` saves and restores parent CMake variables around the BDE subdirectory build so [`BSLS_LIBRARYFEATURES_FORCE_ABI_CPP17`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bsls/bsls_libraryfeatures.h#L3414) and warning suppressions do not leak into Capy. On Windows with Clang, BDE builds in C++20 mode to select `std::span`, while `bde_legacy_tu.cpp` still compiles strictly as C++17 because no [`bsl::span`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslstl/bslstl_span.h#L296) or [`bsl::string_view`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslstl/bslstl_stringview.h#L1173) crosses the boundary.

[`bde_legacy_tu.hpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp) and `bde_legacy_tu.cpp` include [`<bslma_allocator.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_allocator.h), [`<bslma_default.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_default.h), [`<bslmt_threadattributes.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslmt/bslmt_threadattributes.h), [`<bsl_functional.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bsl+bslhdrs/bsl_functional.h), [`<bsl_memory_resource.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bsl+bslhdrs/bsl_memory_resource.h), and [`<bdlmt_threadpool.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt/bdlmt_threadpool.h). The C++17 unit includes [`<boost/capy/ex/work.hpp>`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp) and [`<boost/capy/ex/executor_ref.hpp>`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/executor_ref.hpp) with zero `<coroutine>` dependency and fails compilation if C++20 coroutines are active:

```cpp
#if BOOST_CAPY_CXX_VERSION != 201703L
# error "bde_legacy_tu.cpp must be compiled as C++17"
#endif

#ifdef __cpp_impl_coroutine
# error "C++20 coroutines must not be enabled in bde_legacy_tu.cpp"
#endif

#if BOOST_CAPY_HAS_COROUTINES
# error "BOOST_CAPY_HAS_COROUTINES must be 0 in bde_legacy_tu.cpp"
#endif
```

Static assertions in `bde_legacy_tu.cpp` verify `work_node` is standard-layout and pin the C++17 `work` sizes alongside [`BloombergLP::bslma::Allocator`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_allocator.h#L494) deriving from `std::pmr::memory_resource`:

| Type or Trait | Layout or Relation | 64-Bit Size | Role |
|---|---|---|---|
| [`capy::work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) | `{ resume, destroy, next }`, standard-layout | 24 bytes | Intrusive node base for queues |
| [`capy::work_item`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L77) | `work_node*` | 8 bytes | Move-only RAII handle |
| `capy::work_queue` | `{ head, tail }` | 16 bytes | Intrusive FIFO queue |
| `bslma::Allocator` | `std::is_base_of<std::pmr::memory_resource, ...>` | - | Passes BDE allocators directly as `pmr` |

[`capy::work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) stays independent of [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91), as documented in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf). `<boost/capy/ex/work.hpp>` includes only `detail/config.hpp` and `<utility>`, and [`legacy_io_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.cpp#L67) and [`callback_work`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L100) store ordinary `void (*)(work_node*)` pointers. Coroutine continuation machinery stays inside C++20 launch roots (`run_async_op` and `root_work_base`), away from C++17 BDE code.

Demo 1 tests both directions across this C++17/C++20 link boundary using [`<bslma_testallocator.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_testallocator.h) and [`<bdlma_concurrentmultipoolallocator.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlma/bdlma_concurrentmultipoolallocator.h):

1. **C++17 BDE work posted into Capy's queue:** `demo_1_cxx17_work_queue.cpp` passes one [`bdlma::ConcurrentMultipoolAllocator`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlma/bdlma_concurrentmultipoolallocator.h#L300) backed by [`bslma::TestAllocator`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_testallocator.h#L347) to [`capy::thread_pool::set_frame_allocator`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/execution_context.hpp#L391) and [`submit_legacy_batch`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.cpp#L90). The C++17 unit posts two [`callback_work`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L93) items around an intrusive zero-allocation [`legacy_io_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L72) into a [`capy::strand`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/strand.hpp#L80) between two C++20 `capy::task<void>` coroutines. The strand executes `{100, 201, 202, 203, 300}` in submission order.
2. **C++20 coroutines running on `bdlmt::ThreadPool`:** [`bdlmt_pool_executor`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L184) satisfies [`capy::Executor`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/concept/executor.hpp#L172) over `BloombergLP::bdlmt::ThreadPool`. Because `bsl::function<void()>` requires copyable targets while `work_item` is move-only, [`bdlmt_pool_executor::post`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.cpp#L155) allocates `std::allocate_shared<capy::work_item>` from `ctx_->alloc_` before moving `w`. If `allocate_shared` or [`enqueueJob`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt/bdlmt_threadpool.h#L666) throws, the catch block restores `w = std::move(*holder)` to preserve the strong exception guarantee.

When [`bdlmt_pool_context::stop()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.cpp#L149) calls [`bdlmt::ThreadPool::shutdown()`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt/bdlmt_threadpool.cpp#L646-L661), BDE pops and destroys unexecuted jobs from [`d_queue`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlmt/bdlmt_threadpool.h#L432) before joining worker threads. Destroying the `shared_ptr` calls [`~work_item()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L126), which calls [`reset()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L147) and unwinds a queued [`parked_coro`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_1_cxx17_work_queue.cpp#L118) chain so [`~unwind_probe()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_1_cxx17_work_queue.cpp#L104) runs and unblocks the gated worker thread with zero deadlock. Both Part 1a and Part 1b verify [`ta.numBlocksInUse()`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_testallocator.h#L724) `== 0` and [`ta.numAllocations()`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_testallocator.h#L720) `==` [`ta.numDeallocations()`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_testallocator.h#L756).

## 3. Keeping Callback Callers Unchanged Over Stream I/O

In [P2024R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2024r0.pdf), Bloomberg engineers note that calling a coroutine from synchronous or callback-based RPC layers forces caller signatures above it to change. Replacing `bsl::function` callback signatures across thousands of files is too costly.

In [`demo_2_callback_bridge.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp), [`legacy_rpc_echo`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L328) keeps its `bsl::function` callback parameters and `bslma::Allocator*` argument while launching a C++20 coroutine I/O function over [`capy::any_stream`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/any_stream.hpp#L60):

```cpp
capy::task<capy::results<std::size_t>>
echo_step(capy::any_stream& stream)
{
    std::array<char, 64> buf{};
    std::size_t total_written = 0;
    bool saw_newline = false;

    while(!saw_newline)
    {
        auto [ec, n] = co_await stream.read_some(
            capy::mutable_buffer(buf.data(), buf.size()));
        if(n > 0)
        {
            for(std::size_t i = 0; i < n; ++i)
            {
                if(buf[i] == '\n')
                    saw_newline = true;
                buf[i] = static_cast<char>(
                    std::toupper(static_cast<unsigned char>(buf[i])));
            }

            std::size_t written = 0;
            while(written < n)
            {
                auto [wec, wn] = co_await stream.write_some(
                    capy::const_buffer(buf.data() + written, n - written));
                written += wn;
                total_written += wn;
                if(wec)
                    co_return capy::results<std::size_t>{wec, total_written};
            }
        }
        if(ec == capy::cond::eof)
            break;
        if(ec)
            co_return capy::results<std::size_t>{ec, total_written};
    }

    co_return capy::results<std::size_t>{std::error_code{}, total_written};
}
```

[`echo_step`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L287) returns compound `(error_code, size_t)` values through [`capy::results<std::size_t>`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/results.hpp#L54) without throwing exceptions on normal I/O errors. Between `legacy_rpc_echo` and `echo_step`, [`async_callback_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L168) derives from `capy::root_work_base`.

`root_work_base` embeds `chain_state` and [`await_context`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/await_context.hpp#L52), and derives privately from opaque [`frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91). `frame_cb` uses 16 bytes on 64-bit platforms, keeps [`~frame_cb()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L117) `protected` and trivial, and binds callbacks at compile time through [`frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72). [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf) documents those ABI rules and the omission of `from_handle`. Each bridge step runs directly on `async_callback_op`:

| Stage | Action in `async_callback_op` | Guarantee |
|---|---|---|
| Construct | Installs `bslma::Allocator*` in TLS via [`tls_guard`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L188-L195) and creates `echo_step` | Restores caller TLS on return |
| [`start()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L198-L209) | Binds [`frame_cb::handle()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L160) via [`bind_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L289) and uses [`safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58-L65) | Zero trampoline frame; caller TLS stays intact |
| [`on_resume()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L211) | Resets `aw_` and calls [`alloc->deleteObject`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bsl/bslma/bslma_allocator.h#L595) in a guard, then calls `on_reply` or `on_error` | Stays `noexcept`; no leaked frames |
| [`on_abandon()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L251) | Unwinds `aw_` from root, frees `this`, and calls `on_cancel` | Skips `on_reply` on shutdown |

Inside `root_work_base`, [`do_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L248-L255) checks `chain_.abandoned()` before choosing `on_resume()` or `on_abandon()`, while `noexcept` [`do_destroy`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L257) always calls `on_abandon()`. `echo_step` transfers control inbound into `frame_cb::handle()` via symmetric transfer. Outbound, `safe_resume` and callback dispatch use one stack frame per synchronous hop until `work_queue` suspends the chain.

Demo 2 verifies three cases with `bslma::TestAllocator`, [`capy::test::make_stream_pair()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/stream.hpp#L669), and [`capy::test::fuse`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/fuse.hpp#L118):

- **Suspended completion:** `echo_step` suspends on [`read_some`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/stream.hpp#L269), and a [`null_memory_resource()` sentinel check](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L367-L383) confirms caller TLS is unchanged after `legacy_rpc_echo` returns. A `callback_work` item then supplies `"hello bde\n"`, writes `"HELLO BDE\n"`, frees all memory, and delivers `10` bytes to `on_reply`.
- **Exhaustive fault injection:** [`capy::test::fuse::armed`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/fuse.hpp#L463) injects failures at every `read_some` and [`write_some`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/test/stream.hpp#L496) suspension point on both error-code and exception paths. Every pass ends with `numBlocksInUse() == 0`.
- **Abrupt teardown:** Destroying [`loop_context`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_2_callback_bridge.cpp#L67) while `echo_step` is suspended runs `on_abandon()`. That destroys `aw_`, frees `async_callback_op`, and invokes `on_cancel` without calling `on_reply`.

## 4. Arena Control and Root-Downward Teardown

In [N3916](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2014/n3916.pdf), Bloomberg introduced `std::pmr::memory_resource` so containers select memory strategies at runtime without encoding the allocator in the static type. Because `BloombergLP::bslma::Allocator` derives from `std::pmr::memory_resource`, every existing BDE arena works with Capy with zero adapter code.

By contrast, `std::execution::task` in [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) adds an `Environment` parameter to `task<T, Environment>`. Because `promise_type::operator new` executes before `connect` supplies a receiver, [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) and [P4453R1](https://isocpp.org/files/papers/P4453R1.html) must coordinate `std::allocator_arg_t` parameters with `get_scheduler_allocator`.

[P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) shows that C++20 offers only parameter lists with `allocator_arg_t` or thread-local storage to pass an allocator to `operator new`, and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf) evaluates standardizing per-thread frame-allocator accessors in `<memory_resource>`. [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) shows that adding an `Environment` template parameter to `task` breaks cross-library composition.

Demo 3, in [`demo_3_arena_and_teardown.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp), keeps `capy::task<T>` at one template parameter and one pointer in size, verified by `sizeof(capy::task<int>) == sizeof(void*)` and `sizeof(capy::task<void>) == sizeof(void*)`.

### 4.1 Forward Arena Propagation

In Part 3a, [`bdlma::BufferedSequentialAllocator`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlma/bdlma_bufferedsequentialallocator.h#L217) from [`<bdlma_bufferedsequentialallocator.h>`](https://github.com/bloomberg/bde/blob/7d743cd1d70232273714194b0f050e59a2e407b2/groups/bdl/bdlma/bdlma_bufferedsequentialallocator.h) wraps a 4096-byte stack `char` buffer with a `bslma::TestAllocator` overflow checker named `ta_outer_backing` and drives [`outer_a`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L190). Inside `outer_a`, `co_await` [`capy::run`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run.hpp#L986)`(inner_arena)(`[`middle_b`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L182)`(inner_arena))` switches the active allocator to a separate `bslma::TestAllocator` named `sub_arena` for `middle_b` and [`leaf_c`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L175), then restores the outer arena on return:

```cpp
capy::task<int> outer_a(
    std::pmr::memory_resource* outer_expected,
    std::pmr::memory_resource* inner_arena)
{
    auto* cur = co_await capy::this_coro::frame_allocator;
    bde_demo::check(cur == outer_expected);

    int v = co_await capy::run(inner_arena)(middle_b(inner_arena));

    auto* restored = co_await capy::this_coro::frame_allocator;
    bde_demo::check(restored == outer_expected);
    co_return v + 1;
}
```

All outer frames fit inside the 4096-byte stack buffer, so `ta_outer_backing.numAllocations()` stays `0`. `capy::run_async` launches through [`run_async_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L185) (`frame_cb`) with zero trampoline frame, and every inner frame returns cleanly to `sub_arena` with `numBlocksInUse() == 0`. On resumption, [`chain_state::resume()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L371-L393) restores the thread-local allocator slot even if a coroutine throws, while Capy marks thread-local accessors non-inlinable so optimizers do not cache one thread's slot across suspensions (see [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf)). A companion loop runs 64 iterations on [`capy::get_recycling_memory_resource()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/recycling_memory_resource.hpp#L365) over a single-threaded `loop_context` so freed frames stay in the calling thread's recycling pool.

### 4.2 Root-Downward Teardown

In C++20 coroutines, frame ownership points downward from `root` to `a` to `b` to `c`, while executor queues hold the suspended leaf `c`. Destroying `c` directly leaks `a` and `b` or causes a double-free when a parent unwinds later.

In Part 3b, [`teardown_a`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L310), [`teardown_b`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L300), and [`teardown_c`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L286) suspend inside `test::stream::read_some()`. Every parameter and local frame holds a move-only [`raii_note`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L258) guard.

Destroying `loop_context` invokes [`~loop_context()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_3_arena_and_teardown.cpp#L87), which calls [`shutdown()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/execution_context.hpp#L521) and [`queue_.clear()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L362). That resets the parked [`coro_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L92) and calls [`chain_state::abandon()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L432). Because [`is_shutdown()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/execution_context.hpp#L492) is `true`, `abandon()` calls `root_.destroy()` in place. That enters [`run_async_op::do_destroy`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L263), which destroys `task_h_` before freeing `run_async_op` and unwinds live objects in reverse construction order:

1. `c local`, `c param`
2. `b local`, `b param`
3. `a local`, `a param`
4. `handler`

No completion callback runs, and `bslma::TestAllocator` records `numBlocksInUse() == 0`.

## 5. Coexistence with `std::execution` Senders

Organizations rarely run a single asynchronous model across all teams. Some teams maintain BDE callbacks, some adopt C++20 coroutines for byte-oriented I/O, and others adopt `std::execution` senders for parallel compute graphs.

Demo 4, in [`demo_4_sender_coexistence.cpp`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp), runs all three models through one `capy::work_queue` backed by `bdlma::ConcurrentMultipoolAllocator` and `bslma::TestAllocator`, using minimal `std::execution` receiver helpers in [`mini_exec`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L65):

- **Sender `schedule` on a Capy executor:** [`schedule_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L189) derives directly from standalone `capy::work_node`, with no `frame_cb` or `<coroutine>` dependency. Calling [`start()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L216) posts `work_item{this}` with zero heap allocations, invoking [`set_value`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L67) on completion and [`set_stopped`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L73) on teardown.
- **Operation state awaiting a coroutine:** [`sender_bridge_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L235) derives from `capy::root_work_base` and embeds `std::optional<capy::task<int>>` and the receiver inline with zero trampoline frame. Its [`start()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L251-L274) installs `&multipool` in TLS to allocate [`root_task`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L376) `->` [`mid_task`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L368) `->` [`leaf_task`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L360) from `bdlma::ConcurrentMultipoolAllocator`, starts the task via [`capy::safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L273), and preserves caller TLS across the [`null_memory_resource()` sentinel check](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L406-L413).

In normal execution, `schedule_op`, a BDE-allocated `callback_work`, and the coroutine chain execute in FIFO order: `"sender:set_value"`, `"bde:callback"`, `"coro:set_value=42"`.

In abrupt teardown, [`queue_context`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L87) is destroyed while all three items sit in `work_queue`:

- `sender_bridge_op` unwinds `c local`, `b local`, `a local` and delivers `"coro:set_stopped"`.
- `schedule_op` delivers `"sender:set_stopped"`.
- `callback_work` frees back to `bdlma::ConcurrentMultipoolAllocator` without invoking the callback.

Queueing, chain ownership, environment propagation, and completion policy are separate axes. Senders, BDE callbacks, and coroutines coexist in one queue without forcing any team to rewrite existing code.

## 6. Tradeoffs and Simplifications

The `example/bde` suite uses real BDE allocators and `bdlmt::ThreadPool`, while keeping three test helpers local so the suite builds without external reactor or sender dependencies:

| Component | Role in `example/bde` | Production Equivalent or Cost |
|---|---|---|
| [`bde_error`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L49) | Wraps `std::error_code` | Stand-in for [`ntsa::Error`](https://github.com/bloomberg/ntf-core/blob/2a547cbc017ef98e4e68ccc00e688f2146f95f1b/groups/nts/ntsa/ntsa_error.h#L62) without linking [`ntf-core`](https://github.com/bloomberg/ntf-core/tree/2a547cbc017ef98e4e68ccc00e688f2146f95f1b) |
| `loop_context` and `queue_context` | Single-threaded `work_queue` loop | Required because `capy::test::stream` is single-threaded |
| `mini_exec` | `set_value`, `set_stopped`, and [`set_error`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/demo_4_sender_coexistence.cpp#L79) hooks | Minimal `std::execution` receiver dispatch without external `stdexec` |
| [`bdlmt_pool_executor::dispatch`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/bde/bde_legacy_tu.hpp#L218) | Forwards to `post` | `bdlmt::ThreadPool` lacks `running_in_this_thread()` |
| `bdlmt_pool_executor::post` | Allocates `std::allocate_shared<work_item>` | One BDE-allocated box per copyable `bsl::function` job |

Scope boundaries remain explicit:

- `capy::task<T>` does not express compile-time static sender work graphs or heterogeneous GPU pipelines; `std::execution` serves that domain directly.
- `<boost/capy/ex/work.hpp>` compiles under C++17 with no `<coroutine>` or `frame_cb` dependency. Codebases still compiled strictly under C++03 must place a C++17 wrapper or `extern "C"` boundary between C++03 translation units and `work.hpp`.

## 7. Conclusion

The four demos in `example/bde` compile and link against real Bloomberg BDE packages and verify four properties together:

1. Precompiled C++17 BDE units share one FIFO `work_queue` with C++20 coroutines through standalone `work_node`, with no `<coroutine>` or `frame_cb` dependency ([P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)).
2. Existing `bsl::function` callers invoke C++20 coroutine I/O operations through `root_work_base` and opaque `frame_cb` with no signature changes, no trampoline frames, and intact caller TLS.
3. Existing `bslma` and `bdlma` allocators govern every coroutine frame directly as `std::pmr::memory_resource`, `task<T>` stays one pointer in size, and shutdown unwinds suspended chains cleanly from root to leaf.
4. `std::execution` senders, BDE callbacks, and C++20 coroutines run and tear down side-by-side in one execution queue with zero leaked blocks in `bslma::TestAllocator`.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author believes coroutine-native I/O is a practical foundation for networking in C++ and has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that the `example/bde` demos link real Bloomberg BDE allocators and `bdlmt::ThreadPool`, while substituting in-memory `capy::test::stream` pairs, a local `loop_context`, and `mini_exec` hooks in place of OS sockets, `ntf-core`, and external `stdexec`.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf), and [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf).

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.
