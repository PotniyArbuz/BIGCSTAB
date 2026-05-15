#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <iostream>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

class ThreadPool {
private:
  int n;
  std::mutex m;
  std::condition_variable cv;
  std::condition_variable done_cv;

  std::vector<std::thread> pool;
  std::queue<std::function<void()>> tasks;

  bool exit = false;
  size_t active_tasks = 0;

public:
  inline ThreadPool(int N);
  inline ~ThreadPool();

  inline void work();
  inline void push_task(std::function<void()> task);
  inline void wait_all();

  inline int get_num() const;
};

#include "ThreadPool.tpp"

#endif // THREAD_POOL_H