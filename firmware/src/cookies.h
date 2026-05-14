#pragma once
#include <map>
#include <string>

namespace usage {

class CookieJar {
 public:
  void parseHeader(const std::string& header);    // "a=1; b=2"
  void applySetCookie(const std::string& sc);     // "name=val; Path=/; ..."
  std::string get(const std::string& name) const;
  std::string toHeader() const;                   // "a=1; b=2"
  bool empty() const { return cookies_.empty(); }
  std::size_t size() const { return cookies_.size(); }

 private:
  std::map<std::string, std::string> cookies_;
};

}  // namespace usage
