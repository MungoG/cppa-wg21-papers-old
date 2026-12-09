// ContextAwaitable Protocol - Self-Contained Compiler Explorer Demo
//
// Inlined from Capy (https://github.com/cppalliance/capy)
// Copyright (c) 2025-2026 Vinnie Falco (vinnie.falco@gmail.com)
// Distributed under the Boost Software License, Version 1.0.
//
// Compile standalone with: -std=c++20 -pthread
// Or with NVIDIA/stdexec:  -std=c++23 -pthread -isystem <stdexec>/include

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
#include <memory>
#include <memory_resource>
#include <mutex>
#include <new>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <stop_token>
#include <system_error>
#include <tuple>
#include <type_traits>
#if defined(__cpp_rtti) && __cpp_rtti >= 199711L
#include <typeinfo>
#endif
#include <utility>
#include <variant>
#include <vector>

#if __has_include(<stdexec/execution.hpp>) && __cplusplus >= 202302L
#define CAPY_DEMO_HAS_STDEXEC 1
#include <stdexec/execution.hpp>
namespace std {
using stdexec::get_allocator;
using stdexec::get_stop_token;
namespace this_thread {
using stdexec::sync_wait;
} // namespace this_thread
namespace execution {
using stdexec::completion_signatures;
using stdexec::connect;
using stdexec::forwarding_query_t;
using stdexec::get_env;
using stdexec::get_scheduler;
using stdexec::never_stop_token;
using stdexec::operation_state_tag;
using stdexec::receiver_tag;
using stdexec::schedule;
using stdexec::sender;
using stdexec::sender_tag;
using stdexec::set_error;
using stdexec::set_error_t;
using stdexec::set_stopped;
using stdexec::set_stopped_t;
using stdexec::set_value;
using stdexec::set_value_t;
using stdexec::start;
using stdexec::stop_callback_for_t;
using stdexec::stoppable_token;
using stdexec::then;
using stdexec::unstoppable_token;
} // namespace execution
} // namespace std
#else
#define CAPY_DEMO_HAS_STDEXEC 0
// Minimal self-contained C++20 sender subset for standalone compilation
// (e.g. Compiler Explorer -std=c++20 without external headers).
namespace std {

struct get_allocator_t {
    template<class Env>
        requires requires(Env const& e) { e.query(std::declval<get_allocator_t>()); }
    constexpr auto operator()(Env const& e) const noexcept {
        return e.query(*this);
    }
};
inline constexpr get_allocator_t get_allocator{};

struct get_stop_token_t {
    template<class Env>
        requires requires(Env const& e) { e.query(std::declval<get_stop_token_t>()); }
    constexpr auto operator()(Env const& e) const noexcept {
        return e.query(*this);
    }
};
inline constexpr get_stop_token_t get_stop_token{};

struct never_stop_token {
    struct callback_type {
        template<class F>
        explicit callback_type(never_stop_token, F&&) noexcept {}
    };
    static constexpr bool stop_requested() noexcept { return false; }
    static constexpr bool stop_possible() noexcept { return false; }
    bool operator==(never_stop_token const&) const noexcept = default;
};

namespace execution {

struct forwarding_query_t {};
struct sender_tag {};
struct receiver_tag {};
struct operation_state_tag {};

struct set_value_t {
    template<class R, class... Vs>
    void operator()(R&& r, Vs&&... vs) const noexcept {
        std::forward<R>(r).set_value(std::forward<Vs>(vs)...);
    }
};
struct set_error_t {
    template<class R, class E>
    void operator()(R&& r, E&& e) const noexcept {
        std::forward<R>(r).set_error(std::forward<E>(e));
    }
};
struct set_stopped_t {
    template<class R>
    void operator()(R&& r) const noexcept {
        std::forward<R>(r).set_stopped();
    }
};
inline constexpr set_value_t set_value{};
inline constexpr set_error_t set_error{};
inline constexpr set_stopped_t set_stopped{};

template<class... Sigs>
struct completion_signatures {};

struct empty_env {};

struct get_env_t {
    template<class T>
    constexpr auto operator()(T const& t) const noexcept {
        if constexpr (requires { t.get_env(); })
            return t.get_env();
        else
            return empty_env{};
    }
};
inline constexpr get_env_t get_env{};

struct get_scheduler_t : forwarding_query_t {
    template<class Env>
        requires requires(Env const& e) { e.query(std::declval<get_scheduler_t>()); }
    constexpr auto operator()(Env const& e) const noexcept {
        return e.query(*this);
    }
};
inline constexpr get_scheduler_t get_scheduler{};

template<class S>
concept sender =
    std::move_constructible<std::remove_cvref_t<S>> &&
    requires {
        typename std::remove_cvref_t<S>::sender_concept;
        requires std::derived_from<
            typename std::remove_cvref_t<S>::sender_concept,
            sender_tag>;
    };

struct connect_t {
    template<sender S, class R>
    constexpr auto operator()(S&& s, R&& r) const {
        return std::forward<S>(s).connect(std::forward<R>(r));
    }
};
inline constexpr connect_t connect{};

struct start_t {
    template<class Op>
    constexpr void operator()(Op& op) const noexcept {
        op.start();
    }
};
inline constexpr start_t start{};

struct schedule_t {
    template<class Sch>
    constexpr auto operator()(Sch&& sch) const {
        return std::forward<Sch>(sch).schedule();
    }
};
inline constexpr schedule_t schedule{};

template<sender S, class F>
struct then_sender {
    using sender_concept = sender_tag;
    S sndr_;
    F fn_;

    template<class R>
    struct rcvr {
        using receiver_concept = receiver_tag;
        R out_;
        F fn_;
        auto get_env() const noexcept { return std::execution::get_env(out_); }
        template<class... Vs>
        void set_value(Vs&&... vs) && noexcept {
            try {
                if constexpr (std::is_void_v<std::invoke_result_t<F, Vs...>>) {
                    std::invoke(std::move(fn_), std::forward<Vs>(vs)...);
                    std::execution::set_value(std::move(out_));
                } else {
                    std::execution::set_value(
                        std::move(out_),
                        std::invoke(std::move(fn_), std::forward<Vs>(vs)...));
                }
            } catch (...) {
                std::execution::set_error(
                    std::move(out_), std::current_exception());
            }
        }
        template<class E>
        void set_error(E&& e) && noexcept {
            std::execution::set_error(std::move(out_), std::forward<E>(e));
        }
        void set_stopped() && noexcept {
            std::execution::set_stopped(std::move(out_));
        }
    };

    template<class R>
    auto connect(R r) && {
        return std::execution::connect(
            std::move(sndr_), rcvr<R>{std::move(r), std::move(fn_)});
    }
};

template<sender S, class F>
auto then(S&& s, F&& f) {
    return then_sender<std::decay_t<S>, std::decay_t<F>>{
        std::forward<S>(s), std::forward<F>(f)};
}

struct mini_loop {
    struct task_base {
        void (*run)(task_base*) noexcept;
        task_base* next = nullptr;
    };
    task_base* head = nullptr;
    task_base* tail = nullptr;

    void push(task_base* t) noexcept {
        t->next = nullptr;
        if (tail) tail->next = t;
        else head = t;
        tail = t;
    }

    void drain() noexcept {
        while (head) {
            auto* t = head;
            head = head->next;
            if (!head) tail = nullptr;
            t->run(t);
        }
    }

    struct scheduler {
        mini_loop* loop;
        bool operator==(scheduler const&) const noexcept = default;

        struct sched_sender {
            using sender_concept = sender_tag;
            mini_loop* loop;

            template<class R>
            struct op : task_base {
                using operation_state_concept = operation_state_tag;
                mini_loop* loop;
                R rcvr;
                static void invoke(task_base* b) noexcept {
                    auto* self = static_cast<op*>(b);
                    std::execution::set_value(std::move(self->rcvr));
                }
                op(mini_loop* l, R r) : task_base{&invoke, nullptr}, loop(l), rcvr(std::move(r)) {}
                op(op&&) = delete;
                void start() noexcept { loop->push(this); }
            };

            template<class R>
            op<R> connect(R r) const { return op<R>(loop, std::move(r)); }
        };

        sched_sender schedule() const noexcept { return {loop}; }
    };

    scheduler get_scheduler() noexcept { return {this}; }
};

} // namespace execution

namespace this_thread {

template<execution::sender S>
auto sync_wait(S&& s) {
    execution::mini_loop loop;
    struct state_t {
        execution::mini_loop* loop;
        std::exception_ptr ep;
        bool stopped = false;
        std::optional<std::tuple<>> done;
    } st{&loop, {}, false, std::nullopt};

    struct env_t {
        execution::mini_loop* loop;
        auto query(execution::get_scheduler_t const&) const noexcept {
            return loop->get_scheduler();
        }
        auto query(std::get_stop_token_t const&) const noexcept {
            return std::stop_token{};
        }
    };

    struct rcvr_t {
        using receiver_concept [[maybe_unused]] = execution::receiver_tag;
        state_t* st;
        env_t get_env() const noexcept { return {st->loop}; }
        void set_value() && noexcept { st->done.emplace(); }
        void set_error(std::error_code ec) && noexcept {
            st->ep = std::make_exception_ptr(std::system_error(ec));
        }
        void set_error(std::exception_ptr ep) && noexcept { st->ep = ep; }
        void set_stopped() && noexcept { st->stopped = true; }
    };

    auto op = std::execution::connect(std::forward<S>(s), rcvr_t{&st});
    std::execution::start(op);
    loop.drain();
    if (st.ep) std::rethrow_exception(st.ep);
    return st.done;
}

} // namespace this_thread

} // namespace std
#endif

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

std::pmr::memory_resource*
get_current_frame_allocator() noexcept;

void
set_current_frame_allocator(
    std::pmr::memory_resource* mr) noexcept;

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
// Executor concept, executor_ref, & execution_context
// ============================================================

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

struct executor_vtable;

} // namespace detail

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

class executor_ref
{
    void const* ex_ = nullptr;
    detail::executor_vtable const* vt_ = nullptr;

public:
    executor_ref() = default;

    template<class Ex>
        requires (!std::same_as<std::decay_t<Ex>, executor_ref>)
    executor_ref(Ex const& ex) noexcept;

    explicit operator bool() const noexcept;
    execution_context& context() const noexcept;
    void on_work_started() const noexcept;
    void on_work_finished() const noexcept;
    std::coroutine_handle<> dispatch(coro_chain&& c) const;
    void post(work_item&& w) const;
    bool operator==(executor_ref const& other) const noexcept;
};

namespace detail {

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

template<class Ex>
    requires (!std::same_as<std::decay_t<Ex>, executor_ref>)
inline executor_ref::executor_ref(Ex const& ex) noexcept
    : ex_(&ex)
    , vt_(&detail::vtable_for<Ex>)
{
}

inline executor_ref::operator bool() const noexcept { return ex_ != nullptr; }

inline execution_context& executor_ref::context() const noexcept
{
    return vt_->context(ex_);
}

inline void executor_ref::on_work_started() const noexcept
{
    vt_->on_work_started(ex_);
}

inline void executor_ref::on_work_finished() const noexcept
{
    vt_->on_work_finished(ex_);
}

inline std::coroutine_handle<> executor_ref::dispatch(coro_chain&& c) const
{
    assert(vt_ && vt_->dispatch);
    return vt_->dispatch(ex_, std::move(c));
}

inline void executor_ref::post(work_item&& w) const
{
    vt_->post(ex_, std::move(w));
}

inline bool executor_ref::operator==(executor_ref const& other) const noexcept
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

class execution_context
{
public:
    class service
    {
    public:
        virtual ~service() = default;
    protected:
        service() = default;
        virtual void shutdown() = 0;
    };

    execution_context(execution_context const&) = delete;
    execution_context& operator=(execution_context const&) = delete;
    ~execution_context();
    execution_context();

    template<class T> T& use_service();
    template<class T, class... Args>
    T& make_service(Args&&... args);

    std::pmr::memory_resource* get_frame_allocator() const noexcept;
    void set_frame_allocator(std::pmr::memory_resource* mr) noexcept;
    bool is_shutdown() const noexcept;

protected:
    void shutdown() noexcept;
    void destroy() noexcept;
};

template<class X>
concept ExecutionContext =
    std::derived_from<X, execution_context> &&
    requires(X& x) {
        typename X::executor_type;
        requires Executor<typename X::executor_type>;
        { x.get_executor() } noexcept -> std::same_as<typename X::executor_type>;
    };

static_assert(Executor<executor_ref>);

namespace detail {

struct service_entry
{
    detail::type_info const* key = nullptr;
    std::unique_ptr<execution_context::service> ptr;
    void (*shut)(execution_context::service*) noexcept = nullptr;
};

struct context_impl
{
    mutable std::mutex mtx;
    std::atomic<bool> is_shut{false};
    std::pmr::memory_resource* frame_alloc = nullptr;
    std::vector<service_entry> services;
};

struct context_table
{
    std::mutex mtx;
    std::vector<std::pair<
        execution_context const*,
        std::unique_ptr<context_impl>>> entries;

    context_impl& create(execution_context const* key)
    {
        std::lock_guard<std::mutex> lk(mtx);
        entries.emplace_back(key, std::make_unique<context_impl>());
        return *entries.back().second;
    }

    context_impl* find(execution_context const* key) noexcept
    {
        std::lock_guard<std::mutex> lk(mtx);
        for (auto& kv : entries)
            if (kv.first == key)
                return kv.second.get();
        return nullptr;
    }

    void erase(execution_context const* key) noexcept
    {
        std::lock_guard<std::mutex> lk(mtx);
        for (auto it = entries.begin(); it != entries.end(); ++it)
        {
            if (it->first == key)
            {
                entries.erase(it);
                return;
            }
        }
    }
};

inline context_table& contexts() noexcept
{
    static context_table tbl;
    return tbl;
}

template<class T>
struct service_invoker : execution_context::service
{
    static void call_shutdown(execution_context::service* s) noexcept
    {
        struct accessor : execution_context::service
        {
            using execution_context::service::shutdown;
        };
        (s->*&accessor::shutdown)();
    }
};

} // namespace detail

inline execution_context::execution_context()
{
    detail::contexts().create(this);
}

inline execution_context::~execution_context()
{
    shutdown();
    destroy();
    detail::contexts().erase(this);
}

inline std::pmr::memory_resource*
execution_context::get_frame_allocator() const noexcept
{
    auto* impl = detail::contexts().find(this);
    return impl ? impl->frame_alloc : nullptr;
}

inline void
execution_context::set_frame_allocator(std::pmr::memory_resource* mr) noexcept
{
    if (auto* impl = detail::contexts().find(this))
        impl->frame_alloc = mr;
}

inline bool execution_context::is_shutdown() const noexcept
{
    auto* impl = detail::contexts().find(this);
    return !impl || impl->is_shut.load(std::memory_order_acquire);
}

inline void execution_context::shutdown() noexcept
{
    auto* impl = detail::contexts().find(this);
    if (!impl || impl->is_shut.exchange(true, std::memory_order_acq_rel))
        return;
    std::lock_guard<std::mutex> lk(impl->mtx);
    for (auto it = impl->services.rbegin(); it != impl->services.rend(); ++it)
        if (it->ptr)
            it->shut(it->ptr.get());
}

inline void execution_context::destroy() noexcept
{
    auto* impl = detail::contexts().find(this);
    if (!impl)
        return;
    std::lock_guard<std::mutex> lk(impl->mtx);
    while (!impl->services.empty())
        impl->services.pop_back();
}

template<class T>
T& execution_context::use_service()
{
    static_assert(std::is_base_of_v<service, T>);
    auto* impl = detail::contexts().find(this);
    assert(impl);
    std::unique_lock<std::mutex> lk(impl->mtx);
    for (auto& e : impl->services)
        if (*e.key == detail::type_id<T>())
            return static_cast<T&>(*e.ptr);
    lk.unlock();
    auto created = std::make_unique<T>(*this);
    lk.lock();
    for (auto& e : impl->services)
        if (*e.key == detail::type_id<T>())
            return static_cast<T&>(*e.ptr);
    T& ref = *created;
    auto shut_fn = &detail::service_invoker<T>::call_shutdown;
    impl->services.push_back(
        {&detail::type_id<T>(), std::move(created), shut_fn});
    if (impl->is_shut.load(std::memory_order_acquire))
        shut_fn(&ref);
    return ref;
}

template<class T, class... Args>
T& execution_context::make_service(Args&&... args)
{
    static_assert(std::is_base_of_v<service, T>);
    auto* impl = detail::contexts().find(this);
    assert(impl);
    {
        std::lock_guard<std::mutex> lk(impl->mtx);
        for (auto& e : impl->services)
            if (*e.key == detail::type_id<T>())
                throw std::invalid_argument("service already exists");
    }
    auto created = std::make_unique<T>(*this, std::forward<Args>(args)...);
    std::lock_guard<std::mutex> lk(impl->mtx);
    for (auto& e : impl->services)
        if (*e.key == detail::type_id<T>())
            throw std::invalid_argument("service already exists");
    T& ref = *created;
    auto shut_fn = &detail::service_invoker<T>::call_shutdown;
    impl->services.push_back(
        {&detail::type_id<T>(), std::move(created), shut_fn});
    if (impl->is_shut.load(std::memory_order_acquire))
        shut_fn(&ref);
    return ref;
}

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

    [[nodiscard]] coro_chain bind_and_park(
        std::coroutine_handle<> root,
        std::coroutine_handle<> leaf,
        executor_ref ex,
        std::pmr::memory_resource* alloc = nullptr) noexcept
    {
        root_ = root;
        leaf_ = leaf;
        ex_ = ex;
        alloc_ = alloc;
        return coro_chain{this};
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

    coro_chain park(std::coroutine_handle<> h) const noexcept;
    bool is_unwinding() const noexcept;
};

inline coro_chain await_context::park(std::coroutine_handle<> h) const noexcept
{
    assert(chain);
    chain->set_leaf(h, frame_allocator);
    return coro_chain::from_address(chain);
}

inline bool await_context::is_unwinding() const noexcept
{
    return chain && chain->abandoned();
}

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
        struct context_awaiter
        {
            std::decay_t<Awaitable> a_;
            promise_type* p_;

            bool await_ready() noexcept
                { return a_.await_ready(); }

            template<class Promise>
            auto await_suspend(std::coroutine_handle<Promise> h) noexcept
            {
                return a_.await_suspend(h, p_->environment());
            }

            decltype(auto) await_resume()
            {
                set_current_frame_allocator(
                    p_->environment()->frame_allocator);
                return a_.await_resume();
            }
        };

        template<class Awaitable>
        auto transform_awaitable(Awaitable&& a)
        {
            using A = std::decay_t<Awaitable>;
            if constexpr (ContextAwaitable<A>)
                return context_awaiter<Awaitable>{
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
// results<Ts...>, run_async, run, when_all, & when_any
// ============================================================

template<class... Ts>
using results = std::tuple<std::error_code, Ts...>;

template<typename A>
using awaitable_result_t =
    decltype(std::declval<std::decay_t<A>&>().await_resume());

namespace detail {

struct default_async_handler
{
    template<class... Args>
    void operator()(Args&&...) const noexcept {}

    void operator()(std::exception_ptr ep) const
    {
        if (ep)
            std::rethrow_exception(ep);
    }
};

template<class H1, class H2>
struct async_handler_pair
{
    H1 h1_;
    H2 h2_;

    template<class T>
    void operator()(T&& v) { h1_(std::forward<T>(v)); }
    void operator()() { h1_(); }
    void operator()(std::exception_ptr ep) { h2_(ep); }
};

template<class Ex, class Handlers>
struct run_async_op : frame_cb
{
    using invoke_fn = void (*)(void*, Handlers&);

    Ex ex_;
    Handlers handlers_;
    std::pmr::memory_resource* mr_;
    await_context env_;
    invoke_fn invoke_ = nullptr;
    void* task_promise_ = nullptr;
    std::coroutine_handle<> task_h_;
    chain_state chain_;

    run_async_op(
        Ex ex,
        Handlers h,
        std::pmr::memory_resource* mr) noexcept
        : frame_cb(frame_cb_target<&do_resume, &do_destroy>{})
        , ex_(std::move(ex))
        , handlers_(std::move(h))
        , mr_(mr ? mr : std::pmr::get_default_resource())
    {
        ex_.on_work_started();
    }

    static run_async_op* create(
        Ex ex,
        Handlers h,
        std::pmr::memory_resource* mr)
    {
        auto* res = mr ? mr : std::pmr::get_default_resource();
        void* raw = res->allocate(sizeof(run_async_op), frame_alignment);
        return ::new (raw) run_async_op(std::move(ex), std::move(h), res);
    }

    static void destroy_and_deallocate(run_async_op* op) noexcept
    {
        Ex ex(std::move(op->ex_));
        auto* mr = op->mr_;
        op->~run_async_op();
        mr->deallocate(op, sizeof(run_async_op), frame_alignment);
        ex.on_work_finished();
    }

    static void do_resume(frame_cb* p)
    {
        auto* op = static_cast<run_async_op*>(p);
        struct guard_t
        {
            run_async_op* op;
            ~guard_t() noexcept
            {
                if (op->task_h_)
                    std::exchange(op->task_h_, nullptr).destroy();
                destroy_and_deallocate(op);
            }
        };
        try
        {
            guard_t g{op};
            if (!op->chain_.abandoned())
            {
                set_current_frame_allocator(nullptr);
                op->invoke_(op->task_promise_, op->handlers_);
            }
        }
        catch (...)
        {
            std::terminate();
        }
    }

    static void do_destroy(frame_cb* p) noexcept
    {
        auto* op = static_cast<run_async_op*>(p);
        if (op->task_h_)
            std::exchange(op->task_h_, nullptr).destroy();
        destroy_and_deallocate(op);
    }

    template<ContextRunnable Task>
    static void invoke_impl(void* p, Handlers& h)
    {
        using R = decltype(std::declval<Task&>().await_resume());
        auto& prom = *static_cast<typename Task::promise_type*>(p);
        if (prom.exception())
            h(prom.exception());
        else if constexpr (std::is_void_v<R>)
            h();
        else
            h(std::move(prom.result()));
    }
};

} // namespace detail

template<Executor Ex, class Handlers>
class [[nodiscard]] run_async_wrapper
{
    using op_type = detail::run_async_op<Ex, Handlers>;
    op_type* op_;
    std::stop_token st_;
    std::pmr::memory_resource* saved_tls_;

public:
    run_async_wrapper(
        Ex ex,
        std::stop_token st,
        Handlers h,
        std::pmr::memory_resource* mr)
        : op_(op_type::create(std::move(ex), std::move(h), mr))
        , st_(std::move(st))
        , saved_tls_(get_current_frame_allocator())
    {
        set_current_frame_allocator(op_->mr_);
    }

    ~run_async_wrapper()
    {
        if (op_)
            op_type::destroy_and_deallocate(op_);
        set_current_frame_allocator(saved_tls_);
    }

    run_async_wrapper(run_async_wrapper const&) = delete;
    run_async_wrapper(run_async_wrapper&&) = delete;
    run_async_wrapper& operator=(run_async_wrapper const&) = delete;
    run_async_wrapper& operator=(run_async_wrapper&&) = delete;

    template<ContextRunnable Task>
    void operator()(Task t) &&
    {
        auto task_h = t.handle();
        auto& prom = task_h.promise();
        t.release();

        auto* op = op_;
        auto op_h = op->handle();
        op->invoke_ = &op_type::template invoke_impl<Task>;
        op->task_promise_ = &prom;
        op->task_h_ = task_h;

        prom.set_continuation(op_h);
        op->env_ = await_context{op->ex_, st_, op->mr_, &op->chain_};
        prom.set_environment(&op->env_);

        auto chain = op->chain_.bind_and_park(
            op_h, task_h, op->ex_, op->mr_);
        auto next = op->ex_.dispatch(std::move(chain));
        op_ = nullptr;
        next.resume();
    }
};

template<Executor Ex>
[[nodiscard]] auto run_async(Ex ex)
{
    auto* mr = ex.context().get_frame_allocator();
    return run_async_wrapper<Ex, detail::default_async_handler>(
        std::move(ex), {}, detail::default_async_handler{}, mr);
}

template<Executor Ex, class H1, class H2>
[[nodiscard]] auto run_async(Ex ex, H1 h1, H2 h2)
{
    auto* mr = ex.context().get_frame_allocator();
    using pair_t = detail::async_handler_pair<H1, H2>;
    return run_async_wrapper<Ex, pair_t>(
        std::move(ex), {}, pair_t{std::move(h1), std::move(h2)}, mr);
}

namespace detail {

template<ContextRunnable Task, class ExOpt>
struct run_awaitable
{
    std::conditional_t<std::is_void_v<ExOpt>, int, ExOpt> ex_opt_;
    std::optional<std::stop_token> st_opt_;
    std::pmr::memory_resource* mr_ = nullptr;
    await_context env_;
    Task inner_;

    struct return_bridge : root_work_base<return_bridge>
    {
        using root_work_base<return_bridge>::env_;
        coro_chain caller_chain_;
        executor_ref caller_ex_;
        Task* inner_ptr_ = nullptr;

        void on_resume() noexcept
        {
            auto ex = caller_ex_;
            ex.post(std::move(caller_chain_));
        }

        void on_abandon() noexcept
        {
            if (inner_ptr_ && inner_ptr_->handle())
            {
                auto h = inner_ptr_->handle();
                inner_ptr_->release();
                h.destroy();
            }
            caller_chain_.reset();
        }
    };

    std::unique_ptr<return_bridge> bridge_;

    bool await_ready() const noexcept { return inner_.await_ready(); }

    std::coroutine_handle<> await_suspend(
        std::coroutine_handle<> cont,
        await_context const* caller_env)
    {
        auto h = inner_.handle();
        auto& p = h.promise();

        std::stop_token st = st_opt_ ? *st_opt_ : caller_env->stop_token;
        auto* mr = mr_ ? mr_ : caller_env->frame_allocator;

        if constexpr (!std::is_void_v<ExOpt>)
        {
            bridge_ = std::make_unique<return_bridge>();
            bridge_->caller_ex_ = caller_env->executor;
            bridge_->caller_chain_ = caller_env->park(cont);
            bridge_->inner_ptr_ = &inner_;
            auto root_h = bridge_->bind_chain(
                executor_ref(ex_opt_), st, mr);
            p.set_continuation(root_h);
            p.set_environment(&bridge_->env_);
            auto c = bridge_->env_.park(h);
            ex_opt_.post(std::move(c));
            return std::noop_coroutine();
        }
        else
        {
            env_ = await_context{
                caller_env->executor, st, mr, caller_env->chain};
            p.set_continuation(cont);
            p.set_environment(&env_);
            if (mr_)
                set_current_frame_allocator(mr);
            return h;
        }
    }

    decltype(auto) await_resume()
    {
        return inner_.await_resume();
    }
};

template<class ExOpt>
class [[nodiscard]] run_wrapper
{
    ExOpt ex_;
    std::optional<std::stop_token> st_;
    std::pmr::memory_resource* mr_ = nullptr;
    std::pmr::memory_resource* saved_tls_ = nullptr;
    bool active_tls_ = false;

public:
    run_wrapper(
        ExOpt ex,
        std::optional<std::stop_token> st,
        std::pmr::memory_resource* mr) noexcept
        : ex_(std::move(ex))
        , st_(std::move(st))
        , mr_(mr)
    {
        if (mr_)
        {
            saved_tls_ = get_current_frame_allocator();
            active_tls_ = true;
            set_current_frame_allocator(mr_);
        }
    }

    ~run_wrapper()
    {
        if (active_tls_)
            set_current_frame_allocator(saved_tls_);
    }

    run_wrapper(run_wrapper const&) = delete;
    run_wrapper(run_wrapper&&) = delete;
    run_wrapper& operator=(run_wrapper const&) = delete;
    run_wrapper& operator=(run_wrapper&&) = delete;

    template<ContextRunnable Task>
    [[nodiscard]] auto operator()(Task t) &&
    {
        if (active_tls_)
        {
            set_current_frame_allocator(saved_tls_);
            active_tls_ = false;
        }
        return run_awaitable<Task, ExOpt>{
            std::move(ex_),
            std::move(st_),
            mr_,
            {},
            std::move(t),
            nullptr};
    }
};

template<>
class [[nodiscard]] run_wrapper<void>
{
    std::optional<std::stop_token> st_;
    std::pmr::memory_resource* mr_ = nullptr;
    std::pmr::memory_resource* saved_tls_ = nullptr;
    bool active_tls_ = false;

public:
    run_wrapper(
        std::optional<std::stop_token> st,
        std::pmr::memory_resource* mr) noexcept
        : st_(std::move(st))
        , mr_(mr)
    {
        if (mr_)
        {
            saved_tls_ = get_current_frame_allocator();
            active_tls_ = true;
            set_current_frame_allocator(mr_);
        }
    }

    ~run_wrapper()
    {
        if (active_tls_)
            set_current_frame_allocator(saved_tls_);
    }

    run_wrapper(run_wrapper const&) = delete;
    run_wrapper(run_wrapper&&) = delete;
    run_wrapper& operator=(run_wrapper const&) = delete;
    run_wrapper& operator=(run_wrapper&&) = delete;

    template<ContextRunnable Task>
    [[nodiscard]] auto operator()(Task t) &&
    {
        if (active_tls_)
        {
            set_current_frame_allocator(saved_tls_);
            active_tls_ = false;
        }
        return run_awaitable<Task, void>{
            0,
            std::move(st_),
            mr_,
            {},
            std::move(t),
            nullptr};
    }
};

} // namespace detail

template<Executor Ex>
[[nodiscard]] auto run(Ex ex)
{
    return detail::run_wrapper<Ex>{std::move(ex), std::nullopt, nullptr};
}

[[nodiscard]] inline auto run(std::stop_token st)
{
    return detail::run_wrapper<void>{std::move(st), nullptr};
}

[[nodiscard]] inline auto run(std::pmr::memory_resource* mr)
{
    return detail::run_wrapper<void>{std::nullopt, mr};
}

[[nodiscard]] inline auto run(std::pmr::memory_resource& mr)
{
    return detail::run_wrapper<void>{std::nullopt, &mr};
}

template<Executor Ex>
[[nodiscard]] auto run(
    Ex ex,
    std::stop_token st,
    std::pmr::memory_resource* mr)
{
    return detail::run_wrapper<Ex>{std::move(ex), std::move(st), mr};
}

template<Executor Ex>
[[nodiscard]] auto run(
    Ex ex,
    std::stop_token st,
    std::pmr::memory_resource& mr)
{
    return detail::run_wrapper<Ex>{std::move(ex), std::move(st), &mr};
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
                auto* s = scope_;
                auto* mr = mr_;
                std::ignore = c.release();
                {
                    Task dead(std::move(task_));
                }
                std::pmr::polymorphic_allocator<>(mr).delete_object(this);
                s->count_.fetch_sub(1, std::memory_order_relaxed);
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

// ============================================================
// Range when_all & when_any (Section 5)
// ============================================================

template<class R>
auto when_all(R&& awaitables)
{
    using Elem = std::ranges::range_value_t<R>;
    using Res = awaitable_result_t<Elem>;
    using Payload = std::tuple_element_t<1, Res>;

    return [](std::vector<Elem> items) -> task<results<std::vector<Payload>>>
    {
        auto ex = co_await this_coro::executor;
        std::vector<Payload> out(items.size());
        std::error_code first_ec;
        std::atomic<bool> has_ec{false};
        counting_scope scope;

        for (std::size_t i = 0; i < items.size(); ++i)
        {
            scope.spawn(ex, [](
                Elem item,
                Payload* slot,
                std::error_code* ec_out,
                std::atomic<bool>* has_err,
                counting_scope* sc) -> task<>
            {
                auto [ec, val] = co_await std::move(item);
                *slot = std::move(val);
                if (ec && !has_err->exchange(true, std::memory_order_acq_rel))
                {
                    *ec_out = ec;
                    sc->request_stop();
                }
            }(std::move(items[i]), &out[i], &first_ec, &has_ec, &scope));
        }
        co_await scope.join();
        co_return results<std::vector<Payload>>{first_ec, std::move(out)};
    }(std::vector<Elem>(
        std::make_move_iterator(std::ranges::begin(awaitables)),
        std::make_move_iterator(std::ranges::end(awaitables))));
}

template<class R>
auto when_any(R&& awaitables)
{
    using Elem = std::ranges::range_value_t<R>;
    using Res = awaitable_result_t<Elem>;
    using Payload = std::tuple_element_t<1, Res>;
    using Ret = std::variant<std::error_code, std::pair<std::size_t, Payload>>;

    return [](std::vector<Elem> items) -> task<Ret>
    {
        auto ex = co_await this_coro::executor;
        std::optional<std::pair<std::size_t, Payload>> winner;
        std::error_code last_ec;
        std::atomic<bool> has_winner{false};
        counting_scope scope;

        for (std::size_t i = 0; i < items.size(); ++i)
        {
            scope.spawn(ex, [](
                std::size_t idx,
                Elem item,
                std::optional<std::pair<std::size_t, Payload>>* win_out,
                std::error_code* ec_out,
                std::atomic<bool>* won,
                counting_scope* sc) -> task<>
            {
                auto [ec, val] = co_await std::move(item);
                if (!ec)
                {
                    if (!won->exchange(true, std::memory_order_acq_rel))
                    {
                        win_out->emplace(idx, std::move(val));
                        sc->request_stop();
                    }
                }
                else
                {
                    *ec_out = ec;
                }
            }(i, std::move(items[i]), &winner, &last_ec, &has_winner, &scope));
        }
        co_await scope.join();
        if (winner)
            co_return Ret{std::in_place_index<1>, std::move(*winner)};
        co_return Ret{std::in_place_index<0>, last_ec};
    }(std::vector<Elem>(
        std::make_move_iterator(std::ranges::begin(awaitables)),
        std::make_move_iterator(std::ranges::end(awaitables))));
}

// ============================================================
// Section 7.1: AwaitableSender & awaitable_sender_base
// ============================================================

struct get_context_executor_t : std::execution::forwarding_query_t
{
    template<class Env>
        requires requires(Env const& e) {
            e.query(std::declval<get_context_executor_t const&>());
        }
    auto operator()(Env const& env) const noexcept
    {
        return env.query(*this);
    }
};

inline constexpr get_context_executor_t get_context_executor{};

namespace detail {

template<class T, class = void>
struct has_tuple_protocol : std::false_type {};

template<class T>
struct has_tuple_protocol<T, std::void_t<typename std::tuple_size<T>::type>>
    : std::bool_constant<(std::tuple_size<T>::value > 0)> {};

template<class T, bool = has_tuple_protocol<T>::value>
struct is_ec_outcome : std::is_same<T, std::error_code> {};

template<class T>
struct is_ec_outcome<T, true>
    : std::bool_constant<
        std::tuple_size_v<T> == 1 &&
        std::is_same_v<std::tuple_element_t<0, T>, std::error_code>> {};

template<class T>
constexpr bool is_ec_outcome_v = is_ec_outcome<T>::value;

template<class T, bool = has_tuple_protocol<T>::value>
struct is_compound_ec_result : std::false_type {};

template<class T>
struct is_compound_ec_result<T, true>
    : std::bool_constant<
        std::tuple_size_v<T> >= 2 &&
        std::is_same_v<std::tuple_element_t<0, T>, std::error_code>> {};

template<class... A, class... B>
auto concat_sigs(
    std::execution::completion_signatures<A...>,
    std::execution::completion_signatures<B...>)
    -> std::execution::completion_signatures<A..., B...>;

template<class Aw>
auto make_sigs()
{
    namespace ex = std::execution;
    using A = std::decay_t<Aw>;
    using R = awaitable_result_t<A>;
    static_assert(
        !is_compound_ec_result<R>::value,
        "compound (error_code, payload...) results cannot split channels");

    constexpr bool nothrow_resume =
        noexcept(std::declval<A&>().await_resume());

    auto base = [] {
        if constexpr (std::is_void_v<R>)
            return ex::completion_signatures<ex::set_value_t()>{};
        else if constexpr (is_ec_outcome_v<R>)
            return ex::completion_signatures<
                ex::set_value_t(),
                ex::set_error_t(std::error_code)>{};
        else
            return ex::completion_signatures<ex::set_value_t(R)>{};
    }();

    auto tail = [] {
        if constexpr (nothrow_resume)
            return ex::completion_signatures<ex::set_stopped_t()>{};
        else
            return ex::completion_signatures<
                ex::set_error_t(std::exception_ptr),
                ex::set_stopped_t()>{};
    }();

    return decltype(concat_sigs(base, tail)){};
}

template<class Sched>
class scheduler_executor
{
    Sched sched_;

    struct holder;
    struct resume_rcvr
    {
        using receiver_concept = std::execution::receiver_tag;
        holder* self_;
        void set_value() && noexcept
        {
            auto c = std::move(self_->c_);
            delete self_;
            c.resume();
        }
        template<class E>
        void set_error(E&&) && noexcept { refuse(); }
        void set_stopped() && noexcept { refuse(); }
        void refuse() noexcept
        {
            auto c = std::move(self_->c_);
            delete self_;
            c.reset();
        }
    };

    struct holder
    {
        using op_t = decltype(std::execution::connect(
            std::execution::schedule(std::declval<Sched>()),
            std::declval<resume_rcvr>()));
        op_t op_;
        work_item c_;
        holder(Sched s, work_item&& c)
            : op_(std::execution::connect(
                std::execution::schedule(std::move(s)),
                resume_rcvr{this}))
            , c_(std::move(c))
        {
        }
    };

public:
    explicit scheduler_executor(Sched sched) : sched_(std::move(sched)) {}

    execution_context& context() const noexcept
    {
        static execution_context ctx;
        return ctx;
    }

    void on_work_started() const noexcept {}
    void on_work_finished() const noexcept {}

    bool operator==(scheduler_executor const& o) const noexcept
    {
        return sched_ == o.sched_;
    }

    void post(work_item&& c) const
    {
        auto* p = new holder(sched_, std::move(c));
        std::execution::start(p->op_);
    }

    std::coroutine_handle<> dispatch(coro_chain&& c) const
    {
        post(std::move(c));
        return std::noop_coroutine();
    }
};

template<class Aw, class Receiver>
struct awaitable_op_state : root_work_base<awaitable_op_state<Aw, Receiver>>
{
    using operation_state_concept = std::execution::operation_state_tag;
    using result_type = awaitable_result_t<Aw>;
    using env_type =
        decltype(std::execution::get_env(std::declval<Receiver const&>()));

    static constexpr bool has_ctx_ex =
        requires(env_type const& e) { get_context_executor(e); };
    static constexpr bool has_sched =
        requires(env_type const& e) { std::execution::get_scheduler(e); };

    struct no_sched_bridge {};
    static auto sched_storage()
    {
        if constexpr (!has_ctx_ex && has_sched)
            return std::type_identity<scheduler_executor<
                std::remove_cvref_t<decltype(
                    std::execution::get_scheduler(
                        std::declval<env_type const&>()))>>>{};
        else
            return std::type_identity<no_sched_bridge>{};
    }

    std::optional<Aw> aw_;
    Receiver rcvr_;
    std::optional<typename decltype(sched_storage())::type> sched_ex_;

    awaitable_op_state(Aw aw, Receiver rcvr)
        : aw_(std::in_place, std::move(aw))
        , rcvr_(std::move(rcvr))
    {
    }

    awaitable_op_state(awaitable_op_state const&) = delete;
    awaitable_op_state(awaitable_op_state&&) = delete;
    awaitable_op_state& operator=(awaitable_op_state const&) = delete;
    awaitable_op_state& operator=(awaitable_op_state&&) = delete;

    void on_resume() noexcept { complete(); }

    void on_abandon() noexcept
    {
        aw_.reset();
        std::execution::set_stopped(std::move(rcvr_));
    }

    void do_complete()
    {
        namespace ex = std::execution;
        if constexpr (std::is_void_v<result_type>)
        {
            aw_->await_resume();
            if (this->env_.stop_token.stop_requested())
                ex::set_stopped(std::move(rcvr_));
            else
                ex::set_value(std::move(rcvr_));
        }
        else if constexpr (is_ec_outcome_v<result_type>)
        {
            auto res = aw_->await_resume();
            std::error_code ec;
            if constexpr (std::is_same_v<result_type, std::error_code>)
                ec = res;
            else
                ec = std::get<0>(res);
            if (!ec)
                ex::set_value(std::move(rcvr_));
            else if (ec == std::errc::operation_canceled)
                ex::set_stopped(std::move(rcvr_));
            else
                ex::set_error(std::move(rcvr_), ec);
        }
        else
        {
            auto res = aw_->await_resume();
            if (this->env_.stop_token.stop_requested())
                ex::set_stopped(std::move(rcvr_));
            else
                ex::set_value(std::move(rcvr_), std::move(res));
        }
    }

    void complete() noexcept
    {
        if constexpr (noexcept(std::declval<Aw&>().await_resume()))
        {
            do_complete();
        }
        else
        {
            try
            {
                do_complete();
            }
            catch (...)
            {
                std::execution::set_error(
                    std::move(rcvr_), std::current_exception());
            }
        }
    }

    void start() noexcept
    {
        auto renv = std::execution::get_env(rcvr_);
        static_assert(has_ctx_ex || has_sched);

        executor_ref io_ex = [&]() -> executor_ref {
            if constexpr (has_ctx_ex)
            {
                return get_context_executor(renv);
            }
            else
            {
                sched_ex_.emplace(std::execution::get_scheduler(renv));
                return executor_ref(*sched_ex_);
            }
        }();

        auto h = this->bind_chain(io_ex, {}, nullptr);
        if (aw_->await_ready())
        {
            complete();
            return;
        }
        auto next = detail::call_await_suspend(&*aw_, h, &this->env_);
        if (next != std::noop_coroutine())
            safe_resume(next);
    }
};

} // namespace detail

template<class Derived>
struct awaitable_sender_base
{
    using sender_concept = std::execution::sender_tag;

    template<class Sndr, class... Env>
    static consteval auto get_completion_signatures() noexcept
    {
        return decltype(detail::make_sigs<Derived>()){};
    }

    template<class Receiver>
    auto connect(Receiver rcvr) &&
        -> detail::awaitable_op_state<Derived, Receiver>
    {
        return detail::awaitable_op_state<Derived, Receiver>(
            static_cast<Derived&&>(*this), std::move(rcvr));
    }

    template<class Receiver>
    auto connect(Receiver rcvr) const&
        -> detail::awaitable_op_state<Derived, Receiver>
    {
        return detail::awaitable_op_state<Derived, Receiver>(
            static_cast<Derived const&>(*this), std::move(rcvr));
    }
};

template<class S>
concept AwaitableSender =
    ContextAwaitable<S> &&
    std::execution::sender<S>;

struct read_op : awaitable_sender_base<read_op>
{
private:
    std::error_code ec_{};

public:
    read_op() = default;

    bool await_ready() const noexcept { return false; }

    std::coroutine_handle<> await_suspend(
        std::coroutine_handle<> h,
        await_context const* env)
    {
        auto c = env->park(h);
        env->executor.post(std::move(c));
        return std::noop_coroutine();
    }

    results<> await_resume() noexcept { return {ec_}; }
};

static_assert(AwaitableSender<read_op>);

// ============================================================
// Paper snippet verification (Sections 3, 4, 5, and 7)
// ============================================================

namespace paper_snippets {

inline task<> f() { co_return; }
inline task<> my_coroutine() { co_return; }
inline task<> server_main() { co_return; }
inline task<int> compute() { co_return 42; }
inline task<> sensitive_op() { co_return; }
inline task<> alloc_heavy_op() { co_return; }

struct mock_stream
{
    auto read_some(std::vector<char>& buf)
    {
        struct op
        {
            std::size_t n;
            bool await_ready() const noexcept { return true; }
            void await_suspend(std::coroutine_handle<>, await_context const*) noexcept {}
            results<std::size_t> await_resume() const noexcept
            {
                return {std::error_code{}, n};
            }
        };
        return op{buf.size()};
    }
};

inline task<> section_3_coro_checks()
{
    co_await f();

    mock_stream stream;
    std::vector<char> buf(16);
    auto [ec, n] = co_await stream.read_some(buf);
    assert(!ec && n == 16);

    auto token = co_await this_coro::stop_token;

    if (token.stop_requested())
        co_return;
}

inline void section_3_2_compile_check(inline_executor ex, coro_chain chain)
{
    if (false)
    {
        ex.post(std::move(chain));                 // defer execution
        auto next = ex.dispatch(std::move(chain)); // or symmetric-transfer/safe_resume
        (void)next;
    }
}

inline task<> section_4_6_run_checks(
    inline_executor worker_ex,
    std::stop_source& source,
    std::pmr::memory_resource* pool)
{
    co_await run(worker_ex)(compute());
    co_await run(source.get_token())(sensitive_op());
    co_await run(pool)(alloc_heavy_op());
    co_await run(worker_ex, source.get_token(), pool)(compute());
}

inline task<results<std::size_t>> make_read_task(std::size_t n)
{
    co_return results<std::size_t>{std::error_code{}, n};
}

inline task<> section_5_combinator_syntax_check()
{
    if (false)
    {
        std::vector<task<results<std::size_t>>> reads;
        auto [ec, counts] = co_await when_all(std::move(reads));
        // or:
        auto result = co_await when_any(std::move(reads));
        (void)ec;
        (void)counts;
        (void)result;
    }
    co_return;
}

inline task<> section_5_combinator_runtime_checks()
{
    std::vector<task<results<std::size_t>>> reads_a;
    reads_a.push_back(make_read_task(10));
    reads_a.push_back(make_read_task(20));
    auto [ec, counts] = co_await when_all(std::move(reads_a));
    assert(!ec && counts.size() == 2 && counts[0] + counts[1] == 30);

    std::vector<task<results<std::size_t>>> reads_b;
    reads_b.push_back(make_read_task(64));
    reads_b.push_back(make_read_task(128));
    auto result = co_await when_any(std::move(reads_b));
    assert(result.index() == 1);
}

inline task<> section_7_1_dual_protocol_checks(bool& sender_completed)
{
    auto on_read = [&] { sender_completed = true; };

    namespace ex = std::execution;

    auto [ec] = co_await read_op{};           // as a ContextAwaitable
    std::this_thread::sync_wait(              // as a P2300 sender
        ex::then(read_op{}, on_read));
    assert(!ec);
}

struct demo_service : execution_context::service
{
    bool shut_down = false;
    int factor = 1;

    explicit demo_service(execution_context&, int f = 1) noexcept
        : factor(f)
    {
    }

protected:
    void shutdown() override { shut_down = true; }
};

inline void run_all(inline_context& ctx)
{
    auto ex = ctx.get_executor();

    // Section 3.1-3.4
    std::coroutine_handle<> h = std::noop_coroutine();
    h.resume();
    section_3_2_compile_check(ex, coro_chain{});
    run_sync(ex, section_3_coro_checks());
    run_async(ex)(my_coroutine());

    // Section 4.4 service lifecycle
    {
        inline_context svc_ctx;
        auto& s1 = svc_ctx.make_service<demo_service>(7);
        auto& s2 = svc_ctx.use_service<demo_service>();
        assert(&s1 == &s2 && s2.factor == 7 && !s2.shut_down);
        svc_ctx.stop();
        assert(s2.shut_down && svc_ctx.is_shutdown());
    }

    // Section 4.6 run_async & run
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
    run_async(ex)(server_main());

    run_async(ex,
        [](int result)         { /* use result */   },
        [](std::exception_ptr) { /* handle error */ }
    )(compute());
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

    int async_out = 0;
    run_async(ex,
        [&](int r)             { async_out = r; },
        [](std::exception_ptr) { std::terminate(); }
    )(compute());
    assert(async_out == 42);

    inline_context worker_ctx;
    std::stop_source source;
    std::pmr::monotonic_buffer_resource arena;
    run_sync(
        ex,
        section_4_6_run_checks(worker_ctx.get_executor(), source, &arena));

    // Section 5 when_all & when_any
    run_sync(ex, section_5_combinator_syntax_check());
    run_sync(ex, section_5_combinator_runtime_checks());

    // Section 7.1 AwaitableSender dual-protocol
    bool sender_completed = false;
    run_sync(ex, section_7_1_dual_protocol_checks(sender_completed));
    assert(sender_completed);
}

} // namespace paper_snippets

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

    std::printf("\n--- Running P4003R4 paper snippet suite ---\n");
    paper_snippets::run_all(ctx);
    std::printf("P4003R4 paper snippet suite passed (stdexec=%d).\n",
        CAPY_DEMO_HAS_STDEXEC);

    std::printf("\nAll concept checks passed. Protocol works.\n");
    return 0;
}

} // namespace capy

int main() { return capy::main(); }

