#include "ThreadPool.h"

inline ThreadPool::ThreadPool(int N) : n(N) {
  if (n <= 0) {
    n = 1;
  }

  for (int i = 0; i < n; ++i) {
    pool.emplace_back([this] { work(); });
  }
}

inline void ThreadPool::work() {
  while (true) {
    std::function<void()> task;

    {
      std::unique_lock<std::mutex> lock(m);

      cv.wait(lock, [this] { return exit || !tasks.empty(); });

      if (exit && tasks.empty()) {
        return;
      }

      task = std::move(tasks.front());
      tasks.pop();
      ++active_tasks;
    }

    try {
      task();
    } catch (...) {
      // Пока просто не даём потоку умереть.
      // Позже можно сохранить exception_ptr и пробросить в главный поток.
    }

    {
      std::lock_guard<std::mutex> lock(m);
      --active_tasks;

      if (tasks.empty() && active_tasks == 0) {
        done_cv.notify_all();
      }
    }
  }
}

inline void ThreadPool::push_task(std::function<void()> task) {
  {
    std::lock_guard<std::mutex> lock(m);

    if (exit) {
      std::cout << "Невозможно добавить задачу: пул завершает работу!\n";
      return;
    }

    tasks.push(std::move(task));
  }

  cv.notify_one();
}

inline void ThreadPool::wait_all() {
  std::unique_lock<std::mutex> lock(m);

  done_cv.wait(lock, [this] { return tasks.empty() && active_tasks == 0; });
}

inline int ThreadPool::get_num() const { return n; }

inline ThreadPool::~ThreadPool() {
  wait_all();

  {
    std::lock_guard<std::mutex> lock(m);
    exit = true;
  }

  cv.notify_all();

  for (auto &t : pool) {
    if (t.joinable()) {
      t.join();
    }
  }
}