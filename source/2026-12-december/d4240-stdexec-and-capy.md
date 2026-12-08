---
title: "Socket Networking With Boost.Corosio and std::execution"
document: P4240R0
date: 2026-12-08
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
---

## Abstract

We do not need to rebuild C++ networking on `std::execution` senders because a zero-allocation bridge already lets sender pipelines consume coroutine-native socket I/O directly.

This paper reports findings from the [`example/execution`](https://github.com/cppalliance/corosio/tree/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution) interoperability suite in [Boost.Corosio](https://github.com/cppalliance/corosio) using [Boost.Capy](https://github.com/cppalliance/capy) and [`NVIDIA/stdexec`](https://github.com/NVIDIA/stdexec/tree/307b83c5689ea7c2e5b31561cdc428697705333e). A single bridge header, `corosio_exec`, builds on Capy's opaque `frame_cb` base. Sender pipelines drive Corosio sockets, acceptors, DNS resolution, timers, and timeouts with zero coroutine frames and zero heap allocations across Clang, GCC, and MSVC. One coroutine networking stack gives protocol code separate compilation, natural loops, and lossless partial reads while serving `std::execution` callers with no penalty.

## 1. Introduction

[P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) standardizes `std::execution` for structured concurrency and parallel compute graphs. [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) specifies the _ContextAwaitable_ protocol and coroutine-free `work` layer, and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf) documents its design rationale.

A common worry in WG21 is that building networking on coroutine awaitables leaves `std::execution` users unable to drive sockets from sender pipelines. That worry suggests the standard needs a second networking stack written directly around senders.

The five working socket demos in [`example/execution`](https://github.com/cppalliance/corosio/tree/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution) test that claim over real IOCP, `epoll`, `kqueue`, and `io_uring` sockets:

| Demo | Guide | What It Demonstrates |
|---|---|---|
| [`corosio_example_exec_demo_1`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt#L56) | [Unified queue and echo server](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.md) | `io_context` running senders, callbacks, and coroutines; pure-sender echo server |
| [`corosio_example_exec_demo_2`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt#L57-L60) | [HTTP/1.1 client and lossless I/O](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.md) | Pure-sender HTTP `GET` client vs. [`capy::task`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/task.hpp#L126), timeouts, 4-way `(ec, n)` adapters |
| [`corosio_example_exec_demo_3`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt#L61-L63) | [Fan-out and compute offload](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_3_when_all_and_compute_offload.md) | `when_all` fan-out, sibling socket stop, zero-copy `bulk` compute offload |
| [`corosio_example_exec_demo_4`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt#L64-L66) | [Allocators and telemetry](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_4_allocators_and_telemetry.md) | Stack-PMR `get_frame_allocator` / `get_allocator`, `exec::function` vs. `any_sender`, foreign `sync_wait`, `sizeof` and fast-path timings |
| [`corosio_example_exec_demo_5`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt#L67-L69) | [Dynamic `counting_scope`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_5_counting_scope.md) | Runtime-sized socket scopes with [`stdexec::counting_scope`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__counting_scopes.hpp#L793) and `root_work_base` |

All five demos compile as C++23 via [`example/execution/CMakeLists.txt`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/CMakeLists.txt) and connect to `NVIDIA/stdexec` solely through [`corosio_exec.hpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp).

## 2. What `corosio_exec` Is and How the Zero-Allocation Bridge Works

`Boost.Capy` and `Boost.Corosio` have zero dependency on `<stdexec/execution.hpp>` in their core headers. [`corosio_exec.hpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp) is a standalone bridge header in namespace `corosio_exec` that wraps Corosio's existing _ContextAwaitable_ sockets, DNS resolver, acceptors, timers, and timeouts into `std::execution` senders and schedulers.

Across MSVC, GCC, and Clang, every C++20 coroutine frame starts with two function pointers, `resume` and `destroy`. Capy hides that prefix and compiler calling-convention differences behind the opaque base class [`capy::frame_cb`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L91). `frame_cb` uses 16 bytes on 64-bit platforms, keeps [`~frame_cb()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L117) `protected` and trivial, and binds callbacks at compile time through [`capy::frame_cb_target`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L72) (see [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf) for ABI rules and the omission of `from_handle`). Capy keeps `frame_cb` separate from C++17 `work_node` queues and exposes it to non-coroutine callers through [`capy::root_work_base`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/root_promise_base.hpp#L246):

1. [`corosio_exec::as_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1052) wraps a single-outcome awaitable inside an immovable [`awaitable_op_state`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L669) deriving from `capy::root_work_base`.
2. Inside [`start()`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L864), `bind_chain` records the executor, stop token, and frame allocator in [`await_context`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/await_context.hpp#L52), and calls [`frame_cb::handle`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_cb.hpp#L160) to form a synthetic `std::coroutine_handle<>`.
3. Corosio's `await_suspend(h, &env)` submits the OS reactor operation unchanged. When I/O completes, the reactor resumes that handle, which triggers `on_resume()` (or `on_abandon()` on teardown), calls `await_resume()`, and signals `set_value`, `set_error`, or `set_stopped` with zero coroutine frames.

If `await_suspend` returns a handle immediately, `start()` restores caller thread-local storage (TLS) through [`tls_guard`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L943-L952), matching [`capy::safe_resume`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L58) in Capy's [`awaitable-sender` bridge](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/example/awaitable-sender/awaitable_sender_detail.hpp#L568-L596). Per [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), an awaited coroutine transfers control inbound into `frame_cb::handle()` via symmetric transfer, while outbound `void`-returning callbacks add one stack frame per synchronous hop until reactor suspension breaks the chain.

This single `frame_cb` bridge turns every existing Corosio primitive into a `std::execution` sender with a few one-line wrappers in [`corosio_exec.hpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1263-L1287):

```cpp
inline auto async_connect(corosio::tcp_socket& sock, corosio::endpoint ep)
{
    return as_sender(sock.connect(ep));
}

inline auto async_accept(
    corosio::tcp_acceptor& acc, corosio::tcp_socket& peer)
{
    return as_sender(acc.accept(peer));
}

template<class Rep, class Period>
auto async_delay(std::chrono::duration<Rep, Period> dur)
{
    return as_sender(corosio::delay(dur));
}
```

Socket reads and writes present one subtle channel rule. A [`read_some`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/io/io_read_stream.hpp#L130) call returns [`capy::results`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/results.hpp#L54)`<std::size_t>` because a stream often transfers bytes before hitting [`capy::cond::eof`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/cond.hpp#L44) or `connection_reset`. In `std::execution`, an operation fires either `set_value` or `set_error`, never both, so splitting `(ec, n)` automatically across two channels would silently drop partial bytes.

To prevent silent data loss, `as_sender` rejects compound `(error_code, ...)` awaitables with `static_assert` as analyzed in [P4093R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4093r1.pdf). `corosio_exec` then gives sender callers two zero-allocation alternatives built on the same `frame_cb` bridge:

- [`out_awaitable`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1191), used by [`async_read_some`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1225), [`async_write_some`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1233), [`async_resolve`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1240), [`async_read_some_for`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1252), and [`async_write`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1292), stores the transferred count into caller storage before returning `error_code` through [`awaitable_sender_base`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L994).
- [`as_results_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1176) returns [`results_awaitable_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1128), which wraps `sock.read_some(buf)` directly and delivers `[ec, n]` intact on `set_value`.

Inside [`demo_2_http_client.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.cpp), all four ways to read partial socket streams produce identical `sizeof` footprints across Clang, GCC, and MSVC:

| Pattern | Mechanism | `sizeof` | Partial-Bytes Delivery |
|---|---|---|---|
| `sock.read_some(buf)` | Native awaitable with `co_await` | 56 bytes | Unpacked directly into `[rec, rn]` |
| `async_read_some(..., &n)` | `out_awaitable` side-channel pointer | 64 bytes | Caller reads `*out` inside `upon_error` |
| `as_results_sender` | `results_awaitable_sender` on `set_value` | 56 bytes | Delivers `[ec, n]` together on `set_value` |
| `capy::task<std::error_code>` | Coroutine via [`defer_awaitable`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1104) | 8 bytes | Handles `[ec, n]` internally, returns `ec` |

## 3. Real HTTP Pipelines Show Why Networking Starts With Coroutines

Because `corosio_exec` bridges every socket primitive at zero cost, we can build an entire HTTP/1.1 `GET` client as a pure sender pipeline with zero coroutines and compare it directly against `capy::task`. In [`demo_2_http_client.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.cpp), [`make_http_get_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.cpp#L186) fetches live responses from `http://boost.org/` and tests loopback [`corosio::tcp_server`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/tcp_server.hpp#L101) failures across [`corosio::resolver`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/resolver.hpp#L197), `connection_refused`, [`corosio::timeout`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/timeout.hpp#L66) emitting [`capy::cond::timeout`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/cond.hpp#L69), and [`corosio::delay`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/delay.hpp#L349) stop-token cancellation:

```cpp
auto make_http_get_sender(http_client_state& st)
{
    return /* async_resolve + multi-endpoint async_connect_for omitted */
        corosio_exec::async_write(
            st.sock, capy::const_buffer(st.request.data(), st.request.size()),
            &st.total_written)
        | ex::let_value([&st]() {
            return exec::repeat_until(
                ex::let_value(ex::just(), [&st]() {
                    return corosio_exec::async_read_some_for(
                        st.sock, capy::mutable_buffer(st.buf.data(), st.buf.size()),
                        &st.chunk_read, st.read_timeout);
                })
                | ex::then([&st]() noexcept {
                    st.response.append(st.buf.data(), st.chunk_read);
                    st.chunk_read = 0;
                    return false;
                })
                | ex::upon_error([&st](auto&& e) noexcept {
                    if(st.chunk_read > 0)
                    {
                        st.response.append(st.buf.data(), st.chunk_read);
                        st.chunk_read = 0;
                    }
                    if constexpr (std::is_same_v<
                                      std::decay_t<decltype(e)>, std::error_code>)
                    {
                        if(e == capy::cond::eof)
                            return true;
                        st.read_ec = e;
                    }
                    return true;
                }));
        })
        | ex::let_value([&st]() {
            return corosio_exec::split_ec(
                ex::just() | ex::then([&st]() noexcept -> std::error_code {
                    return st.read_ec;
                }));
        });
}
```

Now read the exact same connect, write, and chunked read loop written as a `capy::task` coroutine in [`demo_2_http_client.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.cpp#L744-L765):

```cpp
capy::task<std::error_code> http_read_task(
    corosio::tcp_socket& sock,
    corosio::endpoint ep,
    std::string_view req,
    std::string& out)
{
    auto [cec] = co_await sock.connect(ep);
    if(cec)
        co_return cec;
    auto [wec, wn] = co_await capy::write(
        sock, capy::const_buffer(req.data(), req.size()));
    if(wec)
        co_return wec;
    char buf[4096];
    for(;;)
    {
        auto [rec, rn] = co_await sock.read_some(
            capy::mutable_buffer(buf, sizeof(buf)));
        out.append(buf, rn);
        if(rec)
            co_return rec == capy::cond::eof ? std::error_code{} : rec;
    }
}
```

Both versions run on the same reactor, yet building networking on senders forces three penalties that coroutines avoid:

1. **Header-only expression templates or heap erasure:** `make_http_get_sender` returns an unnameable `auto` type, forcing HTTP, TLS, and database protocols into header-only templates unless type-erased. `http_read_task` returns a concrete 8-byte `capy::task<std::error_code>` declared in a header and compiled in a `.cpp` file.
2. **Non-standard loop combinators and external state bags:** C++26 `std::execution` has no loop algorithm, so pure-sender socket code relies on [`exec::repeat_until`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/repeat_until.hpp#L336) and manual state structs such as [`http_client_state`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_2_http_client.cpp#L148). Coroutines use standard `for(;;)` loops and frame-local variables.
3. **Channel plumbing for partial transfers:** Pure-sender reads require `&st.chunk_read` side channels and `upon_error` recovery blocks, whereas `auto [rec, rn]` in a coroutine handles partial bytes naturally before testing `rec`.

## 4. Separate Compilation and Performance Across Three Compilers

Type-erasing a sender across a `.cpp` boundary with [`exec::any_sender`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/any_sender_of.hpp#L668) triggers two heap allocations once the sender and operation state outgrow their small buffers. [P4223R2](https://isocpp.org/files/papers/P4223R2.html) improves on `any_sender` with [`exec::function`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/function.hpp#L329), which defers frame allocation until `connect()` and queries [`exec::get_frame_allocator`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/function.hpp#L57-L90) ahead of `stdexec::get_allocator`. C++26 ships only `stdexec::get_allocator`, while [P4453R1](https://isocpp.org/files/papers/P4453R1.html) added `get_scheduler_allocator` for `task`. In Capy, `std::coroutine_handle<>` already type-erases the continuation, so [`capy::executor_ref`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/executor_ref.hpp#L118) type-erases any executor in two pointers and keeps `capy::task` separately compiled with zero steady-state allocations.

[`demo_4_allocators_and_telemetry.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_4_allocators_and_telemetry.cpp) shows bidirectional stack-arena propagation between `std::execution` senders and socket coroutines with zero heap calls. Inside `start()`, `defer_awaitable` checks [`exec::get_frame_allocator`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/function.hpp#L80) ahead of [`stdexec::get_allocator`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__queries.hpp#L109) and installs it into [`get_current_frame_allocator`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/frame_allocator.hpp#L113) under a scope guard. It then constructs [`outer_socket_read`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_4_allocators_and_telemetry.cpp#L300) `->` [`inner_socket_read`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_4_allocators_and_telemetry.cpp#L293) inside an 8 KB stack buffer without `allocator_arg_t` ([P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf)) or `task<T, Environment>` ([P4089R2](https://isocpp.org/files/papers/P4089R2.pdf)). On resumption, [`chain_state::resume()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L371-L393) restores TLS across exceptions, and Capy marks thread-local accessors non-inlinable to prevent cross-suspension TLS caching (see [P4506R0](https://isocpp.org/files/papers/P4506R0.pdf)):

```cpp
std::array<std::byte, 8192> stack_arena{};
std::pmr::monotonic_buffer_resource mono(
    stack_arena.data(), stack_arena.size(), std::pmr::null_memory_resource());
corosio_exec::tracking_memory_resource tracker(&mono);
std::pmr::polymorphic_allocator<std::byte> alloc(&tracker);

auto out = corosio_exec::run_sender(
    ioc,
    ex::write_env(
        corosio_exec::defer_awaitable([&]() {
            return outer_socket_read(srv_sock, rx_buf, 15, rx_n);
        }),
        ex::prop{ex::get_allocator, alloc}));
```

In the reverse direction, `await_sender`'s `bridge_env` forwards `frame_allocator` through `exec::get_frame_allocator`. An `exec::function` awaited inside `capy::task` also allocates from the caller's stack PMR arena with zero `::operator new` calls. Both normal completion and abrupt `~io_context()` teardown record zero global allocations and zero leaked blocks in [`tracking_memory_resource`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L154). When [`stdexec::sync_wait`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__sync_wait.hpp#L503) runs on a foreign `run_loop`, `awaitable_op_state` adapts it through [`scheduler_executor`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L524) using direct `connect` and `start`.

Using [`scoped_new_audit`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_4_allocators_and_telemetry.cpp#L109), we measured sizes, global `new` counts, and latency across 6,400 pre-filled loopback reads on Windows Release builds (Clang 22.1, WinLibs GCC 16.2, and MSVC 14.51). The `exec::function` runs query `exec::get_frame_allocator` backed by `capy::get_recycling_memory_resource()`:

| Measurement | Clang | GCC | MSVC |
|---|---|---|---|
| `io_scheduler::schedule()` op size and `new` calls | 64B, 0 | 64B, 0 | 64B, 0 |
| `async_read_some` op size and `new` calls | 376B, 0 | 376B, 0 | 376B, 0 |
| Inline `connect` + write + `repeat_until` pipe | 904B, 0 | 1016B, 0 | 904B, 0 |
| Type-erased `exec::any_sender` `read_some` | 192B, 2 | 200B, 2 | 192B, 2 |
| `exec::function` `read_some` (default `std::allocator`, `ctor`/`connect`) | 208B, 0 / 1 | 216B, 0 / 1 | 208B, 0 / 1 |
| `exec::function` `read_some` (`exec::get_frame_allocator` PMR) | 232B, 0 (`1` PMR) | 240B, 0 (`1` PMR) | 232B, 0 (`1` PMR) |
| Foreign `sync_wait` [`holder`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L562) `new` calls | 1 | 2 | 2 |
| Warmed `capy::task<capy::results<std::size_t>>` | 8B, 0 | 8B, 0 | 8B, 0 |
| Fast-path `capy::task` time and allocs | 1911.8 ns/op, 0 | 2029.8 ns/op, 0 | 1970.6 ns/op, 0 |
| Fast-path pure `stdexec` time and allocs | 1910.8 ns/op, 0 | 2100.7 ns/op, 0 | 2146.2 ns/op, 0 |
| Fast-path `exec::function` (batch) time and allocs | 1934.0 ns/op, 0 | 2097.8 ns/op, 0 | 1954.1 ns/op, 0 |
| Fast-path `exec::function` (per-op) time and allocs | 1973.2 ns/op, 0 | 2214.5 ns/op, 0 | 2075.2 ns/op, 0 |

The `frame_cb` bridge in `async_read_some`, the inline sender pipeline, and `capy::run_async` (via `frame_cb`-based [`run_async_op`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L185)) all make zero global allocations. `exec::any_sender` allocates twice across `.cpp` boundaries. Wiring `exec::function` to `exec::get_frame_allocator` and `capy::get_recycling_memory_resource()` cuts its global allocations to zero.

Even with zero global allocations, per-operation erased `exec::function` stays slower than `capy::task` across all three toolchains (`1973.2` vs. `1911.8` ns/op Clang, `2214.5` vs. `2029.8` ns/op GCC, `2075.2` vs. `1970.6` ns/op MSVC). Per-batch `exec::function` also keeps `exec::repeat_until` and `&nread` side-channel plumbing inside its erased body. These timings match [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1, where `std::execution::function` executes over three times the instructions of synchronous code (2,484 vs. 732 instructions on GCC 13.3 cache misses; 2,010 vs. 589 on Clang 18.1) due to repeated moves, indirect branches, and operation-state lifetimes. By contrast, `capy::task` provides an 8-byte separately compiled boundary with natural `for` loops today.

## 5. One Reactor Queue and Parallel Compute Offload

`std::execution` excels at static fan-out and parallel CPU or GPU compute offload, and [`corosio::io_context`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/io_context.hpp#L249) hosts both models on one queue.

In [`demo_1_work_queue_and_echo_server.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp), [`corosio_exec::io_scheduler`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L251) implements C++26 member `get_completion_signatures`, `connect`, `start`, and `query` per [P3164R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3164r4.html). Its single reactor queue runs `stdexec::schedule()`, intrusive callbacks, `capy::task` writes via [`capy::write`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/io/write.hpp#L96), and pure-sender reads in FIFO order, then scales into the 4-slot concurrent [`sender_echo_server`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L850) over [`pop_slot_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L563).

| Queued Work | Queue Node | Abrupt `~io_context()` Behavior |
|---|---|---|
| [`io_scheduler::schedule_op`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L256) | Standalone [`capy::work_node`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work.hpp#L50) | Delivers `set_stopped()` to receiver |
| [`intrusive_work_item`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L52) | Standalone `capy::work_node` | Destroys callback without running |
| `capy::task` (`coro_chain`) | [`chain_state`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L217) `: work_node` | [`abandon()`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L432) and [`run_async_op::do_destroy`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/run_async.hpp#L263) unwind from root |

`schedule_op` derives directly from standalone `capy::work_node` (three pointers `{resume, destroy, next}` decoupled from `frame_cb` and `<coroutine>` per [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf)). During abrupt `~io_context()` teardown, a parked [`deep_socket_a`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L175) `->` [`deep_socket_b`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L165) `->` [`deep_socket_c`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_1_work_queue_and_echo_server.cpp#L150) chain owning a [`corosio::tcp_socket`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/include/boost/corosio/tcp_socket.hpp#L70) unwinds innermost-first before socket services stop.

[`demo_3_when_all_and_compute_offload.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_3_when_all_and_compute_offload.cpp) shows bidirectional fan-out and parallel offload over live sockets:

- **Scatter-gather fan-out:** Four [`make_ping_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_3_when_all_and_compute_offload.cpp#L192) requests in a stack `std::array` execute through [`stdexec::when_all`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__when_all.hpp#L352) with zero `std::shared_ptr`, and a 40 ms branch timeout cancels its parked sibling socket cleanly.
- **Zero-copy pure-sender offload:** A pure-sender server slices a 4 KB payload into `std::span<char const>` views and holds [`capy::work_guard`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/work_guard.hpp#L64) across [`stdexec::continues_on`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__continues_on.hpp#L518) onto [`exec::static_thread_pool`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/exec/static_thread_pool.hpp#L1823). It computes parallel FNV-1a digests via [`stdexec::bulk`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__bulk.hpp#L548), returns to `io_scheduler`, and keeps `std::error_code` I/O errors distinct from `std::exception_ptr` compute faults.
- **Coroutine servers calling parallel compute:** Inside [`offload_worker`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_3_when_all_and_compute_offload.cpp#L582), a `capy::task` worker awaits parallel `stdexec::bulk` work directly through [`await_sender`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L1914), per [P4092R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4092r1.pdf), with automatic `work_guard` tracking, standard `try`/`catch`, and automatic resumption onto `io_context`:

```cpp
auto computed = co_await corosio_exec::await_sender(
    ex::starts_on(pool_.get_scheduler(), ex::just())
    | ex::bulk(ex::par, num_blocks, [&](int idx) noexcept {
        auto i = static_cast<std::size_t>(idx);
        pool_tids[i] = std::this_thread::get_id();
        hashes[i] = compute_fnv1a(
            payload.data() + i * block_size, block_size);
    })
    | ex::then([&]() noexcept { return hashes; }));
```

## 6. Dynamic Concurrency With `counting_scope`

[`demo_5_counting_scope.cpp`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_5_counting_scope.cpp) compares runtime-sized socket lifetimes across both models:

- **Pure-sender dynamic scope:** [`test_stdexec_counting_scope`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_5_counting_scope.cpp#L118) spawns sender client sessions into `stdexec::counting_scope` via [`stdexec::spawn`](https://github.com/NVIDIA/stdexec/blob/307b83c5689ea7c2e5b31561cdc428697705333e/include/stdexec/__detail/__spawn.hpp#L301), following [P3149R11](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3149r11.html), and cancels parked socket reads with `scope.request_stop()`.
- **Coroutine dynamic scope:** [`corosio_exec::counting_scope`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L2046) derives each [`branch`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L2057) from `capy::root_work_base` and parks its [`joiner_`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/corosio_exec.hpp#L2054) in [`capy::coro_chain`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/coro_chain.hpp#L92). Each branch allocates from the active [`frame_allocator`](https://github.com/cppalliance/capy/blob/f32b0d1b5642bf663a7a382fed45a93feb31d70c/include/boost/capy/ex/await_context.hpp#L64) with zero trampoline frames:

```cpp
corosio_exec::counting_scope scope;
scope.spawn(ctx.get_executor(), scope_deep_a(ctx, ep_dest, log_out, conn_out));
scope.spawn(ctx.get_executor(), scope_deep_a(ctx, ep_dest, log_out, conn_out));
co_await scope.join();
```

[`test_root_work_counting_scope`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_5_counting_scope.cpp#L385) runs mixed `capy::task` socket branches and `stdexec::bulk` offloads together and cancels parked sibling sockets when a branch throws `std::runtime_error`. During abrupt `~io_context()` teardown, it unwinds two [`scope_deep_a`](https://github.com/cppalliance/corosio/blob/d9c558cec81f5baf7ee37b415b737b96a0675ad0/example/execution/demo_5_counting_scope.cpp#L375) socket stacks and the caller on `scope.join()` with zero `std::terminate`.

## 7. Why One Coroutine I/O Foundation Serves Both Worlds

Building networking libraries around _ContextAwaitable_ coroutines does not shut out `std::execution`, and it avoids duplicating the networking stack:

| Role in Application | Primary Mechanism | Bridge Benefit |
|---|---|---|
| Socket protocols and `.cpp` libraries | `capy::task` + _ContextAwaitable_ | 8B handle, `executor_ref` erasure, `for`/`try`/`catch`, zero warmed allocs |
| Sender pipelines driving sockets | `corosio_exec` via `frame_cb` | Zero heap allocs and zero coroutine frames via `frame_cb_target`, `as_sender`, and `out_awaitable` |
| Fan-out and parallel CPU or GPU work | `stdexec::when_all` + `bulk` | Composes inside `capy::task` via `await_sender` on one `work_node` reactor |
| Dynamic mixed socket and compute work | `corosio_exec::counting_scope` | `root_work_base` (`frame_cb`) and `coro_chain` with clean mid-flight teardown |

Sender users consume Corosio's sockets, resolver, acceptors, and timers today with zero extra allocations. Coroutine users keep separate compilation, lossless `[ec, n]` control flow, and fast-path parity across Clang, GCC, and MSVC.

## 8. Conclusion

Five runnable socket demos across Clang, GCC, and MSVC show that coroutine-native _ContextAwaitable_ I/O gives networking libraries separate compilation, clean control flow, lossless `(ec, n)` reads, and zero-allocation fast paths without disadvantaging `std::execution`. Using `corosio_exec`'s opaque `frame_cb` bridge alongside standalone `work_node` scheduling, sender pipelines consume Corosio sockets with zero heap allocations and zero coroutine frames. At the same time, coroutines invoke parallel `std::execution` compute graphs on the same `corosio::io_context` reactor.

The author does not propose standardizing networking. Instead, the minimal surface documented in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), published in the same mailing, together with the `frame_cb` design explored in [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), shows how ecosystems can provide bridges and I/O runtimes without rebuilding networking around senders.

## Disclosure

The author provides information and serves at the pleasure of the committee.

The author is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio).

The author does not propose standardizing networking, believes coroutine-native I/O is a practical foundation for networking in C++, and has a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that the socket demos and timings measure Windows Release builds (`Clang 22.1`, `GCC 16.2`, and `MSVC 14.51`) against `NVIDIA/stdexec` and `Boost.Corosio` rather than a shipping C++26 `<execution>` standard library.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), and [P4435R0](https://isocpp.org/files/papers/P4435R0.pdf).

The author used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

