#pragma once
// Host stand-in for the background task (components/reterminal_e1001/worker.h).
// Tests choose how a job runs with fake::worker_mode.
#include <atomic>
#include <thread>

namespace fake {

enum class WorkerMode {
  INLINE,  // inside start(), so one loop() does a whole refresh
  HELD,    // only when the test calls run_held()
  THREAD,  // in a real thread, as on the device
};
extern WorkerMode worker_mode;
extern bool worker_setup_ok;

}  // namespace fake

namespace esphome {
namespace reterminal_e1001 {

class Worker {
 public:
  using Job = void (*)(void *arg);

  Worker() = default;
  Worker(const Worker &) = delete;
  Worker &operator=(const Worker &) = delete;
  ~Worker() { this->join_(); }

  bool setup() { return fake::worker_setup_ok; }

  void start(Job job, void *arg) {
    this->join_();
    this->busy_.store(true, std::memory_order_relaxed);
    this->job_ = job;
    this->arg_ = arg;
    if (fake::worker_mode == fake::WorkerMode::INLINE) {
      this->run_();
    } else if (fake::worker_mode == fake::WorkerMode::THREAD) {
      this->thread_ = std::thread([this] { this->run_(); });
    }
  }

  bool busy() const { return this->busy_.load(std::memory_order_acquire); }

  // HELD mode: run the started job, if there is one, to its end.
  void run_held() {
    if (this->busy() && !this->thread_.joinable()) {
      this->run_();
    }
  }

 private:
  void run_() {
    this->job_(this->arg_);
    this->busy_.store(false, std::memory_order_release);
  }
  void join_() {
    if (this->thread_.joinable()) {
      this->thread_.join();
    }
  }

  std::atomic<bool> busy_{false};
  Job job_{nullptr};
  void *arg_{nullptr};
  std::thread thread_;
};

}  // namespace reterminal_e1001
}  // namespace esphome
