#pragma once
#include <stdint.h>

namespace usage {

struct Window {
  uint8_t  utilization_percent = 0;   // 0..100
  int64_t  resets_at = 0;             // unix seconds, 0 = unknown
  bool     present = false;           // false ⇒ omit from UI
};

enum class Status : uint8_t {
  NEVER_SYNCED = 0,
  OK,
  STALE_AUTH,
  BLOCKED_BY_CLOUDFLARE,
  UNREACHABLE,
};

struct SourceState {
  Status   status = Status::NEVER_SYNCED;
  int64_t  last_success_at = 0;
  Window   session;          // five-hour / primary window
  Window   weekly;           // seven-day / secondary window
  int      last_http_status = 0;
  uint8_t  last_fetch_outcome = 0;
  char     last_error[160] = {0};
};

struct UsageSnapshot {
  SourceState claude;
  SourceState codex;
};

}  // namespace usage
