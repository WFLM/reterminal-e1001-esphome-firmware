#include "worker.h"

#ifndef RETERMINAL_E1001_HOST_TEST

namespace esphome {
namespace reterminal_e1001 {

static constexpr uint32_t STACK_SIZE = 8192;
// The main loop runs on core 1 with the same priority. Wi-Fi shares core 0 but
// has a higher priority, so a refresh delays neither.
static constexpr UBaseType_t PRIORITY = 1;
static constexpr BaseType_t CORE = 0;

bool Worker::setup() {
  return this->task_handle_.create(Worker::task_, "e1001_display", STACK_SIZE, this, PRIORITY, false, CORE);
}

void Worker::start(Job job, void *arg) {
  this->job_ = job;
  this->arg_ = arg;
  this->busy_.store(true, std::memory_order_relaxed);
  xTaskNotifyGive(this->task_handle_.get_handle());
}

void Worker::task_(void *arg) {
  auto *self = static_cast<Worker *>(arg);
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    self->job_(self->arg_);
    self->busy_.store(false, std::memory_order_release);
  }
}

}  // namespace reterminal_e1001
}  // namespace esphome

#endif
