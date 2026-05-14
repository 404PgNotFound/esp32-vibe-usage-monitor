#pragma once
#include "snapshot.h"

namespace usage {

class Settings;

// Pure: parse a JSON body into st. Returns false on parse error.
// Sets st.session and st.weekly (or marks them absent). Native-testable.
bool parseClaudeJson(const char* body, SourceState& st);

// Hardware: build URL from org UUID, HTTPS GET, parse, persist cookie
// updates, set st.status according to outcome.
void fetchClaude(Settings& settings, const char* user_agent, SourceState& st);

}  // namespace usage
