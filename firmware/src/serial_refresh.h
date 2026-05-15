#pragma once
#include "settings.h"

namespace usage {

// Non-blocking USB serial credential refresh protocol.
// Host sends lines:
//   @usage:begin
//   @usage:codex_bearer=<jwt>
//   @usage:codex_cookie=<cookie header>
//   @usage:claude_cookie=<cookie header>
//   @usage:claude_org=<uuid>
//   @usage:end
void pollSerialRefresh(Settings& settings);
bool serialRefreshActive();

}  // namespace usage
