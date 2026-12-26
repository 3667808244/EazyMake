#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

namespace ezmk::common {

// Simple thread pool for parallel compilation tasks.
// Fixed number of worker threads that pull from a shared task queue.
class ThreadPool {
public:
    explicit ThreadPool(size_t num_threads)
        : _stop(false) {
        if (num_threads == 0) {
            throw std::invalid_argument(
                "ThreadPool: num_threads must be at least 1");
        }
        try {
            for (size_t i = 0; i < num_threads; ++i) {
                _workers.emplace_back([this] {
                    while (true) {
                        std::function<void()> task;
                        {
                            std::unique_lock<std::mutex> lock(_queue_mutex);
                            _condition.wait(lock, [this] {
                                return _stop || !_tasks.empty();
                            });
                            if (_stop && _tasks.empty()) return;
                            task = std::move(_tasks.front());
                            _tasks.pop();
                        }
                        task();
                    }
                });
            }
        } catch (...) {
            // 1.4.11 Q4-09: if a worker thread cannot be created, unwinding the
            // constructor would destroy joinable std::threads -> std::terminate.
            // Stop, wake and join the workers already created, then rethrow.
            {
                std::lock_guard<std::mutex> lock(_queue_mutex);
                _stop = true;
            }
            _condition.notify_all();
            for (auto& w : _workers) {
                if (w.joinable()) w.join();
            }
            throw;
        }
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(_queue_mutex);
            _stop = true;
        }
        _condition.notify_all();
        for (auto& worker : _workers) {
            if (worker.joinable()) worker.join();
        }
    }

    // Submit a callable and return a future for its result.
    template <typename F>
    auto submit(F&& f) -> std::future<decltype(f())> {
        using ResultType = decltype(f());
        auto promise = std::make_shared<std::promise<ResultType>>();
        auto future = promise->get_future();

        {
            std::lock_guard<std::mutex> lock(_queue_mutex);
            if (_stop) {
                promise->set_exception(std::make_exception_ptr(
                    std::runtime_error("ThreadPool is stopped")));
                return future;
            }
            _tasks.emplace([promise, fn = std::forward<F>(f)]() mutable {
                try {
                    if constexpr (std::is_void_v<ResultType>) {
                        fn();
                        promise->set_value();
                    } else {
                        promise->set_value(fn());
                    }
                } catch (...) {
                    promise->set_exception(std::current_exception());
                }
            });
        }
        _condition.notify_one();
        return future;
    }

    size_t size() const { return _workers.size(); }

    // Non-copyable, non-movable
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

private:
    std::vector<std::thread> _workers;
    std::queue<std::function<void()>> _tasks;
    std::mutex _queue_mutex;
    std::condition_variable _condition;
    bool _stop;
};

} // namespace ezmk::common
