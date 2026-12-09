#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

// A shared pool of worker threads. Threads pick up tasks as they become free, so faster cores do more of
// the work on CPUs that mix core speeds. Results must not depend on which thread runs which task.
class WorkerPool {
public:
    static WorkerPool& instance() {
        static WorkerPool pool;
        return pool;
    }

    WorkerPool(const WorkerPool&) = delete;
    WorkerPool& operator=(const WorkerPool&) = delete;

    // Runs task(i) for every i in [0, count) and returns when all are done. The first exception thrown by
    // a task is rethrown here. Tasks must not call forEach themselves.
    void forEach(size_t count, const std::function<void(size_t)>& task) {
        if (count == 0) return;

        {
            std::lock_guard lock(m_mutex);
            m_task = &task;
            m_count = count;
            m_next.store(0, std::memory_order_relaxed);
            m_error = nullptr;
            m_workersBusy = m_workers.size();
            ++m_generation;
        }
        m_workAvailable.notify_all();

        runTasks(task, count); // The calling thread works too

        std::unique_lock lock(m_mutex);
        m_workersDone.wait(lock, [this] { return m_workersBusy == 0; });
        m_task = nullptr;
        if (m_error) std::rethrow_exception(m_error);
    }

private:
    std::vector<std::jthread> m_workers;
    std::mutex m_mutex;
    std::condition_variable m_workAvailable;
    std::condition_variable m_workersDone;
    const std::function<void(size_t)>* m_task = nullptr;
    size_t m_count = 0;
    std::atomic<size_t> m_next{ 0 };
    size_t m_workersBusy = 0;
    unsigned long long m_generation = 0;
    bool m_stopping = false;
    std::exception_ptr m_error;

    WorkerPool() {
        const unsigned int hardwareThreads = std::thread::hardware_concurrency();
        const unsigned int threadCount = (hardwareThreads > 0) ? hardwareThreads : 4;
        m_workers.reserve(threadCount - 1);
        for (unsigned int i = 0; i + 1 < threadCount; ++i) {
            m_workers.emplace_back([this] { workerLoop(); });
        }
    }

    ~WorkerPool() {
        {
            std::lock_guard lock(m_mutex);
            m_stopping = true;
        }
        m_workAvailable.notify_all();
    }

    void workerLoop() {
        unsigned long long seenGeneration = 0;
        std::unique_lock lock(m_mutex);
        while (true) {
            m_workAvailable.wait(lock, [&] { return m_stopping || m_generation != seenGeneration; });
            if (m_stopping) return;
            seenGeneration = m_generation;

            const auto* task = m_task;
            const size_t count = m_count;
            lock.unlock();
            runTasks(*task, count);
            lock.lock();

            if (--m_workersBusy == 0) m_workersDone.notify_one();
        }
    }

    void runTasks(const std::function<void(size_t)>& task, size_t count) {
        size_t i;
        while ((i = m_next.fetch_add(1, std::memory_order_relaxed)) < count) {
            try {
                task(i);
            }
            catch (...) {
                std::lock_guard lock(m_mutex);
                if (!m_error) m_error = std::current_exception();
                m_next.store(count, std::memory_order_relaxed);
            }
        }
    }
};

// Splits [0, total) into blocks of blockSize and runs body(blockIndex, begin, end) for each, in parallel.
// The blocks don't depend on the thread count, so per-block results can be merged in a repeatable order.
template <typename Body>
void parallelBlocks(size_t total, size_t blockSize, Body&& body) {
    const size_t blockCount = (total + blockSize - 1) / blockSize;
    WorkerPool::instance().forEach(blockCount, [&](size_t block) {
        const size_t begin = block * blockSize;
        body(block, begin, std::min(begin + blockSize, total));
    });
}
