#pragma once

#include <cstddef>
#include <cstdint>

#include "report_scheduler.h"

// Reports the backend has not accepted yet, oldest first. A state change must
// not replace the undelivered report of the previous state, or an ALERT that
// the backend rejected would be lost at the recovery. Free of Arduino code, so
// it is tested on the host. The queue is in RAM and does not survive a restart.
struct PendingReport {
  uint32_t sequence;  // stays the same over retries, so the backend can
                      // recognise a report whose response was lost
  ReportDecision type;
  float voltage;
};

class ReportQueue {
 public:
  static const size_t CAPACITY = 8;

  // Adds a report for a new state, or a reminder when nothing is waiting.
  // Another decision for the newest waiting state is only a retry.
  void add(ReportDecision type, float voltage) {
    if (type == ReportDecision::NONE) return;
    if (count_ > 0 && items_[count_ - 1].type == type) return;
    if (count_ == CAPACITY) removeAt(leastImportant());
    items_[count_++] = PendingReport{++lastSequence_, type, voltage};
  }

  // Sends in order and stops at the first failure. True when nothing is left.
  template <typename Send>
  bool deliver(Send send) {
    while (count_ > 0) {
      if (!send(items_[0])) return false;
      removeAt(0);
    }
    return true;
  }

  size_t size() const { return count_; }

 private:
  // The oldest INFO goes first; an ALERT only when nothing else is waiting.
  size_t leastImportant() const {
    for (size_t i = 0; i < count_; i++) {
      if (items_[i].type == ReportDecision::INFO) return i;
    }
    return 0;
  }

  void removeAt(size_t index) {
    for (size_t i = index + 1; i < count_; i++) items_[i - 1] = items_[i];
    count_--;
  }

  PendingReport items_[CAPACITY];
  size_t count_ = 0;
  uint32_t lastSequence_ = 0;
};
