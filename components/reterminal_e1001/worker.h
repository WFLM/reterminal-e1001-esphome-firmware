#pragma once
// Runs one job at a time in a FreeRTOS task of its own. A display update takes
// about 3 seconds, nearly all of it waiting; here it does not stop the main loop.

#ifdef RETERMINAL_E1001_HOST_TEST

#include "host_worker.h"

#else

#include <atomic>

#include "esphome/core/static_task.h"

namespace esphome {
namespace reterminal_e1001 {

class Worker {
 public:
  using Job = void (*)(void *arg);

  // Create the task. False if there is no memory for it.
  bool setup();
  // Run job(arg) in the task. Only while busy() is false.
  void start(Job job, void *arg);
  // True until the started job has returned; its results can be read after that.
  bool busy() const { return this->busy_.load(std::memory_order_acquire); }

 private:
  static void task_(void *arg);

  StaticTask task_handle_;
  std::atomic<bool> busy_{false};
  Job job_{nullptr};
  void *arg_{nullptr};
};

}  // namespace reterminal_e1001
}  // namespace esphome

#endif
