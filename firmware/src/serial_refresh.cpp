#include "serial_refresh.h"

#include <Arduino.h>

namespace usage {

static String line;
static String accum_key;
static String accum_value;
static bool active = false;

static void resetSession() {
  active = true;
  accum_key = "";
  accum_value = "";
  accum_value.reserve(8192);
}

static void storeValue(Settings& settings, const String& key, const String& value) {
  if (key == "codex_bearer") {
    settings.setCodexBearer(value);
    Serial.printf("@usage:stored codex_bearer %u\n",
                  (unsigned)settings.codexBearer().length());
  } else if (key == "codex_cookie") {
    settings.setCodex(value);
    Serial.printf("@usage:stored codex_cookie %u\n",
                  (unsigned)settings.codexCookie().length());
  } else if (key == "claude_cookie") {
    settings.setClaude(value, settings.claudeOrg());
    Serial.printf("@usage:stored claude_cookie %u\n",
                  (unsigned)settings.claudeCookie().length());
  } else if (key == "claude_org") {
    settings.setClaude(settings.claudeCookie(), value);
    Serial.printf("@usage:stored claude_org %u\n",
                  (unsigned)settings.claudeOrg().length());
  } else {
    Serial.println("@usage:error unknown-key");
  }
}

static void processLine(Settings& settings, String& s) {
  s.trim();
  if (!s.startsWith("@usage:")) return;

  if (s == "@usage:begin") {
    resetSession();
    Serial.println("@usage:ready");
    return;
  }

  if (s == "@usage:clear_codex") {
    if (!active) {
      Serial.println("@usage:error begin-required");
      return;
    }
    settings.clearCodex();
    Serial.println("@usage:cleared codex");
    return;
  }

  if (s == "@usage:end") {
    active = false;
    accum_key = "";
    accum_value = "";
    Serial.printf("@usage:ok codex_cookie=%u codex_bearer=%u claude_cookie=%u claude_org=%u\n",
                  (unsigned)settings.codexCookie().length(),
                  (unsigned)settings.codexBearer().length(),
                  (unsigned)settings.claudeCookie().length(),
                  (unsigned)settings.claudeOrg().length());
    return;
  }

  if (!active) {
    Serial.println("@usage:error begin-required");
    return;
  }

  if (s.startsWith("@usage:start ")) {
    accum_key = s.substring(strlen("@usage:start "));
    accum_value = "";
    accum_value.reserve(8192);
    Serial.printf("@usage:started %s\n", accum_key.c_str());
    return;
  }

  if (s.startsWith("@usage:part=")) {
    if (accum_key.length() == 0) {
      Serial.println("@usage:error start-required");
      return;
    }
    accum_value += s.substring(strlen("@usage:part="));
    Serial.printf("@usage:part %u\n", (unsigned)accum_value.length());
    return;
  }

  if (s.startsWith("@usage:commit ")) {
    String key = s.substring(strlen("@usage:commit "));
    if (key != accum_key) {
      Serial.println("@usage:error commit-key-mismatch");
      return;
    }
    storeValue(settings, accum_key, accum_value);
    accum_key = "";
    accum_value = "";
    return;
  }

  Serial.println("@usage:error bad-line");
}

void pollSerialRefresh(Settings& settings) {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      if (line.length() > 0) processLine(settings, line);
      line = "";
      line.reserve(256);
      continue;
    }
    if (line.length() < 512) {
      line += ch;
    } else {
      line = "";
      active = false;
      accum_key = "";
      accum_value = "";
      Serial.println("@usage:error line-too-long");
    }
  }
}

bool serialRefreshActive() {
  return active;
}

}  // namespace usage
