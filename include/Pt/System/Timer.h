/*
 * Copyright (C) 2006-2013 Marc Boris Duerner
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#ifndef Pt_System_Timer_h
#define Pt_System_Timer_h

#include <Pt/System/Api.h>
#include <Pt/Signal.h>
#include <Pt/Timespan.h>
#include <cstddef>

#if __cplusplus >= 202002L
#include <Pt/Coroutine.h>
#endif

namespace Pt {

namespace System {

class AsyncWait;

/** @brief Interval timeout notifications.

    %Timer emits timeout at a fixed interval. It is not a %Selectable.
    setActive() registers it with an %EventLoop. start() begins the
    interval from the moment it is called. stop() ends it. timeout is
    not sent until the timer is registered and started.

    The interval can be changed while the timer runs. start() again
    replaces it. detach() removes the timer from the loop. The
    destructor emits no timeout after that.

    @code{.cpp}
    void onTimeout()
    {
    }

    Pt::System::MainLoop loop;
    Pt::System::Timer timer;
    timer.timeout() += Pt::slot(onTimeout);
    timer.setActive(loop);
    timer.start(1000);
    loop.run();
    @endcode

    @ingroup Pt-System-EventLoop
*/
class PT_SYSTEM_API Timer
{
    class Sentry;

    public:
        /** @brief Default constructor.

            Constructs an inactive timer.
        */
        Timer();

        /** @brief Destructor.

            The destructor sends the destroyed signal.
        */
        ~Timer();

        //! @internal
        EventLoop* parent()
        { return _loop; }

        /** @brief Returns the used event loop.
        */
        EventLoop* loop()
        { return _loop; }

        /** @brief Sets the used event loop.
        */
        void setActive(EventLoop& loop);

        /** @brief Detach from used event loop.
        */
        void detach();

        /** @brief Returs true if timer was started.
        */
        bool isStarted() const;

        /** @brief Returns the current timer interval in milliseconds.
        */
        std::size_t interval() const;

        /** @brief Starts the timer.

            Start a timer from the moment this method is called. The
            %Timer needs to be registered with an event loop,
            otherwise the timeout signal will not be sent.

            @param interval %Timeout interval in milliseconds
        */
        void start(std::size_t interval);

        /** @brief Starts the timer.

            Start a timer from the moment this method is called. The
            %Timer needs to be registered with an event loop,
            otherwise the timeout signal will not be sent.
        */
        void start(const Pt::Timespan& interval);

        /** @brief Stops the timer.

            If the %Timer is registered with an event loop,
            the timout signal will not be sent anymore.
        */
        void stop();

        /** @internal @brief Update the timer.

            This method is supposed to be called by the
            event loop. If the interval timeout is passed the Timer
            will send the timeout signal and return true, otherwise
            internal times are updated and false is returned.
        */
        bool update();

        //! @internal
        bool update(const Timespan& now);

        /** @brief Notifies about interval timeouts

            This signal is sent if the interval time has expired.
        */
        Signal<>& timeout()
        { return _timeout; }

        //! @internal
        const Timespan& finished() const
        { return _finished; }

#if __cplusplus >= 202002L
        /** @brief Start a one-shot timer delay as a C++20 awaitable.

            Returns an awaitable that suspends the coroutine until the
            timer fires after the specified duration. The timer is automatically
            stopped when the awaitable completes or is cancelled.

            The awaitable takes over the timer when it is awaited. It
            replaces the interval and the timeout signal is also sent to
            other slots. Do not use the timer for something else meanwhile.
            An awaitable that is not awaited leaves the timer untouched.
            Only one awaitable may exist for a timer at a time, creating
            another one throws %std::logic_error.

            The %Timer must be registered with an event loop via setActive()
            before awaiting.

            @param ms Delay duration in milliseconds.
            @return Awaitable that suspends until timeout or cancellation.
        */
        AsyncWait waitAsync(std::size_t ms);
#endif

    private:
#if __cplusplus >= 202002L
        friend class AsyncWait;

        void attachAwaiter(AsyncWait& awaiter);

        void detachAwaiter(AsyncWait& awaiter);
#endif

        Sentry*     _sentry;
        EventLoop*  _loop;
        std::size_t _interval;
        Timespan    _finished;
        Signal<>    _timeout;
        void*       _reserved;

    #if __cplusplus >= 202002L
        AsyncWait*  _awaiter = nullptr;
    #endif
};

#if __cplusplus >= 202002L

/** @brief Awaitable for async one-shot timer delay.

    Wraps the Timer's start() / stop() / timeout() async pattern into a
    C++20 awaitable for use with co_await. The timer is automatically
    started when the awaitable begins and stopped when it completes.

    @ingroup Pt-System-EventLoop
*/
class PT_SYSTEM_API AsyncWait : public Pt::BasicAwaiter<void>
                              , public Pt::Connectable
{
    friend class Timer;

    public:
        /** @brief Construct an awaitable for a one-shot timer delay.

            @param timer Reference to the Timer to delay.
            @param ms Duration in milliseconds.
        */
        AsyncWait(Timer& timer, std::size_t ms);

        ~AsyncWait();

    private:
        void onBegin() override;

        void onCancel() override;

        void onReady() override;

        void onDetach();

        Timer& timer();

        Timer* _timer;
        std::size_t _ms;
};

#endif // __cplusplus >= 202002L

} // namespace System

} // namespace Pt

#endif // Pt_System_Timer_h
