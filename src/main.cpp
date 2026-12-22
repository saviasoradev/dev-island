// Dev Island: Win32 + Direct3D 11. No browser engine.
#include "gfx.h"
#include "agents.h"
#include "media.h"
#include "extra.h"
#include "lang.h"
#include "hover.h"
#include <ole2.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <thread>
#include <mutex>
#include <atomic>
#include <math.h>
#include <time.h>
using std::string; using std::wstring; using std::vector;
static const int WW = 700, WH = 650; static const float TOP = 8, CX = WW / 2.f, PW = 620, PAD = 20;
enum { WM_DATA = WM_APP + 1, WM_LIMITS, WM_CHAT, WM_SHOWME, WM_MEDIA, WM_LYRICS, WM_WX, WM_GH, WM_OCR };
enum Id { NONE, TAB, PIN, PROVSEL, MODE, MODEL, FRESH, SEND, COPY, ASKBOX, PSTART, PRESET, OPT, QUIT, RETRY, MCTL, LINE, BAR, LRETRY, COPYALL, FLINE, SHELF, SHELFX, SHELFCLR, CLIP, CLIPCLR, GHITEM, GHRETRY, WATER, GOAL, HYDRO, WXRETRY, CITY, CALNAV, COUNT, BAREDIT, BARPICK, BARRESET, BARMOVE, LANG };
enum { T_AI, T_BELL, T_SYS, T_POMO, T_MUSIC, T_SET, T_GRID, T_FIND, T_LIVE, T_SHELF, T_CLIP, T_GH, T_HYDRO, T_WEATHER, T_CAL, T_COUNT, T_WATER, NTAB };
static const wchar_t* NAME[] = { L"Claude", L"Codex", L"Antigravity" }; static const wchar_t* ASK[] = { L"Ask Claude", L"Ask Codex", L"Ask Antigravity" };
static const Col PC[] = { { .93f, .52f, .39f }, { .61f, .67f, 1.f }, { .40f, .68f, 1.f } };
static const Col FG = { 1, 1, 1, .96f }, MID = { 1, 1, 1, .72f }, LOW = { 1, 1, 1, .55f }, WAIT = { 1, .76f, .30f }, BAD = { 1, .45f, .40f }, OKC = { .25f, .86f, .47f }, RED = { 1, .43f, .39f }, BLUE = { .35f, .64f, 1 }, GREEN = { .30f, .90f, .56f }, PURP = { .75f, .60f, 1 };

struct Spring { float x = 0, v = 0, t = 0; bool step(float dt, float k = 300, float c = 27) { if (fabsf(t - x) < .05f && fabsf(v) < .5f) { bool m = x != t; x = t; v = 0; return m; } for (float h; dt > 0; dt -= h) { h = std::min(dt, .004f); v += ((t - x) * k - v * c) * h; x += v * h; } return true; } void snap() { x = t; v = 0; } };
struct Hit { D2D1_RECT_F r; int id, arg; };
struct Block { bool code; ComPtr<IDWriteTextLayout> l; float h; };
struct Msg { bool user; string text, err; vector<Block> b; float w = 0; bool copied = false; };
struct Notice { int prov, state; wstring name; i64 at; };

static Gfx g; static HWND hw; static POINT org; static wstring dir, askDir, ini; static bool shotMode = false, demo = false; static bool still() { return shotMode && !demo; }
static std::mutex mx; static Snapshot shared_; static i64 scrWait = 3500; static Snapshot S; static Limits lim[NPROV]; static bool fetching[NPROV];
static Hover hover_; static Spring iw, ih, navX, navW, op, fade; static bool open_ = false, inside = false, pinned = false, dirty = true, pressed = false, hiddenFs = false; static i64 hoverAt = 0;
static int tab = T_AI, prov = CLAUDE; static bool asking = false; static const char* MODELS[] = { "haiku", "sonnet", "opus" }; static int model = 0;
static vector<Hit> hits; static int hovId = 0, hovArg = 0; static vector<Msg> msgs; static float scroll = 0, listScroll = 0, maxScroll = 0, maxList = 0; static bool stick = true;
static Chat chat; static i64 chatAt = 0; static wstring in; static int caret = 0, sel = 0; static i64 caretT = 0; static ComPtr<IDWriteTextLayout> inL; static D2D1_POINT_2F inP;
static vector<Notice> inbox; static int unread = 0; static wstring note; static int noteState = -1, noteProv = -1; static i64 noteEnd = 0; static std::map<string, int> prevState;
static float cpu[60], mem[60]; static int nSys = 0; static double memUsed, memTotal;
static struct { i64 end = 0; int left = 1500; bool work = true; int done = 0; } pomo; static bool optNotify = true, optVisible = false, optDark = false, optClip = true; static wstring hotkey;
static Media media; static Track tr; static bool hasTr = false, optMusic = true; static Lyrics ly; static i64 pausedAt = 0; static int cur = -1; static float musicW = 290; static Spring lineA, lyY; static wstring pillNow, pillOld; static std::map<wstring, Lyrics> lyCache; static vector<Block> ll; static float llW = 0; static float clickX = 0; static std::atomic<int> lyGen{ 0 };

static wstring num(i64 n) { wchar_t b[32]; if (n >= 10000000) swprintf_s(b, L"%.0fM", n / 1e6); else if (n >= 1000000) { swprintf_s(b, L"%.1fM", n / 1e6); if (auto p = english ? nullptr : wcschr(b, '.')) *p = ','; } else if (n >= 1000) swprintf_s(b, L"%.0fk", n / 1e3); else swprintf_s(b, L"%lld", n); return b; }
static wstring span(i64 ms) { i64 m = std::max(0LL, (ms + 30000) / 60000), d = m / 1440, h = m / 60 % 24; wchar_t b[48]; if (d) swprintf_s(b, T(L"%lldd %lldh"), d, h); else if (h) swprintf_s(b, T(L"%lldh %lldm"), h, m % 60); else swprintf_s(b, T(L"%lldm"), m); return b; }
static wstring clockS(i64 ms) { i64 s = std::max(0LL, ms / 1000); wchar_t b[32]; if (s >= 3600) swprintf_s(b, L"%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60); else swprintf_s(b, L"%lld:%02lld", s / 60, s % 60); return b; }
static D2D1_RECT_F R(float x, float y, float w, float h) { return { x, y, x + w, y + h }; }
static bool hov(int id, int arg = 0) { return hovId == id && hovArg == arg; }
static void hit(D2D1_RECT_F r, int id, int arg = 0) { hits.push_back({ r, id, arg }); }
static double usedNow(const Limit& l) { return l.resets && l.resets < nowMs() ? 0 : l.used; }
static bool autostart(int set = -1) {
  HKEY k; bool r = false; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ | KEY_WRITE, &k)) return false;
  if (set == 1) { wchar_t p[MAX_PATH]; GetModuleFileNameW(0, p, MAX_PATH); wstring q = L"\"" + wstring(p) + L"\""; RegSetValueExW(k, L"DevIsland", 0, REG_SZ, (BYTE*)q.c_str(), (DWORD)(q.size() + 1) * 2); } if (set == 0) RegDeleteValueW(k, L"DevIsland");
  r = !RegQueryValueExW(k, L"DevIsland", 0, 0, 0, 0); RegCloseKey(k); return r;
}
static bool autoOn = false;

// ---- interface parts ----
static void card(float x, float y, float w, float h) { g.fill(R(x, y, w, h), 20, { 1, 1, 1, .055f }); g.chip(R(x, y, w, h), 20, .45f); }
static void check(float cx, float cy) { g.fill(R(cx - 6, cy - 6, 12, 12), 6, OKC); g.text(L"\uE73E", cx - 6, cy - 4.5f, 12, 8, 700, { 0, 0, 0 }, CENTER, 2); }
static float limitRow(const Limit& l, int p, float x, float y, float w) {
  double u = usedNow(l); bool passed = l.resets && l.resets < nowMs(); Col c = u >= 85 ? BAD : PC[p]; wchar_t b[16]; swprintf_s(b, T(L"%.0f%%"), u);
  g.text(Ts(l.label), x, y, w - 50, 13, 600, { 1, 1, 1, .85f }); g.text(b, x, y, w, 13, 700, c, RIGHT); g.fill(R(x, y + 23, w, 6), 3, { 1, 1, 1, .13f }); if (u > 0) g.fill(R(x, y + 23, std::max(6.f, w * (float)std::min(100., u) / 100), 6), 3, c);
  g.text(passed ? T(L"just reset") : l.resets && u > 0 ? Tf(L"resets in %s", span(l.resets - nowMs())) : u > 0 ? L"" : T(L"not used"), x, y + 34, w, 12, 400, LOW); return y + 62;
}
static float limitCard(int p, const string& group, float x, float y, float w, float h) {
  card(x, y, w, h); g.logo(p, x + 16, y + 15, 19); g.text(group.empty() ? NAME[p] : W(group), x + 45, y + 13, w - 60, 15.5f, 700, FG); float yy = y + 46;
  for (auto& l : lim[p].v) if (l.group == group) yy = limitRow(l, p, x + 16, yy, w - 32); return yy;
}
static const float LH = 29;
static void listClip(float y, float h) { g.d2->PushAxisAlignedClip(R(0, y, WW, h), D2D1_ANTIALIAS_MODE_ALIASED); }
static float sessions(float x, float y, float w) {
  g.text(T(L"NOW"), x + 2, y, w, 11, 700, LOW); y += 22;
  if (S.sessions.empty()) { g.text(S.ready ? T(L"No sessions in the last hour.") : T(L"Reading logs…"), x + 2, y, w, 12.5f, 400, LOW); return y + 22; }
  float n = (float)S.sessions.size(), h = std::min(n, 5.f) * LH; maxList = std::max(0.f, n * LH - h); listScroll = std::min(listScroll, maxList); listClip(y, h); float yy = y - listScroll; i64 now = nowMs();
  for (auto& s : S.sessions) {
    if (yy > y - LH && yy < y + h) {
      float a = s.state == RUNNING && !still() ? .62f + .38f * cosf((now % 1800) / 1800.f * 6.283f) : 1; g.logo(s.prov, x + 2, yy + 6, 17, a); if (s.state == DONE) check(x + 19, yy + 22);
      wstring nm = W(s.name); float nw = std::min(220.f, g.measure(nm, 13.5f, 650)); g.text(nm, x + 30, yy + 5, nw, 13.5f, 650, FG);
      wstring tm = s.state == RUNNING ? clockS(now - s.since) : now - s.since < 60000 ? T(L"now") : Tf(L"%s ago", span(now - s.since)); float tw = std::max(48.f, g.measure(tm, 12.5f, 500)), cw = 0; g.text(tm, x + w - tw - 2, yy + 6, tw, 12.5f, 500, s.state == RUNNING ? PC[s.prov] : LOW, RIGHT);
      if (!s.ctx.empty()) { wstring c = Ts(s.ctx); cw = g.measure(c, 11.5f, 500) + 16; g.fill(R(x + w - tw - 12 - cw, yy + 6, cw, 18), 9, { 1, 1, 1, .12f }); g.text(c, x + w - tw - 12 - cw, yy + 7, cw, 11.5f, 500, MID, CENTER); cw += 10; }
      g.text(Ts(s.detail), x + 40 + nw, yy + 5, w - nw - 40 - tw - cw - 14, 13.5f, 400, s.state == WAITING ? WAIT : MID);
    } yy += LH;
  }
  g.d2->PopAxisAlignedClip(); return y + h;
}
static void button(const wstring& t, float x, float y, float w, int id, int arg = 0) { g.chip(R(x, y, w, 32), 16, hov(id, arg) ? 1.7f : 1.1f); g.text(t, x, y + 7, w, 12.5f, 650, FG, CENTER); hit(R(x, y, w, 32), id, arg); }
static float aiView(float x, float y, float w) {
  auto& L = lim[prov];
  if (L.v.empty()) { card(x, y, w, 96); g.logo(prov, x + 16, y + 15, 19); g.text(NAME[prov], x + 45, y + 13, 300, 15.5f, 700, FG); g.text(fetching[prov] || !L.tried ? T(L"Loading usage…") : Ts(L.err), x + 16, y + 52, w - 150, 12.5f, 400, LOW); if (L.tried && !fetching[prov]) button(T(L"Try again"), x + w - 122, y + 46, 106, RETRY); y += 96; }
  else if (prov == ANTIGRAVITY) {
    vector<string> gs; for (auto& l : L.v) if (std::find(gs.begin(), gs.end(), l.group) == gs.end()) gs.push_back(l.group); float cw = (w - 12 * (gs.size() - 1)) / gs.size(); for (size_t i = 0; i < gs.size(); i++) limitCard(prov, gs[i], x + i * (cw + 12), y, cw, 172); y += 172;
  } else {
    float lw = (w - 12) * .575f, rw = w - 12 - lw, h = std::max(184.f, 48 + 62.f * L.v.size()); limitCard(prov, "", x, y, lw, h); float rx = x + lw + 12; card(rx, y, rw, h); auto& t = S.tok[prov];
    g.text(T(L"TOKENS TODAY"), rx + 16, y + 15, rw, 11, 700, LOW); g.text(S.ready ? num(t.total) : L"…", rx + 16, y + 29, rw, 29, 700, FG, LEFT, 3); g.text(Tf(L"%s replies", num(t.count)), rx + 16, y + 69, rw, 12, 400, LOW);
    const wchar_t* k[] = { T(L"Input"), T(L"Output"), T(L"Cache read"), T(L"Cache write") }; i64 v[] = { t.in, t.out, t.cr, t.cw }; for (int i = 0; i < 4; i++) { g.text(k[i], rx + 16, y + 95 + i * 19, rw, 12.5f, 400, LOW); g.text(num(v[i]), rx + 16, y + 95 + i * 19, rw - 32, 12.5f, 500, { 1, 1, 1, .85f }, RIGHT); } y += h;
  }
  if (!L.v.empty() && !L.err.empty()) { g.text(Tf(L"From %s ago. ", span(nowMs() - L.at)) + Ts(L.err), x + 2, y + 10, w - 130, 12, 400, LOW); if (!fetching[prov]) button(T(L"Try again"), x + w - 108, y + 5, 106, RETRY); y += 36; }
  if (prov != ANTIGRAVITY) {
    y += 16; auto& t = S.tok[prov]; g.text(T(L"7 DAYS"), x + 2, y + 4, 90, 11, 700, LOW); g.text(num(t.week), x + 2, y + 18, 90, 18, 700, FG); g.text(Tf(L"%s replies", std::to_wstring(t.weekCount)), x + 2, y + 43, 90, 12, 400, LOW); g.text(T(L"LAST 5 HOURS"), x + 88, y + 4, 90, 11, 700, LOW); g.text(num(t.last5h), x + 88, y + 18, 90, 18, 700, FG); g.text(T(L"tokens"), x + 88, y + 43, 90, 12, 400, LOW);
    i64 mxv = 1; for (i64 d : t.days) mxv = std::max(mxv, d); float cx = x + 185, cw = (w - 185) / 7; static const wchar_t* DN[] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
    for (int i = 0; i < 7; i++) { float h = std::max(2.f, 42.f * t.days[i] / mxv); Col c = PC[prov]; c.a = i == 6 ? 1 : .62f; g.fill(R(cx + i * cw + cw / 2 - 10, y + 42 - h, 20, h), std::min(5.f, h / 2), c); time_t s = t.dayT[i] / 1000; tm d = {}; localtime_s(&d, &s); g.text(i == 6 ? T(L"today") : S.ready ? T(DN[d.tm_wday]) : L"", cx + i * cw, y + 45, cw, 11, i == 6 ? 700 : 400, i == 6 ? FG : LOW, CENTER); }
    y += 62;
  }
  return sessions(x, y + 14, w);
}
static void buildMsg(Msg& m, float w) { // small markdown: code block, inline code, bold, bullet
  m.b.clear(); m.w = w; wstring t = W(m.text);
  if (m.user) { auto l = g.layout(t, w * .8f - 30, 13.5f, 400, 0, true); DWRITE_TEXT_METRICS k; l->GetMetrics(&k); m.b.push_back({ false, l, k.height }); m.w = k.width; return; }
  size_t p = 0; bool code = false;
  while (p <= t.size()) {
    size_t e = t.find(L"```", p); if (e == t.npos) e = t.size(); wstring s = t.substr(p, e - p); p = e + 3;
    if (code) { size_t nl = s.find('\n'); if (nl != s.npos && nl < 20) s = s.substr(nl + 1); while (!s.empty() && iswspace(s.back())) s.pop_back(); auto l = g.layout(s, w - 26, 12.5f, 400, 1, true); DWRITE_TEXT_METRICS k; l->GetMetrics(&k); m.b.push_back({ true, l, k.height + 22 }); }
    else {
      wstring o; vector<std::pair<DWRITE_TEXT_RANGE, int>> st; size_t a = 0;
      while (a < s.size()) {
        size_t b = s.find('\n', a); if (b == s.npos) b = s.size(); wstring l = s.substr(a, b - a); a = b + 1; size_t q = l.find_first_not_of(L" \t\r"); if (q == l.npos) continue;
        if (l[q] == '#') { q = l.find_first_not_of(L"# ", q); if (q == l.npos) continue; } l = l.substr(q); if (l.size() > 1 && (l[0] == '-' || l[0] == '*') && l[1] == ' ') l = L"•  " + l.substr(2); if (!o.empty()) o += L"\n";
        for (size_t i = 0; i < l.size();) {
          bool bold = !l.compare(i, 2, L"**"), cd = l[i] == '`'; size_t n = bold ? 2 : 1, c = bold || cd ? l.find(bold ? L"**" : L"`", i + n) : l.npos;
          if (c != l.npos) { UINT32 from = (UINT32)o.size(); o += l.substr(i + n, c - i - n); st.push_back({ { from, (UINT32)o.size() - from }, bold ? 1 : 2 }); i = c + n; } else o += l[i++];
        }
      }
      if (!o.empty()) { auto l = g.layout(o, w, 13.5f, 400, 0, true); l->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 21, 16); static ComPtr<ID2D1SolidColorBrush> cb; if (!cb) g.d2->CreateSolidColorBrush(D2D1::ColorF(1, .72f, .50f), &cb);
        for (auto& r : st) if (r.second == 1) l->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r.first); else { l->SetFontFamilyName(L"Cascadia Mono", r.first); l->SetFontSize(12.5f, r.first); l->SetDrawingEffect(cb.Get(), r.first); } DWRITE_TEXT_METRICS k; l->GetMetrics(&k); m.b.push_back({ false, l, k.height }); }
    }
    code = !code;
  }
}
static float inputBox(float x, float y, float w, const wstring& ph, Col c);
static float chatView(float x, float y, float w) {
  float H = 316; listClip(y, H);
  if (msgs.empty()) { g.logo(prov, CX - 18, y + 112, 36); g.text(T(L"Ask away without leaving your code."), x, y + 164, w, 13.5f, 400, LOW, CENTER); maxScroll = 0; }
  else {
    float tot = 0; for (auto& m : msgs) { if (m.b.empty() && !m.text.empty()) buildMsg(m, w - 10); for (auto& b : m.b) tot += b.h + (m.user ? 16 : 8); tot += m.user ? 14 : (m.text.empty() && m.err.empty() ? 30 : 34) + (m.err.empty() ? 0 : 22); }
    maxScroll = std::max(0.f, tot - H); if (stick) scroll = maxScroll; scroll = std::max(0.f, std::min(scroll, maxScroll)); float yy = y - scroll;
    for (size_t i = 0; i < msgs.size(); i++) {
      auto& m = msgs[i]; if (m.user) { float bw = m.w + 30; D2D1_RECT_F r = R(x + w - bw - 8, yy, bw, m.b[0].h + 16); g.chip(r, 17, 1.5f); g.br->SetColor({ 1, 1, 1, .96f }); g.d2->DrawTextLayout({ r.left + 15, yy + 7.5f }, m.b[0].l.Get(), g.br.Get()); yy += m.b[0].h + 30; continue; }
      for (auto& b : m.b) { if (yy + b.h > y && yy < y + H) { if (b.code) { g.fill(R(x, yy, w - 10, b.h), 12, { 0, 0, 0, .32f }); g.chip(R(x, yy, w - 10, b.h), 12, .35f); } g.br->SetColor({ 1, 1, 1, .94f }); g.d2->DrawTextLayout({ x + (b.code ? 13 : 1), yy + (b.code ? 11 : 0) }, b.l.Get(), g.br.Get()); } yy += b.h + 8; }
      if (!m.err.empty()) { g.text(Ts(m.err), x + 1, yy, w - 10, 13, 400, BAD); yy += 22; }
      bool last = i + 1 == msgs.size(); if (m.text.empty() && m.err.empty()) { g.text(T(L"Waiting for a reply…"), x + 1, yy, w, 13, 400, LOW); yy += 30; } else { if (!(last && chat.busy) && !m.text.empty()) { g.text(m.copied ? T(L"Copied") : T(L"Copy"), x + 1, yy, 90, 12, 400, hov(COPY, (int)i) ? FG : LOW); if (yy > y && yy < y + H) hit(R(x, yy - 2, 70, 20), COPY, (int)i); } yy += 34; }
    }
    if (maxScroll > 0) { float bh = std::max(30.f, H * H / tot); g.fill(R(x + w - 4, y + (H - bh) * scroll / maxScroll, 4, bh), 2, { 1, 1, 1, .25f }); }
  }
  g.d2->PopAxisAlignedClip(); y += H + 10;
  float bh = inputBox(x, y, w, wstring(T(ASK[prov])) + (hotkey.empty() ? L"" : L"  (" + hotkey + L")"), PC[prov]);
  Col c = PC[prov]; c.a = chat.busy || in.empty() ? .45f : 1; float bx = x + w - 36, by = y + bh - 35.5f; g.fill(R(bx, by, 30, 30), 15, c); g.text(L"\uE74A", bx, by + 8, 30, 13, 700, { 0, 0, 0, .85f }, CENTER, 2); hit(R(bx, by, 30, 30), SEND); return y + bh;
}
static float bellView(float x, float y, float w) {
  if (inbox.empty()) { g.text(T(L"Nothing yet. You'll see it here when a session finishes or needs approval."), x + 2, y + 4, w, 13, 400, LOW); return y + 30; }
  for (size_t i = 0; i < std::min<size_t>(inbox.size(), 9); i++, y += LH) { auto& n = inbox[i]; g.logo(n.prov, x + 2, y + 6, 17); if (n.state == DONE) check(x + 19, y + 22); float nw = std::min(280.f, g.measure(n.name, 13.5f, 650)); g.text(n.name, x + 30, y + 5, nw, 13.5f, 650, FG); g.text(n.state == DONE ? T(L"Done") : T(L"Asked for approval"), x + 40 + nw, y + 5, 150, 13.5f, 400, n.state == DONE ? MID : WAIT); i64 d = nowMs() - n.at; g.text(d < 60000 ? T(L"now") : Tf(L"%s ago", span(d)), x, y + 6, w - 2, 12.5f, 400, LOW, RIGHT); } return y;
}
static float sysView(float x, float y, float w) {
  float cw = (w - 12) / 2; for (int k = 0; k < 2; k++) { float cx = x + k * (cw + 12); card(cx, y, cw, 168); float* v = k ? mem : cpu; Col c = k ? PURP : GREEN; wchar_t b[64]; swprintf_s(b, T(L"%.0f%%"), nSys ? v[nSys - 1] : 0); g.text(k ? T(L"MEMORY") : L"CPU", cx + 16, y + 15, 200, 11, 700, LOW); g.text(b, cx + 16, y + 29, 200, 29, 700, FG, LEFT, 3);
    if (k) { swprintf_s(b, L"%.1f / %.1f GB", memUsed, memTotal); for (auto p = b; *p; p++) if (*p == '.' && !english) *p = ','; } else swprintf_s(b, T(L"%u cores"), std::thread::hardware_concurrency()); g.text(b, cx + 16, y + 69, 200, 12, 400, LOW); vector<D2D1_POINT_2F> p; for (int i = 0; i < nSys; i++) p.push_back({ cx + 16 + (cw - 32) * (60 - nSys + i) / 59.f, y + 152 - v[i] * .55f }); g.line(p, y + 153, c); }
  g.text(T(L"Last 2 minutes"), x + 2, y + 178, w, 12, 400, LOW); return y + 196;
}
static int pomoLeft() { return pomo.end ? (int)std::max(0LL, (pomo.end - nowMs() + 999) / 1000) : pomo.left; }
static float pomoView(float x, float y, float w) {
  g.fill(R(x, y + 8, 48, 48), 15, { RED.r, RED.g, RED.b, .2f }); g.chip(R(x, y + 8, 48, 48), 15, .8f, RED); g.text(L"\uE916", x, y + 20, 48, 22, 400, RED, CENTER, 2); g.text(pomo.work ? T(L"FOCUS") : T(L"BREAK"), x + 64, y + 4, 200, 11, 700, LOW); g.text(clockS(pomoLeft() * 1000LL), x + 64, y + 16, 200, 25, 700, FG, LEFT, 3);
  int d = pomo.done ? (pomo.done - 1) % 4 + 1 : 0; for (int i = 0; i < 4; i++) g.fill(R(x + 64 + i * 26, y + 55, 22, 5), 2.5f, i < d ? RED : Col{ 1, 1, 1, .15f }); g.text(Tf(L"%s rounds done", std::to_wstring(pomo.done)), x + 174, y + 49, 120, 12, 400, LOW); button(T(L"Reset"), x + w - 186, y + 16, 80, PRESET); button(pomo.end ? T(L"Pause") : T(L"Start"), x + w - 96, y + 16, 96, PSTART); return y + 68;
}
static float setView(float x, float y, float w) {
  struct { const wchar_t *t, *d; bool on; } o[] = { { T(L"Song lyrics"), T(L"Sends the song name to lrclib.net to find lyrics"), optMusic }, { T(L"Start with Windows"), T(L"Opens the island when you sign in"), autoOn }, { T(L"Island notifications"), T(L"Expands when a session finishes or needs approval"), optNotify }, { T(L"Dark glass"), T(L"Less see-through, easier to read"), optDark }, { T(L"Show in screenshots"), T(L"Turns the glass solid dark while it's on"), optVisible }, { T(L"Clipboard history"), T(L"Copied text stays in memory only"), optClip } };
  for (int i = 0; i < 6; i++, y += 48) { g.text(o[i].t, x + 2, y + 3, w - 70, 13.5f, 650, FG); g.text(o[i].d, x + 2, y + 22, w - 70, 12, 400, LOW); D2D1_RECT_F r = R(x + w - 46, y + 8, 44, 25); g.fill(r, 12.5f, o[i].on ? OKC : Col{ 1, 1, 1, .14f }); g.chip(r, 12.5f, .7f); g.fill(R(r.left + (o[i].on ? 21 : 3), y + 11, 20, 19), 9.5f, { 1, 1, 1 }); hit(R(x, y, w, 44), OPT, i == 5 ? 5 : i ? i - 1 : 4); }
  g.text(T(L"Language"), x + 2, y + 10, 200, 13.5f, 650, FG); for (int i = 0; i < 2; i++) { bool on = english == !i; float bx = x + w - 184 + i * 94; if (on) g.fill(R(bx, y + 3, 90, 32), 16, { OKC.r, OKC.g, OKC.b, .3f }); button(i ? L"Türkçe" : L"English", bx, y + 3, 90, LANG, i); } y += 46;
  button(T(L"Quit"), x, y + 6, 110, QUIT); return y + 38;
}
// ---- music ----
static bool musicOn() { return optMusic && hasTr && (tr.playing || nowMs() - pausedAt < 15000); }
static wstring songLine() { return tr.artist.empty() ? tr.title : tr.title + L"  ·  " + tr.artist; }
static wstring pillLine() { if (tr.playing && ly.synced && cur >= 0 && cur < (int)ly.v.size()) return ly.v[cur].t.empty() ? L"♪" : ly.v[cur].t; return songLine(); }
static void tickMusic(i64 now) { // when the line changes, the old one slides up and the new one comes from below
  int c = ly.synced ? lineAt(ly.v, tr.now(now) + 150) : -1; if (c != cur) { cur = c; dirty = true; } wstring t = pillLine(); if (t != pillNow) { pillOld = pillNow; pillNow = t; lineA.x = lineA.v = 0; lineA.t = 100; dirty = true; }
}
static void measureMusic() { // keep the width fixed during a song so the island does not jump on every line
  vector<float> w; if (ly.synced) for (auto& l : ly.v) if (!l.t.empty()) w.push_back(g.measure(l.t, 13, 650)); float m = std::min(330.f, g.measure(songLine(), 13, 650)); if (!w.empty()) { size_t k = w.size() * 9 / 10; std::nth_element(w.begin(), w.begin() + k, w.end()); m = std::max(m, w[k]); } musicW = std::max(290.f, std::min(560.f, m + 128)); ll.clear();
}
static void findLyrics(bool force = false) {
  int gen = ++lyGen; auto k = tr.key(); auto it = lyCache.find(k); if (it != lyCache.end() && !force) { ly = it->second; return; } ly = Lyrics(); Track t = tr; HWND h = hw;
  std::thread([=] { Sleep(500); if (gen != lyGen) return; auto l = new Lyrics(fetchLyrics(t)); if (!PostMessageW(h, WM_LYRICS, gen, (LPARAM)l)) delete l; }).detach(); // no request for songs that are skipped quickly
}
static void onMedia(MediaMsg& m) {
  if (!optMusic) return; bool was = tr.playing && hasTr, song = m.has && (!hasTr || m.t.key() != tr.key()); i64 now = nowMs(); if (m.artNew) { g.setArt(m.art); dirty = true; } if (!m.has && hasTr) { cur = -1; ly = Lyrics(); ++lyGen; ll.clear(); }
  hasTr = m.has; tr = m.t; if (was && !tr.playing) pausedAt = now; if (was != (tr.playing && hasTr)) dirty = true; if (song) { cur = -1; lyY.x = lyY.t = lyY.v = 0; listScroll = 0; findLyrics(); measureMusic(); dirty = true; } if (open_ && tab == T_MUSIC) dirty = true; tickMusic(now);
}
static void bars(float x, float cy, bool on) { float t = still() ? 1.3f : (nowMs() % 600000) / 1000.f; static const float F[] = { 5.1f, 7.3f, 6.1f, 8.3f }; for (int i = 0; i < 4; i++) { float h = on ? 4 + 5.5f * (1 + sinf(t * F[i] + i * 1.9f) * cosf(t * F[i] * .37f + i)) : 3; g.fill(R(x + i * 4.6f, cy - h / 2, 2.8f, h), 1.4f, g.accent); } }
static void musicPill() {
  float w = iw.x, x = CX - w / 2, y = TOP, rx = CX + w / 2 - 14 - 16.6f; g.artTile(R(x + 7, y + 6.5f, 23, 23), 6); bars(rx, y + 18, tr.playing); rx -= 9;
  bool seen[NPROV] = {}, wt[NPROV] = {}; for (auto& s : S.sessions) if (s.state != DONE) { seen[s.prov] = true; wt[s.prov] |= s.state == WAITING; } for (int i = NPROV - 1; i >= 0; i--) if (seen[i]) { rx -= 17; g.logo(i, rx, y + 11, 14); if (wt[i]) g.fill(R(rx + 9, y + 8, 7, 7), 3.5f, WAIT); }
  float tx = x + 39, tw = rx - 8 - tx, p = std::max(0.f, std::min(1.f, lineA.x / 100)); auto one = [&](const wstring& s, float dy, float a) { if (a <= .01f || s.empty()) return; float z = 13; while (z > 10.5f && g.measure(s, z, 650) > tw) z -= .5f; g.text(s, tx, y + 9 + (13 - z) * .6f + dy, tw, z, 650, { 1, 1, 1, .96f * a }, CENTER); };
  if (p < 1) one(pillOld, -13 * p, 1 - p); one(pillNow, 13 * (1 - p), p);
}
static float musicView(float x, float y, float w) {
  maxList = 0; if (!optMusic) { g.text(T(L"Music is turned off in settings."), x + 2, y + 4, w, 13, 400, LOW); return y + 30; } if (!hasTr) { g.text(T(L"Nothing is playing. Start a song in Spotify and its lyrics appear here."), x + 2, y + 4, w, 13, 400, LOW); return y + 30; }
  const float A = 92; g.artTile(R(x, y, A, A), 16); float tx = x + A + 16, tw = w - A - 16; g.text(tr.title, tx, y + 4, tw - 132, 18, 700, FG); g.text(tr.artist, tx, y + 30, tw - 132, 13.5f, 500, MID);
  static const wchar_t* IC[] = { L"\uE892", L"", L"\uE893" }; static const int CM[] = { M_PREV, M_TOGGLE, M_NEXT }; for (int i = 0; i < 3; i++) { float bx = x + w - 116 + i * 40, s = 36; if (i == 1 || hov(MCTL, CM[i])) g.chip(R(bx, y + 6, s, s), 18, hov(MCTL, CM[i]) ? 1.8f : 1.2f); g.text(i == 1 ? tr.playing ? L"\uE769" : L"\uE768" : IC[i], bx, y + 16, s, 15, 400, FG, CENTER, 2); hit(R(bx, y + 6, s, s), MCTL, CM[i]); }
  i64 pos = tr.now(nowMs()); float f = tr.dur > 0 ? (float)pos / tr.dur : 0, bh = hov(BAR) && tr.seek ? 7.f : 5.f; g.fill(R(tx, y + 67 - bh / 2, tw, bh), bh / 2, { 1, 1, 1, .16f }); if (f > 0) g.fill(R(tx, y + 67 - bh / 2, std::max(bh, tw * f), bh), bh / 2, g.accent); if (tr.seek && tr.dur > 0) hit(R(tx, y + 57, tw, 20), BAR); g.text(clockS(pos), tx, y + 75, 80, 11.5f, 500, LOW); if (tr.dur > 0) g.text(clockS(tr.dur), tx, y + 75, tw, 11.5f, 500, LOW, RIGHT); y += A + 16;
  if (ly.state != LY_OK) { g.text(ly.state == LY_SEARCH ? T(L"Looking for lyrics…") : ly.state == LY_INSTR ? T(L"This track is instrumental.") : ly.state == LY_ERR ? T(L"Couldn't reach the lyrics site.") : T(L"No lyrics found for this song."), x + 2, y + 6, w - 130, 13, 400, LOW); if (ly.state == LY_ERR) button(T(L"Try again"), x + w - 106, y, 106, LRETRY); return y + 34; }
  if (ll.size() != ly.v.size() || llW != w) { ll.clear(); llW = w; for (auto& l : ly.v) { auto t = g.layout(l.t.empty() && ly.synced ? L"♪" : l.t, w - 16, ly.synced ? 21.f : 14.5f, ly.synced ? 700 : 500, ly.synced ? 3 : 0, true); DWRITE_TEXT_METRICS k; t->GetMetrics(&k); ll.push_back({ false, t, k.height + (ly.synced ? 12 : 5) }); } }
  const float H = 232; float tot = 0, top = 0; for (size_t i = 0; i < ll.size(); i++) { if ((int)i == cur) top = tot + ll[i].h / 2; tot += ll[i].h; } if (ly.synced) { lyY.t = cur < 0 ? -20 : top - H * .4f; if (still()) lyY.snap(); } else { maxList = std::max(0.f, tot - H + 30); listScroll = std::min(listScroll, maxList); }
  D2D1_GRADIENT_STOP gs[4] = { { 0, { 0, 0, 0, 0 } }, { .16f, { 0, 0, 0, 1 } }, { .8f, { 0, 0, 0, 1 } }, { 1, { 0, 0, 0, 0 } } }; if (!ly.synced && listScroll < 1) gs[0].color.a = 1; ComPtr<ID2D1GradientStopCollection> gc; g.d2->CreateGradientStopCollection(gs, 4, &gc); ComPtr<ID2D1LinearGradientBrush> gb; g.d2->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, y }, { 0, y + H }), gc.Get(), &gb);
  auto lp = D2D1::LayerParameters1(R(x, y, w, H)); lp.opacityBrush = gb.Get(); g.d2->PushLayer(lp, 0); float yy = y - (ly.synced ? lyY.x : listScroll), p = std::max(0.f, std::min(1.f, lineA.x / 100));
  for (int i = 0; i < (int)ll.size(); i++) { if (yy + ll[i].h > y && yy < y + H) { float a = !ly.synced ? .9f : i == cur ? .36f + .62f * p : i == cur - 1 ? .98f - .62f * p : hov(LINE, i) ? .62f : .36f; g.br->SetColor({ 1, 1, 1, a }); g.d2->DrawTextLayout({ x + 2, yy }, ll[i].l.Get(), g.br.Get()); if (ly.synced && tr.seek) { float a0 = std::max(y, yy), b0 = std::min(y + H, yy + ll[i].h); hit(R(x, a0, w, b0 - a0), LINE, i); } } yy += ll[i].h; }
  g.d2->PopLayer(); g.text(ly.synced ? T(L"Lyrics: LRCLIB") : T(L"Lyrics: LRCLIB. This song isn't synced, so scroll to read."), x + 2, y + H + 6, w, 11, 400, LOW); return y + H + 20;
}
#include "views.inl"
static void icon(const wchar_t* gl, float x, float y, Col c) { g.text(gl, x, y + 9, 34, 16, 400, c, CENTER, 2); }
static float panel() {
  float x = CX - PW / 2 + PAD, y = TOP + 13, w = PW - 2 * PAD, nx = x - 6; vector<int> bar = store.bar; bool edit = tab == T_GRID && barEdit; bool side = tab == T_SET || tab == T_GRID; if (!side && std::find(bar.begin(), bar.end(), tab) == bar.end()) bar.push_back(tab); // an open feature that is not in the bar is added at the end
  float ax = tab == T_SET ? x + w - 72 : x + w - 112, aw = 34; vector<D2D1_POINT_2F> pos; float need = 0; for (int t : bar) need += tab == t ? 56 + g.measure(T(TI[t].name), 13, 650) : isLive(t) ? 49.f : 40.f; bool label = need < w - 118; for (int t : bar) { bool on = tab == t; float ww = on && label ? 34 + g.measure(T(TI[t].name), 13, 650) + 18 : on || edit ? 36.f : isLive(t) ? 45.f : 36.f; pos.push_back({ nx, ww }); if (on) ax = nx, aw = ww; nx += ww + 4; } barMid.clear(); for (auto& p : pos) barMid.push_back(p.x + 17);
  navX.t = ax; navW.t = aw; if (still() || op.x < .05f) navX.snap(), navW.snap(); g.chip(R(navX.x, y, std::max(34.f, navW.x), 34), 17, 1.5f); // the selection glass slides between tabs
  for (size_t i = 0; i < bar.size(); i++) { int t = bar[i]; bool on = tab == t; float px = pos[i].x; if (edit) { bool dr = barDrag == t; if (dr) px = std::max(x - 6, std::min(x + w - 150, barDragX - 17)); g.chip(R(px, y, 34, 34), 17, dr ? 2.f : hov(BARMOVE, t) ? 1.4f : .7f); tabIcon(t, px, y, 34, 18, false); hit(R(pos[i].x, y, 38, 34), BARMOVE, t); continue; } if (!on && hov(TAB, t)) g.fill(R(px, y, 34, 34), 17, { 1, 1, 1, .08f }); tabIcon(t, px, y, 34, 18, t == T_AI); if (on && label) g.text(T(TI[t].name), px + 38, y + 8, 130, 13, 650, FG); else if (!on && isLive(t)) g.fill(R(px + 36, y + 14, 6, 6), 3, OKC); hit(R(px, y, pos[i].y, 34), TAB, t); }
  for (int t : { T_GRID, T_SET }) { float px = x + w - (t == T_GRID ? 112 : 72); icon(TI[t].icon, px, y, tab == t || hov(TAB, t) ? FG : MID); hit(R(px, y, 34, 34), TAB, t); } if (pinned) g.chip(R(x + w - 32, y, 34, 34), 17, 1.5f); icon(pinned ? L"\uE840" : L"\uE718", x + w - 32, y, pinned || hov(PIN) ? FG : MID); hit(R(x + w - 32, y, 34, 34), PIN); y += 46;
  switch (tab) { case T_BELL: return bellView(x, y, w); case T_SYS: return sysView(x, y, w); case T_POMO: return pomoView(x, y, w); case T_MUSIC: return musicView(x, y, w); case T_SET: return setView(x, y, w); case T_GRID: return gridView(x, y, w); case T_FIND: return findView(x, y, w); case T_LIVE: return liveView(x, y, w); case T_SHELF: return shelfView(x, y, w); case T_CLIP: return clipView(x, y, w); case T_GH: return ghView(x, y, w); case T_HYDRO: return hydroView(x, y, w); case T_WEATHER: return weatherView(x, y, w); case T_CAL: return calView(x, y, w); case T_COUNT: return countView(x, y, w); case T_WATER: return waterView(x, y, w); }
  float cx = x; for (int i = 0; i < 3; i++) { bool on = prov == i; float cw = g.measure(NAME[i], 12.5f, 650) + 42; if (on) { g.fill(R(cx, y, cw, 29), 14.5f, { PC[i].r, PC[i].g, PC[i].b, .20f }); g.chip(R(cx, y, cw, 29), 14.5f, 1.2f, PC[i]); } else g.chip(R(cx, y, cw, 29), 14.5f, hov(PROVSEL, i) ? .9f : .45f); g.logo(i, cx + 11, y + 7, 15, on ? 1 : .7f); g.text(NAME[i], cx + 32, y + 6, cw, 12.5f, 650, on ? PC[i] : MID); hit(R(cx, y, cw, 29), PROVSEL, i); cx += cw + 7; }
  float mw = asking ? english ? 80.f : 58.f : 66.f, rx = x + w - mw; g.chip(R(rx, y, mw, 29), 14.5f, hov(MODE) ? 1.7f : 1.1f, PC[prov]); if (asking) g.text(T(L"Overview"), rx, y + 6, mw, 12.5f, 650, PC[prov], CENTER); else { g.logo(prov, rx + 11, y + 7, 15); g.text(T(L"Ask"), rx + 32, y + 6, 40, 12.5f, 650, PC[prov]); } hit(R(rx, y, mw, 29), MODE);
  if (asking) { rx -= 88; g.text(T(L"New chat"), rx, y + 6, 84, 12.5f, 600, hov(FRESH) ? FG : LOW, CENTER); hit(R(rx, y, 84, 29), FRESH); if (prov == CLAUDE) { wstring m = W(MODELS[model]); m[0] = towupper(m[0]); rx -= 62; g.text(m, rx, y + 6, 58, 12.5f, 600, hov(MODEL) ? FG : LOW, CENTER); hit(R(rx, y, 58, 29), MODEL); } } y += 41;
  return asking ? chatView(x, y, w) : aiView(x, y, w);
}
static void pill() {
  if (musicOn() && !noteEnd) return musicPill();
  float w = iw.x, x = CX - w / 2 + 14, y = TOP; int wt = 0, rn = 0, wp = 0, rp = 0; for (auto& s : S.sessions) { if (s.state == WAITING) { if (!wt++) wp = s.prov; } if (s.state == RUNNING) if (!rn++) rp = s.prov; }
  wstring t = T(L"Idle"); int p = -1; Col c = FG; bool ck = false; if (noteEnd) { t = note; p = noteProv; if (noteState == WAITING) c = WAIT; ck = noteState == DONE; if (noteState == -2) c = WTR; } else if (wt) { t = Tf(L"%s waiting for approval", std::to_wstring(wt)); p = wp; c = WAIT; } else if (rn) { t = Tf(L"%s running", std::to_wstring(rn)); p = rp; }
  if (p >= 0) { g.logo(p, x, y + 10, 16); if (ck) check(x + 16, y + 25); } else if (noteEnd && noteState == -2) g.text(L"\uEB42", x, y + 10, 16, 15, 400, WTR, CENTER, 2); else g.fill(R(x + 4, y + 14, 8, 8), 4, { 1, 1, 1, .4f }); float rx = CX + w / 2 - 14; int n = 0;
  for (int i = NPROV - 1; i >= 0; i--) if (!lim[i].v.empty()) { double u = 0; for (auto& l : lim[i].v) u = std::max(u, usedNow(l)); float cx = rx - 11 - n++ * 30; g.ring(cx, y + 18, 11, (float)u, u >= 85 ? BAD : PC[i]); g.logo(i, cx - 5.5f, y + 12.5f, 11); }
  g.text(t, x + 25, y + 9.5f, rx - n * 30 - x - 33, 12.5f, 650, c);
}
static float pillW() { return musicOn() && !noteEnd ? musicW : noteEnd ? std::min(440.f, 160 + g.measure(note, 12.5f, 650)) : 290; }
static void syncField(); static void drawCursor(); static void drawFound();
static void draw(bool vsync) {
  D2D1_RECT_F r = R(CX - iw.x / 2, TOP, iw.x, ih.x); float rad = std::min(ih.x / 2, 34.f), o = std::max(0.f, std::min(1.f, op.x));
  g.begin(r, rad, (optDark ? .66f : .42f) + .06f * o, .82f + .18f * o); hits.clear(); syncField(); ComPtr<ID2D1Factory> f; g.d2->GetFactory(&f); ComPtr<ID2D1RoundedRectangleGeometry> geo; f->CreateRoundedRectangleGeometry({ r, rad, rad }, &geo);
  float h = ih.t; if (o < .98f) { auto lp = D2D1::LayerParameters1(r, geo.Get()); lp.opacity = std::max(0.f, 1 - o * 2.5f); g.d2->PushLayer(lp, 0); pill(); g.d2->PopLayer(); }
  if (o > .02f || open_) { auto lp = D2D1::LayerParameters1(r, geo.Get()); lp.opacity = std::max(0.f, (o - .25f) / .75f); g.d2->PushLayer(lp, 0); h = panel() - TOP + 18; g.d2->PopLayer(); if (!open_) hits.clear(); }
  drawFound(); drawCursor(); if (!g.end(vsync)) PostQuitMessage(2); iw.t = open_ ? PW : pillW(); ih.t = open_ ? std::min(h, WH - TOP - 34.f) : 36; op.t = open_ ? 1.f : 0.f;
}

// ---- behavior ----
static void refresh(int only, i64 minAge) {
  for (int p = 0; p < NPROV; p++) {
    if (only >= 0 && p != only) continue; if (fetching[p] || nowMs() - lim[p].tried < minAge) continue;
    if (p == ANTIGRAVITY && only < 0 && !lim[p].err.empty()) continue; // after an error, only try again when the user asks
    fetching[p] = true; HWND h = hw; wstring d = askDir; std::thread([p, h, d] { static std::mutex one; std::lock_guard<std::mutex> k(one); /* run the tools one after another */ auto l = new Limits(fetchLimits(p, d)); if (!PostMessageW(h, WM_LIMITS, p, (LPARAM)l)) delete l; }).detach();
  } dirty = true;
}
enum Field { F_NONE, F_ASK, F_FIND, F_CITY }; static Field inF = F_ASK; static wstring drafts[4];
static Field field() { return !open_ ? F_NONE : tab == T_AI && asking ? F_ASK : tab == T_FIND ? F_FIND : tab == T_WEATHER && (cityEdit || wx.city.empty()) ? F_CITY : F_NONE; }
static void syncField() { Field f = field(); if (f == F_NONE || f == inF) return; drafts[inF] = in; in = drafts[f]; caret = sel = (int)in.size(); inF = f; } // each box keeps its own text
static void searchFound() { found = inF == F_FIND ? findText(scr, in) : vector<Match>(); }
static void scan_() { // leave screen capture during the scan so the island does not read itself
  if (scrBusy || shotMode) return; scrBusy = true; scrAt = nowMs(); HWND h = hw; bool vis = optVisible; MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTOPRIMARY), &mi); if (vis) SetWindowDisplayAffinity(hw, WDA_EXCLUDEFROMCAPTURE);
  std::thread([=] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); if (vis) Sleep(80); auto r = new ScreenText(readScreen(mi.rcMonitor)); if (!PostMessageW(h, WM_OCR, 0, (LPARAM)r)) delete r; }).detach();
}
static void loadWeather(const wstring& q) { if (wxBusy || shotMode) return; wxBusy = true; HWND h = hw; Weather b = wx; std::thread([=] { auto r = new Weather(fetchWeather(b, q)); if (!PostMessageW(h, WM_WX, 0, (LPARAM)r)) delete r; }).detach(); }
static void loadGh() { if (ghBusy || shotMode) return; ghBusy = true; HWND h = hw; wstring d = askDir; std::thread([=] { auto r = new GitHub(fetchGitHub(d)); if (!PostMessageW(h, WM_GH, 0, (LPARAM)r)) delete r; }).detach(); }
static void enterTab() { if (!open_) return; i64 n = nowMs(); if (tab == T_WEATHER && !wx.city.empty() && n - wx.at > 900000) loadWeather(L""); if (tab == T_GH && n - gh.at > 300000) loadGh(); if (tab == T_FIND) scan_(); if (tab == T_CAL) calOff = 0; }
static i64 openedAt = 0; static HWND overlay = 0; static wstring overSig;
static void updateOverlay() { // yellow boxes over the matches, takes no clicks or focus
  bool want = open_ && tab == T_FIND && !found.empty() && !hiddenFs && !shotMode; if (!want) { if (overlay) { DestroyWindow(overlay); overlay = 0; overSig.clear(); } return; }
  wstring k; for (auto& m : found) k += std::to_wstring(m.r.left) + L"," + std::to_wstring(m.r.top) + L"," + std::to_wstring(m.r.right) + L";"; if (k == overSig) return; overSig = k; MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTOPRIMARY), &mi); RECT o = mi.rcMonitor; int w = o.right - o.left, h = o.bottom - o.top;
  if (!overlay) { overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, o.left, o.top, w, h, 0, 0, 0, 0); SetWindowDisplayAffinity(overlay, WDA_EXCLUDEFROMCAPTURE); }
  HDC s = GetDC(0), d = CreateCompatibleDC(s); BITMAPINFO bi = {}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB }; DWORD* px = 0; HBITMAP b = CreateDIBSection(d, &bi, 0, (void**)&px, 0, 0); if (b) { auto ob = SelectObject(d, b);
    for (auto& m : found) { RECT r = { std::max(0L, m.r.left - 5), std::max(0L, m.r.top - 4), std::min<LONG>(w, m.r.right + 5), std::min<LONG>(h, m.r.bottom + 4) }; for (LONG y = r.top; y < r.bottom; y++) for (LONG x = r.left; x < r.right; x++) { bool e = y < r.top + 2 || y >= r.bottom - 2 || x < r.left + 2 || x >= r.right - 2; px[y * w + x] = e ? 0xFFFFC83C : 0x40403210; } }
    POINT z = {}, p = { o.left, o.top }; SIZE sz = { w, h }; BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA }; UpdateLayeredWindow(overlay, s, &p, &sz, d, &z, 0, &bf, ULW_ALPHA); SelectObject(d, ob); DeleteObject(b); } DeleteDC(d); ReleaseDC(0, s); ShowWindow(overlay, SW_SHOWNOACTIVATE); SetWindowPos(hw, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static void addShelf(const wstring& f) { auto& v = store.shelf; v.erase(std::remove(v.begin(), v.end(), f), v.end()); v.insert(v.begin(), f); if (v.size() > 20) v.pop_back(); }
static void onClip() {
  if (!optClip) return; static UINT ex = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), can = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"), ign = RegisterClipboardFormatW(L"Clipboard Viewer Ignore"); if (IsClipboardFormatAvailable(ex) || IsClipboardFormatAvailable(ign) || !IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
  bool ok = false; for (int i = 0; i < 5 && !(ok = OpenClipboard(hw)); i++) Sleep(8); if (!ok) return; bool allow = true; if (HANDLE h = GetClipboardData(can)) if (auto p = (DWORD*)GlobalLock(h)) { allow = GlobalSize(h) < 4 || *p; GlobalUnlock(h); } wstring t; if (allow) if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto p = (wchar_t*)GlobalLock(h)) { size_t n = wcsnlen(p, GlobalSize(h) / 2); if (n <= 200000) t.assign(p, n); GlobalUnlock(h); } CloseClipboard();
  if (oneLine(t).empty()) return; clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return c.t == t; }), clips.end()); clips.insert(clips.begin(), { t, nowMs() }); if (clips.size() > 30) clips.pop_back(); if (open_ && tab == T_CLIP) dirty = true;
}
static void setOpen(bool v);
struct DropT : IDropTarget { // the shelf opens when a file is dragged in
  bool ok = false; HRESULT __stdcall QueryInterface(REFIID r, void** p) override { if (r == IID_IUnknown || r == IID_IDropTarget) { *p = this; return S_OK; } *p = 0; return E_NOINTERFACE; } ULONG __stdcall AddRef() override { return 1; } ULONG __stdcall Release() override { return 1; } static FORMATETC fmt() { return { CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }; }
  static DWORD eff(DWORD a) { return a & DROPEFFECT_LINK ? DROPEFFECT_LINK : a & DROPEFFECT_COPY; } // never a move: the source file stays in place
  HRESULT __stdcall DragEnter(IDataObject* d, DWORD, POINTL, DWORD* e) override { auto f = fmt(); ok = d->QueryGetData(&f) == S_OK && shelfPress < 0; if (ok) { tab = T_SHELF; ::dirty = true; setOpen(true); } *e = ok ? eff(*e) : 0; return S_OK; } HRESULT __stdcall DragOver(DWORD, POINTL, DWORD* e) override { *e = ok ? eff(*e) : 0; return S_OK; } HRESULT __stdcall DragLeave() override { ok = false; return S_OK; }
  HRESULT __stdcall Drop_(IDataObject* d) { auto f = fmt(); STGMEDIUM m; if (FAILED(d->GetData(&f, &m))) return S_OK; if (auto h = (HDROP)GlobalLock(m.hGlobal)) { UINT n = DragQueryFileW(h, ~0u, 0, 0); for (UINT i = 0; i < std::min(n, 20u); i++) { wstring s(DragQueryFileW(h, i, 0, 0), 0); DragQueryFileW(h, i, &s[0], (UINT)s.size() + 1); addShelf(s); } GlobalUnlock(m.hGlobal); } ReleaseStgMedium(&m); saveStore(); dirty = true; return S_OK; }
  HRESULT __stdcall Drop(IDataObject* d, DWORD, POINTL, DWORD* e) override { if (ok) Drop_(d); *e = ok ? eff(*e) : 0; ok = false; return S_OK; }
}; static DropT dropT;
static ComPtr<IDataObject> fileObj(const wstring& f) { ComPtr<IDataObject> o; PIDLIST_ABSOLUTE id = 0; if (FAILED(SHParseDisplayName(f.c_str(), 0, &id, 0, 0))) return o; ComPtr<IShellFolder> sf; PCUITEMID_CHILD ch; if (SUCCEEDED(SHBindToParent(id, IID_PPV_ARGS(&sf), &ch))) sf->GetUIObjectOf(hw, 1, &ch, IID_IDataObject, 0, (void**)o.GetAddressOf()); CoTaskMemFree(id); return o; }
static void dragOut(const wstring& f) { if (auto o = fileObj(f)) { DWORD e = 0; SHDoDragDrop(hw, o.Get(), 0, DROPEFFECT_COPY | DROPEFFECT_LINK, &e); } }
static void setOpen(bool v) { if (open_ == v) return; open_ = v; dirty = true; noteEnd = 0; iw.t = v ? PW : 290; op.t = v; if (v) { openedAt = nowMs(); } else { pressed = barEdit = false; sel = caret; } }
static void focusIn() { if (shotMode) return; SetForegroundWindow(hw); SetFocus(hw); caretT = nowMs(); }
static void openAsk() { ShowWindow(hw, SW_SHOWNOACTIVATE); hiddenFs = false; tab = T_AI; asking = true; setOpen(true); focusIn(); dirty = true; }
static void saveOpt() { WritePrivateProfileStringW(L"island", L"notifications", optNotify ? L"1" : L"0", ini.c_str()); WritePrivateProfileStringW(L"island", L"dark", optDark ? L"1" : L"0", ini.c_str()); WritePrivateProfileStringW(L"island", L"visible", optVisible ? L"1" : L"0", ini.c_str()); WritePrivateProfileStringW(L"island", L"music", optMusic ? L"1" : L"0", ini.c_str()); WritePrivateProfileStringW(L"island", L"lang", english ? L"en" : L"tr", ini.c_str()); WritePrivateProfileStringW(L"island", L"clipboard", optClip ? L"1" : L"0", ini.c_str()); }
static void applyVisible() { if (!optVisible && !SetWindowDisplayAffinity(hw, WDA_EXCLUDEFROMCAPTURE)) optVisible = true; if (optVisible) { SetWindowDisplayAffinity(hw, WDA_NONE); g.dropCapture(); } }
static void copyText(const wstring& s) { if (!OpenClipboard(hw)) return; EmptyClipboard(); HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2); memcpy(GlobalLock(m), s.c_str(), (s.size() + 1) * 2); GlobalUnlock(m); SetClipboardData(CF_UNICODETEXT, m); CloseClipboard(); }
static void flash(int i) { copied = i; copiedAt = nowMs(); }
static void submit() {
  if (field() == F_FIND) { scan_(); searchFound(); dirty = true; return; } if (field() == F_CITY) { wstring q = oneLine(in); if (!q.empty()) loadWeather(q); dirty = true; return; }
  wstring t = in; while (!t.empty() && iswspace(t.back())) t.pop_back(); if (t.empty() || chat.busy) return; string q = U(t); in.clear(); caret = sel = 0; stick = true;
  msgs.push_back({ true, q }); msgs.push_back({ false }); chatAt = nowMs(); chat.ask(prov, prov == CLAUDE ? MODELS[model] : "", q); if (!chat.busy) msgs.back().err = chat.error; dirty = true;
}
static void click(int id, int a) {
  switch (id) {
    case TAB: tab = a; if (a == T_BELL) unread = 0; listScroll = 0; cityEdit = barEdit = false; enterTab(); if (a == T_FIND) focusIn(); break; case PIN: pinned = !pinned; break; case PROVSEL: if (!(asking && chat.busy)) prov = a; listScroll = 0; break;
    case MODE: asking = !asking; if (asking) focusIn(); break; case MODEL: if (!chat.busy) model = (model + 1) % 3; break; case FRESH: chat.reset(); msgs.clear(); scroll = 0; stick = true; focusIn(); break; case SEND: submit(); focusIn(); break;
    case COPY: if (a < (int)msgs.size()) { copyText(W(msgs[a].text)); msgs[a].copied = true; } break; case PSTART: if (pomo.end) { pomo.left = pomoLeft(); pomo.end = 0; } else pomo.end = nowMs() + pomo.left * 1000LL; break; case PRESET: pomo.end = 0; pomo.left = 1500; pomo.work = true; break;
    case OPT: if (a == 0) autoOn = autostart(!autoOn); else if (a == 1) optNotify = !optNotify; else if (a == 2) optDark = !optDark; else if (a == 5) { optClip = !optClip; if (!optClip) clips.clear(); } else if (a == 4) { optMusic = !optMusic; if (optMusic) media.start(); else { media.stop(); hasTr = false; tr = Track(); ly = Lyrics(); ++lyGen; cur = -1; } } else { optVisible = !optVisible; applyVisible(); } saveOpt(); break; case QUIT: PostQuitMessage(0); break; case RETRY: refresh(prov, 0); break;
    case COPYALL: { wstring t; for (auto& l : scr.lines) t += lineText(l) + L"\r\n"; copyText(t); flash(-2); break; } case FLINE: if (a < (int)scr.lines.size()) { copyText(lineText(scr.lines[a])); flash(a); } break;
    case SHELFX: if (a < (int)store.shelf.size()) { store.shelf.erase(store.shelf.begin() + a); saveStore(); } break; case SHELFCLR: store.shelf.clear(); icons.clear(); saveStore(); break; case CLIP: if (a < (int)clips.size()) { copyText(wstring(clips[a].t)); flash(0); listScroll = 0; } break; case CLIPCLR: clips.clear(); break;
    case GHITEM: if (a < (int)gh.v.size() && !gh.v[a].url.rfind("https://github.com/", 0)) ShellExecuteW(0, L"open", W(gh.v[a].url).c_str(), 0, 0, SW_SHOWNORMAL); break; case GHRETRY: loadGh(); break; case WXRETRY: loadWeather(L""); break; case CITY: cityEdit = true; drafts[F_CITY].clear(); if (inF == F_CITY) { in.clear(); caret = sel = 0; } focusIn(); break;
    case LANG: english = a == 0; saveOpt(); break;
    case BAREDIT: barEdit = !barEdit; break; case BARRESET: store.bar = BAR0; saveStore(); break; case BARPICK: { auto& b = store.bar; auto it = std::find(b.begin(), b.end(), a); if (it != b.end()) b.erase(it); else if (b.size() < 8) b.push_back(a); saveStore(); break; }
    case WATER: checkDay(); store.water = std::max(0, std::min(40, store.water + a)); if (a > 0 && store.hydro) hydroNext = nowMs() + store.every * 60000LL; saveStore(); break; case GOAL: store.goal = std::max(1, std::min(20, store.goal + a)); saveStore(); break; case HYDRO: if (a) { store.every = a; store.hydro = true; } else store.hydro = !store.hydro; hydroNext = nowMs() + store.every * 60000LL; saveStore(); break;
    case CALNAV: calOff = a ? calOff + a : 0; break; case COUNT: store.counter = a ? store.counter + a : 0; saveStore(); break;
    case MCTL: media.cmd(a); break; case LINE: if (a < (int)ly.v.size()) media.cmd(M_SEEK, ly.v[a].ms); break; case BAR: media.cmd(M_SEEK, (i64)(clickX * tr.dur)); break; case LRETRY: findLyrics(true); break;
  } dirty = true;
}
static void say(const wstring& t, int p, int st) { if (!optNotify || open_) return; note = t; noteProv = p; noteState = st; noteEnd = nowMs() + 5000; dirty = true; }
static void onData() {
  Snapshot n; { std::lock_guard<std::mutex> l(mx); n = shared_; } std::map<string, int> cur;
  for (auto& s : n.sessions) { cur[s.id] = s.state; auto it = prevState.find(s.id); if (it != prevState.end() && it->second != s.state && s.state != RUNNING) { inbox.insert(inbox.begin(), { s.prov, s.state, W(s.name), nowMs() }); if (inbox.size() > 30) inbox.pop_back(); if (!(open_ && tab == T_BELL)) unread++; say(W(s.name) + (s.state == DONE ? T(L": done") : T(L": needs approval")), s.prov, s.state); } }
  prevState = cur; S = std::move(n); dirty = true;
}
static void insert(const wstring& s) { int a = std::min(sel, caret), b = std::max(sel, caret); in.replace(a, b - a, s); if (in.size() > 8000) in.resize(8000); caret = sel = std::min((int)in.size(), a + (int)s.size()); if (inF == F_FIND) searchFound(); }
static bool typing() { return field() != F_NONE; }
static void key(WPARAM k) {
  bool c = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0, sh = GetKeyState(VK_SHIFT) < 0; if (k == VK_ESCAPE) { pinned = false; setOpen(false); return; } if (!typing()) return; syncField(); caretT = nowMs(); dirty = true; int n = (int)in.size();
  auto left = [&](int p) { if (!p) return 0; p--; if (c) { while (p && iswspace(in[p])) p--; while (p && !iswspace(in[p - 1])) p--; } else if (p && IS_LOW_SURROGATE(in[p])) p--; return p; }; auto right = [&](int p) { if (p >= n) return n; p++; if (c) while (p < n && !iswspace(in[p])) p++; else if (p < n && IS_LOW_SURROGATE(in[p])) p++; return p; };
  auto go = [&](int p) { caret = p; if (!sh) sel = p; };
  if (k == VK_LEFT) go(!sh && sel != caret ? std::min(sel, caret) : left(caret)); else if (k == VK_RIGHT) go(!sh && sel != caret ? std::max(sel, caret) : right(caret)); else if (k == VK_HOME) go(0); else if (k == VK_END) go(n);
  else if (k == VK_BACK) { if (sel == caret) sel = left(caret); insert(L""); } else if (k == VK_DELETE) { if (sel == caret) sel = right(caret); insert(L""); } else if (k == VK_RETURN) { if (sh && field() == F_ASK) insert(L"\n"); else submit(); }
  else if (c && k == 'A') { sel = 0; caret = n; } else if (c && (k == 'C' || k == 'X') && sel != caret) { copyText(in.substr(std::min(sel, caret), abs(sel - caret))); if (k == 'X') insert(L""); }
  else if (c && k == 'V' && OpenClipboard(hw)) { if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto p = (wchar_t*)GlobalLock(h)) { wstring s = p; GlobalUnlock(h); s.erase(std::remove(s.begin(), s.end(), '\r'), s.end()); if (field() != F_ASK) s = oneLine(s); insert(s); } CloseClipboard(); }
}
static int caretAt(LPARAM lp) { if (!inL) return caret; BOOL tr, ins; DWRITE_HIT_TEST_METRICS m; inL->HitTestPoint(GET_X_LPARAM(lp) / g.scale - inP.x, GET_Y_LPARAM(lp) / g.scale - inP.y, &tr, &ins, &m); return std::min((int)in.size(), (int)(m.textPosition + (tr ? m.length : 0))); }
static bool dragging = false;  static i64 dispAt = 0;
static const Hit* at(LPARAM lp) { float x = GET_X_LPARAM(lp) / g.scale, y = GET_Y_LPARAM(lp) / g.scale; for (size_t i = hits.size(); i--;) { auto& r = hits[i].r; if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return &hits[i]; } return nullptr; }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_MOUSEACTIVATE: return typing() ? MA_ACTIVATE : MA_NOACTIVATE; // do not steal focus while the user is coding
    case WM_MOUSEMOVE: { if (barDrag >= 0) { barDragX = GET_X_LPARAM(l) / g.scale; auto& b = store.bar; auto it = std::find(b.begin(), b.end(), barDrag); if (it != b.end() && barMid.size() == b.size()) { size_t from = it - b.begin(), to = 0; for (size_t i = 0; i < b.size(); i++) if (i != from && barMid[i] < barDragX) to++; if (to != from) { b.erase(it); b.insert(b.begin() + to, barDrag); } } dirty = true; return 0; }
      if (shelfPress >= 0 && (abs(GET_X_LPARAM(l) - pressAt.x) > 6 || abs(GET_Y_LPARAM(l) - pressAt.y) > 6)) { ReleaseCapture(); if (shelfPress < (int)store.shelf.size()) { wstring f = store.shelf[shelfPress]; dragOut(f); } shelfPress = -1; dirty = true; return 0; } if (dragging) { caret = caretAt(l); dirty = true; } auto p = at(l); int i = p ? p->id : 0, a = p ? p->arg : 0; if (i != hovId || a != hovArg) { hovId = i; hovArg = a; dirty = true; } return 0; }
    case WM_SETCURSOR: SetCursor(LoadCursorW(0, hovId == ASKBOX ? IDC_IBEAM : hovId ? IDC_HAND : IDC_ARROW)); return 1;
    case WM_LBUTTONDOWN: { auto p = at(l); if (p && p->id == ASKBOX) { focusIn(); caret = sel = caretAt(l); dragging = true; SetCapture(h); dirty = true; } else if (p && p->id == BARMOVE) { barDrag = p->arg; barDragX = GET_X_LPARAM(l) / g.scale; SetCapture(h); dirty = true; } else if (p && p->id == SHELF) { shelfPress = p->arg; pressAt = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; SetCapture(h); } else if (p) { Hit k = *p; clickX = (GET_X_LPARAM(l) / g.scale - k.r.left) / (k.r.right - k.r.left); click(k.id, k.arg); } else if (!open_) setOpen(true); return 0; }
    case WM_CAPTURECHANGED: if (barDrag >= 0) { barDrag = -1; saveStore(); dirty = true; } return 0;
    case WM_LBUTTONUP: if (barDrag >= 0) ReleaseCapture(); if (shelfPress >= 0) { int i = shelfPress; shelfPress = -1; ReleaseCapture(); if (i < (int)store.shelf.size()) ShellExecuteW(0, L"open", store.shelf[i].c_str(), 0, 0, SW_SHOWNORMAL); } if (dragging) { dragging = false; ReleaseCapture(); } return 0;
    case WM_MOUSEWHEEL: { float d = GET_WHEEL_DELTA_WPARAM(w) / 120.f * 48; if (field() == F_ASK) { scroll = std::max(0.f, std::min(maxScroll, scroll - d)); stick = scroll >= maxScroll - 4; } else listScroll = std::max(0.f, std::min(maxList, listScroll - d)); dirty = true; return 0; }
    case WM_KEYDOWN: key(w); return 0; case WM_CHAR: if (typing() && w >= 32 && w != 127) { syncField(); insert(wstring(1, (wchar_t)w)); caretT = nowMs(); dirty = true; } return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS: dirty = true; hoverAt = nowMs(); return 0; case WM_HOTKEY: openAsk(); return 0; case WM_SHOWME: ShowWindow(h, SW_SHOWNOACTIVATE); setOpen(true); hoverAt = nowMs() + 1500; return 0;
    case WM_DATA: onData(); return 0;
    case WM_LIMITS: { auto n = (Limits*)l; auto& o = lim[w]; if (n->v.empty()) { o.err = n->err; o.tried = n->tried; } else o = *n; delete n; fetching[w] = false; dirty = true; return 0; }
    case WM_CLIPBOARDUPDATE: onClip(); return 0;
    case WM_WX: { auto n = (Weather*)l; wxBusy = false; if (n->state == ST_OK) { wx = *n; store.city = wx.city; store.lat = wx.lat; store.lon = wx.lon; saveStore(); cityEdit = false; } else { wx.state = n->state; wx.at = nowMs() - 840000; } delete n; dirty = true; return 0; }
    case WM_GH: { auto n = (GitHub*)l; ghBusy = false; if (n->state == ST_OK || gh.state != ST_OK) gh = *n; delete n; dirty = true; return 0; }
    case WM_OCR: { auto n = (ScreenText*)l; scrBusy = false; scrWait = std::max<i64>(3500, (nowMs() - scrAt) * 6); if (optVisible) SetWindowDisplayAffinity(hw, WDA_NONE); scr = std::move(*n); delete n; scrAt = nowMs(); searchFound(); dirty = true; return 0; }
    case WM_MEDIA: { auto e = (MediaMsg*)l; onMedia(*e); delete e; return 0; }
    case WM_LYRICS: { auto n = (Lyrics*)l; if ((int)w == lyGen) { ly = *n; cur = -1; if (n->state != LY_ERR) { if (lyCache.size() > 40) lyCache.clear(); lyCache[tr.key()] = *n; } measureMusic(); tickMusic(nowMs()); dirty = true; } delete n; return 0; }
    case WM_CHAT: { auto e = (ChatEvent*)l; bool was = chat.busy; string old = chat.answer; chat.on(*e); delete e; if (was && !msgs.empty()) { auto& b = msgs.back(); if (chat.answer != b.text) { b.text = chat.answer; b.b.clear(); } if (!chat.busy) { b.err = chat.error; refresh(prov, 20000); } dirty = true; } return 0; }
    case WM_DISPLAYCHANGE: case WM_DPICHANGED: dispAt = nowMs(); return 0; // a game may change the resolution: do not restart at once, the loop decides
    case WM_CLOSE: PostQuitMessage(0); return 0;
  } return DefWindowProcW(h, m, w, l);
}
// It is fullscreen if the topmost real window at the island's position covers the whole screen. Checking here and not the foreground window also gives the right answer while working on a second screen.
static bool fullscreenApp() {
  QUERY_USER_NOTIFICATION_STATE q; if (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN) return true; MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTOPRIMARY), &mi); RECT m = mi.rcMonitor; POINT c = { (m.left + m.right) / 2, m.top + (LONG)(26 * g.scale) }; int n = 0;
  for (HWND h = GetTopWindow(0); h && n < 600; h = GetWindow(h, GW_HWNDNEXT), n++) {
    if (h == hw || h == overlay || !IsWindowVisible(h) || IsIconic(h)) continue; RECT r; if (!GetWindowRect(h, &r) || !PtInRect(&r, c)) continue; LONG ex = GetWindowLongW(h, GWL_EXSTYLE); if (ex & (WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW) || (ex & WS_EX_NOACTIVATE && ex & WS_EX_LAYERED)) continue; // overlay layers
    int cl = 0; if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cl, sizeof cl)) && cl) continue; wchar_t k[64] = {}; GetClassNameW(h, k, 64); if (!wcscmp(k, L"XamlExplorerHostIslandWindow")) continue; if (!wcscmp(k, L"WorkerW") || !wcscmp(k, L"Progman")) return false;
    return r.left <= m.left && r.top <= m.top && r.right >= m.right && r.bottom >= m.bottom && (GetWindowLongW(h, GWL_STYLE) & WS_CAPTION) != WS_CAPTION;
  } return false;
}
struct HotKey { UINT m, k; const wchar_t* n; }; static void bindHotkey(bool on) { static const HotKey hk[] = { { MOD_CONTROL | MOD_ALT, VK_SPACE, L"Ctrl+Alt+Space" }, { MOD_CONTROL | MOD_SHIFT, VK_SPACE, L"Ctrl+Shift+Space" }, { MOD_CONTROL | MOD_ALT, 'I', L"Ctrl+Alt+I" } }; UnregisterHotKey(hw, 1); if (on) for (auto& k : hk) if (RegisterHotKey(hw, 1, k.m | MOD_NOREPEAT, k.k)) { hotkey = k.n; break; } }
static void sample() {
  static ULONGLONG li, lt; FILETIME i, k, u; GetSystemTimes(&i, &k, &u); auto q = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; }; ULONGLONG ti = q(i), tt = q(k) + q(u); MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms); memTotal = ms.ullTotalPhys / 1073741824.; memUsed = memTotal - ms.ullAvailPhys / 1073741824.;
  if (lt && tt > lt) { if (nSys == 60) { memmove(cpu, cpu + 1, 59 * 4); memmove(mem, mem + 1, 59 * 4); nSys--; } cpu[nSys] = 100.f * (1 - (float)(ti - li) / (tt - lt)); mem[nSys++] = (float)(100 * memUsed / memTotal); if (open_ && tab == T_SYS) dirty = true; } li = ti; lt = tt;
}
static wstring sig(const Snapshot& s) { string r; for (auto& t : s.tok) r += std::to_string(t.week) + "," + std::to_string(t.last5h) + "," + std::to_string(t.dayT[6]) + ";"; for (auto& x : s.sessions) r += x.id + x.name + x.detail + x.ctx + std::to_string(x.state) + std::to_string(x.since); return W(r); }

#include "demo.inl"
static bool bench = false;
static void shots(const wstring& bg, const wstring& out) { // render test: every view on a fixed background
  shotMode = true; g.loadBg(bg.c_str()); { std::lock_guard<std::mutex> l(mx); S = shared_; } i64 now = nowMs(); if (S.sessions.size() < 3) { S.sessions.push_back({ "a", CLAUDE, "api-server", WAITING, "Waiting for your approval", "88k", now - 317000 }); S.sessions.push_back({ "b", CODEX, "rust-cli", RUNNING, "cargo test", "23%", now - 49000 }); S.sessions.push_back({ "c", CLAUDE, "landing-page", DONE, "Done", "134k", now - 600000 }); }
  if (lim[ANTIGRAVITY].v.empty()) lim[ANTIGRAVITY].v = { { "Gemini", "5 hours", 29, now + 2400000 }, { "Gemini", "Week", 33, now + 400000000 }, { "Claude + GPT", "5 hours", 0, 0 }, { "Claude + GPT", "Week", 4, now + 500000000 } }; for (nSys = 0; nSys < 60; nSys++) cpu[nSys] = 35 + 25 * sinf(nSys / 5.f), mem[nSys] = 62 + 3 * sinf(nSys / 9.f);
  FILE* bf = 0; if (bench) _wfopen_s(&bf, (out + L"\\times.txt").c_str(), L"w");
  auto shot = [&](const wchar_t* n) { if (bench) { for (int i = 0; i < 4; i++) { draw(false); iw.snap(); ih.snap(); op.snap(); } LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); vector<double> v; for (int i = 0; i < 60; i++) { QueryPerformanceCounter(&a); draw(false); QueryPerformanceCounter(&b); v.push_back(1000. * (b.QuadPart - a.QuadPart) / f.QuadPart); } std::sort(v.begin(), v.end()); if (bf) { fprintf(bf, "%-20ls median %6.2f ms  slow %6.2f ms\n", n, v[30], v[56]); fflush(bf); } return; } for (int i = 0; i < 4; i++) { draw(false); iw.snap(); ih.snap(); op.snap(); } g.save((out + L"\\" + n + L".png").c_str()); }; iw.t = 290; ih.t = 36; op.t = 0; iw.snap(); ih.snap(); op.snap(); shot(L"0-closed"); note = L"api-server: needs approval"; noteProv = 0; noteState = WAITING; noteEnd = 1; shot(L"1-notification"); noteEnd = 0; open_ = true;
  for (int i = 0; i < 3; i++) { prov = i; shot((L"2-" + wstring(NAME[i])).c_str()); } prov = 0; asking = true; shot(L"3-empty"); msgs = { { true, "What does EADDRINUSE mean?" }, { false, "The port is used by **another process**.\n- Run `netstat -ano` to find it\n- Then stop that process:\n```powershell\ntaskkill /PID <PID> /F\n```\nOr pick another port." } }; in = L"and on Linux?"; caret = sel = 13; shot(L"3-chat"); { in.clear(); caret = sel = 0; for (wchar_t ch : wstring(L"\u00E9a Two words")) proc(hw, WM_CHAR, ch, 0); key(VK_BACK); key(VK_LEFT); key(VK_LEFT); proc(hw, WM_CHAR, L'X', 0); key(VK_HOME); key(VK_DELETE); string r = U(in) + (in == L"a Two woXrd" && caret == 0 ? "  PASS" : "  FAIL"); HANDLE f = CreateFileW((out + L"\\keyboard.txt").c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD n; WriteFile(f, r.data(), (DWORD)r.size(), &n, 0); CloseHandle(f); } for (int t = 1; t < 6; t++) { tab = t; shot((L"4-" + std::to_wstring(t)).c_str()); }
  // music views: made-up song and lines
  { vector<unsigned char> a; if (HANDLE f = CreateFileW((out + L"\\cover.png").c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); f != INVALID_HANDLE_VALUE) { a.resize(GetFileSize(f, 0)); DWORD n; ReadFile(f, a.data(), (DWORD)a.size(), &n, 0); CloseHandle(f); } g.setArt(a); }
  hasTr = true; tr.title = L"Sample Song"; tr.artist = L"Test Band"; tr.dur = 200000; tr.pos = 21000; tr.at = nowMs(); tr.playing = tr.seek = true; tr.rate = 0; ly.state = LY_OK; ly.synced = true; const wchar_t* L[] = { L"The first test line is here", L"The second line was written to be a little longer", L"", L"The fourth line is playing now", L"The fifth line waits its turn", L"The sixth line is very long, a test sentence stretched on purpose so that it wraps onto two lines", L"The seventh line", L"The last line" }; for (int i = 0; i < 8; i++) ly.v.push_back({ 1000 + i * 6000LL, L[i] });
  measureMusic(); tickMusic(nowMs()); lineA.snap(); tab = T_MUSIC; shot(L"5-music"); open_ = false; shot(L"5-music-closed"); lineA.x = 45; pillOld = L"The previous line"; shot(L"5-music-change"); lineA.snap(); open_ = true; ly.synced = false; ll.clear(); shot(L"5-unsynced"); ly = Lyrics(); ly.state = LY_ERR; shot(L"5-error"); hasTr = false; shot(L"5-empty");
  hasTr = true; pomo.end = nowMs() + 900000; store.hydro = true; hydroNext = nowMs() + 1500000; store.water = 5; store.goal = 8; store.counter = 128; store.shelf = { L"C:\\Windows\\notepad.exe", L"C:\\Windows\\win.ini", L"C:\\Windows" }; clips = { { L"npm run build -- --watch", nowMs() }, { L"const island = document.querySelector('.island');\n  island.focus();", nowMs() - 400000 }, { L"https://example.com/a/long/link", nowMs() - 4000000 } };
  tab = T_WEATHER; shot(L"6-weather-empty"); wx.city = L"Izmir"; wx.state = ST_OK; wx.at = nowMs(); wx.t = 14.2; wx.feels = 12; wx.hum = 63; wx.wind = 18; wx.code = 2; int wc[] = { 0, 2, 3, 45, 61, 75, 95, 1 }; for (int i = 0; i < 8; i++) wx.hours.push_back({ 14 + i, wc[i], 14.0 - i, i < 4 }); for (int i = 0; i < 6; i++) wx.days.push_back({ (1 + i) % 7, wc[i], i * 18, 5.0 + i, 13.0 + i % 3 });
  gh.state = ST_OK; gh.login = "demo-user"; gh.total = 412; for (int i = 0; i < 367; i++) gh.days.push_back((i * 7919 % 11) > 6 ? i * 31 % 9 : 0); gh.counts[0] = 2; gh.counts[1] = 1; gh.v = { { 1, "Fix session refresh bug", "acme/api", "", 42 }, { 0, "New settings screen", "acme/web", "", 17 }, { 0, "Speed up the test suite", "acme/web", "", 16 } };
  scr.state = ST_OK; scr.lines = { { { L"const", {} }, { L"value", {} } }, { { L"value2", {} }, { L"=", {} }, { L"line", {} } } };
  { store.shelf.clear(); tab = T_AI; POINTL z = {}; DWORD e = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, e2 = DROPEFFECT_MOVE; auto o = fileObj(L"C:\\Windows\\win.ini"); bool ok = o; if (o) { dropT.DragEnter(o.Get(), 0, z, &e); ok = tab == T_SHELF && e == DROPEFFECT_LINK; dropT.Drop(o.Get(), 0, z, &e); dropT.DragEnter(o.Get(), 0, z, &e2); dropT.DragLeave(); ok = ok && !e2 && store.shelf.size() == 1 && !_wcsicmp(store.shelf[0].c_str(), L"C:\\Windows\\win.ini"); } HANDLE f = CreateFileW((out + L"\\shelf.txt").c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD n; WriteFile(f, ok ? "shelf PASS" : "shelf FAIL", 10, &n, 0); CloseHandle(f); addShelf(L"C:\\Windows"); addShelf(L"C:\\Windows\\notepad.exe"); }
  store.bar = BAR0; tab = T_GRID; shot(L"6-grid"); barEdit = true; shot(L"6-edit"); barEdit = false; tab = T_FIND; syncField(); shot(L"6-find-empty"); open_ = true; syncField(); in = L"value"; caret = sel = 5; searchFound(); shot(L"6-find"); static const wchar_t* TN[] = { L"6-live", L"6-shelf", L"6-clipboard", L"6-github", L"6-reminder", L"6-weather", L"6-calendar", L"6-counter", L"6-water" }; for (int t = T_LIVE; t < NTAB; t++) { tab = t; shot(TN[t - T_LIVE]); }
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
  int argc; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc); bench = argc == 4 && !wcscmp(argv[1], L"--bench"); bool shot = bench || (argc == 4 && !wcscmp(argv[1], L"--shot")); if (argc == 5 && !wcscmp(argv[1], L"--demo")) demo = shot = shotMode = true;
  HANDLE mu = 0; if (!shot) { mu = CreateMutexW(0, TRUE, L"Local\\DevIslandNative"); if (GetLastError() == ERROR_ALREADY_EXISTS && WaitForSingleObject(mu, 1500) == WAIT_TIMEOUT) { if (HWND o = FindWindowW(L"DevIslandNative", 0)) PostMessageW(o, WM_SHOWME, 0, 0); return 0; } }
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); OleInitialize(0); PWSTR p; SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, 0, &p); dir = wstring(p) + L"\\dev-island-native"; CoTaskMemFree(p); askDir = dir + L"\\ask"; ini = dir + L"\\settings.ini"; CreateDirectoryW(dir.c_str(), 0); CreateDirectoryW(askDir.c_str(), 0); SHGetKnownFolderPath(FOLDERID_Profile, 0, 0, &p); wstring home = p; CoTaskMemFree(p);
  optNotify = GetPrivateProfileIntW(L"island", L"notifications", 1, ini.c_str()); optDark = GetPrivateProfileIntW(L"island", L"dark", 0, ini.c_str()); optClip = GetPrivateProfileIntW(L"island", L"clipboard", 1, ini.c_str()); optVisible = GetPrivateProfileIntW(L"island", L"visible", 0, ini.c_str()); optMusic = GetPrivateProfileIntW(L"island", L"music", 1, ini.c_str()); autoOn = autostart(); { wchar_t q[8]; GetPrivateProfileStringW(L"island", L"lang", L"en", q, 8, ini.c_str()); english = wcscmp(q, L"tr") != 0; }
  WNDCLASSW wc = {}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = shot ? L"DevIslandShot" : L"DevIslandNative"; wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); HMONITOR mon = MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY); MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(mon, &mi);
  // TOOLWINDOW: hidden from the taskbar and Alt+Tab
  hw = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, wc.lpszClassName, L"Dev Island", WS_POPUP, mi.rcMonitor.left, mi.rcMonitor.top, 10, 10, 0, 0, hi, 0); SetLayeredWindowAttributes(hw, 0, 255, LWA_ALPHA);
  float sc = demo ? 2.f : GetDpiForWindow(hw) / 96.f; int w = (int)(WW * sc), h = (int)(WH * sc); org = { (mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top }; SetWindowPos(hw, HWND_TOPMOST, org.x, org.y, w, h, SWP_NOACTIVATE); if (!g.init(hw, w, h, sc, mi.rcMonitor)) { MessageBoxW(0, T(L"Couldn't start the graphics device."), L"Dev Island", MB_ICONERROR); return 1; }
  chat.cwd = askDir; { HWND t = hw; chat.post = [t](ChatEvent* e) { if (!PostMessageW(t, WM_CHAT, 0, (LPARAM)e)) delete e; }; }
  if (demo) { fakeNow = nowMs(); return demoMain(argv[2], argv[3], argv[4]); }
  HANDLE stop = CreateEventW(0, TRUE, 0, 0), once = CreateEventW(0, TRUE, 0, 0); std::thread scan([=] { SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); Scanner s(home, dir + L"\\logs.cache"); wstring last; do { Snapshot n = s.tick(); wstring k = sig(n); if (k != last) { last = k; { std::lock_guard<std::mutex> l(mx); shared_ = std::move(n); } PostMessageW(hw, WM_DATA, 0, 0); } SetEvent(once); } while (WaitForSingleObject(stop, 2500) == WAIT_TIMEOUT); });
  if (shot) { for (int i = 0; i < 2; i++) lim[i] = fetchLimits(i, askDir); WaitForSingleObject(once, 40000); shots(argv[2], argv[3]); SetEvent(stop); scan.join(); return 0; }
  applyVisible(); bindHotkey(true); storeFile = dir + L"\\state.json"; loadStore(); { PWSTR q; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, 0, &q))) { downDir = q; CoTaskMemFree(q); } } AddClipboardFormatListener(hw); RegisterDragDrop(hw, &dropT);
  { HWND t = hw; media.post = [t](MediaMsg* e) { if (!PostMessageW(t, WM_MEDIA, 0, (LPARAM)e)) delete e; }; if (optMusic) media.start(); }
  fade.t = 1; fade.snap(); iw.t = 290; ih.t = 36; iw.snap(); ih.snap(); if (!optVisible) g.capture(org, R(0, 0, WW * sc, WH * sc), true); draw(false); ShowWindow(hw, SW_SHOWNOACTIVATE); refresh(-1, 0);
  LARGE_INTEGER fq, t0, t1; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0); i64 lastSys = 0, lastFs = 0, lastLim = nowMs(), lastSec = 0, lastCap = 0, lastStat = nowMs(), lastPulse = 0, fsSeen = 0; bool moving = false; int code = -1, frames = 0; bool stat = argc > 1 && !wcscmp(argv[1], L"--stats"); MSG m;
  while (code < 0) {
    while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) { code = (int)m.wParam; break; } TranslateMessage(&m); DispatchMessageW(&m); } if (code >= 0) break; i64 now = nowMs();
    if (now - lastSys >= 2000) { sample(); lastSys = now; } if (!moving && now - lastFs >= 250) { lastFs = now; bool f = fullscreenApp(); if (f) fsSeen = now; f = f || (hiddenFs && now - fsSeen < 1500); // a brief window flash must not bring the island back over a game
      if (f != hiddenFs) { hiddenFs = f; if (f) { pinned = false; setOpen(false); g.dropCapture(); } bindHotkey(!f); updateOverlay(); ShowWindow(hw, f ? SW_HIDE : SW_SHOWNOACTIVATE); if (stat) { FILE* q; if (!_wfopen_s(&q, (dir + L"\\stats.txt").c_str(), L"a")) { fprintf(q, "hidden=%d\n", f); fclose(q); } } dirty = true; } } if (dispAt && !hiddenFs && now - dispAt > 2500) { dispAt = 0; MONITORINFO q = { sizeof q }; GetMonitorInfoW(MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &q); if (!EqualRect(&q.rcMonitor, &mi.rcMonitor) || fabsf(GetDpiForWindow(hw) / 96.f - sc) > .001f) { PostQuitMessage(3); continue; } g.dropCapture(); dirty = true; } if (!hiddenFs && now - lastLim >= 300000) { lastLim = now; refresh(-1, 0); }
    if (noteEnd && now > noteEnd) { noteEnd = 0; dirty = true; } if (pomo.end && !pomoLeft()) { if (pomo.work) pomo.done++; pomo.work = !pomo.work; pomo.left = pomo.work ? 1500 : 300; pomo.end = 0; say(pomo.work ? T(L"Break's over, time to focus") : T(L"25 minutes done, take a break"), -1, -1); } if (chat.busy && chat.answer.empty() && now - chatAt > 90000) { chat.fail("Timed out without a reply"); msgs.back().err = chat.error; dirty = true; }
    if (store.hydro && !hiddenFs && now >= hydroNext) { hydroNext = now + store.every * 60000LL; if (!open_) { note = T(L"Time to drink water"); noteProv = -1; noteState = -2; noteEnd = now + 8000; dirty = true; } } if (!hiddenFs && open_ && tab == T_FIND && !in.empty() && !scrBusy && now - scrAt > scrWait) scan_(); if (openedAt && !moving && now - openedAt > 350) { openedAt = 0; if (open_) { enterTab(); refresh(-1, 240000); } } /* heavy work after the opening animation */ updateOverlay();
    if (hiddenFs) { MsgWaitForMultipleObjectsEx(0, 0, 250, QS_ALLINPUT, MWMO_INPUTAVAILABLE); continue; }
    POINT c; GetCursorPos(&c); float x = (c.x - org.x) / sc, y = (c.y - org.y) / sc, mg = open_ ? 6.f : 0.f; bool in_ = fabsf(x - CX) <= iw.x / 2 + mg && y >= 0 && y <= TOP + ih.x + mg;
    if (in_ != inside) { inside = in_; hoverAt = now; } bool down = false, clicked = false; for (int k : { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON }) { SHORT s = GetAsyncKeyState(k); down |= s < 0; clicked |= s & 1; }
    if (hover_.step(now, in_, open_, down, clicked, c.x, c.y)) { setOpen(true); hover_.step(now, in_, true, down, false, c.x, c.y); } fade.t = hover_.faded(open_) ? .15f : 1;
    { static bool grab = false; if (hover_.grab != grab) { grab = hover_.grab; LONG_PTR ex = GetWindowLongPtrW(hw, GWL_EXSTYLE); SetWindowLongPtrW(hw, GWL_EXSTYLE, grab ? ex & ~WS_EX_TRANSPARENT : ex | WS_EX_TRANSPARENT); if (!grab && hovId) { hovId = 0; dirty = true; } } }
    if (!inside && open_ && now - hoverAt > 420 && !pinned && !chat.busy && !dragging && barDrag < 0 && shelfPress < 0 && !(typing() && GetFocus() == hw)) setOpen(false);
    if (!optVisible && now - lastCap >= (moving ? 12 : open_ ? 30 : 48)) { lastCap = now; if (g.capture(org, R((CX - iw.x / 2 - 30) * sc, 0, (iw.x + 60) * sc, (TOP + ih.x + 40) * sc), false, moving)) dirty = true; }
    if (open_ && now / 1000 != lastSec) { lastSec = now / 1000; dirty = true; } if (open_ && now - lastPulse > 33) { bool r = false; if (tab == T_AI && !asking) for (auto& s : S.sessions) r |= s.state == RUNNING; if (r || (typing() && GetFocus() == hw && now / 530 != lastPulse / 530)) dirty = true; lastPulse = now; }
    { static bool on = false; static i64 lastBar = 0; bool m = musicOn(); if (m != on) { on = m; dirty = true; } if (hasTr && tr.playing) { tickMusic(now); if (!open_ && now - lastBar >= 33) { lastBar = now; dirty = true; } } }
    QueryPerformanceCounter(&t1); float dt = std::min(.05f, (float)(t1.QuadPart - t0.QuadPart) / fq.QuadPart); t0 = t1; if (!moving) dt = std::min(dt, .008f);
    moving = false; moving |= iw.step(dt, 260, 25); moving |= ih.step(dt, 260, 25); moving |= op.step(dt, 240, 31); moving |= navX.step(dt, 380, 29); moving |= navW.step(dt, 380, 29); moving |= lineA.step(dt, 190, 27); moving |= lyY.step(dt, 120, 21); if (fade.step(dt, 380, 39)) moving = true; g.opacity(std::max(0.f, std::min(1.f, fade.x)));
    if (dirty || moving) { dirty = false; draw(true); frames++; if (fabsf(iw.t - iw.x) > .05f || fabsf(ih.t - ih.x) > .05f || fabsf(op.t - op.x) > .001f || fabsf(navX.t - navX.x) > .05f || fabsf(navW.t - navW.x) > .05f || fabsf(lineA.t - lineA.x) > .05f || fabsf(lyY.t - lyY.x) > .05f || fabsf(fade.t - fade.x) > .01f) { moving = true; continue; } }
    if (stat && now - lastStat > 5000) { FILE* f; if (!_wfopen_s(&f, (dir + L"\\stats.txt").c_str(), L"a")) { fprintf(f, "frames/5s=%d captures=%d open=%d inside=%d\n", frames, g.captured, open_, inside); fclose(f); } g.save((dir + L"\\stats.png").c_str()); frames = g.captured = 0; lastStat = now; }
    MsgWaitForMultipleObjectsEx(0, 0, open_ || (hasTr && tr.playing && optMusic) ? 30 : 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  }
  RevokeDragDrop(hw); RemoveClipboardFormatListener(hw); if (overlay) DestroyWindow(overlay); media.stop(); chat.stop(); SetEvent(stop); scan.join(); DestroyWindow(hw); if (mu) { ReleaseMutex(mu); CloseHandle(mu); }
  if (code >= 2) { static int n = 0; wchar_t e[MAX_PATH]; GetModuleFileNameW(0, e, MAX_PATH); Sleep(1000); ShellExecuteW(0, 0, e, 0, 0, SW_SHOWNOACTIVATE); }
  return 0;
}
