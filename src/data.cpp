#include "data.h"
#include <algorithm>
#include <string_view>
#include <time.h>
#include <math.h>
using std::string; using std::wstring; using std::vector;
static const i64 DAY = 86400000, KEEP = 8 * DAY;

i64 fakeNow = 0;
i64 nowMs() { if (fakeNow) return fakeNow; FILETIME f; GetSystemTimeAsFileTime(&f); return (((i64)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000LL) / 10000; }
wstring W(const string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0); wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
string U(const wstring& w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), 0, 0, 0, 0); string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, 0, 0); return s; }
string baseName(const string& p) { size_t e = p.find_last_not_of("\\/"); if (e == string::npos) return ""; size_t b = p.find_last_of("\\/", e); return p.substr(b == string::npos ? 0 : b + 1, e - (b == string::npos ? 0 : b + 1) + 1); }
i64 parseIso(const string& s) {
  tm t = {}; int ms = 0; if (sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d.%3d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec, &ms) < 6) return 0;
  t.tm_year -= 1900; t.tm_mon--; return _mkgmtime64(&t) * 1000 + ms;
}
// "Dec 22, 4:20am" / "Dec 23, 1am" / "4:20am" -> epoch ms, local time
i64 parseReset(const string& in, i64 now) {
  const char* p = in.c_str(); while (*p == ' ') p++;
  time_t ns = now / 1000; tm t; localtime_s(&t, &ns); int year = t.tm_year, mon = -1, day = 0, h = 0, m = 0;
  if (*p >= 'A' && *p <= 'Z') {
    static const char* M = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for (int i = 0; i < 12; i++) if (!strncmp(p, M + i * 3, 3)) mon = i;
    if (mon < 0) return 0; p += 3; day = strtol(p, (char**)&p, 10); if (*p == ',') p++; while (*p == ' ') p++;
    if (!strncmp(p, "at ", 3)) p += 3;
  }
  char* q; h = strtol(p, &q, 10); if (q == p) return 0; p = q; if (*p == ':') m = strtol(p + 1, (char**)&p, 10); while (*p == ' ') p++;
  if ((*p | 32) == 'p') h = h % 12 + 12; else if ((*p | 32) == 'a') h %= 12; else return 0;
  tm r = {}; r.tm_year = year; r.tm_mon = mon < 0 ? t.tm_mon : mon; r.tm_mday = mon < 0 ? t.tm_mday : day; r.tm_hour = h; r.tm_min = m; r.tm_isdst = -1;
  tm c = r; i64 v = mktime(&c) * 1000LL;
  if (mon >= 0 && v < now - 180 * DAY) { c = r; c.tm_year++; v = mktime(&c) * 1000LL; }
  if (mon < 0 && v < now) { c = r; c.tm_mday++; v = mktime(&c) * 1000LL; }
  return v;
}
vector<Limit> claudeLimits(const string& text, i64 now) {
  vector<Limit> out; size_t a = 0;
  while (a < text.size()) {
    size_t b = text.find('\n', a); if (b == string::npos) b = text.size(); string l = text.substr(a, b - a); a = b + 1;
    bool ses = !l.compare(0, 15, "Current session"), wk = !l.compare(0, 12, "Current week"); size_t u = l.find("% used");
    if ((!ses && !wk) || u == string::npos) continue;
    size_t c = l.rfind(' ', u); if (c == string::npos) continue;
    Limit x; x.label = ses ? "5 hours" : "Week"; x.used = atof(l.c_str() + c);
    size_t o = l.find('('), cl = l.find(')');
    if (wk && o < c && cl != string::npos) { string m = l.substr(o + 1, cl - o - 1); if (m != "all models") x.label += " · " + m; }
    size_t r = l.find("resets "); if (r != string::npos) x.resets = parseReset(l.substr(r + 7), now);
    out.push_back(x);
  }
  return out;
}
vector<Limit> codexLimits(const J& r) {
  vector<Limit> out;
  for (auto k : { "primary", "secondary" }) {
    const J& w = r["rateLimits"][k]; if (w.t != J::Obj) continue; i64 m = w["windowDurationMins"].i();
    out.push_back({ "", m == 300 ? "5 hours" : m == 10080 ? "Week" : m % 1440 == 0 ? std::to_string(m / 1440) + " days" : std::to_string(m / 60) + " hours", w["usedPercent"].n, w["resetsAt"].i() * 1000 });
  }
  return out;
}
vector<Limit> antigravityLimits(const J& root) {
  vector<Limit> out;
  for (auto& g : root["command"]["data"]["groups"].a) {
    string n = g["name"].s; for (auto suf : { " Models", " models" }) if (n.size() > 7 && !n.compare(n.size() - 7, 7, suf)) n.resize(n.size() - 7);
    size_t k = n.find(" and "); if (k != string::npos) n.replace(k, 5, " + ");
    for (int pass = 0; pass < 2; pass++) for (auto& b : g["buckets"].a) {
      bool five = b["window"].is("5h"); if (five != (pass == 0) || b["remaining_fraction"].t != J::Num) continue;
      out.push_back({ n, five ? "5 hours" : "Week", (double)llround((1 - b["remaining_fraction"].n) * 100), parseIso(b["reset_time"].s) });
    }
  }
  return out;
}
static unsigned long long fnv(const string& s) { unsigned long long h = 1469598103934665603ULL; for (unsigned char c : s) h = (h ^ c) * 1099511628211ULL; return h; }
static string cut(const string& s, size_t n) { if (s.size() <= n) return s; while (n && (s[n] & 0xC0) == 0x80) n--; return s.substr(0, n); }
static string describe(const string& n, const J& in) {
  string f = in["file_path"].s; if (f.empty()) f = in["path"].s; if (f.empty()) f = in["notebook_path"].s; f = baseName(f);
  if (n == "Edit" || n == "Write" || n == "NotebookEdit") return "Editing " + f;
  if (n == "Read") return "Reading " + f;
  if (n == "Bash" || n == "PowerShell") { string d = cut(in["description"] ? in["description"].s : in["command"].s, 90); for (char& c : d) if ((unsigned char)c < 32) c = ' '; return d; }
  if (n == "Grep" || n == "Glob") return "Searching code";
  if (!n.compare(0, 3, "Web")) return "Searching the web";
  size_t k = n.rfind("__"); string r = !n.compare(0, 5, "mcp__") && k != string::npos ? n.substr(k + 2) : n; std::replace(r.begin(), r.end(), '_', ' '); return r;
}
void claudeLine(const J& o, FileState& st, Recs& rec) {
  const J& m = o["message"]; if (!o["type"].is("assistant") || !m) return;
  const J& u = m["usage"];
  if (u && m["id"] && !m["model"].is("<synthetic>")) {
    i64 in = u["input_tokens"].i(), cr = u["cache_read_input_tokens"].i(), cw = u["cache_creation_input_tokens"].i();
    rec[fnv(m["id"].s)] = { parseIso(o["timestamp"].s), CLAUDE, in, u["output_tokens"].i(), cr, cw }; // lines of the same reply overwrite each other
    if (!o["isSidechain"]) st.context = in + cr + cw;
  }
  for (auto& c : m["content"].a) if (c["type"].is("tool_use")) st.detail = describe(c["name"].s, c["input"]);
}
void codexLine(const J& o, FileState& st, Recs& rec, const string& file) {
  const J& p = o["payload"]; const J& t = p["type"]; i64 ts = parseIso(o["timestamp"].s);
  if (o["type"].is("session_meta")) { if (st.id.empty()) st.id = p["id"].s; if (st.cwd.empty()) st.cwd = p["cwd"].s; if (p["source"].t == J::Obj) st.sub = true; }
  else if (o["type"].is("turn_context")) { if (p["cwd"]) st.cwd = p["cwd"].s; }
  else if (t.is("task_started")) { st.running = true; st.since = ts; }
  else if (t.is("task_complete") || t.is("turn_aborted")) { st.running = false; st.ended = ts; }
  else if (t.is("token_count") && p["info"]["last_token_usage"]) {
    const J& i = p["info"]; const J& l = i["last_token_usage"]; i64 in = l["input_tokens"].i(), cr = l["cached_input_tokens"].i(), cw = l["cache_write_input_tokens"].i();
    rec[fnv(file + ":" + std::to_string(i["total_token_usage"]["total_tokens"].i()))] = { ts, CODEX, std::max(0LL, in - cr - cw), l["output_tokens"].i(), cr, cw };
    st.context = in; st.window = i["model_context_window"].i();
  }
}
Tokens summarize(const Recs& rec, int prov, i64 now) {
  Tokens s; time_t n = now / 1000; tm t; localtime_s(&t, &n);
  for (int i = 0; i < 7; i++) { tm d = {}; d.tm_year = t.tm_year; d.tm_mon = t.tm_mon; d.tm_mday = t.tm_mday - 6 + i; d.tm_isdst = -1; s.dayT[i] = mktime(&d) * 1000LL; }
  for (auto& kv : rec) {
    const Rec& r = kv.second; if (r.prov != prov || r.ts < s.dayT[0]) continue;
    i64 tot = r.in + r.out + r.cr + r.cw; int k = 6; while (r.ts < s.dayT[k]) k--;
    s.days[k] += tot; s.week += tot; s.weekCount++; if (r.ts >= now - 5 * 3600000) s.last5h += tot;
    if (k == 6) { s.in += r.in; s.out += r.out; s.cr += r.cr; s.cw += r.cw; s.total += tot; s.count++; }
  }
  return s;
}

// ---- log scan: read only, continues where it stopped ----
static i64 ftMs(FILETIME f) { return (((i64)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000LL) / 10000; }
static string slurp(const wstring& f, size_t max = 64 << 20) {
  string s; HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return s;
  LARGE_INTEGER z; DWORD n = 0; if (GetFileSizeEx(h, &z) && z.QuadPart <= (i64)max) { s.resize((size_t)z.QuadPart); if (!ReadFile(h, s.data(), (DWORD)s.size(), &n, 0)) n = 0; s.resize(n); }
  CloseHandle(h); return s;
}
Scanner::Scanner(wstring h, wstring c) : home(h), cache(c) { load(); }
void Scanner::walk(const wstring& dir, int kind) {
  WIN32_FIND_DATAW d; HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, 0, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return;
  do {
    if (d.cFileName[0] == '.') continue; wstring p = dir + L"\\" + d.cFileName;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (!(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) walk(p, kind); }
    else if (p.size() > 6 && !p.compare(p.size() - 6, 6, L".jsonl") && !files.count(p)) {
      WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) && ftMs(a.ftLastWriteTime) > nowMs() - KEEP) files[p].kind = kind;
    }
  } while (FindNextFileW(h, &d));
  FindClose(h);
}
void Scanner::readNew(const wstring& f, FileState& st) {
  WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a)) return;
  i64 size = (i64)a.nFileSizeHigh << 32 | a.nFileSizeLow; st.mtime = ftMs(a.ftLastWriteTime);
  if (size < st.offset) { int k = st.kind; i64 m = st.mtime; st = FileState(); st.kind = k; st.mtime = m; }
  if (size == st.offset) return;
  HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 7, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0); if (h == INVALID_HANDLE_VALUE) return;
  LARGE_INTEGER o; o.QuadPart = st.offset; SetFilePointerEx(h, o, 0, FILE_BEGIN);
  static const char* CM[] = { "\"type\":\"assistant\"" }; static const char* XM[] = { "\"session_meta\"", "\"turn_context\"", "\"task_started\"", "\"task_complete\"", "\"turn_aborted\"", "\"token_count\"" };
  string name = baseName(U(f)); size_t have = 0; i64 pos = st.offset;
  while (pos < size) {
    size_t want = (size_t)std::min<i64>(1 << 20, size - pos); if (buf.size() < have + want) buf.resize(have + want);
    DWORD n = 0; if (!ReadFile(h, buf.data() + have, (DWORD)want, &n, 0) || !n) break; pos += n; have += n;
    size_t from = 0; const char* nl;
    // there is no newline before the new part, but searching from the start is cheap
    while ((nl = (const char*)memchr(buf.data() + from, '\n', have - from))) {
      std::string_view l(buf.data() + from, nl - buf.data() - from); from = nl - buf.data() + 1; bool hit = false;
      if (st.kind == CLAUDE) hit = l.find(CM[0]) != l.npos;
      else { std::string_view head = l.substr(0, 400); for (auto m : XM) if (head.find(m) != head.npos) { hit = true; break; } }
      if (!hit) continue; J j; if (!JParser::parse(l.data(), l.size(), j)) continue;
      if (st.kind == CLAUDE) claudeLine(j, st, recs); else codexLine(j, st, recs, name);
    }
    if (from) { memmove(buf.data(), buf.data() + from, have - from); have -= from; }
    st.offset = pos - (i64)have; // a partial line is read on the next pass
  }
  CloseHandle(h); dirty = true;
}
static bool alive(DWORD pid) { HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, 0, pid); if (!h) return GetLastError() == ERROR_ACCESS_DENIED; bool r = WaitForSingleObject(h, 0) == WAIT_TIMEOUT; CloseHandle(h); return r; }
static bool own(const string& cwd) { size_t k = cwd.rfind("dev-island"); return k != string::npos && k && cwd.size() > 4 && !_stricmp(cwd.c_str() + cwd.size() - 4, "\\ask"); }

Snapshot Scanner::tick() {
  i64 now = nowMs(); Snapshot s; s.ready = true;
  if (now - lastWalk > 10000) { walk(home + L"\\.claude\\projects", CLAUDE); walk(home + L"\\.codex\\sessions", CODEX); lastWalk = now; }
  for (auto it = files.begin(); it != files.end();) { readNew(it->first, it->second); if (it->second.mtime < now - KEEP) it = files.erase(it); else ++it; }
  if (buf.size() > (4 << 20)) vector<char>().swap(buf);
  for (auto it = recs.begin(); it != recs.end();) if (it->second.ts < now - KEEP) it = recs.erase(it); else ++it;
  s.tok[0] = summarize(recs, CLAUDE, now); s.tok[1] = summarize(recs, CODEX, now);

  std::map<string, const FileState*> byId; for (auto& f : files) if (f.second.kind == CLAUDE) { string b = baseName(U(f.first)); byId[b.substr(0, b.size() - 6)] = &f.second; }
  wstring sd = home + L"\\.claude\\sessions\\"; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((sd + L"*.json").c_str(), &d);
  if (h != INVALID_HANDLE_VALUE) { do {
    J j; if (!JParser::parse(slurp(sd + d.cFileName, 1 << 20), j) || !j["sessionId"] || !j["kind"].is("interactive") || own(j["cwd"].s) || !alive((DWORD)j["pid"].i())) continue;
    int state = j["status"].is("busy") ? RUNNING : j["status"].is("waiting") ? WAITING : DONE;
    i64 at = j["statusUpdatedAt"].i(); if (!at) at = j["updatedAt"].i(); if (!at) at = j["startedAt"].i(); i64 pr = j["promptedAt"].i();
    if (state == DONE && (!pr || now - at > 3600000)) continue;
    auto it = byId.find(j["sessionId"].s); const FileState* st = it == byId.end() ? nullptr : it->second;
    s.sessions.push_back({ j["sessionId"].s, CLAUDE, j["name"] ? j["name"].s : baseName(j["cwd"].s), state,
      state == WAITING ? "Waiting for your approval" : state == DONE ? "Done" : st && !st->detail.empty() ? st->detail : "Thinking",
      st && st->context ? std::to_string((st->context + 500) / 1000) + "k" : "", state == RUNNING && pr ? pr : at });
  } while (FindNextFileW(h, &d)); FindClose(h); }

  std::map<string, string> titles; bool loaded = false;
  for (auto& f : files) {
    const FileState& st = f.second; if (st.kind != CODEX || st.sub || !st.since || now - st.mtime > 3600000) continue;
    bool run = st.running && now - st.mtime < 600000; if (!run && !st.ended) continue; // not counted as running after 10 quiet minutes
    if (!loaded) { loaded = true; string t = slurp(home + L"\\.codex\\session_index.jsonl"); size_t a = 0; while (a < t.size()) { size_t b = t.find('\n', a); if (b == t.npos) b = t.size(); J j; if (JParser::parse(t.data() + a, b - a, j)) titles[j["id"].s] = j["thread_name"].s; a = b + 1; } }
    string nm = titles[st.id]; if (nm.empty()) nm = baseName(st.cwd); if (nm.empty()) nm = "Codex";
    s.sessions.push_back({ st.id, CODEX, nm, run ? RUNNING : DONE, run ? "Working" : "Done", st.window ? std::to_string(std::min(100LL, st.context * 100 / st.window)) + "%" : "", run ? st.since : st.ended });
  }
  std::sort(s.sessions.begin(), s.sessions.end(), [](auto& a, auto& b) { return a.state != b.state ? a.state < b.state : a.since > b.since; });
  if (dirty && now - lastSave > 60000) { save(); dirty = false; lastSave = now; }
  return s;
}
static string clean(string s) { for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }
void Scanner::save() {
  string o = "DEVISLAND3\n"; char b[256];
  for (auto& f : files) { auto& s = f.second; sprintf_s(b, "\t%d\t%lld\t%lld\t%lld\t%lld\t%lld\t%lld\t%d\t%d\t", s.kind, s.offset, s.mtime, s.context, s.window, s.since, s.ended, s.sub, s.running); o += "F\t" + U(f.first) + b + clean(s.id) + "\t" + clean(s.cwd) + "\t" + clean(s.detail) + "\n"; }
  for (auto& r : recs) { auto& x = r.second; sprintf_s(b, "R\t%llu\t%lld\t%d\t%lld\t%lld\t%lld\t%lld\n", r.first, x.ts, x.prov, x.in, x.out, x.cr, x.cw); o += b; }
  wstring t = cache + L".tmp"; HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return;
  DWORD n; bool ok = WriteFile(h, o.data(), (DWORD)o.size(), &n, 0) && n == o.size(); CloseHandle(h); if (ok) MoveFileExW(t.c_str(), cache.c_str(), MOVEFILE_REPLACE_EXISTING);
}
void Scanner::load() {
  string t = slurp(cache); if (t.compare(0, 11, "DEVISLAND3\n")) return; size_t a = 11;
  while (a < t.size()) {
    size_t b = t.find('\n', a); if (b == t.npos) break; vector<string> v; size_t p = a;
    while (true) { size_t q = t.find('\t', p); if (q == t.npos || q > b) q = b; v.push_back(t.substr(p, q - p)); if (q == b) break; p = q + 1; }
    a = b + 1; auto n = [&](int i) { return _atoi64(v[i].c_str()); };
    if (v[0] == "F" && v.size() == 14) { FileState s; s.kind = (int)n(2); s.offset = n(3); s.mtime = n(4); s.context = n(5); s.window = n(6); s.since = n(7); s.ended = n(8); s.sub = n(9) != 0; s.running = n(10) != 0; s.id = v[11]; s.cwd = v[12]; s.detail = v[13]; files[W(v[1])] = s; }
    else if (v[0] == "R" && v.size() == 8) recs[strtoull(v[1].c_str(), 0, 10)] = { n(2), (int)n(3), n(4), n(5), n(6), n(7) };
  }
}
