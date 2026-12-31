/*
 * Copyright (C) 2026 by Marc Boris Duerner
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * As a special exception, you may use this file as part of a free
 * software library without restriction. Specifically, if other files
 * instantiate templates or use macros or inline functions from this
 * file, or you compile this file and link it with other files to
 * produce an executable, this file does not by itself cause the
 * resulting executable to be covered by the GNU General Public
 * License. This exception does not however invalidate any other
 * reasons why the executable file might be covered by the GNU Library
 * General Public License.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the:
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA
 */

#ifndef PT_COROUTINE_H
#define PT_COROUTINE_H

#include <Pt/Api.h>
#include <Pt/Connectable.h>

#if __cplusplus >= 202002L

#include <coroutine>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

namespace Pt {

/** @brief Defines the cancellation interface for a pending awaitable.

    %Task, %Awaiter and %Generator derive from this class so a single
    %AwaiterBase::cancel() can abort whichever operation is in flight.
    Application code uses those derived types rather than %AwaiterBase
    directly.

    @ingroup Pt-Coroutines
*/
class AwaiterBase
{
    public:
        /** @brief Cancels the pending operation.
        */
        virtual void cancel() = 0;

    protected:
        /** @brief Constructor.
        */
        AwaiterBase() = default;

        /** @brief No copy constructor.
        */
        AwaiterBase(const AwaiterBase&) = delete;

        /** @brief No copy assignment.
        */
        AwaiterBase& operator=(const AwaiterBase&) = delete;

        /** @brief Destructor.
        */
        virtual ~AwaiterBase() = default;
};

/** @brief Provides the base class for I/O-driven co_await-able operations.

    Derive from %Awaiter to wrap an asynchronous operation so a %Task
    or %Generator can suspend until it completes. Implement %Awaiter::onBegin()
    to subscribe to completion and start the work. Implement
    %Awaiter::onCancel() to abort that work. Call %Awaiter::setReady()
    when the operation finishes; that resumes the waiting coroutine.

    %Awaiter::onBegin() only starts the operation. It must neither call
    %Awaiter::setReady() synchronously nor emit signals that reach user
    code, because the coroutine is not yet suspended. It may throw. The
    exception then appears in the coroutine body at the co_await, where
    it can be caught. If it is thrown, %Awaiter::onCancel() is not
    called, so %Awaiter::onBegin() must leave nothing running behind.

    When the waiting task is cancelled while its coroutine is running,
    the awaitable of the next co_await is constructed but never started
    and then destroyed. Its destructor must cope with that. It must not
    touch the resource unless %Awaiter::isPending() is true, because
    the resource may be in use by someone else. %Awaiter::onCancel() is
    called only while the operation is pending.

    Implement await_resume() in the subclass to deliver the result, or
    derive from %BasicAwaiter when the awaitable only needs to produce
    a value through %BasicAwaiter::onReady().

    The following awaiter starts a device operation and resumes when
    the device signals completion:

    @code{.cpp}
    class AsyncOp : public Pt::Awaiter
    {
        public:
            explicit AsyncOp(Device& device)
            : _device(device)
            {}

            int await_resume()
            {
                return _device.endOp();
            }

        protected:
            void onBegin() override
            {
                _device.finished() += Pt::slot(*this, &AsyncOp::setReady);
                _device.beginOp();
            }

            void onCancel() override
            {
                _device.cancel();
            }

        private:
            Device& _device;
    };
    @endcode

    @ingroup Pt-Coroutines
*/
class Awaiter : public AwaiterBase
{
    public:
        /** @brief Returns false so co_await always suspends.
        */
        bool await_ready() const
        { return false; }

        /** @brief Starts the operation and suspends the coroutine.
        */
        template<typename P>
        bool await_suspend(std::coroutine_handle<P> h)
        {
            onBegin();
            _handle = h;
            return true;
        }

        /** @brief Cancels the in-flight operation.

            Has no effect if the operation was not started or is no
            longer pending.
        */
        void cancel() override
        {
            if( isPending() )
            {
                release();
                onCancel();
            }
        }

    protected:
        /** @brief Constructor.
        */
        Awaiter()
        {}

        /** @brief Returns true while the started operation is neither completed nor cancelled.
        */
        bool isPending() const
        { return _handle != nullptr; }

        /** @brief Drops the waiting coroutine without resuming it.

            Use it when the resource of the operation is gone. The
            operation is no longer pending afterwards.
        */
        void release() noexcept
        { _handle = nullptr; }

        /** @brief Resumes the waiting coroutine.

            Call this when the asynchronous operation has completed.
            Typically connect a completion signal to this method. It
            never throws, exceptions of the coroutine body are stored
            in the task.
        */
        void setReady() noexcept
        {
            if( _handle )
            {
                std::coroutine_handle<> h = _handle;
                _handle = nullptr;
                h.resume();
            }
        }

    protected:
        /** @brief Starts the asynchronous operation.

            Subscribe to completion and begin the work. The coroutine
            remains suspended until %Awaiter::setReady() is called.

            Do not call %Awaiter::setReady() from here and do not
            emit signals that reach user code. Exceptions are allowed
            and appear in the coroutine body at the co_await.
        */
        virtual void onBegin() = 0;

        /** @brief Aborts the in-flight operation.

            Called from %Awaiter::cancel() when the waiting task or
            generator is cancelled while the operation is pending.

            It must complete synchronously and must not throw. After it
            returns %Awaiter::setReady() must not be called anymore,
            because the coroutine frame is destroyed.
        */
        virtual void onCancel() = 0;

    private:
        std::coroutine_handle<> _handle;
};


/** @brief Provides an awaitable that delivers a result through onReady().

    Use %BasicAwaiter instead of %Awaiter when the awaitable only needs
    to produce a value, or to complete with no value. Subclasses still
    implement %Awaiter::onBegin() and %Awaiter::onCancel(). Implement
    %BasicAwaiter::onReady() to return the result. The co_await
    expression is that return value.

    %BasicAwaiter<void> is the specialization for operations that do
    not produce a result. Its %BasicAwaiter::onReady() returns nothing
    and can finalize or clean up the operation.

    @ingroup Pt-Coroutines
*/
template<typename R>
class BasicAwaiter : public Awaiter
{
    public:
        /** @brief Returns the result produced when the awaitable resumes.
        */
        R await_resume()
        {
            return onReady();
        }

    protected:
        /** @brief Returns the result for the co_await expression.

            Called exactly once when the coroutine is resumed.
        */
        virtual R onReady() = 0;
};


/** @brief Specializes %BasicAwaiter for awaitables without a result.

    Use this when the operation completes without producing a value.
    Implement %BasicAwaiter::onReady() to finalize or clean up.

    @ingroup Pt-Coroutines
*/
template<>
class BasicAwaiter<void> : public Awaiter
{
    public:
        /** @brief Resumes the coroutine after the operation completed.
        */
        void await_resume()
        { onReady(); }

    protected:
        /** @brief Finalizes the operation when the awaitable resumes.

            Called exactly once when the coroutine is resumed.
        */
        virtual void onReady() = 0;
};


/** @internal

    Shared state of the coroutine frame of a %Task or %Generator.

    A frame is awaited by at most one parent. The frames linked by their
    parents form an await chain from the innermost frame to the root, which
    %Task::run() started. The chain is running while it executes on the
    stack and suspended while its innermost frame waits on an awaiter.
    Cancelling a running chain only marks the frame. The marked frames
    are destroyed by unwind() at the next suspension point.
*/
class PromiseBase
{
    public:
        /** @brief Sets the handle of the frame this promise belongs to.
        */
        void setHandle(std::coroutine_handle<> handle)
        { _handle = handle; }

        /** @brief Sets the awaiter this frame is suspended on.

            Set it before the suspension, use null if nothing is awaited.
        */
        void setAwaiting(AwaiterBase* awaiter)
        { _awaiter = awaiter; }

        /** @brief Returns true if the frame awaits an awaiter.
        */
        bool isAwaiting() const
        { return _awaiter != nullptr; }

        /** @brief Cancels the awaiter this frame awaits and clears it.
        */
        void cancel()
        {
            AwaiterBase* awaiter = _awaiter;
            _awaiter = nullptr;

            if(awaiter)
                awaiter->cancel();
        }

        /** @brief Starts the frame as the root of a chain, which has no parent.
        */
        void setRoot()
        {
            _started = true;
            _parent = this;
            setRunning(true);
        }

        /** @brief Returns true if the frame is the root of a chain.
        */
        bool isRoot() const
        { return _parent == this; }

        /** @brief Starts the frame as awaited by @a parent.
        */
        void setParent(PromiseBase& parent)
        {
            _started = true;
            _parent = &parent;
            setRunning(true);
        }

        /** @brief Returns the frame that awaits this one.

            Returns null for the root and for a frame that is not attached.
        */
        PromiseBase* parent() const
        { return isRoot() ? nullptr : _parent; }

        /** @brief Returns true if the frame is part of a chain.

            The frame is attached as the root or as an awaited frame.
        */
        bool isAttached() const
        { return _parent != nullptr; }

        /** @brief Leaves the chain at a yield or at the end.

            Stops the chain and releases the parent, which no longer
            awaits an awaiter.
        */
        void detach()
        {
            PromiseBase* p = parent();
            setRunning(false);

            if(p)
                p->_awaiter = nullptr;

            _parent = nullptr;
        }

        /** @brief Returns the handle of the parent, which resumes when this frame yields or ends.

            Returns an empty handle if there is no parent. Read it
            before detach().
        */
        std::coroutine_handle<> continuation() const
        {
            const PromiseBase* p = parent();
            return p ? p->_handle : std::coroutine_handle<>();
        }

        /** @brief Stops the chain because the awaiter takes over.
        */
        void setSuspended()
        { setRunning(false); }

        /** @brief Runs the chain again because the awaiter is done.
        */
        void setResumed()
        {
            setRunning(true);
            _awaiter = nullptr;
        }

        /** @brief Returns true if the frame was started.
        */
        bool isStarted() const
        { return _started; }

        /** @brief Returns true if the frame or a frame it awaits is executing.
        */
        bool isRunning() const
        { return _running; }

        /** @brief Marks the frame as cancelled while its chain runs.
        */
        void setCancelled()
        { _cancelled = true; }

        /** @brief Returns true if this frame or a frame that awaits it is cancelled.
        */
        bool isCancelled() const
        {
            for( const PromiseBase* p = this; p; p = p->parent() )
            {
                if(p->_cancelled)
                    return true;
            }

            return false;
        }

        /** @brief Destroys the cancelled frames and the frames they await.

            Call it from the innermost frame at a suspension point and only if
            isCancelled() is true. The frames are unwound from the innermost
            to the outermost cancelled one. Frames above it keep waiting. No
            frame may be accessed afterwards.
        */
        void unwind()
        {
            PromiseBase* top = nullptr;

            // Stop the chain and find the frame on top of the cancelled frames.
            for(PromiseBase* p = this; p; p = p->parent())
            {
                p->_running = false;

                if(p->_cancelled)
                    top = p->parent();
            }

            _awaiter = nullptr;

            // Destroy the cancelled frames and the frames they await.
            PromiseBase* p = this;
            while(p != top)
            {
                PromiseBase* next = p->parent();

                if(p->_cancelled)
                {
                    std::coroutine_handle<> handle = p->_handle;
                    p->cancel();
                    handle.destroy();
                }

                p = next;
            }
        }

    protected:
        PromiseBase() = default;

        ~PromiseBase() = default;

        PromiseBase(const PromiseBase&) = delete;

        PromiseBase& operator=(const PromiseBase&) = delete;

    private:
        /** @brief Marks this frame and all frames that await it as running or suspended.
        */
        void setRunning(bool on)
        {
            for( PromiseBase* p = this; p; p = p->parent() )
                p->_running = on;
        }

    private:
        AwaiterBase*            _awaiter   = nullptr;
        std::coroutine_handle<> _handle    = nullptr;
        PromiseBase*            _parent    = nullptr;
        bool                    _started   = false;
        bool                    _running   = false;
        bool                    _cancelled = false;
};


/** @internal

    Destroys the cancelled frames of a chain after the frame that found the
    cancellation has returned from await_suspend().

    Some compilers keep the handle returned by await_suspend() in the frame,
    so a frame must not be destroyed before it returns. The unwinder starts by
    symmetric transfer and destroys itself when it ends.
*/
class TaskUnwinder
{
    public:
        struct promise_type
        {
            TaskUnwinder get_return_object()
            { return TaskUnwinder(std::coroutine_handle<promise_type>::from_promise(*this)); }

            std::suspend_always initial_suspend() noexcept
            { return {}; }

            std::suspend_never final_suspend() noexcept
            { return {}; }

            void return_void() noexcept
            {}

            void unhandled_exception() noexcept
            { std::terminate(); }
        };

        // Returns the handle that unwinds the chain of @a promise when it is resumed.
        static std::coroutine_handle<> start(PromiseBase& promise)
        {
            try
            {
                return run(&promise)._handle;
            }
            catch(const std::bad_alloc&)
            {
                promise.unwind();
                return std::noop_coroutine();
            }
        }

    private:
        explicit TaskUnwinder(std::coroutine_handle<promise_type> handle)
        : _handle(handle)
        {}

        static TaskUnwinder run(PromiseBase* chain)
        {
            chain->unwind();
            co_return;
        }

        std::coroutine_handle<promise_type> _handle;
};


/** @internal
*/
class ThisTask
{};


/** @brief Provides information about the running task to its own coroutine.

    Obtain a %TaskContext inside a %Task or %Generator body with
    co_await of %TaskContext::current(). After callbacks or signals that may
    have cancelled the task, %TaskContext::isCancelled() tells whether
    to stop working.

    @code{.cpp}
    Pt::Task<> work()
    {
        const Pt::TaskContext ctx = co_await Pt::TaskContext::current();
        notifyListeners();

        if( ctx.isCancelled() )
            co_return;

        // ...
    }
    @endcode

    A %TaskContext is a copyable value. It is valid only as long as the
    coroutine frame it was obtained from is alive, so do not keep it
    after the coroutine has finished or when the task may be destroyed.

    @ingroup Pt-Coroutines
*/
class TaskContext
{
    public:
        /** @brief Returns a tag to obtain the %TaskContext of the running task.

            Use it in a %Task or %Generator body as
            <tt>co_await Pt::TaskContext::current()</tt>. It completes
            immediately and is not a cancellation point.
        */
        static ThisTask current()
        { return ThisTask(); }

        /** @brief Returns true if the task or a task awaiting it was cancelled.

            A cancelled coroutine keeps running until its next co_await,
            co_yield or co_return, where it is destroyed. Its result and
            any exception are discarded.
        */
        bool isCancelled() const
        { return _promise->isCancelled(); }

    private:
        friend class ThisTaskAwaiter;

        explicit TaskContext(const PromiseBase* promise)
        : _promise(promise)
        {}

        const PromiseBase* _promise;
};


/** @internal
*/
class ThisTaskAwaiter
{
    public:
        explicit ThisTaskAwaiter(const PromiseBase& promise) noexcept
        : _promise(&promise)
        {}

        bool await_ready() const noexcept
        { return true; }

        void await_suspend(std::coroutine_handle<>) const noexcept
        {}

        TaskContext await_resume() const noexcept
        { return TaskContext(_promise); }

    private:
        const PromiseBase* _promise;
};


/** @internal
*/
template<typename T>
class PromiseResult
{
    public:
        void return_value(T v)
        { _result = std::move(v); }

        T getResult()
        { return std::move(_result); }

        T _result{};

    protected:
        PromiseResult() = default;

        ~PromiseResult() = default;

        PromiseResult(const PromiseResult&) = delete;

        PromiseResult& operator=(const PromiseResult&) = delete;
};


/** @internal
*/
template<typename T>
class PromiseResult<T&>
{
    public:
        void return_value(T& v)
        { _result = &v; }

        T& getResult()
        { return *_result; }

        T* _result = nullptr;

    protected:
        PromiseResult() = default;

        ~PromiseResult() = default;

        PromiseResult(const PromiseResult&) = delete;

        PromiseResult& operator=(const PromiseResult&) = delete;
};


/** @internal
*/
template<>
class PromiseResult<void>
{
    public:
        void return_void()
        {}

        void getResult()
        {}

    protected:
        PromiseResult() = default;

        ~PromiseResult() = default;

        PromiseResult(const PromiseResult&) = delete;

        PromiseResult& operator=(const PromiseResult&) = delete;
};


/** @internal
*/
template<typename A>
class AwaiterProxy
{
    private:
        // Keeps the coroutine suspended and destroys the cancelled frames. A returned
        // handle may live in the frame, so then the frames are destroyed later.
        static void suspended(PromiseBase& promise, void*)
        { promise.unwind(); }

        static bool suspended(PromiseBase& promise, bool*)
        {
            promise.unwind();
            return true;
        }

        template<typename H>
        static std::coroutine_handle<> suspended(PromiseBase& promise, H*)
        { return TaskUnwinder::start(promise); }

        // The type await_suspend() of the awaitable returns for the coroutine type P.
        template<typename P>
        using AwaitableResult =
            decltype(std::declval<A&>().await_suspend(std::declval<std::coroutine_handle<P>>()));

        // The type the proxy returns, which maps every handle to std::coroutine_handle<>.
        template<typename P>
        using SuspendResult = decltype(suspended(std::declval<PromiseBase&>(),
                                                 static_cast<AwaitableResult<P>*>(nullptr)));

    public:
        A&& _awaitable;
        PromiseBase* _promise;

        bool await_ready()
        { return ! _promise->isCancelled() && _awaitable.await_ready(); }

        template<typename P>
        auto await_suspend(std::coroutine_handle<P> h) -> SuspendResult<P>
        {
            using R = AwaitableResult<P>;

            // The proxy lives in the frame, which may be gone after unwind().
            PromiseBase* promise = _promise;

            if( promise->isCancelled() )
                return suspended(*promise, static_cast<R*>(nullptr));

            promise->setSuspended();

            try
            {
                return _awaitable.await_suspend(h);
            }
            catch(...)
            {
                promise->setResumed();
                throw;
            }
        }

        auto await_resume() -> decltype(_awaitable.await_resume())
        {
            _promise->setResumed();
            return _awaitable.await_resume();
        }
};


/** @internal
*/
class FinalAwaiter
{
    public:
        bool await_ready() const noexcept
        { return false; }

        template<typename P>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<P> h) noexcept
        {
            PromiseBase& promise = h.promise();

            if( promise.isCancelled() )
                return TaskUnwinder::start(promise);

            std::coroutine_handle<> continuation = promise.continuation();
            promise.detach();

            if(continuation)
                return continuation;

            return std::noop_coroutine();
        }

        void await_resume() noexcept
        {}
};

/** @brief Represents a cancellable C++20 coroutine that produces a single result.

    A %Task is move-only and owns the coroutine frame. A
    default-constructed task is empty; %Task::operator bool() is false
    until a coroutine is assigned. Move assignment cancels the current
    task first.

    %Task<void> produces no value. %Task<T&> returns a reference; that
    object must outlive the consumer.

    An outer coroutine can co_await an inner %Task. The co_await
    expression is the inner result:

    @code{.cpp}
    Pt::Task<int> inner()
    {
        co_return 41;
    }

    Pt::Task<int> outer()
    {
        int n = co_await inner();
        co_return n + 1;
    }
    @endcode

    %Task::run() and awaiting a task that is already pending throw
    %std::logic_error. So does awaiting an empty task, and reading the
    result of an empty or unfinished task.

    @par Cancellation
    %Task::cancel(), move assignment and the destructor cancel the
    task. A task that is suspended is cancelled at once: its pending
    awaitable is aborted, the frame is destroyed, and so are all tasks
    it awaits. Tasks that await the cancelled task are not resumed.
    They stay suspended and their owner must cancel them.

    A task may also be cancelled while it runs on the stack, for
    example by a slot that the coroutine itself triggers, by an awaited
    task, or by assigning a new task to the object that owns it. The
    chain that runs is the coroutine and every coroutine it awaits.
    Such a cancellation is deferred. The owner lets go of the frame at
    once, but the code runs up to the next co_await, co_yield or
    co_return. There the cancelled frame and the tasks it awaits are
    destroyed. A new awaitable is then not started. Use %TaskContext::current()
    and %TaskContext::isCancelled() to detect a cancellation after
    callbacks. The result and any exception of a cancelled coroutine
    are discarded.

    Destructors of locals in a coroutine frame must not touch coroutines
    of the same chain while the frame is torn down. Cancel only from the
    thread that executes the coroutine.

    @ingroup Pt-Coroutines
*/
template<typename T = void>
class Task : public AwaiterBase
{
    public:
        /** @internal
        */
        class Promise : public PromiseResult<T>
                      , public PromiseBase
        {
            public:
                std::exception_ptr _exception;

                template<typename A>
                AwaiterProxy<A> await_transform(A&& a)
                {
                    setAwaiting(&a);
                    return AwaiterProxy<A>{ std::forward<A>(a), this };
                }

                ThisTaskAwaiter await_transform(ThisTask)
                {
                    return ThisTaskAwaiter(*this);
                }

                Task get_return_object()
                {
                    handle_type handle = handle_type::from_promise(*this);
                    setHandle(handle);
                    return Task(handle);
                }

                std::suspend_always initial_suspend() noexcept
                { return {}; }

                FinalAwaiter final_suspend() noexcept
                { return {}; }

                void unhandled_exception()
                { _exception = std::current_exception(); }
        };

        using promise_type = Promise;
        using handle_type = std::coroutine_handle<promise_type>;

    public:
        /** @brief Constructs an empty task with no coroutine frame.
        */
        Task() noexcept
        : _handle(nullptr)
        {}

        /** @brief Constructs a task that takes ownership of @a h.
        */
        explicit Task(handle_type h)
        : _handle(h)
        {}

        /** @brief Moves the coroutine frame from @a other.
        */
        Task(Task&& other) noexcept
        : _handle(other._handle)
        {
            other._handle = nullptr;
        }

        /** @brief Moves the coroutine frame from @a other.

            Cancels this task before taking ownership of @a other.
        */
        Task& operator=(Task&& other) noexcept
        {
            if(this != &other)
            {
                cancel();
                _handle = other._handle;
                other._handle = nullptr;
            }
            return *this;
        }

        /** @brief Cancels the task if it still owns a coroutine frame.
        */
        ~Task()
        { cancel(); }

        /** @brief Starts execution of the coroutine.

            Has no effect if the task is empty or already finished.

            @throw %std::logic_error if the task is already pending.
        */
        void run()
        {
            if( _handle && ! _handle.done() )
            {
                PromiseBase& promise = _handle.promise();

                if(promise.isAttached())
                    throw std::logic_error("task pending");

                promise.setRoot();
                _handle.resume();
            }
        }

        /** @brief Cancels the coroutine.

            A suspended task aborts its pending awaitable, destroys the
            coroutine frame and cancels the tasks it awaits. If the
            coroutine is running on the stack, the cancellation takes
            effect at its next co_await, co_yield or co_return. In both
            cases the task is empty afterwards.

            Tasks that await this task stay suspended. Their owner must
            cancel them.
        */
        void cancel() override
        {
            if( ! _handle )
                return;

            handle_type handle = _handle;
            _handle = nullptr;

            if(handle.promise().isRunning())
            {
                handle.promise().setCancelled();
                return;
            }

            handle.promise().cancel();
            handle.destroy();
        }

        /** @brief Returns true if the coroutine has finished.
        */
        bool done() const
        { return _handle && _handle.done(); }

        /** @brief Returns true if the task has an associated coroutine frame.
        */
        explicit operator bool() const
        { return _handle != nullptr; }

        /** @brief Returns true if the task has a frame and was started.
        */
        bool isStarted() const
        { return _handle && _handle.promise().isStarted(); }

        /** @brief Returns true if the task was started and has not finished.
        */
        bool isPending() const
        { return isStarted() && ! _handle.done(); }

        /** @brief Returns true if the coroutine or a coroutine it awaits is executing.
        */
        bool isRunning() const
        { return _handle && _handle.promise().isRunning(); }

        /** @brief Returns the coroutine result.

            Use this after %Task::done() is true. If the coroutine body
            exited with an exception, that exception is rethrown.

            @throw %std::logic_error if the task is empty or not finished.
        */
        T result()
        {
            if( ! done() )
                throw std::logic_error("task not done");

            if( _handle.promise()._exception )
                std::rethrow_exception(_handle.promise()._exception);

            return _handle.promise().getResult();
        }

        /** @brief Returns true if the inner coroutine has already finished.
        */
        bool await_ready() const noexcept
        { return done(); }

        /** @brief Suspends the outer coroutine and starts the inner coroutine.

            @throw %std::logic_error if the task is empty or already pending.
        */
        template<typename P>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<P> outer)
        {
            if( ! _handle )
                throw std::logic_error("task empty");

            PromiseBase& promise = _handle.promise();

            if(promise.isAttached())
                throw std::logic_error("task pending");

            promise.setParent(outer.promise());
            return _handle;
        }

        /** @brief Returns the result of the inner task.

            Rethrows if the inner coroutine body exited with an exception.

            @throw %std::logic_error if the task is empty or not finished.
        */
        T await_resume()
        {
            return result();
        }

    private:
        Task(const Task&) = delete;
        Task& operator=(const Task&) = delete;

        handle_type _handle;

};

} // namespace Pt

#endif // __cplusplus >= 202002L

#endif // PT_COROUTINE_H
