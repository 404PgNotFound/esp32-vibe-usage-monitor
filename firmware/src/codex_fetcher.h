#pragma once
#include "snapshot.h"
#include <stddef.h>

namespace usage {

class Settings;

// Pure: parse usage JSON into st. Returns false on parse error.
bool parseCodexUsage(const char* body, SourceState& st);

// Pure: extract accessToken string from /api/auth/session JSON.
// Writes into `out` (zero-terminated, truncated if needed). Returns false
// if no accessToken field is present.
bool parseCodexAuthSession(const char* body, char* out, size_t out_size);

// Hardware: two-stage fetch (auth session → usage), persist cookie
// updates, set st.status according to outcome.
void fetchCodex(Settings& settings, const char* user_agent, SourceState& st);

}  // namespace usage
