#pragma once
#include <cstring>
#include <cstdlib>
#include <cctype>
namespace ReleaseVersion {
struct Version { unsigned number[3] = {}; bool stable = true; unsigned rc = 0; };
inline bool parse(const char* s, Version& v) {
  if (!s || std::strlen(s) > 40) return false;
  v = Version{};
  for (int i = 0; i < 3; ++i) {
    if (!std::isdigit((unsigned char)*s) || (*s == '0' && std::isdigit((unsigned char)s[1]))) return false;
    char* end; unsigned long n = std::strtoul(s, &end, 10);
    if (n > 65535) return false;
    v.number[i] = (unsigned)n; s = end;
    if (i < 2 && *s++ != '.') return false;
  }
  if (!*s) return true;
  if (std::strncmp(s, "-rc.", 4)) return false;
  s += 4;
  if (!std::isdigit((unsigned char)*s) || (*s == '0' && std::isdigit((unsigned char)s[1]))) return false;
  char* end; unsigned long n = std::strtoul(s, &end, 10);
  if (*end || n > 65535) return false;
  v.stable = false; v.rc = (unsigned)n; return true;
}
inline bool newer(const char* candidate, const char* current) {
  Version a, b;
  if (!parse(candidate, a) || !parse(current, b)) return false;
  for (int i = 0; i < 3; ++i) if (a.number[i] != b.number[i]) return a.number[i] > b.number[i];
  return a.stable != b.stable ? a.stable : (!a.stable && a.rc > b.rc);
}
}
