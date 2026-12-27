/*
    A long calculation in pieces, for a page without threads: a coroutine that stops now and then, until resume() is called.
    One can wait for another with co_await. The equaliser's optimiser is one: CMakeLists.txt puts the stops into LBFGSpp.
*/

#pragma once

#include <coroutine>
#include <exception>
#include <memory>
#include <utility>

/** Shared by a coroutine and those it waits for. */
struct StepsPosition
{
    std::coroutine_handle<> next;
    bool isPause = true;
};

template <typename Result>
class Steps
{
public:
    struct promise_type
    {
        Result result {};
        std::exception_ptr exception;
        std::coroutine_handle<> waiting; // goes on when this one is done
        StepsPosition* position = nullptr;

        Steps get_return_object() { return Steps (std::coroutine_handle<promise_type>::from_promise (*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }
        void return_value (Result r) { result = std::move (r); }
        void unhandled_exception() { exception = std::current_exception(); }

        std::suspend_always final_suspend() noexcept
        {
            if (waiting)
                *position = { waiting, false };
            return {};
        }
    };

    Steps (Steps&& other) noexcept : handle (std::exchange (other.handle, {})), position (std::move (other.position)) {}
    ~Steps()
    {
        if (handle)
            handle.destroy();
    }

    bool isDone() const { return handle.done(); }

    /** Until the next co_await std::suspend_always, or the end. */
    void resume()
    {
        if (position == nullptr)
        {
            position = std::make_unique<StepsPosition> (StepsPosition { handle });
            handle.promise().position = position.get();
        }
        do
        {
            position->isPause = true;
            position->next.resume();
        } while (! position->isPause);
    }

    bool await_ready() const noexcept { return false; }

    template <typename Outer>
    void await_suspend (std::coroutine_handle<Outer> outer) noexcept
    {
        auto& promise = handle.promise();
        promise.waiting = outer;
        promise.position = outer.promise().position;
        *promise.position = { handle, false };
    }

    Result await_resume()
    {
        if (handle.promise().exception)
            std::rethrow_exception (handle.promise().exception);
        return std::move (handle.promise().result);
    }

private:
    explicit Steps (std::coroutine_handle<promise_type> h) : handle (h) {}

    std::coroutine_handle<promise_type> handle;
    std::unique_ptr<StepsPosition> position;
};
