// ContextAwaitable Protocol - Self-Contained Compiler Explorer Demo
//
// Inlined from Capy (https://github.com/cppalliance/capy)
// Copyright (c) 2025-2026 Vinnie Falco (vinnie.falco@gmail.com)
// Distributed under the Boost Software License, Version 1.0.
//
// Compile with: -std=c++20

#include <atomic>
#include <cassert>
#include <concepts>
#include <coroutine>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <exception>
#include <functional>
#include <limits>
#include <memory_resource>
#include <new>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <tuple>
#include <type_traits>
#if defined(__cpp_rtti) && __cpp_rtti >= 199711L
#include <typeinfo>
#endif
#include <utility>

namespace capy {

class execution_context;
class executor_ref;
class chain_state;
class coro_chain;

// ============================================================
// get/set_current_frame_allocator (thread-local)
// ============================================================

namespace detail {
inline std::pmr::memory_resource*& tls_frame_allocator() noexcept
{
    static thread_local std::pmr::memory_resource* mr = nullptr;
    return mr;
}
} // namespace detail

inline std::pmr::memory_resource*
get_current_frame_allocator() noexcept
{
    return detail::tls_frame_allocator();
}

inline void
set_current_frame_allocator(std::pmr::memory_resource* mr) noexcept
{
    detail::tls_frame_allocator() = mr;
}

inline void
safe_resume(std::coroutine_handle<> h) noexcept
{
    auto* saved = get_current_frame_allocator();
    h.resume();
    set_current_frame_allocator(saved);
}

// ============================================================
// execution_context (minimal for demo)
// ============================================================

class execution_context
{
    std::atomic<bool> shutdown_{false};
    std::pmr::memory_resource* frame_alloc_ = nullptr;

public:
    execution_context() = default;
    ~execution_context() = default;

    execution_context(execution_context const&) = delete;
    execution_context& operator=(execution_context const&) = delete;

    std::pmr::memory_resource* get_frame_allocator() const noexcept
    {
        return frame_alloc_;
    }

    void set_frame_allocator(std::pmr::memory_resource* mr) noexcept
    {
        frame_alloc_ = mr;
    }

    bool is_shutdown() const noexcept
    {
        return shutdown_.load(std::memory_order_acquire);
    }

protected:
    void shutdown() noexcept
    {
        shutdown_.store(true, std::memory_order_release);
    }
};

// ============================================================
// Coroutine-free work hierarchy: work_node, work_item, work_queue
// ============================================================

struct work_node
{
    void (*resume)(work_node*) = nullptr;
    void (*destroy)(work_node*) = nullptr;
    work_node* next = nullptr;
};

static_assert(std::is_standard_layout_v<work_node>);
static_assert(sizeof(work_node) == 3 * sizeof(void*));

// ============================================================
// Opaque callback continuation: frame_cb_target, frame_cb (P4126R2)
// ============================================================

class frame_cb;

namespace detail {

template<void (*Fn)(frame_cb*)>
inline constexpr bool is_nonnull_resume_v = true;

template<>
inline constexpr bool is_nonnull_resume_v<nullptr> = false;

template<void (*Fn)(frame_cb*) noexcept>
inline constexpr bool is_nonnull_destroy_v = true;

template<>
inline constexpr bool is_nonnull_destroy_v<nullptr> = false;

} // namespace detail

template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*) noexcept>
    requires (detail::is_nonnull_resume_v<Resume> &&
              detail::is_nonnull_destroy_v<Destroy>)
struct frame_cb_target {};

class frame_cb
{
#if defined(__clang__) && (defined(__i386__) || defined(_M_IX86))
    using coro_fn_t = void (__attribute__((fastcall)) *)(frame_cb*);

    template<void (*Fn)(frame_cb*)>
    static void __attribute__((fastcall)) abi_thunk(frame_cb* p)
    {
        Fn(p);
    }

    template<void (*Fn)(frame_cb*) noexcept>
    static void __attribute__((fastcall)) abi_thunk_noexcept(frame_cb* p) noexcept
    {
        Fn(p);
    }
#else
    using coro_fn_t = void (*)(frame_cb*);
#endif

    coro_fn_t resume_;
    coro_fn_t destroy_;

protected:
    ~frame_cb() = default;

public:
    template<void (*Resume)(frame_cb*), void (*Destroy)(frame_cb*) noexcept>
    explicit constexpr frame_cb(
        frame_cb_target<Resume, Destroy> target) noexcept
#if defined(__clang__) && (defined(__i386__) || defined(_M_IX86))
        : resume_(&abi_thunk<Resume>)
        , destroy_(&abi_thunk_noexcept<Destroy>)
#else
        : resume_(Resume)
        , destroy_(Destroy)
#endif
    {
        (void)target;
        (void)resume_;
        (void)destroy_;
        static_assert(
            detail::is_nonnull_resume_v<Resume> &&
                detail::is_nonnull_destroy_v<Destroy>,
            "frame_cb callbacks must be non-null");
    }

    frame_cb(frame_cb const&) = delete;
    frame_cb& operator=(frame_cb const&) = delete;

    [[nodiscard]] std::coroutine_handle<> handle() noexcept
    {
        void* p = this;
#if defined(__clang__)
        __asm__("" : "+r"(p));
#endif
        return std::coroutine_handle<>::from_address(p);
    }
};

static_assert(sizeof(frame_cb) == 2 * sizeof(void*));
static_assert(std::is_standard_layout_v<frame_cb>);
static_assert(!std::is_base_of_v<frame_cb, work_node>);
static_assert(!std::is_copy_constructible_v<frame_cb>);
static_assert(!std::is_move_constructible_v<frame_cb>);
static_assert(!std::is_destructible_v<frame_cb>);

class [[nodiscard]] work_item
{
protected:
    work_node* node_ = nullptr;
    friend class work_queue;

public:
    work_item() = default;

    explicit work_item(work_node* node) noexcept
        : node_(node)
    {
        assert(!node || (node->resume && node->destroy));
    }

    work_item(work_item&& other) noexcept
        : node_(std::exchange(other.node_, nullptr))
    {
    }

    work_item& operator=(work_item&& other) noexcept
    {
        if (this != &other)
        {
            work_item old(std::move(*this));
            node_ = std::exchange(other.node_, nullptr);
        }
        return *this;
    }

    ~work_item() { reset(); }

    work_item(work_item const&) = delete;
    work_item& operator=(work_item const&) = delete;

    explicit operator bool() const noexcept { return node_ != nullptr; }

    void reset() noexcept
    {
        if (auto* n = std::exchange(node_, nullptr))
            n->destroy(n);
    }

    void resume()
    {
        assert(node_);
        auto* n = std::exchange(node_, nullptr);
        n->resume(n);
    }

    void operator()() { resume(); }

    work_node* target() const noexcept { return node_; }

    [[nodiscard]] work_node* release() noexcept
    {
        return std::exchange(node_, nullptr);
    }
};

class work_queue
{
    work_node* head_ = nullptr;
    work_node* tail_ = nullptr;

    void push_node(work_node* n) noexcept
    {
        if (!n)
            return;
        n->next = nullptr;
        if (tail_)
            tail_->next = n;
        else
            head_ = n;
        tail_ = n;
    }

public:
    work_queue() = default;

    work_queue(work_queue&& other) noexcept
        : head_(std::exchange(other.head_, nullptr))
        , tail_(std::exchange(other.tail_, nullptr))
    {
    }

    work_queue& operator=(work_queue&& other) noexcept
    {
        if (this != &other)
        {
            work_queue old(std::move(*this));
            head_ = std::exchange(other.head_, nullptr);
            tail_ = std::exchange(other.tail_, nullptr);
        }
        return *this;
    }

    ~work_queue() { clear(); }

    work_queue(work_queue const&) = delete;
    work_queue& operator=(work_queue const&) = delete;

    bool empty() const noexcept { return head_ == nullptr; }

    void push(work_item&& w) noexcept { push_node(w.release()); }
    void push(work_node* node) noexcept { push_node(node); }

    work_item pop() noexcept
    {
        if (!head_)
            return {};
        auto* n = head_;
        head_ = n->next;
        n->next = nullptr;
        if (!head_)
            tail_ = nullptr;
        return work_item{n};
    }

    void clear() noexcept
    {
        auto* h = std::exchange(head_, nullptr);
        tail_ = nullptr;
        while (h)
        {
            auto* n = h;
            h = n->next;
            n->next = nullptr;
            work_item{n}.reset();
        }
    }
};

// ============================================================
// coro_chain - RAII handle for suspended coroutine chains
// ============================================================

class [[nodiscard]] coro_chain : public work_item
{
    friend class chain_state;

    explicit coro_chain(chain_state* state) noexcept;
    chain_state* state() const noexcept;

public:
    coro_chain() = default;
    coro_chain(coro_chain&& other) noexcept
        : work_item(std::move(other))
    {
    }

    coro_chain& operator=(coro_chain&& other) noexcept
    {
        work_item::operator=(std::move(other));
        return *this;
    }

    ~coro_chain() = default;

    coro_chain(coro_chain const&) = delete;
    coro_chain& operator=(coro_chain const&) = delete;

    void resume();
    void operator()() { resume(); }
    void post();
    [[nodiscard]] std::coroutine_handle<> dispatch();
    [[nodiscard]] std::coroutine_handle<> release_handle() noexcept;
    [[nodiscard]] std::coroutine_handle<> handle() const noexcept;

    [[nodiscard]] void* release_address() noexcept
    {
        return std::exchange(node_, nullptr);
    }

    static coro_chain from_address(void* addr) noexcept;
};

// ============================================================
// Executor concept & executor_ref
// ============================================================

template<class E>
concept Executor =
    std::is_nothrow_copy_constructible_v<E> &&
    std::is_nothrow_move_constructible_v<E> &&
    requires(E const& ce, E const& ce2, coro_chain c, work_item w) {
        { ce == ce2 } noexcept -> std::convertible_to<bool>;
        { ce.context() } noexcept;
        requires std::is_lvalue_reference_v<decltype(ce.context())> &&
            std::derived_from<
                std::remove_reference_t<decltype(ce.context())>,
                execution_context>;
        { ce.on_work_started() } noexcept;
        { ce.on_work_finished() } noexcept;
        { ce.dispatch(std::move(c)) } -> std::same_as<std::coroutine_handle<>>;
        { ce.post(std::move(w)) };
    };

template<class X>
concept ExecutionContext =
    std::derived_from<X, execution_context> &&
    requires(X& x) {
        typename X::executor_type;
        requires Executor<typename X::executor_type>;
        { x.get_executor() } noexcept -> std::same_as<typename X::executor_type>;
    };

namespace detail {

#if defined(__cpp_rtti) && __cpp_rtti >= 199711L
using type_info = std::type_info;

template<typename T>
inline constexpr type_info const& type_id() noexcept
{
    return typeid(T);
}
#else
class type_info
{
    void const* id_;

    constexpr explicit type_info(void const* id) noexcept
        : id_(id)
    {
    }

    template<typename T>
    friend struct type_id_impl;

public:
    constexpr bool operator==(type_info const& rhs) const noexcept
    {
        return id_ == rhs.id_;
    }

    constexpr bool operator!=(type_info const& rhs) const noexcept
    {
        return id_ != rhs.id_;
    }
};

template<typename T>
struct type_id_impl
{
    inline static constexpr char tag{};
    inline static constexpr type_info value{&tag};
};

template<typename T>
inline constexpr type_info const& type_id() noexcept
{
    return type_id_impl<std::remove_cv_t<T>>::value;
}
#endif

struct executor_vtable
{
    execution_context& (*context)(void const*) noexcept;
    void (*on_work_started)(void const*) noexcept;
    void (*on_work_finished)(void const*) noexcept;
    void (*post)(void const*, work_item&&);
    std::coroutine_handle<> (*dispatch)(void const*, coro_chain&&);
    bool (*equals)(void const*, void const*) noexcept;
    detail::type_info const* type_id;
};

template<class Ex>
inline constexpr executor_vtable vtable_for = {
    [](void const* p) noexcept -> execution_context& {
        return const_cast<Ex*>(static_cast<Ex const*>(p))->context();
    },
    [](void const* p) noexcept {
        const_cast<Ex*>(static_cast<Ex const*>(p))->on_work_started();
    },
    [](void const* p) noexcept {
        const_cast<Ex*>(static_cast<Ex const*>(p))->on_work_finished();
    },
    [](void const* p, work_item&& w) {
        static_cast<Ex const*>(p)->post(std::move(w));
    },
    [](void const* p, coro_chain&& c) -> std::coroutine_handle<> {
        return static_cast<Ex const*>(p)->dispatch(std::move(c));
    },
    [](void const* a, void const* b) noexcept -> bool {
        return *static_cast<Ex const*>(a) == *static_cast<Ex const*>(b);
    },
    &detail::type_id<Ex>()
};

} // namespace detail

class executor_ref
{
    void const* ex_ = nullptr;
    detail::executor_vtable const* vt_ = nullptr;

public:
    executor_ref() = default;
    executor_ref(executor_ref const&) = default;
    executor_ref& operator=(executor_ref const&) = default;

#if defined(__GNUC__) && !defined(__clang__)
    template<class Ex,
        std::enable_if_t<!std::is_same_v<
            std::decay_t<Ex>, executor_ref>, int> = 0>
#else
    template<class Ex>
        requires (!std::same_as<std::decay_t<Ex>, executor_ref>)
#endif
    executor_ref(Ex const& ex) noexcept
        : ex_(&ex)
        , vt_(&detail::vtable_for<Ex>)
    {
    }

    explicit operator bool() const noexcept { return ex_ != nullptr; }

    execution_context& context() const noexcept { return vt_->context(ex_); }
    void on_work_started() const noexcept { vt_->on_work_started(ex_); }
    void on_work_finished() const noexcept { vt_->on_work_finished(ex_); }

    std::coroutine_handle<> dispatch(coro_chain&& c) const
    {
        assert(vt_ && vt_->dispatch);
        return vt_->dispatch(ex_, std::move(c));
    }

    void post(work_item&& w) const
    {
        vt_->post(ex_, std::move(w));
    }

    bool operator==(executor_ref const& other) const noexcept
    {
        if (ex_ == other.ex_)
            return true;
        if (vt_ == other.vt_)
            return vt_->equals(ex_, other.ex_);
        if (!vt_ || !other.vt_)
            return false;
        if (*vt_->type_id != *other.vt_->type_id)
            return false;
        return vt_->equals(ex_, other.ex_);
    }

    template<typename E>
    E const* target() const noexcept
    {
        if (vt_ && *vt_->type_id == detail::type_id<E>())
            return static_cast<E const*>(ex_);
        return nullptr;
    }

    template<typename E>
    E* target() noexcept
    {
        if (vt_ && *vt_->type_id == detail::type_id<E>())
            return const_cast<E*>(static_cast<E const*>(ex_));
        return nullptr;
    }
};

static_assert(Executor<executor_ref>);

// ============================================================
// chain_state & coro_chain inline methods
// ============================================================

class chain_state : public work_node
{
    friend class coro_chain;

    std::coroutine_handle<> leaf_;
    std::coroutine_handle<> root_;
    executor_ref ex_;
    std::pmr::memory_resource* alloc_ = nullptr;
    std::atomic<bool> unwinding_{false};

    static void do_resume(work_node* p)
    {
        static_cast<chain_state*>(p)->resume();
    }

    static void do_destroy(work_node* p) noexcept
    {
        static_cast<chain_state*>(p)->abandon();
    }

public:
    chain_state() noexcept
        : work_node{&do_resume, &do_destroy, nullptr}
    {
    }

    chain_state(chain_state const&) = delete;
    chain_state& operator=(chain_state const&) = delete;

    void bind(
        std::coroutine_handle<> root,
        executor_ref ex,
        std::pmr::memory_resource* alloc = nullptr) noexcept
    {
        root_ = root;
        leaf_ = root;
        ex_ = ex;
        alloc_ = alloc;
    }

    void set_leaf(
        std::coroutine_handle<> leaf,
        std::pmr::memory_resource* alloc = nullptr) noexcept
    {
        leaf_ = leaf;
        alloc_ = alloc;
    }

    std::coroutine_handle<> handle() const noexcept { return leaf_; }
    bool abandoned() const noexcept { return unwinding_.load(std::memory_order_acquire); }

    void resume()
    {
        auto*& slot = detail::tls_frame_allocator();
        auto* const saved = slot;
        if (saved != alloc_)
            slot = alloc_;
        try
        {
            leaf_.resume();
        }
        catch (...)
        {
            slot = saved;
            throw;
        }
        slot = saved;
    }

    void post(coro_chain&& c)
    {
        assert(static_cast<bool>(ex_));
        auto ex = ex_;
        ex.post(std::move(c));
    }

    std::coroutine_handle<> dispatch(coro_chain&& c)
    {
        assert(static_cast<bool>(ex_));
        auto ex = ex_;
        return ex.dispatch(std::move(c));
    }

    void abandon() noexcept
    {
        if (!unwinding_.exchange(true, std::memory_order_acq_rel) &&
            ex_ && !ex_.context().is_shutdown())
        {
            leaf_ = root_;
            alloc_ = nullptr;
            auto ex = ex_;
            ex.post(coro_chain{this});
        }
        else if (root_)
        {
            std::exchange(root_, nullptr).destroy();
        }
    }
};

inline coro_chain::coro_chain(chain_state* state) noexcept
    : work_item(static_cast<work_node*>(state))
{
}

inline chain_state* coro_chain::state() const noexcept
{
    return static_cast<chain_state*>(node_);
}

inline void coro_chain::resume()
{
    assert(node_);
    static_cast<chain_state*>(std::exchange(node_, nullptr))->resume();
}

inline void coro_chain::post()
{
    assert(node_);
    state()->post(std::move(*this));
}

inline std::coroutine_handle<> coro_chain::dispatch()
{
    assert(node_);
    return state()->dispatch(std::move(*this));
}

inline std::coroutine_handle<> coro_chain::release_handle() noexcept
{
    if (auto* n = std::exchange(node_, nullptr))
        return static_cast<chain_state*>(n)->handle();
    return {};
}

inline std::coroutine_handle<> coro_chain::handle() const noexcept
{
    return node_ ? state()->handle() : std::coroutine_handle<>{};
}

inline coro_chain coro_chain::from_address(void* addr) noexcept
{
    return coro_chain{static_cast<chain_state*>(addr)};
}

// ============================================================
// await_context - execution environment
// ============================================================

struct await_context
{
    executor_ref executor;
    std::stop_token stop_token;
    std::pmr::memory_resource* frame_allocator = nullptr;
    chain_state* chain = nullptr;

    coro_chain park(std::coroutine_handle<> h) const noexcept
    {
        assert(chain);
        chain->set_leaf(h, frame_allocator);
        return coro_chain::from_address(chain);
    }

    bool is_unwinding() const noexcept
    {
        return chain && chain->abandoned();
    }
};

// ============================================================
// this_coro tags
// ============================================================

namespace this_coro {

struct environment_tag {};
struct executor_tag {};
struct stop_token_tag {};
struct frame_allocator_tag {};

inline constexpr environment_tag environment{};
inline constexpr executor_tag executor{};
inline constexpr stop_token_tag stop_token{};
inline constexpr frame_allocator_tag frame_allocator{};

} // namespace this_coro

// ============================================================
// ContextAwaitable & ContextRunnable concepts
// ============================================================

template<typename T>
concept AwaitSuspendResult =
    std::same_as<T, void> ||
    std::same_as<T, bool> ||
    std::same_as<T, std::coroutine_handle<>> ||
    requires(T h) {
        requires std::same_as<T, std::coroutine_handle<
            std::remove_reference_t<decltype(h.promise())>>>;
    };

template<typename A>
concept ContextAwaitable =
    std::is_object_v<A> &&
    std::move_constructible<A> &&
    requires(A a, std::coroutine_handle<> h, await_context const* env) {
        { a.await_ready() } -> std::same_as<bool>;
        { a.await_suspend(h, env) } -> AwaitSuspendResult;
        a.await_resume();
    };

template<typename T>
concept ContextRunnable =
    ContextAwaitable<T> &&
    requires { typename T::promise_type; } &&
    requires(T& t, T const& ct,
             typename T::promise_type const& cp,
             typename T::promise_type& p) {
        { ct.handle() } noexcept
            -> std::same_as<std::coroutine_handle<typename T::promise_type>>;
        { cp.exception() } noexcept -> std::same_as<std::exception_ptr>;
        { t.release() } noexcept;
        { p.set_continuation(std::coroutine_handle<>{}) } noexcept;
        { p.set_environment(static_cast<await_context const*>(nullptr)) } noexcept;
    } &&
    (std::is_void_v<decltype(std::declval<T&>().await_resume())> ||
     requires(typename T::promise_type& p) {
         p.result();
     });

// ============================================================
// context_awaitable_promise_base, root_promise_base & root_work_base
// ============================================================

namespace detail {

inline constexpr std::size_t frame_alignment =
#ifdef __STDCPP_DEFAULT_NEW_ALIGNMENT__
    __STDCPP_DEFAULT_NEW_ALIGNMENT__ > alignof(std::max_align_t)
        ? __STDCPP_DEFAULT_NEW_ALIGNMENT__
        : alignof(std::max_align_t);
#else
    alignof(std::max_align_t);
#endif

template<class A, class P>
struct context_awaiter
{
    A a_;
    P* p_;

    bool await_ready() noexcept
    {
        return a_.await_ready();
    }

    template<class Promise>
    auto await_suspend(std::coroutine_handle<Promise> h) noexcept
    {
        return a_.await_suspend(h, p_->environment());
    }

    decltype(auto) await_resume()
    {
        set_current_frame_allocator(p_->environment()->frame_allocator);
        return a_.await_resume();
    }
};

template<class Decayed, class PromiseBase>
struct root_awaiter
{
    context_awaiter<Decayed, PromiseBase> inner_;
    PromiseBase* p_;

    bool await_ready() noexcept
    {
        return inner_.await_ready();
    }

    template<class Promise>
    auto await_suspend(std::coroutine_handle<Promise> h) noexcept
    {
        return inner_.await_suspend(h);
    }

    auto await_resume()
    {
        using R = decltype(inner_.await_resume());
        bool const unwinding = p_->chain_unwound();
        if constexpr (std::is_void_v<R>)
        {
            if (unwinding)
            {
                set_current_frame_allocator(
                    p_->environment()->frame_allocator);
                return false;
            }
            inner_.await_resume();
            return true;
        }
        else if constexpr (std::is_lvalue_reference_v<R>)
        {
            using Ref = std::reference_wrapper<std::remove_reference_t<R>>;
            if (unwinding)
            {
                set_current_frame_allocator(
                    p_->environment()->frame_allocator);
                return std::optional<Ref>();
            }
            return std::optional<Ref>(inner_.await_resume());
        }
        else
        {
            using V = std::remove_cvref_t<R>;
            if (unwinding)
            {
                set_current_frame_allocator(
                    p_->environment()->frame_allocator);
                return std::optional<V>();
            }
            return std::optional<V>(inner_.await_resume());
        }
    }
};

template<typename Awaitable>
std::coroutine_handle<> call_await_suspend(
    Awaitable* a,
    std::coroutine_handle<> h,
    await_context const* env)
{
    using R = decltype(a->await_suspend(h, env));
    if constexpr (std::is_void_v<R>)
    {
        a->await_suspend(h, env);
        return std::noop_coroutine();
    }
    else if constexpr (std::is_same_v<R, bool>)
    {
        if (a->await_suspend(h, env))
            return std::noop_coroutine();
        return h;
    }
    else
    {
        return a->await_suspend(h, env);
    }
}

} // namespace detail

template<typename Derived>
class context_awaitable_promise_base
{
    await_context const* env_ = nullptr;
    mutable std::coroutine_handle<> cont_{std::noop_coroutine()};

public:
    static void* operator new(std::size_t size)
    {
        if (size > (std::numeric_limits<std::size_t>::max)() -
                sizeof(std::pmr::memory_resource*))
            throw std::bad_alloc();

        auto* mr = get_current_frame_allocator();
        if (!mr)
            mr = std::pmr::get_default_resource();

        auto total = size + sizeof(std::pmr::memory_resource*);
        void* raw = mr->allocate(total, detail::frame_alignment);
        std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
        return raw;
    }

    static void operator delete(void* ptr, std::size_t size) noexcept
    {
        if (!ptr)
            return;

        std::pmr::memory_resource* mr;
        std::memcpy(&mr, static_cast<char*>(ptr) + size, sizeof(mr));
        auto total = size + sizeof(std::pmr::memory_resource*);
        mr->deallocate(ptr, total, detail::frame_alignment);
    }

    void set_continuation(std::coroutine_handle<> cont) noexcept { cont_ = cont; }

    std::coroutine_handle<> continuation() const noexcept
    {
        return std::exchange(cont_, std::noop_coroutine());
    }

    void set_environment(await_context const* env) noexcept { env_ = env; }

    await_context const* environment() const noexcept
    {
        assert(env_);
        return env_;
    }

    template<typename A>
    decltype(auto) transform_awaitable(A&& a)
    {
        if constexpr (ContextAwaitable<std::decay_t<A>>)
            return detail::context_awaiter<
                std::decay_t<A>, context_awaitable_promise_base>{
                std::forward<A>(a), this};
        else
            return std::forward<A>(a);
    }

    template<typename T>
    decltype(auto) await_transform(T&& t)
    {
        using Tag = std::decay_t<T>;

        if constexpr (std::is_same_v<Tag, this_coro::environment_tag>)
        {
            assert(env_);
            struct awaiter
            {
                await_context const* env_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                await_context const* await_resume() const noexcept { return env_; }
            };
            return awaiter{env_};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::executor_tag>)
        {
            assert(env_);
            struct awaiter
            {
                executor_ref executor_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                executor_ref await_resume() const noexcept { return executor_; }
            };
            return awaiter{env_->executor};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::stop_token_tag>)
        {
            assert(env_);
            struct awaiter
            {
                std::stop_token token_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                std::stop_token await_resume() const noexcept { return token_; }
            };
            return awaiter{env_->stop_token};
        }
        else if constexpr (std::is_same_v<Tag, this_coro::frame_allocator_tag>)
        {
            assert(env_);
            struct awaiter
            {
                std::pmr::memory_resource* frame_allocator_;
                bool await_ready() const noexcept { return true; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                std::pmr::memory_resource* await_resume() const noexcept { return frame_allocator_; }
            };
            return awaiter{env_->frame_allocator};
        }
        else
        {
            return static_cast<Derived*>(this)->transform_awaitable(std::forward<T>(t));
        }
    }
};

template<typename Derived>
class root_promise_base : public context_awaitable_promise_base<Derived>
{
protected:
    chain_state chain_;
    await_context env_;

public:
    void bind_chain(
        std::coroutine_handle<> self,
        executor_ref ex,
        std::stop_token st = {},
        std::pmr::memory_resource* alloc = nullptr) noexcept
    {
        env_ = await_context{ex, std::move(st), alloc, &chain_};
        chain_.bind(self, env_.executor, alloc);
        this->set_environment(&env_);
    }

    bool chain_unwound() const noexcept { return chain_.abandoned(); }
    chain_state& state() noexcept { return chain_; }

    template<typename A>
    decltype(auto) transform_awaitable(A&& a)
    {
        using Decayed = std::decay_t<A>;
        if constexpr (ContextAwaitable<Decayed>)
        {
            return detail::root_awaiter<Decayed, root_promise_base>{
                detail::context_awaiter<Decayed, root_promise_base>{
                    std::forward<A>(a), this},
                this};
        }
        else
        {
            return std::forward<A>(a);
        }
    }
};

template<typename Derived>
class root_work_base : private frame_cb
{
    static void do_resume(frame_cb* p)
    {
        auto* self = static_cast<Derived*>(static_cast<root_work_base*>(p));
        if (self->chain_.abandoned())
            self->on_abandon();
        else
            self->on_resume();
    }

    static void do_destroy(frame_cb* p) noexcept
    {
        static_cast<Derived*>(static_cast<root_work_base*>(p))->on_abandon();
    }

protected:
    chain_state chain_;
    await_context env_;

public:
    root_work_base() noexcept
        : frame_cb(frame_cb_target<&do_resume, &do_destroy>{})
    {
    }

    root_work_base(root_work_base const&) = delete;
    root_work_base& operator=(root_work_base const&) = delete;

    std::coroutine_handle<> bind_chain(
        executor_ref ex,
        std::stop_token st = {},
        std::pmr::memory_resource* alloc = nullptr) noexcept
    {
        env_ = await_context{ex, std::move(st), alloc, &chain_};
        auto h = this->handle();
        chain_.bind(h, env_.executor, alloc);
        return h;
    }

    bool chain_unwound() const noexcept { return chain_.abandoned(); }
};

// ============================================================
// task<T> - lazy coroutine task satisfying ContextRunnable
// ============================================================

namespace detail {

template<typename T>
struct task_return_base
{
    std::optional<T> result_;

    template<typename U = T>
        requires std::convertible_to<U, T> && std::constructible_from<T, U>
    void return_value(U&& value) noexcept(std::is_nothrow_constructible_v<T, U>)
    {
        result_.emplace(std::forward<U>(value));
    }

    T&& result() noexcept
    {
        assert(result_.has_value());
        return std::move(*result_);
    }
};

template<>
struct task_return_base<void>
{
    void return_void() noexcept {}
};

} // namespace detail

template<typename T = void>
struct [[nodiscard]] task
{
    static_assert(
        (!std::is_const_v<T> && !std::is_volatile_v<T>) &&
            (std::is_void_v<T> || std::is_object_v<T>),
        "task<T> requires void or a cv-unqualified object type");

    struct promise_type
        : context_awaitable_promise_base<promise_type>
        , detail::task_return_base<T>
    {
        std::exception_ptr ep_;

        std::exception_ptr exception() const noexcept { return ep_; }

        task get_return_object() noexcept
        {
            return task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }

        auto initial_suspend() noexcept
        {
            struct awaiter
            {
                promise_type* p_;
                bool await_ready() const noexcept { return false; }
                void await_suspend(std::coroutine_handle<>) const noexcept {}
                void await_resume() const noexcept
                {
                    set_current_frame_allocator(p_->environment()->frame_allocator);
                }
            };
            return awaiter{this};
        }

        auto final_suspend() noexcept
        {
            struct awaiter
            {
                promise_type* p_;
                bool await_ready() const noexcept { return false; }
                std::coroutine_handle<> await_suspend(std::coroutine_handle<>) const noexcept
                {
                    return p_->continuation();
                }
                void await_resume() const noexcept {}
            };
            return awaiter{this};
        }

        void unhandled_exception() noexcept { ep_ = std::current_exception(); }

        template<class Awaitable>
        auto transform_awaitable(Awaitable&& a)
        {
            using A = std::decay_t<Awaitable>;
            if constexpr (ContextAwaitable<A>)
                return detail::context_awaiter<A, promise_type>{
                    std::forward<Awaitable>(a), this};
            else
                static_assert(ContextAwaitable<A>, "requires ContextAwaitable");
        }
    };

    std::coroutine_handle<promise_type> h_;

    ~task()
    {
        if (h_)
            h_.destroy();
    }

    bool await_ready() const noexcept { return false; }

    auto await_resume()
    {
        assert(h_);
        if (h_.promise().ep_)
            std::rethrow_exception(h_.promise().ep_);
        if constexpr (!std::is_void_v<T>)
        {
            assert(h_.promise().result_.has_value());
            return std::move(*h_.promise().result_);
        }
    }

    std::coroutine_handle<> await_suspend(
        std::coroutine_handle<> cont,
        await_context const* env) noexcept
    {
        assert(h_ && !h_.done());
        h_.promise().set_continuation(cont);
        h_.promise().set_environment(env);
        return h_;
    }

    std::coroutine_handle<promise_type> handle() const noexcept { return h_; }
    void release() noexcept { h_ = nullptr; }

    task(task const&) = delete;
    task& operator=(task const&) = delete;

    task(task&& other) noexcept
        : h_(std::exchange(other.h_, nullptr))
    {
    }

    task& operator=(task&& other) noexcept
    {
        if (this != &other)
        {
            auto const next = std::exchange(other.h_, nullptr);
            if (h_)
                h_.destroy();
            h_ = next;
        }
        return *this;
    }

private:
    explicit task(std::coroutine_handle<promise_type> h) noexcept
        : h_(h)
    {
    }
};

// ============================================================
// Concept satisfaction checks
// ============================================================

static_assert(ContextAwaitable<task<int>>);
static_assert(ContextRunnable<task<int>>);
static_assert(ContextAwaitable<task<>>);
static_assert(ContextRunnable<task<>>);

// ============================================================
// inline_executor - trivial synchronous executor for demo
// ============================================================

struct inline_executor;

struct inline_context : execution_context
{
    using executor_type = inline_executor;
    inline_executor get_executor() noexcept;
    void stop() noexcept { shutdown(); }
};

struct inline_executor
{
    inline_context* ctx_ = nullptr;

    execution_context& context() const noexcept { return *ctx_; }
    void on_work_started() const noexcept {}
    void on_work_finished() const noexcept {}

    std::coroutine_handle<> dispatch(coro_chain&& c) const
    {
        if (ctx_->is_shutdown())
        {
            c.reset();
            return std::noop_coroutine();
        }
        return c.release_handle();
    }

    void post(work_item&& w) const
    {
        if (ctx_->is_shutdown())
        {
            w.reset();
            return;
        }
        w.resume();
    }

    bool operator==(inline_executor const& other) const noexcept
    {
        return ctx_ == other.ctx_;
    }
};

inline inline_executor inline_context::get_executor() noexcept
{
    return inline_executor{this};
}

static_assert(Executor<inline_executor>);
static_assert(ExecutionContext<inline_context>);

// ============================================================
// Minimal run_sync - synchronous launcher for demonstration
// ============================================================

template<Executor Ex, ContextRunnable Task>
auto run_sync(Ex ex, std::stop_token token, Task t)
{
    using R = decltype(t.await_resume());
    struct runner : root_work_base<runner>
    {
        Ex ex_;
        Task task_;
        bool done_ = false;
        bool abandoned_ = false;

        runner(Ex e, Task t_in) noexcept
            : ex_(std::move(e))
            , task_(std::move(t_in))
        {
        }

        void start(std::stop_token st)
        {
            auto* alloc = ex_.context().get_frame_allocator();
            auto root_h = this->bind_chain(
                executor_ref(ex_), std::move(st), alloc);
            auto h = task_.handle();
            h.promise().set_continuation(root_h);
            h.promise().set_environment(&this->env_);
            safe_resume(h);
        }

        void on_resume() noexcept { done_ = true; }
        void on_abandon() noexcept
        {
            abandoned_ = true;
            Task dead(std::move(task_));
        }
    } r(std::move(ex), std::move(t));

    r.start(std::move(token));
    assert(r.done_ || r.abandoned_);
    if (r.abandoned_)
        throw std::runtime_error("run_sync: task abandoned");
    if (auto ep = r.task_.handle().promise().exception())
        std::rethrow_exception(ep);
    if constexpr (!std::is_void_v<R>)
        return r.task_.handle().promise().result();
}

template<Executor Ex, ContextRunnable Task>
auto run_sync(Ex ex, Task t)
{
    return run_sync(std::move(ex), std::stop_token{}, std::move(t));
}

// ============================================================
// Demo: ContextAwaitable + work_queue + root_work_base
// ============================================================

struct immediate_value
{
    int value_;

    bool await_ready() const noexcept { return true; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<>, await_context const*)
    {
        return std::noop_coroutine();
    }
    int await_resume() const noexcept { return value_; }
};

static_assert(ContextAwaitable<immediate_value>);

task<int> compute(int x)
{
    auto env = co_await this_coro::environment;
    std::printf("  compute(%d): has executor=%s, stop_possible=%s\n",
        x,
        env->executor ? "yes" : "no",
        env->stop_token.stop_possible() ? "yes" : "no");

    int v = co_await immediate_value{x * 10};
    co_return v + 1;
}

task<int> parent_task()
{
    auto ex = co_await this_coro::executor;
    auto alloc = co_await this_coro::frame_allocator;
    std::printf("parent_task: has executor=%s, custom_alloc=%s\n",
        ex ? "yes" : "no",
        alloc ? "yes" : "no");

    int a = co_await compute(3);
    int b = co_await compute(7);
    co_return a + b;
}

task<> void_task()
{
    auto token = co_await this_coro::stop_token;
    std::printf("void_task: stop_requested=%s\n",
        token.stop_requested() ? "yes" : "no");
    co_return;
}

// Non-coroutine callback node queued in work_queue alongside coro_chains
struct callback_node : work_node
{
    int id;
    static void do_resume(work_node* p)
    {
        std::printf("callback_node(%d): resumed from work_queue\n",
            static_cast<callback_node*>(p)->id);
    }
    static void do_destroy(work_node*) noexcept {}

    explicit callback_node(int i) noexcept
        : work_node{&do_resume, &do_destroy, nullptr}
        , id(i)
    {
    }
};

struct default_bridge_error
{
    [[noreturn]] void operator()(std::exception_ptr) const noexcept
    {
        std::terminate();
    }
};

// Non-coroutine root awaiting a ContextAwaitable via root_work_base (zero trampoline frame)
template<Executor Ex, ContextAwaitable Aw, class Callback,
         class ErrorCallback = default_bridge_error>
struct callback_bridge
    : root_work_base<callback_bridge<Ex, Aw, Callback, ErrorCallback>>
{
    Ex ex_;
    std::optional<Aw> aw_;
    Callback cb_;
    ErrorCallback err_cb_;

    callback_bridge(Ex ex, Aw aw, Callback cb, ErrorCallback err_cb = {})
        : ex_(std::move(ex))
        , aw_(std::move(aw))
        , cb_(std::move(cb))
        , err_cb_(std::move(err_cb))
    {
    }

    void start()
    {
        auto* alloc = ex_.context().get_frame_allocator();
        auto h = this->bind_chain(executor_ref(ex_), {}, alloc);
        if (aw_->await_ready())
        {
            on_resume();
            return;
        }
        auto next = detail::call_await_suspend(&*aw_, h, &this->env_);
        if (next != std::noop_coroutine())
            safe_resume(next);
    }

    void on_resume() noexcept
    {
        using R = decltype(aw_->await_resume());
        set_current_frame_allocator(nullptr);
        try
        {
            if constexpr (std::is_void_v<R>)
            {
                aw_->await_resume();
                aw_.reset();
                cb_();
            }
            else
            {
                decltype(auto) v = aw_->await_resume();
                auto val = std::forward<R>(v);
                aw_.reset();
                cb_(std::move(val));
            }
        }
        catch (...)
        {
            aw_.reset();
            try
            {
                err_cb_(std::current_exception());
            }
            catch (...)
            {
                std::terminate();
            }
        }
    }

    void on_abandon() noexcept
    {
        aw_.reset();
    }
};

// Dynamic structured concurrency scope built directly on root_work_base & coro_chain
class counting_scope
{
    std::atomic<std::size_t> count_{1};
    std::atomic<bool> spawned_{false};
    std::atomic<bool> has_ep_{false};
    std::atomic<bool> lost_{false};
    std::exception_ptr ep_;
    std::stop_source stop_;
    coro_chain joiner_;

    template<Executor Ex, ContextRunnable Task>
    struct branch final : root_work_base<branch<Ex, Task>>
    {
        counting_scope* scope_;
        std::pmr::memory_resource* mr_;
        Ex ex_;
        Task task_;

        branch(counting_scope* s, std::pmr::memory_resource* mr, Ex ex, Task t)
            : scope_(s), mr_(mr), ex_(std::move(ex)), task_(std::move(t))
        {
        }

        void start()
        {
            Ex local_ex = ex_;
            executor_ref ex_ref(ex_);
            auto root_h = this->bind_chain(
                ex_ref, scope_->stop_.get_token(), mr_);
            auto task_h = task_.handle();
            task_h.promise().set_continuation(root_h);
            task_h.promise().set_environment(&this->env_);
            coro_chain c = this->env_.park(task_h);
            try {
                local_ex.post(std::move(c));
            } catch (...) {
                std::ignore = c.release();
                {
                    Task dead(std::move(task_));
                }
                std::pmr::polymorphic_allocator<>(mr_).delete_object(this);
                scope_->count_.fetch_sub(1, std::memory_order_relaxed);
                throw;
            }
        }

        void on_resume() noexcept
        {
            if (auto e = task_.handle().promise().exception())
                scope_->on_exception(e);
            finish(false);
        }

        void on_abandon() noexcept
        {
            {
                Task dead(std::move(task_)); // unwinds c -> b -> a while chain_ and env_ are live
            }
            finish(true);
        }

        void finish(bool abandoned) noexcept
        {
            auto* s = scope_;
            auto* mr = mr_;
            std::pmr::polymorphic_allocator<>(mr).delete_object(this);
            s->on_branch_done(abandoned);
        }
    };

    void on_exception(std::exception_ptr e) noexcept
    {
        if (!has_ep_.exchange(true, std::memory_order_acq_rel))
            ep_ = std::move(e);
        stop_.request_stop();
    }

    void on_branch_done(bool abandoned) noexcept
    {
        if (abandoned)
            lost_.store(true, std::memory_order_relaxed);
        if (count_.fetch_sub(1, std::memory_order_acq_rel) == 1)
        {
            auto j = std::move(joiner_);
            if (lost_.load(std::memory_order_relaxed))
                j.reset();
            else
                j.post();
        }
    }

public:
    ~counting_scope()
    {
        if ((spawned_.load(std::memory_order_acquire) &&
             count_.load(std::memory_order_acquire) != 0) || joiner_)
            std::terminate();
    }

    void request_stop() noexcept { stop_.request_stop(); }

    template<Executor Ex, ContextRunnable Task>
    void spawn(Ex ex, Task t)
    {
        auto* mr = get_current_frame_allocator();
        if (!mr)
            mr = std::pmr::get_default_resource();
        auto* b = std::pmr::polymorphic_allocator<>(mr)
            .new_object<branch<Ex, Task>>(this, mr, std::move(ex), std::move(t));
        count_.fetch_add(1, std::memory_order_relaxed);
        b->start();
        spawned_.store(true, std::memory_order_release);
    }

    auto join() noexcept
    {
        struct awaiter
        {
            counting_scope* s_;
            bool await_ready() const noexcept { return false; }
            std::coroutine_handle<> await_suspend(
                std::coroutine_handle<> h, await_context const* env) noexcept
            {
                assert(env);
                s_->joiner_ = env->park(h);
                if (s_->count_.fetch_sub(1, std::memory_order_acq_rel) == 1)
                {
                    auto j = std::move(s_->joiner_);
                    if (s_->lost_.load(std::memory_order_relaxed))
                    {
                        j.reset();
                        return std::noop_coroutine();
                    }
                    return j.release_handle();
                }
                return std::noop_coroutine();
            }
            void await_resume()
            {
                if (s_->ep_)
                    std::rethrow_exception(s_->ep_);
            }
        };
        return awaiter{this};
    }
};

task<int> scope_demo(inline_executor ex)
{
    std::atomic<int> sum{0};
    counting_scope scope;
    scope.spawn(ex, [](std::atomic<int>& total, int v) -> task<> {
        total.fetch_add(co_await compute(v), std::memory_order_relaxed);
    }(sum, 2));
    scope.spawn(ex, [](std::atomic<int>& total, int v) -> task<> {
        total.fetch_add(co_await compute(v), std::memory_order_relaxed);
    }(sum, 4));
    co_await scope.join();
    co_return sum.load(std::memory_order_relaxed);
}

int main()
{
    inline_context ctx;
    auto ex = ctx.get_executor();

    std::printf("--- Running parent_task ---\n");
    int result = run_sync(ex, parent_task());
    std::printf("result = %d\n\n", result);

    std::printf("--- Running void_task with stop token ---\n");
    std::stop_source source;
    run_sync(ex, source.get_token(), void_task());

    std::printf("--- Running void_task with stop requested ---\n");
    source.request_stop();
    run_sync(ex, source.get_token(), void_task());

    std::printf("\n--- Running work_queue with callback_node ---\n");
    callback_node cb_node{42};
    work_queue q;
    q.push(&cb_node);
    while (auto item = q.pop())
        item.resume();

    std::printf("\n--- Running root_work_base callback_bridge ---\n");
    callback_bridge bridge(ctx.get_executor(), compute(5), [](int v) {
        std::printf("callback_bridge received: %d\n", v);
    });
    bridge.start();

    callback_bridge void_bridge(ctx.get_executor(), void_task(), []() {
        std::printf("callback_bridge void_task completed\n");
    });
    void_bridge.start();

    std::printf("\n--- Running counting_scope ---\n");
    int scope_sum = run_sync(ex, scope_demo(ex));
    std::printf("counting_scope sum = %d\n", scope_sum);

    std::printf("\nAll concept checks passed. Protocol works.\n");
    return 0;
}

} // namespace capy

int main() { return capy::main(); }

