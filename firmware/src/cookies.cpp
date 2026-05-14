#include "cookies.h"

namespace usage {

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

void CookieJar::parseHeader(const std::string& header) {
  size_t i = 0;
  while (i < header.size()) {
    size_t end = header.find(';', i);
    if (end == std::string::npos) end = header.size();
    std::string pair = header.substr(i, end - i);
    size_t eq = pair.find('=');
    if (eq != std::string::npos) {
      std::string k = trim(pair.substr(0, eq));
      std::string v = trim(pair.substr(eq + 1));
      if (!k.empty()) cookies_[k] = v;
    }
    i = end + 1;
  }
}

void CookieJar::applySetCookie(const std::string& sc) {
  // First pair is the cookie itself; remainder is attributes (ignored for storage).
  size_t end = sc.find(';');
  std::string pair = (end == std::string::npos) ? sc : sc.substr(0, end);
  size_t eq = pair.find('=');
  if (eq == std::string::npos) return;
  std::string k = trim(pair.substr(0, eq));
  std::string v = trim(pair.substr(eq + 1));
  if (!k.empty()) cookies_[k] = v;
}

std::string CookieJar::get(const std::string& name) const {
  auto it = cookies_.find(name);
  return it == cookies_.end() ? "" : it->second;
}

std::string CookieJar::toHeader() const {
  std::string out;
  for (auto& kv : cookies_) {
    if (!out.empty()) out += "; ";
    out += kv.first + "=" + kv.second;
  }
  return out;
}

}  // namespace usage
