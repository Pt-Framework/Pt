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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301 USA
 */

#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/RegisterTest.h>

#include <Pt/Coroutine.h>
#include <Pt/Generator.h>
#include <Pt/Signal.h>

#include <stdexcept>
#include <utility>

namespace Pt {

#if __cplusplus >= 202002L

class PendingAwaiter : public Pt::Awaiter
{
    public:
        explicit PendingAwaiter(bool& cancelled)
        : _cancelled(cancelled)
        {}

        void await_resume()
        {}

    private:
        void onBegin() override
        {}

        void onCancel() override
        { _cancelled = true; }

        bool& _cancelled;
};


namespace {

// Counts destructions of a frame local.
class DestroyCount
{
    public:
        explicit DestroyCount(int& count)
        : _count(count)
        {}

        DestroyCount(const DestroyCount&) = delete;
        DestroyCount& operator=(const DestroyCount&) = delete;

        ~DestroyCount()
        { ++_count; }

    private:
        int& _count;
};


class ManualAwaiter;

// Shared state of an awaiter that a test completes by hand.
struct ManualState
{
    bool started = false;
    bool cancelled = false;
    bool resumed = false;
    ManualAwaiter* awaiter = nullptr;

    void complete();
};


class ManualAwaiter : public Pt::Awaiter
{
    public:
        explicit ManualAwaiter(ManualState& state)
        : _state(state)
        {}

        ~ManualAwaiter()
        {
            if(_state.awaiter == this)
                _state.awaiter = nullptr;
        }

        void await_resume()
        { _state.resumed = true; }

        void ready()
        { this->setReady(); }

    private:
        void onBegin() override
        {
            _state.started = true;
            _state.awaiter = this;
        }

        void onCancel() override
        {
            _state.cancelled = true;
            _state.awaiter = nullptr;
        }

        ManualState& _state;
};


inline void ManualState::complete()
{
    if(awaiter)
        awaiter->ready();
}


// Awaitable with a void await_suspend() and a configurable await_ready().
class SyncAwaiter : public Pt::AwaiterBase
{
    public:
        SyncAwaiter(bool& suspended, bool& resumed, bool ready)
        : _suspended(suspended)
        , _resumed(resumed)
        , _ready(ready)
        {}

        bool await_ready() const
        { return _ready; }

        template<typename P>
        void await_suspend(std::coroutine_handle<P>)
        { _suspended = true; }

        void await_resume()
        { _resumed = true; }

        void cancel() override
        {}

    private:
        bool& _suspended;
        bool& _resumed;
        bool _ready;
};


class ThrowingAwaiter : public Pt::Awaiter
{
    public:
        void await_resume()
        {}

    private:
        void onBegin() override
        { throw std::runtime_error("begin failed"); }

        void onCancel() override
        {}
};


// Cancels a task or generator from a slot.
class Canceller : public Pt::Connectable
{
    public:
        explicit Canceller(Pt::AwaiterBase& target)
        : _target(&target)
        {}

        void cancel()
        { _target->cancel(); }

    private:
        Pt::AwaiterBase* _target;
};


Pt::Task<> pendingCounted(ManualState& state, int& count)
{
    DestroyCount local(count);
    co_await ManualAwaiter(state);
}


Pt::Task<> nestedCounted(ManualState& state, int& outerCount, int& innerCount)
{
    DestroyCount local(outerCount);
    co_await pendingCounted(state, innerCount);
}


Pt::Task<> cancelSelf(Pt::Task<>& self, int& count, int& countSeen, bool& after)
{
    DestroyCount local(count);
    self.cancel();
    countSeen = count;
    after = true;
    co_return;
}


Pt::Task<> replacement(int& runs)
{
    ++runs;
    co_return;
}


Pt::Task<> assignSelf(Pt::Task<>& self, int& count, int& runs, ManualState& state)
{
    DestroyCount local(count);
    self = replacement(runs);
    co_await ManualAwaiter(state);
}


// Triggers the signal, then reaches a suspension point.
Pt::Task<> signalThenWait(Pt::Signal<>& signal, int& count, ManualState& state)
{
    DestroyCount local(count);
    signal.send();
    co_await ManualAwaiter(state);
}


Pt::Task<> signalThenSync(Pt::Signal<>& signal, int& count, bool& suspended,
                          bool& resumed, bool ready)
{
    DestroyCount local(count);
    signal.send();
    co_await SyncAwaiter(suspended, resumed, ready);
}


Pt::Task<> startedTask(bool& started)
{
    started = true;
    co_return;
}


Pt::Task<> signalThenAwaitTask(Pt::Signal<>& signal, int& count, bool& started)
{
    DestroyCount local(count);
    signal.send();
    co_await startedTask(started);
}


Pt::Task<> innerSignals(Pt::Signal<>& signal, int& count, const int& outerCount,
                        int& outerCountSeen, bool& after, ManualState& state)
{
    DestroyCount local(count);
    signal.send();
    outerCountSeen = outerCount;
    after = true;
    co_await ManualAwaiter(state);
}


Pt::Task<> outerOfSignals(Pt::Signal<>& signal, int& outerCount, int& innerCount,
                          int& outerCountSeen, bool& after, ManualState& state)
{
    DestroyCount local(outerCount);
    co_await innerSignals(signal, innerCount, outerCount, outerCountSeen, after, state);
}


Pt::Task<> waitFor(Pt::Task<>& inner, int& count, bool& resumed)
{
    DestroyCount local(count);
    co_await inner;
    resumed = true;
}


Pt::Generator<int> signalYield(Pt::Signal<>& signal, int& count)
{
    DestroyCount local(count);
    signal.send();
    co_yield 1;
    co_yield 2;
}


Pt::Generator<int> signalReturn(Pt::Signal<>& signal, int& count)
{
    DestroyCount local(count);
    signal.send();
    co_return;
}


Pt::Generator<int> signalThenWaitGenerator(Pt::Signal<>& signal, int& count, ManualState& state)
{
    DestroyCount local(count);
    signal.send();
    co_await ManualAwaiter(state);
    co_yield 1;
}


Pt::Generator<int> waitingGenerator(ManualState& state, int& count)
{
    DestroyCount local(count);
    co_await ManualAwaiter(state);
    co_yield 1;
}


Pt::Task<> ownedGeneratorWaiter(Pt::Signal<>& signal, int& taskCount, int& genCount,
                                ManualState& state)
{
    DestroyCount local(taskCount);
    Pt::Generator<int> gen = signalThenWaitGenerator(signal, genCount, state);
    co_await gen.next();
}


Pt::Task<> foreignGeneratorWaiter(Pt::Generator<int>& gen, int& count)
{
    DestroyCount local(count);
    co_await gen.next();
}


Pt::Task<> consumeCount(Pt::Generator<int>& gen, int& values)
{
    while( co_await gen.next() )
        ++values;
}


Pt::Task<bool> nextOnce(Pt::Generator<int>& gen)
{
    co_return co_await gen.next();
}


Pt::Task<> catchBegin(bool& caught, int& count, ManualState& state)
{
    DestroyCount local(count);

    try
    {
        co_await ThrowingAwaiter();
    }
    catch(const std::runtime_error&)
    {
        caught = true;
    }

    co_await ManualAwaiter(state);
}


Pt::Task<> awaitEmpty(bool& caught)
{
    Pt::Task<> empty;

    try
    {
        co_await empty;
    }
    catch(const std::logic_error&)
    {
        caught = true;
    }
}


Pt::Task<> contextTask(Pt::Signal<>& signal, bool& before, bool& after, bool& reached,
                       bool& again, int& count)
{
    DestroyCount local(count);

    const Pt::TaskContext ctx = co_await Pt::TaskContext::current();
    before = ctx.isCancelled();

    signal.send();
    after = ctx.isCancelled();

    const Pt::TaskContext ctx2 = co_await Pt::TaskContext::current();
    reached = true;
    again = ctx2.isCancelled();
}


Pt::Task<> contextInner(Pt::Signal<>& signal, bool& seen, bool& reached)
{
    signal.send();

    const Pt::TaskContext ctx = co_await Pt::TaskContext::current();
    reached = true;
    seen = ctx.isCancelled();
}


Pt::Task<> contextOuter(Pt::Signal<>& signal, bool& seen, bool& reached)
{
    co_await contextInner(signal, seen, reached);
}


Pt::Generator<int> contextGenerator(bool& seen)
{
    const Pt::TaskContext ctx = co_await Pt::TaskContext::current();
    seen = ctx.isCancelled();
    co_yield 1;
}


struct TaskStates
{
    bool started = false;
    bool pending = false;
    bool running = false;
    bool done = false;
};


Pt::Task<> stateTask(Pt::Task<>& self, TaskStates& states, ManualState& state)
{
    states.started = self.isStarted();
    states.pending = self.isPending();
    states.running = self.isRunning();
    states.done = self.done();
    co_await ManualAwaiter(state);
}


Pt::Task<> stateInner(Pt::Task<>& outer, bool& outerRunning)
{
    outerRunning = outer.isRunning();
    co_return;
}


Pt::Task<> stateOuter(Pt::Task<>& self, bool& outerRunning)
{
    co_await stateInner(self, outerRunning);
}


Pt::Generator<int> stateGenerator(Pt::Generator<int>*& self, TaskStates& states,
                                  ManualState& state)
{
    states.started = self->isStarted();
    states.pending = self->isPending();
    states.running = self->isRunning();
    states.done = self->done();
    co_await ManualAwaiter(state);
    co_yield 1;
}


Pt::Generator<int> yieldSeven()
{
    co_yield 7;
}


Pt::Task<int> valueTask()
{
    co_return 1;
}


Pt::Task<> awaitStored(ManualAwaiter& awaiter)
{
    co_await awaiter;
}


bool hasState(const Pt::Task<>& task, bool started, bool pending, bool running, bool done)
{
    return task.isStarted() == started
        && task.isPending() == pending
        && task.isRunning() == running
        && task.done() == done;
}


bool hasState(const Pt::Generator<int>& gen, bool started, bool pending, bool running, bool done)
{
    return gen.isStarted() == started
        && gen.isPending() == pending
        && gen.isRunning() == running
        && gen.done() == done;
}

} // namespace


class CoroutineTest : public Pt::Unit::TestSuite
{
    public:
        CoroutineTest()
        : Pt::Unit::TestSuite("Pt::CoroutineTest")
        {
            registerMethod("GeneratorTask",                        *this, &CoroutineTest::GeneratorTask);
            registerMethod("GeneratorException",                  *this, &CoroutineTest::GeneratorException);
            registerMethod("TaskException",                       *this, &CoroutineTest::TaskException);
            registerMethod("GeneratorByReference",                *this, &CoroutineTest::GeneratorByReference);
            registerMethod("TaskByReference",                     *this, &CoroutineTest::TaskByReference);
            registerMethod("TaskAssign",                          *this, &CoroutineTest::TaskAssign);
            registerMethod("TaskDestructorCancels",               *this, &CoroutineTest::TaskDestructorCancels);
            registerMethod("NestedTaskDestructorCancels",         *this, &CoroutineTest::NestedTaskDestructorCancels);
            registerMethod("GeneratorCancel",                     *this, &CoroutineTest::GeneratorCancel);
            registerMethod("CancelPending",                       *this, &CoroutineTest::CancelPending);
            registerMethod("CancelNested",                        *this, &CoroutineTest::CancelNested);
            registerMethod("CancelSelf",                          *this, &CoroutineTest::CancelSelf);
            registerMethod("AssignSelf",                          *this, &CoroutineTest::AssignSelf);
            registerMethod("CancelBeforeAwaiter",                 *this, &CoroutineTest::CancelBeforeAwaiter);
            registerMethod("CancelBeforeVoidAwaitable",           *this, &CoroutineTest::CancelBeforeVoidAwaitable);
            registerMethod("CancelBeforeTask",                    *this, &CoroutineTest::CancelBeforeTask);
            registerMethod("CancelBeforeReadyAwaitable",          *this, &CoroutineTest::CancelBeforeReadyAwaitable);
            registerMethod("CancelOuterFromInner",                *this, &CoroutineTest::CancelOuterFromInner);
            registerMethod("CancelMiddle",                        *this, &CoroutineTest::CancelMiddle);
            registerMethod("CancelOuterOfForeignTask",            *this, &CoroutineTest::CancelOuterOfForeignTask);
            registerMethod("CancelTwoFramesOfChain",              *this, &CoroutineTest::CancelTwoFramesOfChain);
            registerMethod("GeneratorCancelAtYield",              *this, &CoroutineTest::GeneratorCancelAtYield);
            registerMethod("GeneratorCancelAtReturn",             *this, &CoroutineTest::GeneratorCancelAtReturn);
            registerMethod("GeneratorCancelsOwnerTask",           *this, &CoroutineTest::GeneratorCancelsOwnerTask);
            registerMethod("GeneratorCancelsForeignConsumer",     *this, &CoroutineTest::GeneratorCancelsForeignConsumer);
            registerMethod("GeneratorConsumerCancel",             *this, &CoroutineTest::GeneratorConsumerCancel);
            registerMethod("AwaiterBeginThrows",                  *this, &CoroutineTest::AwaiterBeginThrows);
            registerMethod("AwaiterCancelNotPending",             *this, &CoroutineTest::AwaiterCancelNotPending);
            registerMethod("ThisTask",                            *this, &CoroutineTest::ThisTask);
            registerMethod("TaskStateQueries",                    *this, &CoroutineTest::TaskStateQueries);
            registerMethod("GeneratorStateQueries",               *this, &CoroutineTest::GeneratorStateQueries);
            registerMethod("GeneratorMoveConstruct",              *this, &CoroutineTest::GeneratorMoveConstruct);
            registerMethod("GeneratorMoveAssign",                 *this, &CoroutineTest::GeneratorMoveAssign);
            registerMethod("ResultThrows",                        *this, &CoroutineTest::ResultThrows);
        }

    protected:
        void GeneratorTask()
        {
            // the sum of 1...5 squared is 1 + 4 + 9 + 16 + 25 = 55
            Pt::Task<int> task = squaresTask(5);
            task.run();

            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_EQUAL(task.result(), 55);
        }

        void GeneratorException()
        {
            Pt::Task<int> task = throwingGeneratorTask();
            task.run();

            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_THROW( task.result(), std::runtime_error );
        }

        void TaskException()
        {
            Pt::Task<int> task = throwingTask();
            task.run();

            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_THROW( task.result(), std::runtime_error );
        }

        void GeneratorByReference()
        {
            // Generator yields int& into its own frame locals;
            // consumer doubles each value in place and sums: (10+20+30)*2 = 120
            Pt::Task<int> task = refsTask();
            task.run();

            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_EQUAL( task.result(), 120 );
        }

        void TaskByReference()
        {
            // Inner Task<int&> returns a reference to a local in the outer frame;
            // outer modifies through the reference: 5 * 10 = 50
            Pt::Task<int> task = modifyRefTask();
            task.run();

            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_EQUAL( task.result(), 50 );
        }

        void TaskAssign()
        {
            // Test default constructor
            Pt::Task<int> task;
            PT_UNIT_ASSERT( ! task );  // Should have no handle

            // Test move assignment
            task = squaresTask(3);  // 1² + 2² + 3² = 14
            PT_UNIT_ASSERT( task );  // Should have a handle now

            // Verify task runs correctly
            task.run();
            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_EQUAL( task.result(), 14 );
        }

        void TaskDestructorCancels()
        {
            bool cancelled = false;

            {
                Pt::Task<> task = pendingTask(cancelled);
                task.run();
                PT_UNIT_ASSERT( task );
            }

            PT_UNIT_ASSERT( cancelled );
        }

        void NestedTaskDestructorCancels()
        {
            bool cancelled = false;

            {
                Pt::Task<> task = nestedPendingTask(cancelled);
                task.run();
                PT_UNIT_ASSERT( task );
            }

            PT_UNIT_ASSERT( cancelled );
        }

        void GeneratorCancel()
        {
            bool cancelled = false;
            Pt::Generator<int> generator = pendingGenerator(cancelled);
            Pt::Task<> task = awaitNext(generator);
            task.run();

            generator.cancel();
            PT_UNIT_ASSERT( cancelled );

            task.cancel();
            PT_UNIT_ASSERT( ! task );
        }

        void CancelPending()
        {
            ManualState state;
            int count = 0;

            Pt::Task<> task = pendingCounted(state, count);
            task.run();
            PT_UNIT_ASSERT( state.started );

            task.cancel();
            PT_UNIT_ASSERT( state.cancelled );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelNested()
        {
            ManualState state;
            int outerCount = 0;
            int innerCount = 0;

            Pt::Task<> task = nestedCounted(state, outerCount, innerCount);
            task.run();
            PT_UNIT_ASSERT( state.started );

            task.cancel();
            PT_UNIT_ASSERT( state.cancelled );
            PT_UNIT_ASSERT_EQUAL( outerCount, 1 );
            PT_UNIT_ASSERT_EQUAL( innerCount, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelSelf()
        {
            int count = 0;
            int countSeen = -1;
            bool after = false;

            Pt::Task<> task;
            task = cancelSelf(task, count, countSeen, after);
            task.run();

            // the body runs on and its locals live until it ends
            PT_UNIT_ASSERT( after );
            PT_UNIT_ASSERT_EQUAL( countSeen, 0 );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void AssignSelf()
        {
            ManualState state;
            int count = 0;
            int runs = 0;

            Pt::Task<> task;
            task = assignSelf(task, count, runs, state);
            task.run();

            // the old frame is gone, the new task has not run yet
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT( task );
            PT_UNIT_ASSERT( ! task.isStarted() );
            PT_UNIT_ASSERT_EQUAL( runs, 0 );

            task.run();
            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT_EQUAL( runs, 1 );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
        }

        void CancelBeforeAwaiter()
        {
            Pt::Signal<> signal;
            ManualState state;
            int count = 0;

            Pt::Task<> task = signalThenWait(signal, count, state);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();
            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelBeforeVoidAwaitable()
        {
            Pt::Signal<> signal;
            bool suspended = false;
            bool resumed = false;
            int count = 0;

            Pt::Task<> task = signalThenSync(signal, count, suspended, resumed, false);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();
            PT_UNIT_ASSERT( ! suspended );
            PT_UNIT_ASSERT( ! resumed );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelBeforeTask()
        {
            Pt::Signal<> signal;
            bool started = false;
            int count = 0;

            Pt::Task<> task = signalThenAwaitTask(signal, count, started);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();
            PT_UNIT_ASSERT( ! started );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelBeforeReadyAwaitable()
        {
            Pt::Signal<> signal;
            bool suspended = false;
            bool resumed = false;
            int count = 0;

            Pt::Task<> task = signalThenSync(signal, count, suspended, resumed, true);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            // a cancelled task does not continue even if the awaitable is ready
            task.run();
            PT_UNIT_ASSERT( ! suspended );
            PT_UNIT_ASSERT( ! resumed );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelOuterFromInner()
        {
            Pt::Signal<> signal;
            ManualState state;
            int outerCount = 0;
            int innerCount = 0;
            int outerCountSeen = -1;
            bool after = false;

            Pt::Task<> task = outerOfSignals(signal, outerCount, innerCount,
                                             outerCountSeen, after, state);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();

            // the inner task runs on and the outer locals live until then
            PT_UNIT_ASSERT( after );
            PT_UNIT_ASSERT_EQUAL( outerCountSeen, 0 );
            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( outerCount, 1 );
            PT_UNIT_ASSERT_EQUAL( innerCount, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void CancelMiddle()
        {
            Pt::Signal<> signal;
            ManualState state;
            int middleCount = 0;
            int outerCount = 0;
            bool resumed = false;

            Pt::Task<> middle = signalThenWait(signal, middleCount, state);
            Canceller canceller(middle);
            signal += Pt::slot(canceller, &Canceller::cancel);

            Pt::Task<> outer = waitFor(middle, outerCount, resumed);
            outer.run();

            PT_UNIT_ASSERT_EQUAL( middleCount, 1 );
            PT_UNIT_ASSERT( ! middle );

            // the awaiting task is not resumed, its owner has to cancel it
            PT_UNIT_ASSERT( outer );
            PT_UNIT_ASSERT( outer.isPending() );
            PT_UNIT_ASSERT( ! outer.isRunning() );
            PT_UNIT_ASSERT_EQUAL( outerCount, 0 );
            PT_UNIT_ASSERT( ! resumed );

            outer.cancel();
            PT_UNIT_ASSERT_EQUAL( outerCount, 1 );
            PT_UNIT_ASSERT( ! outer );
            PT_UNIT_ASSERT( ! resumed );
        }

        void CancelOuterOfForeignTask()
        {
            Pt::Signal<> signal;
            ManualState state;
            int innerCount = 0;
            int outerCount = 0;
            bool resumed = false;

            Pt::Task<> inner = signalThenWait(signal, innerCount, state);
            Pt::Task<> outer = waitFor(inner, outerCount, resumed);
            Canceller canceller(outer);
            signal += Pt::slot(canceller, &Canceller::cancel);

            outer.run();

            // the awaited task is held elsewhere and is cancelled with its waiter
            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( innerCount, 1 );
            PT_UNIT_ASSERT_EQUAL( outerCount, 1 );
            PT_UNIT_ASSERT( ! inner );
            PT_UNIT_ASSERT( ! outer );
            PT_UNIT_ASSERT( ! resumed );
        }

        void CancelTwoFramesOfChain()
        {
            Pt::Signal<> signal;
            ManualState state;
            int innerCount = 0;
            int outerCount = 0;
            bool resumed = false;

            Pt::Task<> inner = signalThenWait(signal, innerCount, state);
            Pt::Task<> outer = waitFor(inner, outerCount, resumed);
            Canceller cancelInner(inner);
            Canceller cancelOuter(outer);
            signal += Pt::slot(cancelInner, &Canceller::cancel);
            signal += Pt::slot(cancelOuter, &Canceller::cancel);

            outer.run();

            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( innerCount, 1 );
            PT_UNIT_ASSERT_EQUAL( outerCount, 1 );
            PT_UNIT_ASSERT( ! inner );
            PT_UNIT_ASSERT( ! outer );
        }

        void GeneratorCancelAtYield()
        {
            Pt::Signal<> signal;
            int count = 0;
            int values = 0;

            Pt::Generator<int> gen = signalYield(signal, count);
            Canceller canceller(gen);
            signal += Pt::slot(canceller, &Canceller::cancel);

            Pt::Task<> task = consumeCount(gen, values);
            task.run();

            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! gen );
            PT_UNIT_ASSERT_EQUAL( values, 0 );

            // the consumer is not resumed, its owner has to cancel it
            PT_UNIT_ASSERT( task.isPending() );
            task.cancel();
            PT_UNIT_ASSERT( ! task );
        }

        void GeneratorCancelAtReturn()
        {
            Pt::Signal<> signal;
            int count = 0;
            int values = 0;

            Pt::Generator<int> gen = signalReturn(signal, count);
            Canceller canceller(gen);
            signal += Pt::slot(canceller, &Canceller::cancel);

            Pt::Task<> task = consumeCount(gen, values);
            task.run();

            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! gen );
            PT_UNIT_ASSERT_EQUAL( values, 0 );
            PT_UNIT_ASSERT( task.isPending() );

            task.cancel();
            PT_UNIT_ASSERT( ! task );
        }

        void GeneratorCancelsOwnerTask()
        {
            Pt::Signal<> signal;
            ManualState state;
            int taskCount = 0;
            int genCount = 0;

            Pt::Task<> task = ownedGeneratorWaiter(signal, taskCount, genCount, state);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();

            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( genCount, 1 );
            PT_UNIT_ASSERT_EQUAL( taskCount, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void GeneratorCancelsForeignConsumer()
        {
            Pt::Signal<> signal;
            ManualState state;
            int taskCount = 0;
            int genCount = 0;

            Pt::Generator<int> gen = signalThenWaitGenerator(signal, genCount, state);
            Pt::Task<> task = foreignGeneratorWaiter(gen, taskCount);
            Canceller canceller(task);
            signal += Pt::slot(canceller, &Canceller::cancel);

            task.run();

            PT_UNIT_ASSERT( ! state.started );
            PT_UNIT_ASSERT_EQUAL( genCount, 1 );
            PT_UNIT_ASSERT_EQUAL( taskCount, 1 );
            PT_UNIT_ASSERT( ! task );

            // the generator was cancelled with its consumer
            PT_UNIT_ASSERT( ! gen );

            Pt::Task<bool> next = nextOnce(gen);
            next.run();
            PT_UNIT_ASSERT( next.done() );
            PT_UNIT_ASSERT( ! next.result() );
        }

        void GeneratorConsumerCancel()
        {
            ManualState state;
            int taskCount = 0;
            int genCount = 0;

            Pt::Generator<int> gen = waitingGenerator(state, genCount);
            Pt::Task<> task = foreignGeneratorWaiter(gen, taskCount);
            task.run();
            PT_UNIT_ASSERT( state.started );

            task.cancel();
            PT_UNIT_ASSERT( state.cancelled );
            PT_UNIT_ASSERT_EQUAL( genCount, 1 );
            PT_UNIT_ASSERT_EQUAL( taskCount, 1 );
            PT_UNIT_ASSERT( ! gen );
            PT_UNIT_ASSERT( ! task );
        }

        void AwaiterBeginThrows()
        {
            ManualState state;
            bool caught = false;
            int count = 0;

            Pt::Task<> task = catchBegin(caught, count, state);
            task.run();

            // the exception surfaces at the co_await and the task goes on
            PT_UNIT_ASSERT( caught );
            PT_UNIT_ASSERT( state.started );
            PT_UNIT_ASSERT( task.isPending() );
            PT_UNIT_ASSERT( ! task.isRunning() );

            task.cancel();
            PT_UNIT_ASSERT( state.cancelled );
            PT_UNIT_ASSERT_EQUAL( count, 1 );
            PT_UNIT_ASSERT( ! task );
        }

        void AwaiterCancelNotPending()
        {
            ManualState state;
            ManualAwaiter awaiter(state);

            // never started, so there is nothing to abort
            awaiter.cancel();
            PT_UNIT_ASSERT( ! state.cancelled );

            Pt::Task<> task = awaitStored(awaiter);
            task.run();
            PT_UNIT_ASSERT( state.started );

            state.complete();
            PT_UNIT_ASSERT( task.done() );

            // completed, so there is nothing to abort
            awaiter.cancel();
            PT_UNIT_ASSERT( ! state.cancelled );
        }

        void ThisTask()
        {
            {
                Pt::Signal<> signal;
                bool before = true;
                bool after = false;
                bool reached = false;
                bool again = false;
                int count = 0;

                Pt::Task<> task = contextTask(signal, before, after, reached, again, count);
                Canceller canceller(task);
                signal += Pt::slot(canceller, &Canceller::cancel);
                task.run();

                // asking for the context is not a cancellation point
                PT_UNIT_ASSERT( ! before );
                PT_UNIT_ASSERT( after );
                PT_UNIT_ASSERT( reached );
                PT_UNIT_ASSERT( again );
                PT_UNIT_ASSERT_EQUAL( count, 1 );
                PT_UNIT_ASSERT( ! task );
            }

            {
                Pt::Signal<> signal;
                bool seen = false;
                bool reached = false;

                Pt::Task<> task = contextOuter(signal, seen, reached);
                Canceller canceller(task);
                signal += Pt::slot(canceller, &Canceller::cancel);
                task.run();

                // the inner task sees the cancellation of the outer task
                PT_UNIT_ASSERT( reached );
                PT_UNIT_ASSERT( seen );
                PT_UNIT_ASSERT( ! task );
            }

            {
                bool seen = true;
                int values = 0;

                Pt::Generator<int> gen = contextGenerator(seen);
                Pt::Task<> task = consumeCount(gen, values);
                task.run();

                PT_UNIT_ASSERT( ! seen );
                PT_UNIT_ASSERT_EQUAL( values, 1 );
            }
        }

        void TaskStateQueries()
        {
            Pt::Task<> empty;
            PT_UNIT_ASSERT( ! empty );
            PT_UNIT_ASSERT( hasState(empty, false, false, false, false) );

            ManualState state;
            TaskStates states;

            Pt::Task<> task;
            task = stateTask(task, states, state);
            PT_UNIT_ASSERT( task );
            PT_UNIT_ASSERT( hasState(task, false, false, false, false) );

            task.run();
            PT_UNIT_ASSERT( states.started );
            PT_UNIT_ASSERT( states.pending );
            PT_UNIT_ASSERT( states.running );
            PT_UNIT_ASSERT( ! states.done );
            PT_UNIT_ASSERT( hasState(task, true, true, false, false) );

            state.complete();
            PT_UNIT_ASSERT( hasState(task, true, false, false, true) );

            // the whole chain is running while an awaited task executes
            bool outerRunning = false;
            Pt::Task<> outer;
            outer = stateOuter(outer, outerRunning);
            outer.run();
            PT_UNIT_ASSERT( outerRunning );
            PT_UNIT_ASSERT( hasState(outer, true, false, false, true) );

            ManualState otherState;
            int count = 0;
            Pt::Task<> cancelled = pendingCounted(otherState, count);
            cancelled.run();
            cancelled.cancel();
            PT_UNIT_ASSERT( hasState(cancelled, false, false, false, false) );
        }

        void GeneratorStateQueries()
        {
            ManualState state;
            TaskStates states;
            Pt::Generator<int>* self = nullptr;

            Pt::Generator<int> gen = stateGenerator(self, states, state);
            self = &gen;
            PT_UNIT_ASSERT( hasState(gen, false, false, false, false) );

            Pt::Task<bool> first = nextOnce(gen);
            first.run();
            PT_UNIT_ASSERT( states.started );
            PT_UNIT_ASSERT( states.pending );
            PT_UNIT_ASSERT( states.running );
            PT_UNIT_ASSERT( ! states.done );
            PT_UNIT_ASSERT( hasState(gen, true, true, false, false) );

            state.complete();
            PT_UNIT_ASSERT( first.done() );
            PT_UNIT_ASSERT( first.result() );
            PT_UNIT_ASSERT( hasState(gen, true, false, false, false) );

            Pt::Task<bool> second = nextOnce(gen);
            second.run();
            PT_UNIT_ASSERT( second.done() );
            PT_UNIT_ASSERT( ! second.result() );
            PT_UNIT_ASSERT( hasState(gen, true, false, false, true) );

            Pt::Generator<int> moved(std::move(gen));
            PT_UNIT_ASSERT( hasState(gen, false, false, false, false) );
            PT_UNIT_ASSERT( hasState(moved, true, false, false, true) );
        }

        void GeneratorMoveConstruct()
        {
            ManualState state;
            int count = 0;

            Pt::Generator<int> a = waitingGenerator(state, count);
            Pt::Task<bool> task = nextOnce(a);
            task.run();
            PT_UNIT_ASSERT( a.isPending() );

            // the pending next() follows the generator
            Pt::Generator<int> b(std::move(a));
            PT_UNIT_ASSERT( ! a );
            PT_UNIT_ASSERT( ! a.isPending() );
            PT_UNIT_ASSERT( b.isPending() );

            state.complete();
            PT_UNIT_ASSERT( task.done() );
            PT_UNIT_ASSERT( task.result() );
            PT_UNIT_ASSERT( ! b.isPending() );
            PT_UNIT_ASSERT_EQUAL( b.value(), 1 );

            int values = 0;
            Pt::Generator<int> c = yieldSeven();
            Pt::Generator<int> d(std::move(c));
            Pt::Task<> consumer = consumeCount(d, values);
            consumer.run();
            PT_UNIT_ASSERT( consumer.done() );
            PT_UNIT_ASSERT_EQUAL( values, 1 );
        }

        void GeneratorMoveAssign()
        {
            ManualState oldState;
            ManualState newState;
            int oldCount = 0;
            int newCount = 0;

            Pt::Generator<int> target = waitingGenerator(oldState, oldCount);
            Pt::Task<bool> oldTask = nextOnce(target);
            oldTask.run();
            PT_UNIT_ASSERT( target.isPending() );

            Pt::Generator<int> source = waitingGenerator(newState, newCount);
            Pt::Task<bool> newTask = nextOnce(source);
            newTask.run();

            // the old frame is cancelled, the pending next() of the source follows
            target = std::move(source);
            PT_UNIT_ASSERT( oldState.cancelled );
            PT_UNIT_ASSERT_EQUAL( oldCount, 1 );
            PT_UNIT_ASSERT( ! source );
            PT_UNIT_ASSERT( ! source.isPending() );
            PT_UNIT_ASSERT( target.isPending() );
            PT_UNIT_ASSERT( ! oldTask.done() );

            newState.complete();
            PT_UNIT_ASSERT( newTask.done() );
            PT_UNIT_ASSERT( newTask.result() );
            PT_UNIT_ASSERT( ! target.isPending() );
            PT_UNIT_ASSERT_EQUAL( target.value(), 1 );

            oldTask.cancel();
            PT_UNIT_ASSERT( ! oldTask );
        }

        void ResultThrows()
        {
            Pt::Task<int> empty;
            PT_UNIT_ASSERT_THROW( empty.result(), std::logic_error );

            Pt::Task<int> created = valueTask();
            PT_UNIT_ASSERT_THROW( created.result(), std::logic_error );
            created.run();
            PT_UNIT_ASSERT_EQUAL( created.result(), 1 );

            ManualState state;
            int count = 0;
            Pt::Task<> pending = pendingCounted(state, count);
            pending.run();
            PT_UNIT_ASSERT_THROW( pending.result(), std::logic_error );

            bool caught = false;
            Pt::Task<> awaitsEmpty = awaitEmpty(caught);
            awaitsEmpty.run();
            PT_UNIT_ASSERT( caught );
            PT_UNIT_ASSERT( awaitsEmpty.done() );

            Pt::Generator<int> gen = yieldSeven();
            PT_UNIT_ASSERT_THROW( gen.value(), std::logic_error );

            Pt::Task<bool> first = nextOnce(gen);
            first.run();
            PT_UNIT_ASSERT( first.result() );
            PT_UNIT_ASSERT_EQUAL( gen.value(), 7 );

            Pt::Task<bool> second = nextOnce(gen);
            second.run();
            PT_UNIT_ASSERT( ! second.result() );
            PT_UNIT_ASSERT_THROW( gen.value(), std::logic_error );

            Pt::Generator<int> moved(std::move(gen));
            PT_UNIT_ASSERT_THROW( gen.value(), std::logic_error );
        }

    private:
        Pt::Generator<int> throwingGenerator()
        {
            co_yield 1;
            co_yield 2;
            throw std::runtime_error("generator error");
        }

        Pt::Task<int> throwingGeneratorTask()
        {
            auto gen = throwingGenerator();
            int sum = 0;

            while( co_await gen.next() )
                sum += gen.value();

            co_return sum;
        }

        Pt::Task<int> throwingInnerTask()
        {
            throw std::runtime_error("task error");
            co_return 0;
        }

        Pt::Task<int> throwingTask()
        {
            int val = co_await throwingInnerTask();
            co_return val;
        }

        Pt::Generator<int&> refs()
        {
            int values[3] = {10, 20, 30};
            co_yield values[0];
            co_yield values[1];
            co_yield values[2];
        }

        Pt::Task<int> refsTask()
        {
            auto gen = refs();
            int sum = 0;
            while( co_await gen.next() )
            {
                int& v = gen.value();
                v *= 2;
                sum += v;
            }
            co_return sum;
        }

        Pt::Task<int&> refTask(int& val)
        {
            co_return val;
        }

        Pt::Task<int> modifyRefTask()
        {
            int x = 5;
            decltype(auto) ref = co_await refTask(x);
            ref *= 10;
            co_return x;
        }

        Pt::Generator<int> squares(int upTo)
        {
            for (int i = 1; i <= upTo; ++i)
                co_yield i * i;
        }

        Pt::Task<int> squaresTask(int upTo)
        {
            auto gen = squares(upTo);
            int sum = 0;

            while( co_await gen.next() )
                sum += gen.value();

            co_return sum;
        }

        Pt::Task<> pendingTask(bool& cancelled)
        {
            co_await PendingAwaiter(cancelled);
        }

        Pt::Task<> nestedPendingTask(bool& cancelled)
        {
            co_await pendingTask(cancelled);
        }

        Pt::Generator<int> pendingGenerator(bool& cancelled)
        {
            co_await PendingAwaiter(cancelled);
            co_yield 1;
        }

        Pt::Task<> awaitNext(Pt::Generator<int>& generator)
        {
            co_await generator.next();
        }
};

Pt::Unit::RegisterTest<CoroutineTest> _registerCoroutineTest;

#endif // __cplusplus >= 202002L

} // namespace Pt