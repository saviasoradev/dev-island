// Talks to the official CLIs. Never reads sign-in tokens or credential files.
#include "agents.h"
#include <thread>
using std::string; using std::wstring; using std::vector; using std::shared_ptr;
static const char* SYS = "You answer quick developer questions in a small overlay. Reply in the language of the question. Be brief: a few sentences or bullets, code only when useful. No tables or headings.";
static const char* EXE[] = { "claude", "codex", "agy" };
static HANDLE job() { static HANDLE j = [] { HANDLE x = CreateJobObjectW(0, 0); JOBOBJECT_EXTENDED_LIMIT_INFORMATION i = {}; i.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(x, JobObjectExtendedLimitInformation, &i, sizeof i); return x; }(); return j; }
static wstring quote(const wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\n\"") == a.npos) return a; wstring r = L"\""; size_t bs = 0;
  for (wchar_t c : a) { if (c == '\\') { bs++; continue; } if (c == '"') r.append(bs * 2 + 1, '\\'); else r.append(bs, '\\'); bs = 0; r += c; }
  r.append(bs * 2, '\\'); return r + L"\"";
}
void Proc::closeIn() { if (in) { CloseHandle(in); in = 0; } }
void Proc::kill() { if (h) TerminateProcess(h, 1); }
Proc::~Proc() { closeIn(); kill(); if (out) CloseHandle(out); if (h) CloseHandle(h); }
bool Proc::write(const string& s) { DWORD n; return in && WriteFile(in, s.data(), (DWORD)s.size(), &n, 0); }
void Proc::lines(const std::function<bool(const J&)>& fn) {
  string b; char t[8192]; DWORD n; size_t from = 0;
  while (ReadFile(out, t, sizeof t, &n, 0) && n) { b.append(t, n); size_t i; while ((i = b.find('\n', from)) != b.npos) { J j; if (JParser::parse(b.data() + from, i - from, j) && !fn(j)) return; from = i + 1; } b.erase(0, from); from = 0; }
  J j; if (!b.empty() && JParser::parse(b, j)) fn(j);
}
string Proc::all() { string b; char t[8192]; DWORD n; while (ReadFile(out, t, sizeof t, &n, 0) && n) b.append(t, n); return b; }
shared_ptr<Proc> spawn(const wchar_t* exe, const vector<wstring>& args, const wstring& cwd, bool alone, bool calm) {
  wchar_t path[1024]; if (!SearchPathW(0, exe, L".exe", 1024, path, 0)) return nullptr;
  SECURITY_ATTRIBUTES sa = { sizeof sa, 0, TRUE }; HANDLE ir, iw, or_, ow; CreatePipe(&ir, &iw, &sa, 0); CreatePipe(&or_, &ow, &sa, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, 3, &sa, OPEN_EXISTING, 0, 0); SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOEXW si = {}; si.StartupInfo.cb = sizeof si; si.StartupInfo.dwFlags = STARTF_USESTDHANDLES; si.StartupInfo.hStdInput = ir; si.StartupInfo.hStdOutput = ow; si.StartupInfo.hStdError = nul;
  // only these three handles are inherited, so processes started at the same time do not hold each other's pipes
  HANDLE inh[] = { ir, ow, nul }; SIZE_T sz = 0; InitializeProcThreadAttributeList(0, 1, 0, &sz); vector<char> mem(sz); si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
  InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &sz); UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inh, sizeof inh, 0, 0);
  wstring cmd = quote(path); for (auto& a : args) cmd += L" " + quote(a); PROCESS_INFORMATION pi = {};
  BOOL ok = CreateProcessW(path, cmd.data(), 0, 0, TRUE, (alone ? DETACHED_PROCESS : CREATE_NO_WINDOW) | (calm ? BELOW_NORMAL_PRIORITY_CLASS : 0) | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, 0, cwd.c_str(), &si.StartupInfo, &pi);
  DeleteProcThreadAttributeList(si.lpAttributeList); CloseHandle(ir); CloseHandle(ow); CloseHandle(nul);
  if (!ok) { CloseHandle(iw); CloseHandle(or_); return nullptr; }
  AssignProcessToJobObject(job(), pi.hProcess);
  if (alone) { // no child processes allowed: a signed-out agy must not open a browser on its own
    HANDLE one = CreateJobObjectW(0, 0); JOBOBJECT_BASIC_LIMIT_INFORMATION l = {}; l.LimitFlags = JOB_OBJECT_LIMIT_ACTIVE_PROCESS; l.ActiveProcessLimit = 1;
    SetInformationJobObject(one, JobObjectBasicLimitInformation, &l, sizeof l);
    bool set = AssignProcessToJobObject(one, pi.hProcess); CloseHandle(one);
    if (!set) { TerminateProcess(pi.hProcess, 1); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(iw); CloseHandle(or_); return nullptr; }
  }
  ResumeThread(pi.hThread); CloseHandle(pi.hThread);
  auto p = std::make_shared<Proc>(); p->h = pi.hProcess; p->in = iw; p->out = or_; return p;
}
struct Watchdog { HANDLE ev, t; HANDLE proc; Watchdog(HANDLE p) : proc(p) { ev = CreateEventW(0, 1, 0, 0); t = CreateThread(0, 65536, [](void* v) -> DWORD { auto w = (Watchdog*)v; if (WaitForSingleObject(w->ev, 45000) == WAIT_TIMEOUT) TerminateProcess(w->proc, 1); return 0; }, this, STACK_SIZE_PARAM_IS_A_RESERVATION, 0); } ~Watchdog() { SetEvent(ev); WaitForSingleObject(t, INFINITE); CloseHandle(t); CloseHandle(ev); } };
Limits fetchLimits(int prov, const wstring& cwd) {
  Limits r; r.tried = nowMs(); shared_ptr<Proc> p;
  if (prov == CLAUDE) p = spawn(L"claude", { L"-p", L"/usage", L"--output-format", L"json", L"--strict-mcp-config", L"--no-session-persistence", L"--safe-mode" }, cwd, false, true);
  else if (prov == CODEX) p = spawn(L"codex", { L"app-server" }, cwd, false, true);
  else p = spawn(L"agy", { L"--sandbox", L"--mode", L"plan", L"--output-format", L"json", L"-p", L"/usage" }, cwd, true, true);
  if (!p) { r.err = string(EXE[prov]) + " CLI not found"; return r; }
  Watchdog w(p->h);
  if (prov == CODEX) {
    p->write("{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"dev-island\",\"title\":\"Dev Island\",\"version\":\"0.2.0\"}}}\n");
    p->lines([&](const J& m) {
      if (m["id"].i() == 1) p->write("{\"method\":\"initialized\"}\n{\"id\":2,\"method\":\"account/rateLimits/read\"}\n");
      if (m["id"].i() != 2) return true; if (m["error"]) r.err = m["error"]["message"].s; else r.v = codexLimits(m["result"]); return false; });
  } else { p->closeIn(); J j; if (JParser::parse(p->all(), j)) r.v = prov == CLAUDE ? claudeLimits(j["result"].s, nowMs()) : antigravityLimits(j); }
  if (!r.v.empty()) r.at = nowMs(); else if (r.err.empty()) r.err = prov == ANTIGRAVITY ? "Couldn't connect. You may be signed out, or the network may be blocking it." : "No usage data came back"; return r;
}
string Chat::withHistory(const string& t) { if (turns.empty()) return t; string r = "Previous conversation:\n"; for (size_t i = turns.size() > 8 ? turns.size() - 8 : 0; i < turns.size(); i++) r += "User: " + turns[i].first + "\nAssistant: " + turns[i].second + "\n"; return r + "\nNew question: " + t; }
void Chat::stop() { gen++; if (proc) { proc->kill(); proc.reset(); } busy = false; }
void Chat::reset() { stop(); turns.clear(); agyId.clear(); answer.clear(); error.clear(); }
void Chat::finish(string err) { if (!busy) return; busy = false; if (err.empty() && answer.empty()) err = "The reply was empty"; error = err; if (err.empty()) turns.push_back({ question, answer }); }
void Chat::on(const ChatEvent& e) {
  if (e.gen != gen) return;
  if (e.type == 'd') answer += e.text; else if (e.type == 'e') finish(e.text); else if (e.type == 'i') agyId = e.text;
  else if (e.type == 'x') { proc.reset(); finish(answer.empty() ? "Couldn't get a reply" : ""); }
}
shared_ptr<Proc> Chat::run(const wchar_t* exe, const vector<wstring>& args) {
  auto p = proc = spawn(exe, args, cwd, prov == ANTIGRAVITY); if (!p) { finish(U(exe) + " CLI not found"); return p; }
  int g = ++gen, pv = prov; auto send = post;
  std::thread([p, g, pv, send] {
    bool first = true; auto ev = [&](char t, string s = "") { send(new ChatEvent{ g, t, s }); };
    p->lines([&](const J& o) {
      if (pv == CLAUDE) { const J& d = o["event"]["delta"]; if (o["type"].is("stream_event") && d["type"].is("text_delta")) ev('d', d["text"].s); if (o["type"].is("result")) ev('e', o["is_error"] ? (o["result"].s.empty() ? "Claude returned an error" : o["result"].s) : ""); }
      else if (pv == CODEX) { if (o["type"].is("item.completed") && o["item"]["type"].is("agent_message")) { ev('d', (first ? "" : "\n\n") + o["item"]["text"].s); first = false; } if (o["type"].is("turn.failed")) ev('e', o["error"]["message"].s.empty() ? "Codex returned an error" : o["error"]["message"].s); if (o["type"].is("turn.completed")) ev('e'); }
      else { if (o["conversation_id"]) ev('i', o["conversation_id"].s); const J& u = o["step_update"]; if (u["step_type"].is("agent_response") && u["text_delta"]) ev('d', u["text_delta"].s); if (o["event"].is("result")) ev('e', o["result"]["status"].is("SUCCESS") ? "" : o["result"]["error"].s.empty() ? "Antigravity returned an error" : o["result"]["error"].s); }
      return true; });
    ev('x');
  }).detach();
  return p;
}
void Chat::ask(int pv, const string& m, const string& text) {
  if (busy) return; if (pv != prov || m != model) { stop(); agyId.clear(); }
  prov = pv; model = m; question = text; answer.clear(); error.clear(); busy = true;
  if (pv == CLAUDE) {
    string body = text; auto p = proc;
    if (!p) { body = withHistory(text); p = run(L"claude", { L"-p", L"--model", W(m), L"--input-format", L"stream-json", L"--output-format", L"stream-json", L"--verbose", L"--include-partial-messages", L"--tools", L"", L"--system-prompt", W(SYS), L"--strict-mcp-config", L"--no-session-persistence", L"--safe-mode" }); }
    if (p) p->write("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":" + jstr(body) + "}}\n");
  } else if (pv == CODEX) {
    if (auto p = run(L"codex", { L"exec", L"--json", L"--ephemeral", L"--skip-git-repo-check", L"-s", L"read-only", L"-" })) { p->write(string(SYS) + "\n\n" + withHistory(text)); p->closeIn(); }
  } else {
    vector<wstring> a = { L"--sandbox", L"--mode", L"plan", L"--disable-slash-commands", L"--output-format", L"stream-json" };
    if (!agyId.empty()) { a.push_back(L"--conversation"); a.push_back(W(agyId)); }
    a.push_back(L"-p"); a.push_back(W(agyId.empty() ? string(SYS) + "\n\n" + withHistory(text) : text));
    if (auto p = run(L"agy", a)) p->closeIn();
  }
}
