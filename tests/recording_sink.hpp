#pragma once

#include <vector>

#include "hsmatch/events.hpp"

namespace hsmatch {

struct RecordingSink {
  std::vector<Event> events;
  void operator()(const ExecutionReport& e) { events.push_back(e); }
  void operator()(const Trade& e) { events.push_back(e); }
  void operator()(const BookDelta& e) { events.push_back(e); }
};

}  // namespace hsmatch
