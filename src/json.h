// Small JSON reader with no dependencies.
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <cstdlib>
#include <cstring>
#include <cstdio>
struct J {
  enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
  double n = 0; std::string s; std::vector<J> a; std::vector<std::pair<std::string, J>> o;
  static const J& none() { static const J j; return j; }
  const J& operator[](const char* k) const { for (auto& p : o) if (p.first == k) return p.second; return none(); }
  explicit operator bool() const { return t != Null && !(t == Bool && n == 0); }
  bool is(const char* v) const { return t == Str && s == v; }
  long long i() const { return (long long)n; }
};
class JParser {
  const char *p, *e; bool ok = true;
  void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
  static void utf8(std::string& s, unsigned c) {
    if (c < 0x80) s += (char)c;
    else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
  }
  unsigned hex() {
    unsigned v = 0; if (e - p < 4) { ok = false; return 0; }
    for (int i = 0; i < 4; i++) { char c = *p++; int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) { ok = false; return 0; } v = v * 16 + d; }
    return v;
  }
  void str(std::string& out) {
    p++;
    while (ok) {
      const char* q = p; while (q < e && *q != '"' && *q != '\\') q++;
      out.append(p, q); p = q;
      if (p >= e) { ok = false; return; }
      if (*p++ == '"') return;
      if (p >= e) { ok = false; return; }
      char c = *p++;
      switch (c) {
        case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break; case 'b': out += '\b'; break; case 'f': out += '\f'; break;
        case 'u': { unsigned u = hex(); if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; unsigned l = hex(); u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); } utf8(out, u); break; }
        default: out += c;
      }
    }
  }
  void val(J& j, int depth) {
    ws(); if (p >= e || depth > 200) { ok = false; return; }
    if (*p == '"') { j.t = J::Str; str(j.s); }
    else if (*p == '{') {
      j.t = J::Obj; p++; ws(); if (p < e && *p == '}') { p++; return; }
      while (ok) {
        ws(); if (p >= e || *p != '"') { ok = false; return; }
        j.o.emplace_back(); str(j.o.back().first); ws();
        if (p >= e || *p++ != ':') { ok = false; return; }
        val(j.o.back().second, depth + 1); ws();
        if (p >= e) { ok = false; return; }
        if (*p == ',') { p++; continue; }
        if (*p++ != '}') ok = false; return;
      }
    } else if (*p == '[') {
      j.t = J::Arr; p++; ws(); if (p < e && *p == ']') { p++; return; }
      while (ok) {
        j.a.emplace_back(); val(j.a.back(), depth + 1); ws();
        if (p >= e) { ok = false; return; }
        if (*p == ',') { p++; continue; }
        if (*p++ != ']') ok = false; return;
      }
    } else if (e - p >= 4 && !memcmp(p, "true", 4)) { j.t = J::Bool; j.n = 1; p += 4; }
    else if (e - p >= 5 && !memcmp(p, "false", 5)) { j.t = J::Bool; p += 5; }
    else if (e - p >= 4 && !memcmp(p, "null", 4)) p += 4;
    else {
      char b[48]; int k = 0; while (p < e && k < 47 && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9')) && *p) b[k++] = *p++;
      b[k] = 0; if (!k) { ok = false; return; } j.t = J::Num; j.n = strtod(b, nullptr);
    }
  }
public:
  static bool parse(const char* s, size_t n, J& out) { JParser x; x.p = s; x.e = s + n; out = J(); x.val(out, 0); return x.ok; }
  static bool parse(const std::string& s, J& out) { return parse(s.data(), s.size(), out); }
};
inline std::string jstr(const std::string& s) {
  std::string r = "\""; char b[8];
  for (unsigned char c : s) { if (c == '"' || c == '\\') { r += '\\'; r += c; } else if (c == '\n') r += "\\n"; else if (c < 32) { sprintf_s(b, "\\u%04x", c); r += b; } else r += c; }
  return r + "\"";
}
