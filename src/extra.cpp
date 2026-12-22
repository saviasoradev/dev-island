#include "extra.h"
#include "lang.h"
#include "agents.h"
#include <time.h>
#include <math.h>
#include <algorithm>
#include <thread>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
using std::string; using std::wstring; using std::vector;
// ---- calendar ----
int today() { time_t t = time(0); tm d; localtime_s(&d, &t); return (d.tm_year + 1900) * 10000 + (d.tm_mon + 1) * 100 + d.tm_mday; }
int daysIn(int y, int m) { static const int D[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return m == 2 && (y % 4 == 0 && (y % 100 || y % 400 == 0)) ? 29 : D[m - 1]; }
int weekday(int y, int m, int d) { static const int T[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 }; if (m < 3) y--; return ((y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7 + 6) % 7; }
// ---- weather ----
int weatherKind(int c) { return c == 0 ? 0 : c <= 2 ? 1 : c == 3 ? 2 : c <= 48 ? 3 : (c >= 71 && c <= 77) || c == 85 || c == 86 ? 5 : c >= 95 ? 6 : 4; }
const wchar_t* weatherName(int c) { return c == 0 ? T(L"Clear sky") : c == 1 ? T(L"Mostly clear") : c == 2 ? T(L"Partly cloudy") : c == 3 ? T(L"Cloudy") : c <= 48 ? T(L"Foggy") : c <= 57 ? T(L"Drizzle") : c == 66 || c == 67 ? T(L"Freezing rain") : c <= 65 ? T(L"Rain") : c <= 77 ? T(L"Snow") : c <= 82 ? T(L"Showers") : c <= 86 ? T(L"Snow showers") : T(L"Thunderstorm"); }
bool parseWeather(const J& j, Weather& w) {
  const J &c = j["current"], &h = j["hourly"], &d = j["daily"]; if (!c || h["time"].a.empty() || d["time"].a.empty()) return false; i64 off = j["utc_offset_seconds"].i(), now = c["time"].i();
  auto num = [](const J& a, size_t i) { return i < a.a.size() ? a.a[i].n : 0; }; w.t = c["temperature_2m"].n; w.feels = c["apparent_temperature"].n; w.wind = c["wind_speed_10m"].n; w.hum = (int)c["relative_humidity_2m"].n; w.code = (int)c["weather_code"].n; w.day = c["is_day"].n != 0; w.days.clear(); w.hours.clear();
  for (size_t i = 0; i < h["time"].a.size() && w.hours.size() < 8; i++) { i64 t = h["time"].a[i].i(); if (t <= now) continue; w.hours.push_back({ (int)((t + off) / 3600 % 24), (int)num(h["weather_code"], i), num(h["temperature_2m"], i), num(h["is_day"], i) != 0 }); }
  for (size_t i = 0; i < d["time"].a.size(); i++) w.days.push_back({ (int)(((d["time"].a[i].i() + off) / 86400 + 3) % 7), (int)num(d["weather_code"], i), (int)num(d["precipitation_probability_max"], i), num(d["temperature_2m_min"], i), num(d["temperature_2m_max"], i) });
  w.state = ST_OK; w.at = nowMs(); return true;
}
Weather fetchWeather(Weather w, const wstring& q) {
  J j; if (!q.empty()) { if (!httpsGet(L"geocoding-api.open-meteo.com", wstring(english ? L"/v1/search?count=1&language=en&format=json&name=" : L"/v1/search?count=1&language=tr&format=json&name=") + urlEnc(q), j)) { w.state = ST_ERR; return w; } if (j["results"].a.empty()) { w.state = ST_MISSING; return w; } auto& r = j["results"].a[0]; w.city = W(r["name"].s); w.lat = r["latitude"].n; w.lon = r["longitude"].n; }
  wchar_t p[600]; swprintf_s(p, L"/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day&hourly=temperature_2m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=6&timeformat=unixtime", w.lat, w.lon);
  if (!httpsGet(L"api.open-meteo.com", p, j) || !parseWeather(j, w)) w.state = ST_ERR; return w;
}
// ---- GitHub: official gh CLI, the token is never read ----
bool parseGitHub(const J& r, GitHub& g) {
  const J& d = r["data"]; const J& v = d["viewer"]; if (!v) return false; g.login = v["login"].s; const J& c = v["contributionsCollection"]["contributionCalendar"]; g.total = (int)c["totalContributions"].i();
  for (auto& w : c["weeks"].a) for (auto& x : w["contributionDays"].a) g.days.push_back((int)x["contributionCount"].i());
  const J* s[] = { &v["pullRequests"], &d["rev"], &d["iss"] }; for (int k : { 1, 0, 2 }) { g.counts[k] = (int)(*s[k])[k ? "issueCount" : "totalCount"].i(); for (auto& n : (*s[k])["nodes"].a) if (n["title"]) g.v.push_back({ k, n["title"].s, n["repository"]["nameWithOwner"].s, n["url"].s, (int)n["number"].i() }); }
  g.state = ST_OK; g.at = nowMs(); return true;
}
GitHub fetchGitHub(const wstring& cwd) {
  GitHub g; static const wchar_t* Q = L"query=query{viewer{login contributionsCollection{contributionCalendar{totalContributions weeks{contributionDays{contributionCount}}}} pullRequests(states:OPEN,first:4,orderBy:{field:UPDATED_AT,direction:DESC}){totalCount nodes{title number url repository{nameWithOwner}}}} rev:search(query:\"is:open is:pr review-requested:@me\",type:ISSUE,first:4){issueCount nodes{... on PullRequest{title number url repository{nameWithOwner}}}} iss:search(query:\"is:open is:issue assignee:@me\",type:ISSUE,first:4){issueCount nodes{... on Issue{title number url repository{nameWithOwner}}}}}";
  g.at = nowMs(); auto p = spawn(L"gh", { L"api", L"graphql", L"-f", Q }, cwd, false, true); if (!p) { g.state = ST_MISSING; g.err = "GitHub CLI (gh) isn't installed."; return g; } p->closeIn(); HANDLE h = p->h; std::thread wd([h] { if (WaitForSingleObject(h, 20000) == WAIT_TIMEOUT) TerminateProcess(h, 1); }); J j; bool ok = JParser::parse(p->all(), j) && parseGitHub(j, g); wd.join(); if (!ok) { g.state = ST_ERR; g.err = "Couldn't reach GitHub. You may need to run \"gh auth login\" in a terminal."; } return g;
}
// ---- text on screen: Windows' own offline reader ----
wstring fold(const wstring& s) { wstring r; for (wchar_t c : s) { static const wchar_t A[] = L"ıİşŞğĞüÜöÖçÇâÂîÎûÛ", B[] = L"iissgguuooccaaiiuu"; auto p = wcschr(A, c); r += p && c ? B[p - A] : towlower(c); } return r; }
wstring lineText(const vector<Word>& l) { wstring r; for (auto& w : l) r += (r.empty() ? L"" : L" ") + w.t; return r; }
// Looks for an exact match first. If there is none, ignores punctuation and spaces, then the letters the reader mixes up (l/1/i, 0/o).
vector<Match> findText(const ScreenText& s, const wstring& q0) {
  vector<Match> r; auto conf = [](wchar_t c) -> wchar_t { return c == '1' || c == 'l' || c == '|' || c == '!' ? L'i' : c == '0' ? L'o' : c == '5' ? L's' : c; }; wstring f = fold(q0); while (!f.empty() && iswspace(f.back())) f.pop_back(); f.erase(0, std::min(f.size(), f.find_first_not_of(L' ')));
  for (int lv = 0; lv < 3 && r.empty(); lv++) {
    wstring q; for (wchar_t c : f) { if (lv == 2) c = conf(c); if (!lv || iswalnum(c)) q += c; } if (q.empty() || (lv == 2 && q.size() < 3)) break;
    for (size_t i = 0; i < s.lines.size(); i++) {
      struct C { int w, k, n; }; wstring t; vector<C> at; auto& L = s.lines[i]; for (size_t w = 0; w < L.size(); w++) { if (!lv && w) { t += ' '; at.push_back({ -1, 0, 1 }); } wstring x = fold(L[w].t); for (size_t k = 0; k < x.size(); k++) { wchar_t c = lv == 2 ? conf(x[k]) : x[k]; if (lv && !iswalnum(c)) continue; t += c; at.push_back({ (int)w, (int)k, (int)x.size() }); } }
      for (size_t p = 0; (p = t.find(q, p)) != t.npos; p += q.size()) { RECT b = {}; bool any = false; for (size_t j = p; j < p + q.size(); j++) { if (at[j].w < 0) continue; RECT w = L[at[j].w].r; double wd = w.right - w.left; LONG l = w.left + (LONG)(wd * at[j].k / at[j].n), e = w.left + (LONG)(wd * (at[j].k + 1) / at[j].n); if (!any) b = { l, w.top, e, w.bottom }; else { b.left = std::min(b.left, l); b.right = std::max(b.right, e); b.top = std::min(b.top, w.top); b.bottom = std::max(b.bottom, w.bottom); } any = true; } r.push_back({ b, (int)i }); }
    }
  } return r;
}
// Dots and commas get lost in small text. Enlarging the image lets the reader tell them apart.
ScreenText readBitmap(HDC src, int w, int h, int k) {
  using namespace winrt::Windows::Media::Ocr; using namespace winrt::Windows::Graphics::Imaging; ScreenText o; o.state = ST_ERR;
  try {
    auto en = OcrEngine::TryCreateFromUserProfileLanguages(); if (!en) { o.state = ST_MISSING; return o; } while (k > 1 && std::max(w, h) * k > (int)OcrEngine::MaxImageDimension()) k--; int W_ = w * k, H_ = h * k; size_t n = (size_t)W_ * H_ * 4;
    HDC d = CreateCompatibleDC(src); BITMAPINFO bi = {}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), W_, -H_, 1, 32, BI_RGB }; void* px = 0; HBITMAP b = CreateDIBSection(d, &bi, 0, &px, 0, 0); if (!b) { DeleteDC(d); return o; } auto ob = SelectObject(d, b); SetStretchBltMode(d, HALFTONE); SetBrushOrgEx(d, 0, 0, 0); StretchBlt(d, 0, 0, W_, H_, src, 0, 0, w, h, SRCCOPY); GdiFlush();
    SoftwareBitmap bm{ nullptr }; { winrt::Windows::Storage::Streams::Buffer buf((uint32_t)n); memcpy(buf.data(), px, n); for (size_t i = 3; i < n; i += 4) buf.data()[i] = 255; buf.Length((uint32_t)n); SelectObject(d, ob); DeleteObject(b); DeleteDC(d); bm = SoftwareBitmap::CreateCopyFromBuffer(buf, BitmapPixelFormat::Bgra8, W_, H_, BitmapAlphaMode::Premultiplied); }
    auto res = en.RecognizeAsync(bm).get(); for (auto l : res.Lines()) { vector<Word> v; for (auto x : l.Words()) { auto r = x.BoundingRect(); v.push_back({ wstring(x.Text()), { (LONG)(r.X / k), (LONG)(r.Y / k), (LONG)((r.X + r.Width) / k + 1), (LONG)((r.Y + r.Height) / k + 1) } }); } o.lines.push_back(std::move(v)); } o.state = ST_OK;
  } catch (...) {} return o;
}
ScreenText readScreen(RECT m) {
  static ScreenText last; static unsigned long long lastHash = 0; ScreenText o; o.state = ST_ERR; int w = m.right - m.left, h = m.bottom - m.top; try { winrt::init_apartment(); } catch (...) {}
  HDC s = GetDC(0), d = CreateCompatibleDC(s); BITMAPINFO bi = {}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB }; unsigned long long* px = 0; HBITMAP b = CreateDIBSection(d, &bi, 0, (void**)&px, 0, 0); if (b) { auto ob = SelectObject(d, b); BOOL ok = BitBlt(d, 0, 0, w, h, s, m.left, m.top, SRCCOPY); GdiFlush();
    if (ok) { unsigned long long k = 1469598103934665603ULL; for (size_t i = 0; i < (size_t)w * h / 2; i++) k = (k ^ px[i]) * 1099511628211ULL; if (k == lastHash && last.state == ST_OK) o = last; else { o = readBitmap(d, w, h, OCR_SCALE); last = o; lastHash = k; } } // do not read again if the screen has not changed
    SelectObject(d, ob); DeleteObject(b); } DeleteDC(d); ReleaseDC(0, s); return o;
}
// ---- saved state ----
string Store::json() const {
  char b[300]; sprintf_s(b, ",\"lat\":%.5f,\"lon\":%.5f,\"water\":%d,\"goal\":%d,\"waterDay\":%d,\"hydro\":%s,\"every\":%d,\"counter\":%lld,\"shelf\":[", lat, lon, water, goal, waterDay, hydro ? "true" : "false", every, counter); string r = "{\"city\":" + jstr(U(city)) + b; for (size_t i = 0; i < shelf.size(); i++) r += (i ? "," : "") + jstr(U(shelf[i])); r += "],\"bar\":["; for (size_t i = 0; i < bar.size(); i++) r += (i ? "," : "") + std::to_string(bar[i]); return r + "]}";
}
void Store::read(const J& j) {
  city = W(j["city"].s); lat = j["lat"].n; lon = j["lon"].n; water = std::max(0, (int)j["water"].n); if (j["goal"].n >= 1) goal = std::min(20, (int)j["goal"].n); waterDay = (int)j["waterDay"].n; hydro = (bool)j["hydro"]; if (j["every"].n >= 5) every = (int)j["every"].n; counter = j["counter"].i(); for (auto& x : j["shelf"].a) shelf.push_back(W(x.s)); if (j["bar"].t == J::Arr) { bar.clear(); for (auto& x : j["bar"].a) { int t = (int)x.n; if (bar.size() < 8 && std::find(bar.begin(), bar.end(), t) == bar.end()) bar.push_back(t); } } if (waterDay != today()) { water = 0; waterDay = today(); }
}
vector<Download> downloads(const wstring& dir) {
  vector<Download> r; for (auto e : { L".crdownload", L".part", L".opdownload" }) { WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((dir + L"\\*" + e).c_str(), &f); if (h == INVALID_HANDLE_VALUE) continue; do { wstring n = f.cFileName; i64 sz = (i64)f.nFileSizeHigh << 32 | f.nFileSizeLow; HANDLE x = CreateFileW((dir + L"\\" + n).c_str(), FILE_READ_ATTRIBUTES, 7, 0, OPEN_EXISTING, 0, 0); if (x != INVALID_HANDLE_VALUE) { LARGE_INTEGER q; if (GetFileSizeEx(x, &q)) sz = q.QuadPart; CloseHandle(x); } n.resize(n.size() - wcslen(e)); if (n.rfind(L"Unconfirmed", 0) == 0 || n.rfind(L"Onaylanmam", 0) == 0) n = T(L"Download"); r.push_back({ n, sz }); } while (r.size() < 5 && FindNextFileW(h, &f)); FindClose(h); } return r;
}
