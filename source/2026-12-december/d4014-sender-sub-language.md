---
title: "The Sender Sub-Language For Beginners"
document: P4014R3
date: 2026-12-07
intent: info
audience: LEWG
reply-to:
  - "Vinnie Falco <vinnie.falco@gmail.com>"
  - "Mungo Gill <mungo.gill@me.com>"
---

## Abstract

This paper explains, demonstrates, and maps every sender algorithm in C++26 - all thirty-one - to its plain C++ equivalent, for beginners, grounded in its theoretical foundations and followed by the `task` coroutine, 2026 interface refinements, four-layer compositions, real-world examples, and coroutine networking bridges.

The authors dedicate all original content in this paper to the public domain under [CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/). It may be freely reused as the basis of tutorials, documentation, and other teaching materials.

## Revision History

### R3: December 2026

- Moved Disclosure to the end, replaced footnote references with inline links, and removed the References section.
- Updated the C++26 algorithm inventory to all thirty-one standard algorithms (replacing non-standard `split` with `spawn` and `sync_wait_with_variant`), corrected `schedule_from`, `write_env`, `bulk_chunked`, `associate`, and `spawn_future` signatures and semantics against the C++26 working draft, added `error_types` environments to typed-error `task` examples, completed missing plain-C++ equivalents, and standardized `std::` qualification.
- Updated Section 11 (`task`) for 2026 C++26 and C++29 developments: [P4453R1](https://isocpp.org/files/papers/P4453R1.html) (`get_scheduler_allocator`), [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html) (`task_scheduler` parallel `bulk`), [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) and [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) (`co_return with_error` and `with_stopped`), Croydon/Brno LWG fixes, symmetric transfer limits, and multi-layer allocator trade-offs.
- Updated Sections 9, 10, 12, and 13 for [P4470R1](https://isocpp.org/files/papers/P4470R1.html) (`<execution_policy>`), [P3296R6](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3296r6.html) (`let_async_scope`), [P3955R3](https://isocpp.org/files/papers/P3955R3.pdf), [P4329R1](https://isocpp.org/files/papers/P4329R1.pdf) (`variant_sender`), [P4320R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4320r1.pdf) (`sequence`), [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html), [P4154R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4154r0.html) (`sender_tag`), and added Section 13.3 covering [P4223R2](https://isocpp.org/files/papers/P4223R2.html), [D4481R0](https://isocpp.org/files/papers/D4481R0.html), [D4482R0](https://isocpp.org/files/papers/D4482R0.html), and the coroutine bridge in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf).
- Mechanical prose cleanup preserving the tutorial's structure and tone.

### R2: May 2026 (pre-Brno mailing)

- Formatting corrections.

### R1: April 2026 (post-Croydon mailing)

- Complete rewrite as a progressive tutorial.
- Covers all thirty sender algorithms in the C++26 working draft.
- Adds coverage of `task` and sender-coroutine composition.
- Adds real-world examples (backtracker, retry) from stdexec and sender-examples.
- Updated for Croydon: `affine_on` renamed to `affine` ([P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf)) and made unary
  ([P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html)), `task_scheduler` uses `get_start_scheduler`, allocator description
  updated for [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) two-tier model.

### R0: March 2026 (pre-Croydon mailing)

- Initial version.

## 1. Theoretical Foundations

This section is optional. Readers who prefer to learn by example may skip to Section 2 and return here when the theoretical connections become interesting.

The Sender Sub-Language is not merely a fluent API. It is continuation-passing style expressed as composable value types, drawing on techniques refined across four decades of programming language research. Understanding where the pieces come from makes the tutorial that follows easier to absorb.

### 1.1 Continuations and CPS

The [Lambda Papers](https://en.wikisource.org/wiki/Lambda_Papers) (Steele and Sussman, 1975-1980) formalized continuation-passing style: Every function receives an explicit continuation representing "what happens next." Instead of returning a value to its caller, a function passes its result forward into the continuation. The sender protocol works the same way. `connect(sndr, rcvr)` reifies the continuation - it binds a sender to its receiver, producing an operation state that holds the entire work graph as a concrete type. `start(op)` evaluates it.

Gordon Plotkin's 1975 paper on [call-by-value lambda calculus](<https://doi.org/10.1016/0304-3975(75)90017-1>) established that CPS makes evaluation order explicit in the term structure. This is why optimizing compilers - [SML/NJ](https://www.smlnj.org/), [Chicken Scheme](https://www.call-cc.org/) - use CPS as their intermediate representation, why [GHC](https://www.haskell.org/ghc/) uses a closely related continuation-based model in its STG machine, and why the Sender Sub-Language can build non-allocating pipelines and compile-time work graphs.

### 1.2 Monads

Eugenio Moggi's 1991 paper ["Notions of Computation and Monads"](<https://doi.org/10.1016/0890-5401(91)90052-4>) showed that monads structure computation with effects (see also [Milewski](https://github.com/hmemcpy/milewski-ctfp-pdf) for an accessible treatment). Two operations are sufficient: `return` (lift a value into the computational context) and `bind` (sequence one computation into the next). In the Sender Sub-Language, `just(x)` is monadic return and `let_value(f)` is monadic bind. `then(f)` is the functor lift - `fmap` - a specialization where the function returns a plain value rather than a new sender.

### 1.3 Delimited Continuations and Algebraic Effects

Olivier Danvy and Andrzej Filinski's 1990 paper ["Abstracting Control"](https://doi.org/10.1145/91556.91622) introduced delimited continuations and the shift/reset operators, enabling multiple effect channels within a single computation. The sender three-channel model - `set_value`, `set_error`, `set_stopped` - applies the algebraic-effects pattern with a fixed channel set. Each channel serves a distinct semantic role, and the composition algebra dispatches on which channel a result arrives on.

Timothy Griffin's 1990 paper ["A Formulae-as-Types Notion of Control"](https://doi.org/10.1145/96709.96714) connected control operators to type systems. The sender completion signatures - the type-level declaration of which channels a sender may complete on and with what argument types - are this connection made concrete in C++.

### 1.4 The Mapping

| Sender concept                            | Theoretical origin                          |
| ----------------------------------------- | ------------------------------------------- |
| `just(x)`                                 | Monadic return / `pure`                     |
| `let_value(f)`                            | Monadic bind (`>>=`)                        |
| `then(f)`                                 | Functor `fmap`                              |
| `set_value` / `set_error` / `set_stopped` | Algebraic effect channels                   |
| `connect(sndr, rcvr)`                     | CPS reification                             |
| `start(op)`                               | CPS evaluation                              |
| `sync_wait` / `sync_wait_with_variant`    | CPS elimination / effect runner             |
| Completion signatures                     | Type-level signature sets                   |
| Scheduler algorithms                      | Indexed monad / delimited continuations     |
| `read_env` / `write_env`                  | Reader monad (`ask` / `local`)              |
| `when_all`                                | Parallel composition (CCS)                  |
| `split` (`stdexec` extension)             | Contraction (linear logic)                  |
| Async scopes                              | Region-based lifetimes                      |
| `bulk` family                             | Data-parallel map                           |

The names are not arbitrary. The [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) authors chose them with care, and the choices reflect genuine scholarship. `just` echoes [Haskell](https://www.haskell.org/onlinereport/haskell2010/)'s `Just`. `let_value` mirrors monadic bind. The three completion channels form a closed effect algebra. The framework is grounded in real theory, and the theory is worth knowing before the tutorial begins.

## 2. Value Lifting

The simplest sender algorithms place a value into the pipeline and pass it forward. Nothing is computed, nothing is fetched. The value is already known, and these algorithms welcome it into the sender world.

**Theory:** In [Moggi's framework](<https://doi.org/10.1016/0890-5401(91)90052-4>), `just` is the unit of the monad - the natural transformation eta : Id -> T that lifts a plain value into a computational context without performing any effect. The sender completion type is a three-way coproduct - Value + Error + Stopped - and each `just` variant is a coproduct injection into one of its summands. `just` is the monadic unit injecting into the value summand, `just_error` injects into the error summand, and `just_stopped` into the stopped summand. The construction is the same; only the target channel differs.

Unless qualified otherwise, code examples assume `using namespace std::execution;` along with `using std::this_thread::sync_wait;` and `using std::this_thread::sync_wait_with_variant;` (note that in C++26 both `sync_wait` functions reside in `std::this_thread` rather than `std::execution`). Standard library types outside `std::execution`, such as `std::string` and `std::error_code`, remain qualified with `std::`, while domain objects and I/O helpers such as `pool`, `socket`, and `async_read` are illustrative non-standard primitives. In Sections 2 through 4, each equivalent program shows the plain C++ value or exception outcome once driven by `sync_wait`, while asynchronous scheduling and callback equivalents begin in Section 5.

### 2.1 `just`

`just(vs...)` creates a sender that completes immediately with the given values on the value channel, where `vs...` are the values to pass forward.

```cpp
auto sndr = just(42);
```

Put values into the pipeline. Nothing happens to them - they are simply there for the next step. The reader will appreciate the elegance: one value, placed into the sender context, ready to go.

**Theory:** This is monadic return - the `pure` operation that lifts a value into the sender context. The sender completes synchronously and inline, without heap allocation or scheduling. It is the entry point into every pipeline.

The equivalent program:

```cpp
int v = 42;
```

### 2.2 `just_error`

`just_error(e)` creates a sender that completes immediately with the error `e` on the error channel.

```cpp
auto sndr = just_error(
    std::make_error_code(
        std::errc::invalid_argument));
```

Signal that something went wrong. The error travels down the pipeline until something handles it. Equally natural - when an error needs to enter the pipeline, `just_error` provides it cleanly and without ceremony.

`just_error` lifts an error into the sender context the way `just` lifts a value. The error is delivered to the first error handler downstream - an `upon_error` or `let_error` in the pipeline.

The equivalent program:

```cpp
throw std::system_error(
    std::make_error_code(
        std::errc::invalid_argument));
```

### 2.3 `just_stopped`

`just_stopped()` creates a sender that completes immediately on the stopped channel. It takes no arguments. No value is produced and no error is reported. The operation was canceled.

```cpp
auto sndr = just_stopped();
```

Signal that the operation was canceled. This is how the programmer says "never mind" in a sender pipeline. The third channel completes the picture - a dedicated path for a dedicated intent.

The stopped channel is the third path in the sender completion algebra - distinct from both success and failure. It represents cancellation as a first-class concept. The reader will find this a natural extension of the two-channel error model. Regular C++ represents outcomes via return values or exceptions; the three-channel model adds cancellation as a separate completion path.

The equivalent program (using an empty `std::optional` to signal cancellation without a value or exception):

```cpp
std::optional<int> try_compute() {
    return std::nullopt;
}
```

### 2.4 `sync_wait`

`std::this_thread::sync_wait(sndr)` blocks the current thread until the sender completes, then returns the result as a `std::optional<std::tuple<...>>`. The argument `sndr` is the sender to execute. Strictly, `sync_wait` is a consumer, not a lifter - it appears here because every example from this point forward needs it.

```cpp
auto [result] =
    sync_wait(just(42)).value();
// result == 42
```

The reader has built a sender. Now they want the result. `sync_wait` is that moment - the point where the sender world opens and delivers its contents to regular C++ code. Alongside `sync_wait_with_variant` and `spawn`, it is one of the standard sender consumers in C++26, and nothing in a lazy pipeline executes until a consumer drives it to completion.

`sync_wait` is a bridge between the Sender Sub-Language and regular C++. Everything upstream is lazy - a description of work, not the execution of it. `sync_wait` makes it real.

**Theory:** In [Moggi's framework](<https://doi.org/10.1016/0890-5401(91)90052-4>), `sync_wait` is the effect runner - the elimination form that collapses the monadic layer back to a plain value. The [Lambda Papers](https://en.wikisource.org/wiki/Lambda_Papers) showed that CPS transforms every computation into a suspended form awaiting its continuation; `sync_wait` provides the final continuation and forces evaluation. The analogous boundaries in Haskell are `runST` and `unsafePerformIO` - the single point where the computational context yields a result to the world outside. Synchronous callers cross that boundary through `sync_wait` or `sync_wait_with_variant`.

The equivalent program:

```cpp
int result = 42;
```

### 2.5 `sync_wait_with_variant`

`std::this_thread::sync_wait_with_variant(sndr)` blocks the current thread until `sndr` completes, accepting senders with multiple value completion signatures and returning `std::optional<std::variant<std::tuple<...>, ...>>`.

```cpp
auto result = sync_wait_with_variant(
    query_database(stmt));
// result is std::optional<
//     std::variant<std::tuple<row>,
//                  std::tuple<int>>>
```

Where `sync_wait` rejects any sender that can complete with more than one `set_value` signature, `sync_wait_with_variant` wraps each possible value completion tuple in a `std::variant`. It is equivalent to `sync_wait(into_variant(sndr))` with the outer single-element tuple unwrapped.

The equivalent program:

```cpp
std::optional<
    std::variant<std::tuple<row>,
                 std::tuple<int>>>
    result = query_database_sync(stmt);
```

## 3. Transformation

Take what came before, apply a function, and pass the result forward. The transformation algorithms are the most natural thing a pipeline can do - they turn one value into another.

**Theory:** `then` is the [functorial action on morphisms](<https://doi.org/10.1016/0890-5401(91)90052-4>) - Moggi's `fmap`, the lifting T(f) : T(A) -> T(B) for a function f : A -> B on the value summand of the coproduct completion. `upon_error` and `upon_stopped` are recovery handlers (coproduct eliminations) that fold the error and stopped summands into the value summand while the remaining components pass through unchanged. Three algorithms, one coproduct algebra - mapping or folding one summand into the value channel.

### 3.1 `then`

`then(f)` applies `f` to the values produced by the predecessor sender, where `f` is a callable that receives those values and returns a new value. The return value of `f` becomes the new value completion.

```cpp
auto sndr = just(3, 4)
          | then([](int a, int b) {
                return a * a + b * b;
            });
// completes with set_value(25)
```

The most natural operation in the Sub-Language: Take what came before, apply a function, and pass the result forward. The reader will find this immediately familiar - it is function application, expressed as a pipeline stage.

**Theory:** `then` is functor `fmap`. It transforms values without changing the structure of the pipeline - the sender still completes on the value channel, with a different value. Errors and stopped signals pass through untouched. If `f` throws, the exception is caught and delivered as `set_error(std::current_exception())`.

The equivalent program:

```cpp
int result = 3 * 3 + 4 * 4;
```

### 3.2 `upon_error`

`upon_error(f)` applies `f` to the error produced by the predecessor sender, where `f` is a callable that receives the error value and returns a recovery value. The return value of `f` becomes a value completion.

```cpp
auto sndr = just_error(
        std::make_error_code(
            std::errc::connection_reset))
      | upon_error([](std::error_code ec) {
            return -1;
        });
// completes with set_value(-1)
```

When something goes wrong, `upon_error` provides the recovery. The function receives the error and returns a fallback value. The error is handled; the pipeline continues as if nothing happened.

`upon_error` is the error-channel counterpart of `then`. Where `then` transforms values, `upon_error` transforms errors into values - the result crosses channels, converting an error completion into a value completion. Values and stopped signals pass through untouched.

The equivalent program:

```cpp
int result;
try {
    throw std::system_error(
        std::make_error_code(
            std::errc::connection_reset));
} catch (std::system_error const&) {
    result = -1;
}
```

### 3.3 `upon_stopped`

`upon_stopped(f)` applies `f` when the predecessor sender is canceled, where `f` takes no arguments and returns a recovery value. The return value of `f` becomes a value completion.

```cpp
auto sndr = just_stopped()
          | upon_stopped([] {
                return 0;
            });
// completes with set_value(0)
```

The cancellation counterpart. If the operation was stopped, provide a fallback value instead. The stopped signal is absorbed; the pipeline moves on.

`upon_stopped` converts a cancellation into a value. It is used when a pipeline needs a fallback result in the event of cancellation rather than propagating the stopped signal. Regular C++ models cancellation only through user-defined error codes, empty optionals, or booleans.

The equivalent program (matching `try_compute()` from Section 2.3):

```cpp
std::optional<int> maybe = try_compute();
int result = maybe.value_or(0);
```

## 4. Monadic Composition

Sometimes the next step in a computation is itself a whole new computation. The `let_*` family handles that moment - when the function returns not just a value, but an entire pipeline.

**Theory:** A Kleisli arrow, as formalized by [Moggi](<https://doi.org/10.1016/0890-5401(91)90052-4>) and [Wadler](https://doi.org/10.1145/143165.143169), is a morphism A -> T(B) - a function from a plain value to a computation. Monadic bind takes a Kleisli arrow and extends it to T(A) -> T(B), composing the outer computation with the inner one through the monad's multiplication mu : T(T(A)) -> T(A). `let_value(f)` is this extension. The Kleisli category of the sender monad is the category whose morphisms are sender-returning functions and whose composition is `let_value` chaining - the pipeline the programmer writes. `let_error` and `let_stopped` are the same Kleisli extension applied to the error and stopped injections of the coproduct. Three algorithms, one categorical construction.

### 4.1 `let_value`

`let_value(f)` applies `f` to the values produced by the predecessor, where `f` is a callable that receives those values and returns a new sender. That sender's completion becomes the completion of the composed pipeline.

```cpp
auto sndr = just(std::string("hello"))
          | let_value([](std::string s) {
                return just(s + " world")
                     | then([](std::string r) {
                           return r.size();
                       });
            });
// completes with set_value(11)
```

Here the Sub-Language reveals its expressive depth. Where `then` applies a function that returns a value, `let_value` applies a function that returns an entirely new sender - a new pipeline within the pipeline. The reader will find this a natural extension of the composition model.

**Theory:** `let_value` is monadic bind. The function receives the predecessor's values and returns a sender which may itself be a multi-stage pipeline. The result is a sender whose completion type is determined by the inner sender, not by the function's return type directly. This is what makes `let_value` more powerful than `then`: The next stage of computation is itself a sender. The pattern is straightforward once the distinction between returning a value and returning a sender is clear.

The equivalent program:

```cpp
std::string s = "hello";
s += " world";
std::size_t result = s.size();
```

### 4.2 `let_error`

`let_error(f)` applies `f` to the error produced by the predecessor, where `f` is a callable that receives the error and returns a new sender. The error is recovered by routing into a new computation.

```cpp
auto sndr = just_error(
        std::make_error_code(
            std::errc::timed_out))
      | let_error([](std::error_code ec) {
            return just(ec.message());
        });
// completes with set_value("timed out")
```

The same principle, applied to errors. The recovery is itself an asynchronous operation - a pipeline that does real work to recover from the failure.

`let_error` is the error-channel counterpart of `let_value`. Where `upon_error` transforms an error into a value, `let_error` transforms an error into a sender - enabling recovery paths that are themselves multi-stage pipelines.

The equivalent program:

```cpp
std::string result;
try {
    throw std::system_error(
        std::make_error_code(
            std::errc::timed_out));
} catch (std::system_error const& e) {
    result = e.code().message();
}
```

### 4.3 `let_stopped`

`let_stopped(f)` applies `f` when the predecessor is canceled, where `f` takes no arguments and returns a new sender that replaces the cancellation.

```cpp
auto sndr = just_stopped()
          | let_stopped([] {
                return just(
                    std::string("recovered"));
            });
// completes with set_value("recovered")
```

And for cancellation. The replacement for a stopped operation is itself a sender - a new computation that takes over where the canceled one left off.

`let_stopped` converts a cancellation into a new computation. The function receives no arguments - the stopped channel supplies no payload - and returns a sender whose completion replaces the stopped signal. The reader will recognize the pattern: Each `let_*` variant handles one channel and routes its result into a new sender. Regular C++ expresses cancellation in application logic rather than on a third return channel.

The equivalent program (matching `try_compute()` from Section 2.3 and running a fallback operation on cancellation):

```cpp
std::optional<std::string> maybe =
    try_compute_str();
std::string result = maybe
    ? *maybe
    : recover_str();
```

## 5. Execution Contexts

Work has to run somewhere. These algorithms decide where - which thread, which I/O loop, which GPU stream owns the next step of the computation. In the examples below, `pool`, `io_ctx`, and I/O helpers such as `async_read` and `async_write` are illustrative non-standard primitives because C++26 ships no standard networking library and provides only `parallel_scheduler`.

**Theory:** [Plotkin](<https://doi.org/10.1016/0304-3975(75)90017-1>) showed that CPS makes evaluation order explicit in the term structure; the scheduler algorithms make the evaluation *context* - the execution resource - explicit as well. In the indexed-monad pattern, a grade or index tracks a resource annotation through a computation; here the index is the scheduler. `schedule` introduces the index. `continues_on` changes it. `on` brackets a sub-computation with a context switch and its inverse - a `reset`/`shift` pair in [Danvy and Filinski's](https://doi.org/10.1145/91556.91622) framework that delimits the region where the alternate context applies. All six algorithms in this section are morphisms in the indexed category of execution contexts, composing context transitions the way CPS composes evaluation steps.

### 5.1 `schedule`

`schedule(sch)` produces a sender that, when started, completes on the execution context of `sch`, the specified scheduler.

```cpp
auto sndr = schedule(pool.get_scheduler())
          | then([] {
                return handle_request();
            });
```

The reader enters an execution context. `schedule` is the entry point - it produces a sender that, when started, transitions to the scheduler's context. Everything piped after it runs there.

`schedule` creates a sender from a scheduler. The sender completes with an empty value tuple - it serves purely as a transition point. Work piped after `schedule` runs on the scheduler's context.

The equivalent program:

```cpp
pool.post([&] {
    handle_request();
});
```

### 5.2 `starts_on`

`starts_on(sch, sndr)` arranges for `sndr` to begin execution on the scheduler `sch`.

```cpp
auto sndr = starts_on(
    pool.get_scheduler(),
    just(request) | then([](auto req) {
        return handle(req);
    }));
```

The reader has a sender and wants it to run somewhere specific. `starts_on` arranges the introduction - the sender begins its work on the chosen scheduler.

The equivalent program:

```cpp
pool.post([request] {
    auto result = handle(request);
});
```

### 5.3 `continues_on`

`continues_on(sch)` transitions execution to the scheduler `sch` after the predecessor completes.

```cpp
auto sndr =
    starts_on(io_ctx.get_scheduler(),
              async_read(socket, buf))
  | continues_on(pool.get_scheduler())
  | then([](auto data) {
        return parse(data);
    });
```

A graceful transition. When the previous step finishes on one context, `continues_on` moves execution to another. The data passes over; the thread changes. This is how a pipeline moves work between contexts - read on the I/O thread, parse on the thread pool.

The equivalent program:

```cpp
async_read(socket, buf,
    [&pool](auto data) {
        pool.post(
            [d = std::move(data)] {
                auto result = parse(d);
            });
    });
```

### 5.4 `on`

`on(sch, sndr)` runs `sndr` on the scheduler `sch`, then returns execution to the caller's start scheduler (`get_start_scheduler(get_env(rcvr))`). A second, pipeable form `sndr | on(sch, closure)` transfers `sndr`'s result to `sch` to run the adaptor closure `closure`, then transfers back to `sndr`'s completion scheduler.

```cpp
auto sndr = on(
    pool.get_scheduler(),
    just(request) | then([](auto req) {
        return handle(req);
    }));
```

A round trip - work runs on another context and the result comes back. The reader does not need to manage the return; it is handled.

The equivalent program (posting onto `pool` and posting the result back to `caller_ex`):

```cpp
pool.post([request, caller_ex] {
    auto result = handle(request);
    caller_ex.post([result] {
        deliver(result);
    });
});
```

### 5.5 `affine`

`affine(sndr)` ensures `sndr` completes on the receiver's start scheduler, skipping the transition if the sender already completes there. The scheduler is obtained from `get_start_scheduler(get_env(rcvr))` at `connect` time.

```cpp
auto sndr = some_operation()
          | affine;
```

The optimization the reader would hope for - if the sender already completes on the start scheduler, the transition is skipped entirely. No wasted work.

`affine` is the scheduler affinity primitive, redesigned in [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html) (Dietmar K&uuml;hl) and renamed from `affine_on` by Robert Leahy in [P4151R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4151r1.pdf). It behaves like `continues_on` but avoids the scheduling overhead when the predecessor already completes on the start scheduler. The scheduler is not passed as an argument - it comes from the receiver's environment. This is what makes scheduler affinity practical for coroutine `task` - the `await_transform` injects `affine` around every `co_await`ed sender. We will return to this in Section 11.

The equivalent program (checking the execution context explicitly after an asynchronous callback, whereas synchronous calls stay on the caller's thread):

```cpp
async_some_operation([caller_ex](auto res) {
    if (caller_ex.running_in_this_thread())
        deliver(std::move(res));
    else
        caller_ex.post(
            [r = std::move(res)]() mutable {
                deliver(std::move(r));
            });
});
```

### 5.6 `schedule_from`

`schedule_from(sndr)` is the unary domain-customization hook inserted inside `continues_on(sndr, sch)` so `sndr`'s completion scheduler can control how all three completion signals - value, error, and stopped - leave its execution context before `continues_on` schedules onto `sch`.

```cpp
// continues_on(sndr, sch) lowers internally
// to make_sender(continues_on, sch,
//                schedule_from(sndr))
auto sndr = schedule_from(
    async_read(socket, buf));
```

An implementer's tool. Most readers will not invoke `schedule_from` directly, because `continues_on(sndr, sch)` inserts it automatically. Uncustomized `schedule_from(sndr)` forwards all three completion channels inline while preserving `sndr`'s completion domain; it exists separately under [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html) so a source domain (such as a GPU stream that must stage buffers to host memory) can customize departure across all three channels without knowing the destination scheduler `sch`.

The equivalent program (staging values, errors, and cancellations off a source resource before transferring to a target executor):

```cpp
source_ctx.on_complete(
    [&](auto&& outcome) {
        auto host_copy =
            stage_to_host(outcome);
        target_ex.post(
            [h = std::move(host_copy)] {
                deliver(h);
            });
    });
```

## 6. Environment

A pipeline sometimes needs to ask its surroundings a question - what scheduler am I running on, what allocator should I use, has anyone asked me to stop? The environment holds those answers, and these algorithms read from it and write to it.

**Theory:** In [Wadler's formulation](https://doi.org/10.1145/143165.143169), the Reader monad R(A) = E -> A threads an environment E through a computation without mentioning it in the function signature. `read_env` is `ask` - the projection that extracts a value from E. `write_env` is `local` - the combinator that applies a transformation to the environment before passing it to the inner computation. The sender environment - scheduler, allocator, stop token - is E. The receiver holds it. The receiver's `get_env` is the elimination form that opens E for inspection.

### 6.1 `read_env`

`read_env(query)` creates a sender that reads the value associated with `query` from the receiver's environment and completes with it on the value channel.

```cpp
auto sndr = read_env(get_scheduler)
          | let_value([](auto sch) {
                return schedule(sch)
                     | then([] {
                           return load_config();
                       });
            });
```

The pipeline asks its context a question. What scheduler am I on? What allocator should I use? The environment holds these answers, and `read_env` retrieves them.

`read_env` is the introspection primitive. The sender does not store the environment value itself - it reads it from the connected receiver's environment when `start` is called. This enables context-dependent behavior: The same pipeline can behave differently depending on which scheduler, allocator, or stop token the enclosing context provides. The composition reads naturally once the receiver's role as environment holder is understood.

The equivalent program:

```cpp
auto sch = caller_env.scheduler;
sch.post([] {
    auto config = load_config();
});
```

### 6.2 `write_env`

`write_env(sndr, env)` wraps `sndr` so that `sndr` and its inner child operations see the additional or overridden query entries in `env` (built with `prop` or `env`).

```cpp
auto sndr = write_env(
    process_file(path),
    prop(std::get_allocator,
         pool_alloc));
```

The reader can shape the environment for an inner operation. Override the allocator, substitute a scheduler, or inject custom context - `process_file(path)` and every child sender inside it see the modified environment without any change to its function signature, while later stages piped after `write_env` keep the outer environment.

`write_env` overlays entries onto the receiver's environment passed inward to the wrapped sender. This is how a pipeline provides a custom allocator, overrides a scheduler, or injects application-specific context without threading parameters through every function signature.

The equivalent program (where the allocator must be threaded as an explicit parameter):

```cpp
auto result = process_file(path, pool_alloc);
```

### 6.3 `unstoppable`

`unstoppable(sndr)` wraps `sndr` so that it does not receive stop requests from the parent context.

```cpp
auto sndr = unstoppable(
    commit_transaction(db, txn));
```

Some operations must not be interrupted. `unstoppable` shields a sender from cancellation - the operation runs to completion regardless of what the parent pipeline decides. Transaction commits, resource cleanup, finalization steps - these are the operations that earn this protection.

**Theory:** This is environment-driven effect masking in [the algebraic-effects framework](https://doi.org/10.1145/91556.91622). By overriding `std::get_stop_token` with `never_stop_token` in the child environment, incoming stop requests cannot trigger cancellation, and environment-sensitive senders whose stopped channel depends on the stop token omit `set_stopped_t()` from their completion signatures; the type system records the masking.

The equivalent program (passing a disconnected `std::stop_token` instead of the caller's token):

```cpp
commit_transaction(db, txn, std::stop_token{});
```

## 7. Structured Concurrency

Run things at the same time, wait for all of them, and know that nothing outlives its scope. These algorithms give C++ something its statements alone cannot express - concurrent execution with structured lifetime guarantees.

**Theory:** In Robin Milner's process algebra (*Communication and Concurrency*, 1989), parallel composition P | Q runs two processes independently and synchronizes them at a rendezvous. `when_all(S1, S2, ..., Sn)` is the n-ary tensor product in a symmetric monoidal category of senders, with a synchronization barrier at the join. The structured-lifetime guarantee - no child sender outlives the join point - is a region discipline imposed on the tensor: The scope of the product is delimited, and deallocation occurs at the closing delimiter. `when_all_with_variant` is the same tensor product composed with a coproduct injection on each factor, accommodating heterogeneous value completions.

### 7.1 `when_all`

`when_all(sndrs...)` starts all of the given senders concurrently and completes when every sender has completed. The value completions are concatenated.

```cpp
auto sndr = when_all(
    fetch_user(user_id),
    fetch_orders(user_id),
    fetch_preferences(user_id))
  | then([](auto user, auto orders,
            auto prefs) {
        return build_profile(
            user, orders, prefs);
    });
```

The reader will recognize this immediately - run everything at once, wait for all of them. If any fails, cancel the rest. This is structured concurrency, and it is one of the genuine strengths of the sender model.

`when_all` is genuine structured concurrency. All child senders start together, run concurrently, and the join point is the `when_all` sender's completion. If any child completes with an error or is stopped, the remaining children are canceled. The lifetime guarantee is structural - no child outlives the join point. Once the programmer has internalized the pattern, the intent is clear: three fetches, run concurrently, results combined.

The equivalent program (using `std::async` with a shared `std::stop_source`, which spawns OS threads rather than multiplexing inline and cancels siblings only once `.get()` catches an exception):

```cpp
std::stop_source stop;
auto f_user = std::async(
    std::launch::async, [&] {
        return fetch_user(
            user_id, stop.get_token());
    });
auto f_orders = std::async(
    std::launch::async, [&] {
        return fetch_orders(
            user_id, stop.get_token());
    });
auto f_prefs = std::async(
    std::launch::async, [&] {
        return fetch_preferences(
            user_id, stop.get_token());
    });
profile_type profile;
try {
    profile = build_profile(
        f_user.get(),
        f_orders.get(),
        f_prefs.get());
} catch (...) {
    stop.request_stop();
    throw;
}
```

### 7.2 `when_all_with_variant`

`when_all_with_variant(sndrs...)` is semantically equivalent to `when_all(into_variant(sndrs)...)`. It allows child senders with multiple value completion signatures.

```cpp
auto sndr = when_all_with_variant(
    fetch_json(url_a),
    fetch_binary(url_b))
  | then([](auto json_var, auto bin_var) {
        return combine(json_var, bin_var);
    });
```

The same structured concurrency, when individual child senders may complete with more than one value type. Each result is wrapped in a variant - a natural accommodation for multi-signature work.

Each child of `when_all` must have a single value completion signature, though children may differ from each other in what that signature is - the results are concatenated in input order. `when_all_with_variant` relaxes the single-signature constraint: Children with multiple possible value completion paths have each path wrapped in a `std::variant`, and the programmer destructures the variants at the join point.

The equivalent program:

```cpp
auto f_json = std::async(
    std::launch::async, [&] {
        return fetch_json_variant(url_a);
    });
auto f_bin = std::async(
    std::launch::async, [&] {
        return fetch_binary_variant(
            url_b);
    });
auto result = combine(
    f_json.get(), f_bin.get());
```

Note on multi-shot sharing: Senders in C++26 are single-shot (linear in [Girard's logic](<https://doi.org/10.1016/0304-3975(87)90045-4>)) and consumed once by `connect`. Earlier P2300 drafts (through [P2300R8](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r8.html)) included `split(sndr)` to apply linear-logic contraction via reference-counted shared state, allowing multiple downstream consumers; `split` was removed prior to C++26 and remains available as a `stdexec` extension rather than part of the C++26 standard library.

## 8. Signal Adaptation

Sometimes the shape of a completion does not quite fit what the next stage expects. These algorithms reshape it - wrapping values, collapsing channels, making everything line up.

**Theory:** The signal adaptation algorithms are natural transformations on the completion-signature functor. The sender's completion type is a coproduct - Value + Error + Stopped - and the adaptation algorithms are morphisms in the category of coproducts that reshape the signature set. `into_variant` applies the universal property of the coproduct, mapping an n-ary sum into a single tagged union. `stopped_as_optional` and `stopped_as_error` collapse one summand into another, reducing the coproduct's arity. These are the effect-handler signature transformations in [the algebraic-effects literature](https://doi.org/10.1145/91556.91622) - an outer handler that intercepts one effect and re-emits it on a different channel.

### 8.1 `into_variant`

`into_variant` adapts a sender with multiple value completion signatures into one that completes with a single `std::variant` of `std::tuple`s.

```cpp
auto sndr = query_database(stmt)
          | into_variant;
// if the query can complete with either
// set_value(row) or set_value(int),
// now completes with
// set_value(std::variant<
//     std::tuple<row>,
//     std::tuple<int>>)
```

When a sender might produce different types of values, `into_variant` wraps them all into a single variant type - a unification step that lets the rest of the pipeline proceed with one type.

`into_variant` collapses heterogeneous value completions into a single variant type. The result is a sender with a single value completion signature. This is used when a sender's multiple value paths must be unified - for example, before passing to `when_all`, which requires a single value completion signature from each child.

The equivalent program (ordinary C++ functions cannot overload on return type and must return the variant directly):

```cpp
std::variant<std::tuple<row>, std::tuple<int>>
    result = query_database_sync(stmt);
```

### 8.2 `stopped_as_optional`

`stopped_as_optional` converts a sender's value completion into a `std::optional` and its stopped completion into an empty `std::optional`.

```cpp
auto sndr = dequeue(work_queue)
          | stopped_as_optional;
// value(item) -> value(std::optional(item))
// stopped()   -> value(std::optional<item_type>())
```

Cancellation becomes an empty optional; values become engaged optionals. Both paths merge onto the value channel - the reader handles both cases with a single `if`.

`stopped_as_optional` is the bridge between the stopped channel and ordinary value processing. A queue that reports "closed" via `set_stopped` becomes a sender that completes with an empty `std::optional` - the programmer handles both cases in the value channel with a single `if`. The predecessor must have a single non-`void` value completion signature (multiple value arguments are bundled into a `std::tuple` inside the `std::optional`).

The equivalent program:

```cpp
auto item = dequeue(work_queue);
// returns std::optional<item_type>
```

### 8.3 `stopped_as_error`

`stopped_as_error(e)` converts a sender's stopped completion into an error completion delivering `e`.

```cpp
auto sndr = timed_operation(deadline)
          | stopped_as_error(
                std::make_error_code(
                    std::errc::timed_out));
```

Cancellation becomes an error. The two failure paths unify into one, and the downstream error handling takes over.

`stopped_as_error` reclassifies cancellation as an error. The stopped channel is eliminated from the completion signatures and replaced by an error. This is used when the downstream pipeline handles errors but not cancellation - the reclassification unifies the two failure paths.

The equivalent program:

```cpp
auto result = timed_operation(deadline);
if (!result)
    throw std::system_error(
        std::make_error_code(
            std::errc::timed_out));
```

## 9. Data Parallelism

Do the same thing to every element. The `bulk` family is a parallel for-loop expressed as a sender - one function, applied uniformly across an index space.

**Theory:** [Hillis and Steele](https://doi.org/10.1145/7902.7903) showed that the foundational primitive of data-parallel computation is the uniform application of a function across a set of indices - the data-parallel `map`. The `bulk` family is this primitive realized as a sender algorithm, with the execution policy selecting the evaluation strategy (sequential fold, parallel map, SIMD broadcast) and the scheduler selecting the hardware. The three variants - `bulk`, `bulk_chunked`, `bulk_unchunked` - partition the index space at different granularities, but the algebraic structure is the same indexed traversal.

### 9.1 `bulk`

`bulk(policy, shape, f)` invokes `f(i, args...)` for each index `i` in the range `[0, shape)`, where `policy` is an execution policy (`std::execution::par`, `std::execution::seq`), `shape` is the number of invocations, and `args` are the values produced by the predecessor sender.

```cpp
auto sndr = just(records)
          | bulk(
                std::execution::par,
                records.size(),
                [](std::size_t i,
                   auto& recs) {
                    recs[i].score =
                        compute_score(
                            recs[i]);
                });
```

A parallel for-loop. The function runs once per index, and the execution policy controls whether the invocations overlap. Note that `just(records)` moves or copies `records` into the sender and completes with the updated container.

`bulk` is the data-parallel primitive. The execution policy controls whether the invocations may run concurrently. The `parallel_scheduler` ([P2079R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2079r10.html), "Parallel Scheduler") provides a customized implementation that executes the index space across the system thread pool. The design is remarkably expressive - a single algorithm covers sequential iteration, parallel map, and GPU-dispatched computation depending on the scheduler and policy. Note that placing the full `std::execution` machinery inside `<execution>` increased header compile times for ordinary C++17 `std::for_each(std::execution::par, ...)` callers enough that [P4470R1](https://isocpp.org/files/papers/P4470R1.html) (Ruslan Arutyunyan) proposes a dedicated `<execution_policy>` header.

The equivalent program (mutating `records` directly in place):

```cpp
std::for_each(std::execution::par,
    records.begin(), records.end(),
    [](auto& r) {
        r.score = compute_score(r);
    });
```

### 9.2 `bulk_chunked`

`bulk_chunked(policy, shape, f)` partitions the index space `[0, shape)` into chunks and invokes `f(begin, end, args...)` once per chunk, where `policy` is the execution policy, `shape` is the total index count, `begin` and `end` define the half-open index range `[begin, end)`, and `args` are the predecessor's values.

```cpp
auto sndr = just(data)
          | bulk_chunked(
                std::execution::par,
                data.size(),
                [](std::size_t begin,
                   std::size_t end,
                   auto& d) {
                    for (std::size_t i =
                             begin;
                         i < end; ++i)
                        d[i] =
                            transform(d[i]);
                });
```

The same parallel work, but the implementation groups indices into chunks. Each invocation processes a `[begin, end)` slice - ideal for cache-friendly access patterns and vectorization.

`bulk_chunked` gives the implementation control over how the index space is divided. The `parallel_scheduler` uses this to distribute work across threads in chunks sized for the hardware. The callable receives half-open index bounds `(begin, end)` rather than a single index, enabling vectorization and cache-friendly access patterns within each chunk.

The equivalent program (expressing the same parallel transform, though C++17 `std::for_each` exposes element-wise access rather than `[begin, end)` chunk bounds):

```cpp
std::for_each(std::execution::par,
    data.begin(), data.end(),
    [](auto& x) { x = transform(x); });
```

### 9.3 `bulk_unchunked`

`bulk_unchunked(policy, shape, f)` invokes `f` once per index without chunking iterations onto shared agents, where `policy`, `shape`, and `f` have the same roles as in `bulk`.

```cpp
auto sndr = just(pixels)
          | bulk_unchunked(
                std::execution::par,
                pixels.size(),
                [](std::size_t i,
                   auto& px) {
                    px[i] =
                        apply_filter(px[i]);
                });
```

One invocation per index, no chunking. The simplest mental model for parallel iteration.

`bulk_unchunked` is the unchunked counterpart. Whereas `bulk` passes one index at a time to `f` while permitting the scheduler to batch iterations internally, `bulk_unchunked` recommends executing each iteration on a distinct execution agent. Each piece of the `bulk` family fits together with the precision one expects from a well-engineered system: `bulk` dispatches to `bulk_chunked` by default, which the scheduler can further specialize.

The equivalent program:

```cpp
std::for_each(std::execution::par,
    pixels.begin(), pixels.end(),
    [](auto& p) { p = apply_filter(p); });
```

## 10. Async Scopes

When work is spawned dynamically, someone has to keep track of it. These algorithms tie each sender's lifetime to a scope, so that shutdown waits for everything to finish.

**Theory:** In [Tofte and Talpin's framework](https://doi.org/10.1145/174675.177855), a region is a lexically delimited lifetime boundary that no allocation may outlive. A `counting_scope` is a region - the join operation is its closing delimiter. `associate` binds a sender's lifetime to the region without eager scheduling. `spawn` is fire-and-forget allocation within the region, and `spawn_future` is the same eager allocation with a return channel that delivers the result when the inner computation completes. The structured guarantee is enforced dynamically when the active count reaches `0` rather than statically via a type-level region variable, and the invariant is identical: No child outlives its region.

### 10.1 `associate`

`associate(sndr, token)` (or `sndr | associate(token)`) wraps `sndr` so its lifetime is tied to the scope represented by `token`. The returned sender remains lazy and must still be started; `scope.join()` will not complete until every associated sender finishes or is destroyed.

```cpp
counting_scope scope;
auto token = scope.get_token();

auto task_a = associate(
    starts_on(pool.get_scheduler(),
              process_batch(a)),
    token);
auto task_b = associate(
    starts_on(pool.get_scheduler(),
              process_batch(b)),
    token);
sync_wait(when_all(
    std::move(task_a),
    std::move(task_b)));
sync_wait(scope.join());
```

A sender's lifetime is tied to a scope without dynamic allocation on the scope side. Unlike `spawn`, `associate` does not launch `sndr` on its own: It acquires a scope association on creation and releases it when the wrapped operation finishes (or when an unstarted associated sender is destroyed). If an exception exits before `scope.join()` runs while work remains active, `counting_scope`'s destructor calls `std::terminate()`, which motivated [P3296R6](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3296r6.html) (`let_async_scope`, Anthony Williams) and Robert Leahy's [P3955R3](https://isocpp.org/files/papers/P3955R3.pdf) on scope-exit cleanup and asynchronous destructors.

The equivalent program (attaching an RAII scope guard around a lazily constructed task):

```cpp
auto guard_a = scope.acquire_guard();
auto guard_b = scope.acquire_guard();
run_and_join(
    [&] { process_batch(a); guard_a.release(); },
    [&] { process_batch(b); guard_b.release(); });
scope.wait_all();
```

### 10.2 `spawn`

`spawn(sndr, token)` (or `spawn(sndr, token, env)`) is a sender consumer returning `void`. It associates `sndr` with `token`, dynamically allocates the operation state using `std::get_allocator` (defaulting to `std::allocator<void>`), connects `sndr`, and eagerly starts it if the scope is still open (`sndr` must have a `set_value()` completion and handle any errors beforehand).

```cpp
counting_scope scope;
auto token = scope.get_token();

for (auto& conn : accepted_connections) {
    spawn(
        starts_on(pool.get_scheduler(),
                  handle_connection(conn)),
        token);
}
sync_wait(scope.join());
```

Fire-and-forget work inside a structured lifetime boundary. Each connection starts immediately on the pool, and `scope.join()` waits until every active connection drains. If the scope has already closed, `spawn` leaves `sndr` unstarted.

The equivalent program:

```cpp
std::latch done(
    accepted_connections.size());
for (auto& conn : accepted_connections)
    pool.post([&conn, &done] {
        handle_connection(conn);
        done.count_down();
    });
done.wait();
```

### 10.3 `spawn_future`

`spawn_future(sndr, token)` (or `spawn_future(sndr, token, env)`) spawns `sndr` into a scope eagerly like `spawn` and returns a new sender that completes with the spawned sender's result (or `set_stopped` if the scope was closed, the spawned sender stopped, or the awaiting receiver requested stop; destroying the returned sender early requests stop on the spawned work).

```cpp
auto sndr = spawn_future(
    starts_on(pool.get_scheduler(),
              fetch_data(key)),
    token)
  | then([](auto data) {
        return process(data);
    });
```

Start work in the background and keep a handle to the result. The work runs now; the result arrives when the reader asks for it.

`spawn_future` is `spawn` with a return channel. The spawned sender begins executing immediately, and the returned sender completes with the result when it is ready. This is the sender equivalent of `std::async` - fire off work, get a handle to the result, consume it later.

The equivalent program (spawning on an OS thread and blocking at `.get()`):

```cpp
auto future = std::async(
    std::launch::async,
    [&] { return fetch_data(key); });
auto result = process(future.get());
```

## 11. The `task` Coroutine Type

[P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html) (Dietmar K&uuml;hl and Maikel Nadolski) adds `execution::task<T, Environment>` to C++26 - a coroutine type that is also a sender. [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) (Dietmar K&uuml;hl) catalogs open design concerns, while 2026 Croydon and B&uacute;zios resolutions updated `let_*` storage lifetimes in [P3373R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3373r4.pdf), opt-in receiver inlining in [P3986R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3986r1.pdf), concept tag names in [P4154R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4154r0.html), exposition-only `sender_to` and `receiver_of` in [P4159R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4159r0.html), [`[exec.let]`](https://eel.is/c++draft/exec.let) wording in [P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf), and a `sender-awaitable` deduction guide in [P4485R0](https://isocpp.org/files/papers/P4485R0.html). The `task` is the bridge between coroutine-style `co_await` and the sender pipeline model. The integration between the two worlds is seamless: A `task` can `co_await` any sender, and a `task` can be used as a sender in any pipeline.

### 11.1 `task<T>`

`task<T>` declares a coroutine that produces a value of type `T` on the value channel when it completes.

```cpp
task<int> the_answer() {
    co_return 42;
}

int main() {
    auto [v] =
        sync_wait(the_answer()).value();
    // v == 42
}
```

A `task` is lazy - the coroutine body does not execute until the task is connected to a receiver and started. It is a sender: It can be piped, composed, passed to `sync_wait`, or used as a child of `when_all`. With default `Environment = env<>`, the completion signatures are `set_value_t(T)` (or `set_value_t()` when `T` is `void`), `set_error_t(std::exception_ptr)`, and `set_stopped_t()`.

### 11.2 `co_await` a Sender

Inside a `task`, any sender can be `co_await`ed. The sender is connected to an internal receiver, started, and the result is delivered as the value of the `co_await` expression.

```cpp
task<int> add_one() {
    int v = co_await just(41);
    co_return v + 1;
}
```

When the sender completes with `set_value(args...)`, the `co_await` expression produces the values. A single value is returned directly. Multiple values are returned as a `std::tuple`. A sender completing with an empty value tuple produces `void`. If the sender completes with `set_error(e)`, `e` is thrown as an exception (`std::rethrow_exception(e)` for `std::exception_ptr`, `std::system_error(e)` for `std::error_code`, or `e` directly for other types). If it completes with `set_stopped`, the coroutine is canceled without resuming.

### 11.3 `task_scheduler`

`task_scheduler` is a type-erased scheduler used by `task` for scheduler affinity. When a connected `task`'s operation state is started, the scheduler is obtained from the receiver's environment via `get_start_scheduler(get_env(rcvr))` and stored in the `task_scheduler`.

```cpp
task<void> work() {
    co_await async_read(socket, buf);
    // resumes on the task's scheduler
    process(buf);
}

int main() {
    sync_wait(
        starts_on(pool.get_scheduler(),
                  work()));
}
```

The `task_scheduler` uses small-object optimization to avoid allocation for common scheduler types. The type erasure is the cost of not knowing the scheduler type at coroutine definition time. The programmer has everything they need: The scheduler is obtained automatically, the affinity is maintained transparently, and the type erasure overhead is minimal.

At Croydon, [P3927R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3927r2.html) enabled parallel `bulk` dispatch on `task_scheduler` through `parallel_scheduler_replacement::parallel_scheduler_backend`. When a scheduler exceeds the small-object buffer, Ireland's Draft International Standard (DIS) ballot comment IE-133 noted that `task_scheduler` silently used `std::allocator`. At B&uacute;zios, [P4453R1](https://isocpp.org/files/papers/P4453R1.html) (Dietmar K&uuml;hl and Lucian Radu Teodorescu) added `std::get_scheduler_allocator` on the receiver environment to construct `start_scheduler_type`, while excluding `task`'s own `allocator_arg` allocator and leaving `parallel_scheduler` backends without a client-guaranteed allocator.

### 11.4 `inline_scheduler`

`inline_scheduler` completes immediately on the calling thread. Using it as the task's scheduler type disables scheduler affinity.

```cpp
struct no_affinity {
    using start_scheduler_type = inline_scheduler;
};

task<void, no_affinity> fast_path() {
    co_await async_op();
    // no rescheduling - resumes wherever
    // the sender completed
}
```

Disabling affinity removes the rescheduling overhead at the cost of the guarantees affinity provides. The programmer who understands the implications is free to make this choice.

### 11.5 Scheduler Affinity

The `task`'s promise type injects `affine` around every `co_await`ed sender via `await_transform`. The effect: After each `co_await`, execution resumes on the task's scheduler regardless of where the sender completed.

```cpp
task<void> affine_demo() {
    // running on pool's scheduler
    co_await async_read(socket, buf);
    // still on pool's scheduler
    auto result = parse(buf);
    co_await async_write(socket, result);
    // still on pool's scheduler
}
```

Scheduler affinity means the programmer can reason about execution context the same way they reason about synchronous code - each line runs on the same context as the line before it. The `affine` insertion is invisible. The rescheduling happens only when necessary - if the sender already completes on the correct scheduler, `affine` skips the transition.

Note one structural limit at the sender boundary: Because sender `start` and completion functions return `void`, C++20 symmetric transfer cannot cross an arbitrary sender `await_transform` boundary. [P3801R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3801r0.html) documents that awaiting inline-completing senders in a loop grows the call stack, and Croydon declined US 246-373 for C++26, leaving [P2583R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p2583r4.pdf) for C++29.

### 11.6 Allocator Support

The template parameter `Environment` declares the allocator type via `Environment::allocator_type`. Three allocator paths exist post-[P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html) (Dietmar K&uuml;hl) and [P4453R1](https://isocpp.org/files/papers/P4453R1.html): The frame allocator arrives at the call site via leading `std::allocator_arg`, child senders query `std::get_allocator(get_env(rcvr))` from the connected receiver's environment, and `start_scheduler_type` reads `std::get_scheduler_allocator(get_env(rcvr))` inside `start` (falling back to `std::get_allocator`).

```cpp
struct alloc_ctx {
    using allocator_type =
        std::pmr::polymorphic_allocator<
            std::byte>;
};

task<int, alloc_ctx> allocated_work(
        std::allocator_arg_t,
        std::pmr::polymorphic_allocator<
            std::byte>,
        int input) {
    co_return input * 2;
}

std::pmr::monotonic_buffer_resource pool;
auto sndr = allocated_work(
    std::allocator_arg,
    std::pmr::polymorphic_allocator<
        std::byte>{&pool},
    21);
```

For a single call supplying `std::allocator_arg`, the frame avoids global `operator new`. Across multi-layer coroutine chains, [P4127R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4127r0.pdf) shows every intermediate coroutine must forward `std::allocator_arg`, [P4089R2](https://isocpp.org/files/papers/P4089R2.pdf) documents that distinct `Environment` types split task interfaces across libraries, and [P4123R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4123r0.pdf) counts 40 extra spec-mandated sender operations in a five-coroutine, ten-I/O-operation HTTP session.

### 11.7 `co_yield with_error(e)` and Terminal `co_return`

`co_yield with_error(e)` reports an error on the error channel without throwing an exception. Because `task<void>` defaults `error_types` to `std::exception_ptr` only, yielding a typed error requires declaring it in `Environment::error_types` (keeping `set_error_t(std::exception_ptr)` as well so uncaught exceptions do not call `std::terminate()`).

```cpp
struct error_env {
    using error_types =
        completion_signatures<
            set_error_t(std::error_code),
            set_error_t(
                std::exception_ptr)>;
};

task<void, error_env> validate(
        request const& req) {
    if (!req.valid())
        co_yield with_error(
            std::make_error_code(
                std::errc::invalid_argument));
    co_return;
}
```

This is how a `task` delivers a typed error to the sender composition algebra in C++26 without relying on exceptions. The coroutine is suspended and completes with `set_error(e)`. The downstream pipeline handles the error through `upon_error` or `let_error`. This is a feature of the design: Errors keep their static type, and the composition algebra participates. One documented edge case in [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html) is that `co_yield` cannot appear inside a `catch` block.

Robert Leahy's [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf) (adopted at Brno as a Defect Report for C++29) lifts the [`[dcl.fct.def.coroutine]`](https://eel.is/c++draft/dcl.fct.def.coroutine) prohibition against declaring both `return_void` and `return_value` on one promise type, allowing his follow-up [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) (prototyped in `stdexec` [PR #2154](https://github.com/NVIDIA/stdexec/pull/2154)) to restore terminal `co_return` semantics for typed errors and cancellation:

```cpp
task<void, error_env> validate_cpp29(
        request const& req) {
    if (req.cancelled())
        co_return with_stopped();
    if (!req.valid())
        co_return with_error(
            std::make_error_code(
                std::errc::invalid_argument));
    co_return;
}
```

### 11.8 Cancellation

In C++26, `co_await just_stopped()` cancels the coroutine, completing on the stopped channel without resuming.

```cpp
task<void> check_cancel() {
    auto token = co_await
        read_env(std::get_stop_token);
    if (token.stop_requested())
        co_await just_stopped();
    co_return;
}
```

Any sender that completes with `set_stopped` cancels the `task`. The coroutine is never resumed - local variables are destroyed and the task completes on the stopped channel. The `task`'s stop token is linked to the parent context's stop token, so cancellation propagates structurally. In C++29, [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf) replaces `co_await just_stopped()` with `co_return with_stopped()` so the syntax matches terminal control flow.

### 11.9 Error Channel Mapping

When a `task` `co_await`s a sender that completes with `set_error(ec)`, the error is delivered as a thrown exception.

```cpp
task<void> error_mapping_demo() {
    try {
        co_await async_connect(
            socket, endpoint);
    } catch (std::system_error const& e) {
        // set_error(ec) became throw
        log("connect failed: {}",
            e.code().message());
    }
}
```

This is how the three-channel model composes with coroutines. The value channel becomes the `co_await` return value. The error channel becomes a thrown exception. The stopped channel becomes cancellation. The mapping is clean and the programmer can use familiar `try`/`catch` for error handling. The composition algebra built on `set_error` integrates with coroutines through the exception mechanism - the two error models meet at the `co_await` boundary.

### 11.10 Compound Results

When an I/O operation returns both a status code and a byte count, the compound result can stay on the value channel. Both values arrive at the `co_await` expression.

```cpp
task<void> read_with_status() {
    auto [ec, n] = co_await
        async_read(socket, buf);
    if (!ec) {
        process(buf, n);
    } else if (
            ec ==
            std::errc::connection_reset) {
        cleanup(n);
    }
}
```

Both values are visible. The programmer branches with `if`. The composition algebra - `retry`, `upon_error`, `when_all` - does not participate in this dispatch, because the result stayed on the value channel. This is the trade-off: data preservation or composition algebra participation, not both simultaneously. The programmer always has the option of writing sender code directly instead of using the coroutine, gaining access to the full composition algebra at the cost of the programming model documented in Sections 2 through 10.

Alternatively, the compound result can be bundled into the error type (declared in `Environment::error_types`):

```cpp
struct io_result {
    std::error_code ec;
    std::size_t bytes;
};

struct io_error_env {
    using error_types =
        completion_signatures<
            set_error_t(io_result),
            set_error_t(
                std::exception_ptr)>;
};

task<void, io_error_env>
bundled_error() {
    auto [ec, n] = co_await
        async_read(socket, buf);
    if (ec)
        co_yield with_error(
            io_result{ec, n});
    process(buf, n);
}
```

The composition algebra now participates - `retry` sees the error, `upon_error` can handle it. Every `upon_error` handler downstream must accept `io_result` alongside any other error types in the pipeline. The data survives the channel crossing because it is inside the error object. Both approaches are legitimate design choices. The programmer evaluates the trade-off for the domain at hand.

### 11.11 Pipelines Inside Coroutines

A sender pipeline can be `co_await`ed as a single expression inside a `task`.

```cpp
task<std::string> fetch_and_transform(
        url u) {
    auto result = co_await (
        async_fetch(u)
      | then([](auto resp) {
            return resp.body();
        })
      | then([](auto body) {
            return compress(body);
        }));
    co_return result;
}
```

The pipeline is composed using the pipe operator, then `co_await`ed as a unit. The `task` provides the execution context; the pipeline provides the composition. The integration between coroutines and senders is seamless - each model contributes its strength.

### 11.12 Tasks as Senders

A `task` is a sender. It can be used anywhere a sender is expected - piped into `then`, passed to `when_all`, composed with any algorithm from Sections 2 through 10.

```cpp
auto sndr = fetch_and_transform(my_url)
          | then([](std::string compressed) {
                return store(compressed);
            });
auto [stored] =
    sync_wait(std::move(sndr)).value();
```

The `task` enters the sender world as a first-class participant. The coroutine's completion signatures become the sender's completion signatures. The scheduler affinity, allocator support, and error handling all compose through the sender protocol. The programmer has everything they need.

## 12. Composition

The final composition example demonstrates how senders and coroutines compose together in a realistic program. The example uses four layers, each building on the previous, combining the algorithms from this tutorial into a single system. The resulting program is readable - each layer is a natural application of the patterns introduced earlier.

### 12.1 Sensor Fusion

A `task` that `co_await`s a structured-concurrency pipeline to read three sensors in parallel and fuse the results.

```cpp
task<sensor_data> read_sensors(
        sensor_array const& sensors) {
    auto [lidar, radar, camera] = co_await
        when_all(
            starts_on(
                sensors.lidar_ctx(),
                async_read(
                    sensors.lidar()))
            | then([](raw_data raw) {
                  return decode_lidar(raw);
              }),
            starts_on(
                sensors.radar_ctx(),
                async_read(
                    sensors.radar()))
            | then([](raw_data raw) {
                  return decode_radar(raw);
              }),
            starts_on(
                sensors.camera_ctx(),
                async_read(
                    sensors.camera()))
            | then([](raw_data raw) {
                  return decode_camera(raw);
              }));
    co_return fuse(lidar, radar, camera);
}
```

Three sensors, three execution contexts, one `when_all`. The `task` provides scheduler affinity; the pipeline provides concurrency. The fused result is a single `sensor_data` value.

### 12.2 Collision Detection

The `task` from 12.1 is used as a sender inside a pipeline that evaluates whether immediate braking is required.

```cpp
auto collision_pipeline(
        sensor_array const& sensors,
        vehicle_state const& state) {
    return read_sensors(sensors)
         | then([state](
                    sensor_data data) {
               return detect_obstacles(
                   data, state);
           })
         | let_value(
               [](obstacle_set obstacles) {
                   if (obstacles.imminent())
                       return just(brake_cmd{
                           obstacles.severity()});
                   return just(
                       brake_cmd::none());
               });
}
```

The `task` is a sender. The pipeline consumes it with `then` and `let_value` (capturing `state` by value so it does not dangle if stored, while `read_sensors` keeps the `sensors` reference for the awaited read). The branching inside `let_value` returns different `brake_cmd` values - both branches return the same sender type, so no type erasure is needed. When two branches return different sender types instead, `let_value` needs a sum type such as `exec::variant_sender` (proposed as `std::execution::variant_sender` by Robert Leahy in [P4329R1](https://isocpp.org/files/papers/P4329R1.pdf)), and caller-owned I/O buffers must be lifted into `just` and `let_value` ([P4045R0](https://isocpp.org/files/papers/P4045R0.pdf) Section 3).

### 12.3 Actuator Command

A `task` that `co_await`s the collision pipeline and sends brake commands on a real-time scheduler.

```cpp
task<actuator_result> actuate_brakes(
        sensor_array const& sensors,
        vehicle_state const& state,
        brake_controller& brakes) {
    auto cmd = co_await
        collision_pipeline(sensors, state);
    if (cmd.severity() > 0) {
        co_await starts_on(
            brakes.realtime_ctx(),
            async_write(
                brakes.channel(), cmd));
        co_return
            actuator_result::applied(cmd);
    }
    co_return actuator_result::none();
}
```

The pipeline from 12.2 is `co_await`ed inside a `task`. The brake command is issued on a real-time scheduler - a context transition from the sensor-processing context to the actuator context.

### 12.4 Failover

The `task` from 12.3 is used as a sender inside a pipeline that handles sensor failure with emergency braking. Because `actuate_brakes` returns a default `task<actuator_result>`, its `set_error` channel carries `std::exception_ptr`, and `associate(..., scope.get_token())` returns an associated sender ready to be connected and started.

```cpp
auto safety_controller(
        sensor_array const& sensors,
        vehicle_state const& state,
        brake_controller& brakes,
        counting_scope& scope) {
    return associate(
        actuate_brakes(
            sensors, state, brakes)
      | let_error(
            [&brakes](std::exception_ptr) {
            return starts_on(
                brakes.realtime_ctx(),
                async_write(
                    brakes.channel(),
                    brake_cmd::emergency()))
              | then([] {
                    log("sensor failure, "
                        "emergency brake "
                        "applied");
                    return actuator_result
                        ::emergency();
                });
        })
      | upon_stopped([] {
            log("controller stopped");
            return
                actuator_result::none();
        }),
        scope.get_token());
}
```

Four layers. A sender pipeline containing a `task` containing a sender pipeline containing a `task` containing a sender pipeline. Each layer is individually reasonable - a natural application of the algorithms this tutorial has introduced. The structure is intuitive. The composition follows the patterns established in the preceding sections. The tutorial has, in a sense, been unnecessary - the Sub-Language is its own best teacher. Follow-on 2026 work from Robert Leahy explores serial sender chaining in [P4320R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4320r1.pdf) (`sequence`), reference completion forwarding in [P4288R3](https://isocpp.org/files/papers/P4288R3.pdf) and [P4293R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4293r0.pdf), and `when_all` edge cases in [P4217R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4217r1.pdf), [P4269R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4269r1.pdf), and [P4373R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4373r0.pdf).

### 12.5 The Equivalent Program

The single-`task` equivalent collapses Layers 2 through 4 around `read_sensors` from 12.1 (propagating cancellation on the stopped channel rather than converting it with `upon_stopped`, and omitting the `counting_scope` token):

```cpp
task<actuator_result> safety_controller(
        sensor_array const& sensors,
        vehicle_state const& state,
        brake_controller& brakes) {
    try {
        auto data = co_await
            read_sensors(sensors);
        auto obs =
            detect_obstacles(data, state);
        if (obs.imminent()) {
            auto cmd =
                brake_cmd{obs.severity()};
            co_await starts_on(
                brakes.realtime_ctx(),
                async_write(
                    brakes.channel(), cmd));
            co_return
                actuator_result::applied(
                    cmd);
        }
        co_return actuator_result::none();
    } catch (...) {}
    // co_await cannot appear in catch
    co_await starts_on(
        brakes.realtime_ctx(),
        async_write(
            brakes.channel(),
            brake_cmd::emergency()));
    log("sensor failure, "
        "emergency brake applied");
    co_return
        actuator_result::emergency();
}
```

## 13. Real-World Examples

The following examples are drawn from the [stdexec](https://github.com/NVIDIA/stdexec) reference implementation (whose algorithm customization model was fixed for C++26 by Eric Niebler in [P3826R5](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3826r5.html)) and Steve Downey's [sender-examples](https://github.com/steve-downey/sender-examples) repository. They demonstrate patterns that combine the algorithms from this tutorial into working code at a scale the reader may encounter in practice.

### 13.1 The Backtracker

A recursive tree search with continuation-passing failure recovery, adapted from [backtrack.cpp](https://github.com/steve-downey/sender-examples/blob/main/src/examples/backtrack.cpp) in the sender-examples repository (using `exec::any_sender` with `exec::any_receiver` and `schedule(sch)` rather than `on(sch, just())` so the erased receiver needs no start-scheduler query). The `search_tree` function traverses a binary tree looking for a node that satisfies a predicate. When a subtree yields no match, the failure continuation - itself a sender - takes over.

```cpp
template <class... Sigs>
using any_sender_of =
    exec::any_sender<
        exec::any_receiver<
            completion_signatures<
                Sigs...>>>;

using any_node_sender = any_sender_of<
    set_value_t(tree::NodePtr),
    set_stopped_t(),
    set_error_t(std::exception_ptr)>;

auto search_tree(
        auto test,
        tree::NodePtr tree,
        scheduler auto sch,
        any_node_sender&& fail)
    -> any_node_sender {
    if (tree == nullptr)
        return std::move(fail);
    if (test(tree))
        return just(tree);
    return schedule(sch)
      | let_value(
            [=, fail = std::move(fail)]()
                mutable {
            return search_tree(
                test,
                tree->left(),
                sch,
                schedule(sch)
                  | let_value(
                        [=, fail =
                            std::move(fail)]()
                            mutable {
                        return search_tree(
                            test,
                            tree->right(),
                            sch,
                            std::move(fail));
                    }));
        });
}
```

The function is recursive Kleisli composition with type-erased return. Each recursive call nests another `let_value` lambda that captures and moves the failure sender. The reader must trace the `fail` parameter through three levels of `std::move` to understand which path executes. The `any_sender_of<>` alias wraps `exec::any_sender` and `exec::any_receiver` from [any_sender_of.hpp](https://github.com/NVIDIA/stdexec/blob/main/include/exec/any_sender_of.hpp) in [stdexec](https://github.com/NVIDIA/stdexec) - it is not part of C++26. Without type erasure, the recursive return type would be infinite. Under [`[dcl.spec.auto#13]`](https://eel.is/c++draft/dcl.spec.auto#13) ([P4034R0](https://isocpp.org/files/papers/P4034R0.pdf)), returning deduced `auto` also prevents separate `.cpp` compilation, while erasing senders through `exec::any_sender` allocates twice per `read_some` operation in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Section 4.

The equivalent program (executing synchronously on the call stack rather than trampolining each recursive step through `sch`):

```cpp
auto search_tree(auto test,
        tree::NodePtr node)
    -> tree::NodePtr {
    if (node == nullptr)
        return nullptr;
    if (test(node))
        return node;
    if (auto found = search_tree(
            test, node->left()))
        return found;
    return search_tree(
        test, node->right());
}
```

### 13.2 The `retry` Algorithm

A complete sender algorithm implementation from [retry.hpp](https://github.com/NVIDIA/stdexec/blob/main/examples/algorithms/retry.hpp) in the [stdexec](https://github.com/NVIDIA/stdexec) examples. Where the preceding sections show how to *use* sender algorithms, this example shows how to *implement* one. The `retry` algorithm re-executes a sender whenever it completes with an error. The code uses stdexec extension utilities (`exec::receiver_adaptor`, `stdexec::__transform_completion_signatures_t`), C++26 `sender_tag` ([P4154R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4154r0.html)), and macros (`STDEXEC_TRY`, `STDEXEC_CATCH_ALL`) where the extension utilities and macros are not part of the C++26 standard library. Standard-matching `stdexec::` prefixes on completion-signature and trait aliases are omitted here for brevity.

```cpp
template <class Fun>
    requires std::is_nothrow_move_constructible_v<
        Fun>
struct _conv {
    Fun f_;
    explicit _conv(Fun f) noexcept
        : f_(static_cast<Fun&&>(f)) {}
    operator std::invoke_result_t<Fun>() && {
        return static_cast<Fun&&>(f_)();
    }
};

template <class S, class R>
struct _op;

template <class S, class R>
struct _retry_receiver
    : exec::receiver_adaptor<
          _retry_receiver<S, R>> {
    _op<S, R>* o_;

    auto base() && noexcept -> R&& {
        return static_cast<R&&>(o_->r_);
    }
    auto base() const& noexcept
        -> R const& {
        return o_->r_;
    }
    explicit _retry_receiver(
        _op<S, R>* o) : o_(o) {}

    template <class Error>
    void set_error(Error&&) && noexcept {
        o_->_retry();
    }
};

template <class S, class R>
struct _op {
    S s_;
    R r_;
    std::optional<connect_result_t<
        S&, _retry_receiver<S, R>>> o_;

    _op(S s, R r)
        : s_(static_cast<S&&>(s))
        , r_(static_cast<R&&>(r))
        , o_{_connect()} {}
    _op(_op&&) = delete;

    auto _connect() noexcept {
        return _conv{[this] {
            return stdexec::connect(
                s_,
                _retry_receiver<S, R>{
                    this});
        }};
    }

    void _retry() noexcept {
        STDEXEC_TRY {
            o_.emplace(_connect());
            stdexec::start(*o_);
        }
        STDEXEC_CATCH_ALL {
            stdexec::set_error(
                static_cast<R&&>(r_),
                std::current_exception());
        }
    }

    void start() & noexcept {
        stdexec::start(*o_);
    }
};

template <class S>
struct _retry_sender {
    using sender_concept =
        stdexec::sender_tag;
    S s_;

    explicit _retry_sender(S s)
        : s_(static_cast<S&&>(s)) {}

    template <class... Args>
    using _error =
        completion_signatures<>;
    template <class... Args>
    using _value =
        completion_signatures<
            set_value_t(Args...)>;

    template <class Self, class... Env>
    static consteval auto
    get_completion_signatures()
        -> stdexec::__transform_completion_signatures_t<
            completion_signatures_of_t<
                S&, Env...>,
            completion_signatures<
                set_error_t(
                    std::exception_ptr)>,
            _value, _error> {
        return {};
    }

    template <class R>
    auto connect(R r) &&
        -> _op<S, R> {
        return {
            static_cast<S&&>(s_),
            static_cast<R&&>(r)};
    }

    auto get_env() const noexcept
        -> env_of_t<S const&> {
        return stdexec::get_env(s_);
    }
};

template <class S>
auto retry(S s) -> sender auto {
    return _retry_sender{
        static_cast<S&&>(s)};
}
```

The implementation demonstrates receiver adaptation, operation state lifecycle management, completion signature transformation, and the deferred construction pattern. The `_retry_receiver` intercepts `set_error` and calls `_retry()`, which destroys the nested operation state, reconnects the sender, and restarts it. The `_retry_sender` uses `stdexec::__transform_completion_signatures_t` to remove error signatures from the public interface, since the retry loop absorbs errors internally.

The equivalent program (accepting a sender factory `make_sender` because `co_await` consumes a single-shot sender once rather than reconnecting an lvalue-connectable sender `S`):

```cpp
template <class T, class F>
auto retry(F make_sender) -> task<T> {
    for (;;) {
        auto sndr = make_sender();
        try {
            if constexpr (
                std::is_void_v<T>) {
                co_await std::move(sndr);
                co_return;
            } else {
                co_return co_await
                    std::move(sndr);
            }
        } catch (...) {}
    }
}
```

### 13.3 Interfaces and Where Coroutines Bridge

Ian Petersen's [P4223R2](https://isocpp.org/files/papers/P4223R2.html) cleanly separates virtual and header declarations from sender implementation types while deferring activation-frame allocation to `connect()` via `std::execution::get_frame_allocator` - a design explicitly inspired by the frame-allocator model in [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) and [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf) (updated in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf)) - so callers select the frame pool without polluting override signatures.

```cpp
struct kv_store {
    virtual ~kv_store() = default;
    virtual function<
        sender_tag(std::string) const &,
        completion_signatures<
            set_value_t(
                std::optional<
                    std::string>),
            set_error_t(
                std::exception_ptr),
            set_stopped_t()>>
    get(std::string key) const = 0;
};

auto lookup_in(
    kv_store const& store,
    std::string key,
    std::pmr::memory_resource& frames)
{
    return write_env(
        store.get(std::move(key)),
        prop(
            get_frame_allocator,
            std::pmr::polymorphic_allocator<>{
                &frames}));
}
```

In [D4481R0](https://isocpp.org/files/papers/D4481R0.html) Section 3.1, Petersen candidly measures that even without heap allocations, `std::execution::function` executes 2,484 x86-64 instructions versus 732 synchronous instructions on a two-call GCC 13.3 cache miss (2,010 versus 589 on Clang 18.1). To close that instruction gap without `promise_type`, [D4471R0](https://isocpp.org/files/papers/D4471R0.html) and [D4482R0](https://isocpp.org/files/papers/D4482R0.html) sketch an eleven-step C++29 direct-style language and `operation_handle` C-ABI roadmap, adopting the algorithm list from [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf) (updated in Sections 2 through 10 of this revision to all thirty-one C++26 algorithms) as an acceptance suite.

On shipping Clang, GCC, and MSVC compilers today, [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) shows an opaque `frame_cb` bridge that lets `std::execution` pipelines drive [Corosio](https://github.com/cppalliance/corosio) sockets without heap allocations or extra coroutine frames. Meanwhile, single-parameter `capy::task<T>` ([P4003R4](https://isocpp.org/files/papers/P4003R4.pdf)) preserves an 8-byte separately compiled interface that, in [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) Sections 4 and 5, runs 6,400 loopback reads in 1,911.8 to 2,029.8 ns per operation without steady-state allocations and invokes parallel `stdexec::bulk` offload on the same reactor queue.

## 14. Conclusion

This tutorial has progressed from the simplest sender algorithm - `just(42)` - to a four-layer composition of sender pipelines and coroutines, and then to real-world algorithm implementations drawn from production repositories. Some readers may find the later examples challenging. There is no rush. The examples reward careful study and repeated reading. The Sender Sub-Language is C++26's asynchronous programming model - the standard's answer to structured concurrency and heterogeneous execution. The programmer who masters it has mastered the model the standard provides. With patience and practice, every pattern in this tutorial becomes familiar.

There is something to be said for one size fits all. Every C++ developer learns the same abstractions. Every codebase uses the same patterns. Every team shares the same vocabulary for asynchronous programming. The consistency is real, and the predictability is a gift. For the programmer whose domain would benefit from a different model?

[The ecosystem provides](https://corosio.org), bridging single-parameter coroutine networking from [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf), and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf) directly to `std::execution`.

## Disclosure

The authors provide information and serve at the pleasure of the committee.

Vinnie Falco is President of The C++ Alliance, which funds GCC and Clang compiler engineering and sponsors Boost libraries including Boost.Beast, Boost.JSON, Boost.URL, [Boost.Capy](https://github.com/cppalliance/capy), and [Boost.Corosio](https://github.com/cppalliance/corosio). The C++ Alliance employs Mungo Gill.

The authors do not propose standardizing networking; instead, the minimal _ContextAwaitable_ and executor surface in [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf) and the `frame_cb` design in [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf) allow the ecosystem to provide bridges and I/O runtimes, and the authors have a professional interest in the adoption of Boost.Capy and Boost.Corosio. Coroutine-native I/O and `std::execution` are complementary; each serves the domain where its design choices pay off.

One limitation of this paper is that its examples use illustrative domain primitives and were compile-checked against `NVIDIA/stdexec` rather than a shipping standard-library C++26 `<execution>` implementation.

This paper accompanies [P4003R4](https://isocpp.org/files/papers/P4003R4.pdf), [P4034R0](https://isocpp.org/files/papers/P4034R0.pdf), [P4045R0](https://isocpp.org/files/papers/P4045R0.pdf), [P4126R2](https://isocpp.org/files/papers/P4126R2.pdf), [P4172R2](https://isocpp.org/files/papers/P4172R2.pdf), and [P4240R0](https://isocpp.org/files/papers/P4240R0.pdf).

All original content in this paper is dedicated to the public domain under [CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/). This dedication does not affect the non-exclusive rights already granted to ISO/IEC and INCITS through the authors' participation in standards development. Anyone may freely reuse, adapt, or republish this material - in whole or in part - as tutorials, documentation, or other teaching materials, with or without attribution.

The authors used machine-assisted drafting to verify citations and tighten prose.

This paper asks for nothing.

## Acknowledgments

The authors warmly thank the [P2300R10](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2300r10.html) authors - Micha&lstrok; Dominiak, Georgy Evtushenko, Lewis Baker, Lucian Radu Teodorescu, Lee Howes, Kirk Shoop, Michael Garland, Eric Niebler, and Bryce Adelstein Lelbach - for building `std::execution` and for the theoretical depth that informs this tutorial.

The authors are especially grateful to Ian Petersen for [P4223R2](https://isocpp.org/files/papers/P4223R2.html) (`std::execution::function` and `get_frame_allocator`, generously acknowledging [P4003R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4003r3.pdf) and [P4172R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4172r1.pdf)), for publishing clear callgrind measurements in [D4481R0](https://isocpp.org/files/papers/D4481R0.html), and for engaging directly with [P4014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4014r2.pdf)'s algorithm list in [D4482R0](https://isocpp.org/files/papers/D4482R0.html). We also thank Robert Leahy for his thoughtful 2026 sender improvements across [P3950R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3950r1.pdf), [P4282R3](https://isocpp.org/files/papers/P4282R3.pdf), [P3986R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3986r1.pdf), [P3373R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3373r4.pdf), and [P4354R0](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4354r0.pdf), Steve Downey for the `sender-examples` that informed our understanding, and Peter Dimov for editorial guidance. Dietmar K&uuml;hl and Maikel Nadolski specified `std::execution::task` in [P3552R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html), and Dietmar K&uuml;hl authored [P3796R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3796r1.html), [P3941R4](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3941r4.html), [P3980R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3980r1.html), and [P4453R1](https://isocpp.org/files/papers/P4453R1.html).
