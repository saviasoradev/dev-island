#include "media.h"
#include "extra.h"
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
using std::string; using std::wstring; using std::vector;

// ---- lyrics ----
vector<LyricLine> parseLrc(const string& s) {
  vector<LyricLine> r; i64 off = 0; size_t p = 0;
  while (p < s.size()) {
    size_t e = s.find('\n', p); if (e == s.npos) e = s.size(); string l = s.substr(p, e - p); p = e + 1; vector<i64> ts; size_t q = 0;
    while (q < l.size() && l[q] == '[') {
      size_t c = l.find(']', q); if (c == l.npos) break; string t = l.substr(q + 1, c - q - 1); int m = 0; double sec = 0;
      if (!t.compare(0, 7, "offset:")) off = atoll(t.c_str() + 7); else if (!t.empty() && isdigit((unsigned char)t[0]) && sscanf_s(t.c_str(), "%d:%lf", &m, &sec) == 2) ts.push_back((i64)(m * 60000 + sec * 1000 + .5)); else if (!ts.empty()) break;
      q = c + 1; while (q < l.size() && l[q] == ' ') q++;
    }
    if (ts.empty()) continue; string x = l.substr(q);
    for (size_t a = 0; (a = x.find('<', a)) != x.npos;) { size_t b = x.find('>', a); if (b == x.npos) break; if (a + 1 < b && isdigit((unsigned char)x[a + 1])) x.erase(a, b - a + 1); else a = b; } // word timings
    while (!x.empty() && isspace((unsigned char)x.back())) x.pop_back(); x.erase(0, x.find_first_not_of(' ') == x.npos ? x.size() : x.find_first_not_of(' ')); for (i64 t : ts) r.push_back({ t, W(x) });
  }
  for (auto& l : r) l.ms = std::max(0LL, l.ms - off); std::stable_sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.ms < b.ms; }); return r;
}
int lineAt(const vector<LyricLine>& v, i64 ms) { return (int)(std::upper_bound(v.begin(), v.end(), ms, [](i64 t, const LyricLine& l) { return t < l.ms; }) - v.begin()) - 1; }
static wstring low(wstring s) { for (auto& c : s) c = towlower(c); return s; }
static bool has(const wstring& s, std::initializer_list<const wchar_t*> k) { for (auto x : k) if (s.find(x) != s.npos) return true; return false; }
static bool browser(const wstring& app) { return has(low(app), { L"chrome", L"msedge", L"vivaldi", L"firefox", L"opera", L"brave", L"308046b0af4a39cb", L"thebrowsercompany", L"zen" }); }
static bool ends(const wstring& s, const wchar_t* e) { size_t n = wcslen(e); return s.size() >= n && !s.compare(s.size() - n, n, e); }
// Do not send the names of ordinary browser videos: only the ones that are clearly music.
bool isMusic(const wstring& app, bool video, const wstring& title, const wstring& artist, const wstring& album) {
  if (title.empty()) return false; if (!browser(app)) return !video;
  return !artist.empty() && (!album.empty() || ends(artist, L" - Topic") || ends(artist, L"VEVO") || has(low(title), { L"official video", L"official music", L"official audio", L"official lyric", L"lyric video", L"(lyrics", L"[lyrics", L"(audio)", L"[audio]", L"resmi video", L"official klip" }));
}
void cleanSong(const wstring& app, wstring& t, wstring& a) {
  auto trim = [](wstring& s) { while (!s.empty() && iswspace(s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && iswspace(s[i])) i++; s.erase(0, i); };
  for (size_t p = 0; (p = t.find_first_of(L"([", p)) != t.npos;) { size_t e = t.find(t[p] == '(' ? L')' : L']', p); if (e == t.npos) break; if (has(low(t.substr(p, e - p)), { L"official", L"lyric", L"audio", L"video", L"remaster", L"feat", L"ft.", L"with ", L"hd", L"4k", L"klip", L"visualizer" })) t.erase(p, e - p + 1); else p = e; }
  if (ends(a, L" - Topic")) a.resize(a.size() - 8); if (ends(a, L"VEVO")) a.resize(a.size() - 4);
  size_t d = t.find(L" - "); if (d != t.npos) { wstring r = t.substr(d + 3); if (has(low(r), { L"remaster", L"version", L"edit", L"live", L"mono", L"stereo", L"from ", L"bonus" })) t.resize(d); else if (browser(app)) { a = t.substr(0, d); t = r; } }
  size_t c = a.find_first_of(L",;"); if (c != a.npos && c) a.resize(c); trim(t); trim(a);
}
Lyrics pickLyrics(const J& r, i64 dur) {
  Lyrics o; o.state = LY_NONE; const J* best = 0; double bs = 1e9; double d = dur / 1000.;
  for (auto& x : r.a) { double diff = dur > 0 ? fabs(x["duration"].n - d) : 0; bool sy = !x["syncedLyrics"].s.empty() && diff <= 5, pl = !x["plainLyrics"].s.empty(), in = (bool)x["instrumental"]; if (!sy && !pl && !in) continue; double sc = diff + (sy ? 0 : pl ? 1000 : 2000); if (sc < bs) { bs = sc; best = &x; } }
  if (!best) return o; if (bs < 1000) { o.v = parseLrc((*best)["syncedLyrics"].s); if (!o.v.empty()) { o.synced = true; o.state = LY_OK; return o; } }
  wstring p = W((*best)["plainLyrics"].s); if (p.empty()) { o.state = (bool)(*best)["instrumental"] ? LY_INSTR : LY_NONE; return o; }
  for (size_t a = 0; a <= p.size();) { size_t b = p.find('\n', a); if (b == p.npos) b = p.size(); wstring l = p.substr(a, b - a); if (!l.empty() && l.back() == '\r') l.pop_back(); o.v.push_back({ 0, l }); a = b + 1; } o.state = LY_OK; return o;
}
wstring urlEnc(const wstring& s) { wstring r; wchar_t b[8]; for (unsigned char c : U(s)) if (c < 128 && isalnum(c)) r += c; else { swprintf_s(b, L"%%%02X", c); r += b; } return r; }
bool httpsGet(const wchar_t* host, const wstring& path, J& out) {
  struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } };
  H s{ WinHttpOpen(L"DevIsland/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0) }; if (!s.h) return false; WinHttpSetTimeouts(s.h, 5000, 5000, 5000, 10000);
  H c{ WinHttpConnect(s.h, host, 443, 0) }; if (!c.h) return false; H r{ WinHttpOpenRequest(c.h, L"GET", path.c_str(), 0, 0, 0, WINHTTP_FLAG_SECURE) };
  if (!r.h || !WinHttpSendRequest(r.h, 0, 0, 0, 0, 0, 0) || !WinHttpReceiveResponse(r.h, 0)) return false; DWORD st = 0, n = sizeof st; WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &n, 0); if (st != 200) return false;
  string b; char buf[16384]; do { if (!WinHttpReadData(r.h, buf, sizeof buf, &n)) return false; b.append(buf, n); } while (n && b.size() < (4 << 20)); return JParser::parse(b, out);
}
Lyrics fetchLyrics(const Track& t) {
  Lyrics best; best.state = LY_NONE; if (t.artist.empty()) return best; wstring ct = t.title, ca = t.artist; cleanSong(t.app, ct, ca); bool ok = false;
  wstring q[] = { L"/api/search?track_name=" + urlEnc(ct) + L"&artist_name=" + urlEnc(ca), L"/api/search?q=" + urlEnc(ca + L" " + ct) };
  for (auto& p : q) { J j; if (!httpsGet(L"lrclib.net", p, j)) continue; ok = true; Lyrics l = pickLyrics(j, t.dur); if (l.synced) return l; if (best.state == LY_NONE) best = l; } if (!ok) best.state = LY_ERR; return best;
}

// ---- now playing ----
using namespace winrt::Windows::Media::Control; typedef GlobalSystemMediaTransportControlsSessionManager Mgr; typedef GlobalSystemMediaTransportControlsSession Ses;
struct Media::Sh { HANDLE ev = CreateEventW(0, FALSE, TRUE, 0); std::atomic<bool> quit{ false }, list{ true }; std::mutex m; vector<std::pair<int, i64>> cmds; ~Sh() { CloseHandle(ev); } };
struct Sub { Ses s{ nullptr }; std::shared_ptr<std::atomic<bool>> stale; Ses::MediaPropertiesChanged_revoker a; Ses::PlaybackInfoChanged_revoker b; Ses::TimelinePropertiesChanged_revoker c; Track t; vector<unsigned char> art; bool music = false, was = false, seen = false; i64 since = 0; };
template <class T> static auto wait(T op) { if (op.wait_for(std::chrono::seconds(4)) != winrt::Windows::Foundation::AsyncStatus::Completed) { op.Cancel(); throw winrt::hresult_error(E_FAIL); } return op.GetResults(); }
static void props(Sub& u) {
  auto p = wait(u.s.TryGetMediaPropertiesAsync()); u.t.title = p.Title(); u.t.artist = p.Artist(); u.t.album = p.AlbumTitle(); if (u.t.artist.empty()) u.t.artist = p.AlbumArtist(); auto ty = p.PlaybackType(); u.t.app = u.s.SourceAppUserModelId();
  u.music = isMusic(u.t.app, ty && ty.Value() == winrt::Windows::Media::MediaPlaybackType::Video, u.t.title, u.t.artist, u.t.album); vector<unsigned char> art;
  if (u.music) try { if (auto th = p.Thumbnail()) { auto st = wait(th.OpenReadAsync()); uint32_t n = (uint32_t)std::min<uint64_t>(st.Size(), 8 << 20); if (n) { winrt::Windows::Storage::Streams::Buffer b(n); auto r = wait(st.ReadAsync(b, n, winrt::Windows::Storage::Streams::InputStreamOptions::None)); art.assign(r.data(), r.data() + r.Length()); } } } catch (...) {}
  u.art = std::move(art);
}
static void timeline(Sub& u) {
  auto i = u.s.GetPlaybackInfo(); auto l = u.s.GetTimelineProperties(); i64 now = nowMs(); auto ms = [](winrt::Windows::Foundation::TimeSpan t) { return (i64)std::chrono::duration_cast<std::chrono::milliseconds>(t).count(); };
  u.t.playing = i.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing; if (u.seen && u.t.playing && !u.was) u.since = now; u.was = u.t.playing; u.seen = true;
  auto r = i.PlaybackRate(); u.t.rate = r && r.Value() > 0 ? r.Value() : 1; auto c = i.Controls(); u.t.seek = c && c.IsPlaybackPositionEnabled(); u.t.pos = ms(l.Position() - l.StartTime()); u.t.dur = ms(l.EndTime() - l.StartTime());
  i64 at = l.LastUpdatedTime().time_since_epoch().count() / 10000 - 11644473600000LL; if (at > now || at < now - 86400000) at = now; u.t.at = std::max(at, u.since); // an old timestamp must not jump ahead after resuming
}
void Media::run(std::shared_ptr<Sh> h, std::function<void(MediaMsg*)> post) {
  winrt::init_apartment(); try {
    Mgr mgr = wait(Mgr::RequestAsync()); auto r1 = mgr.SessionsChanged(winrt::auto_revoke, [h](auto&&, auto&&) { h->list = true; SetEvent(h->ev); }); auto r2 = mgr.CurrentSessionChanged(winrt::auto_revoke, [h](auto&&, auto&&) { SetEvent(h->ev); });
    vector<Sub> subs; MediaMsg last; vector<unsigned char> art; bool first = true;
    while (!h->quit) {
      WaitForSingleObject(h->ev, 10000); if (h->quit) break; Sleep(25);
      try {
        if (h->list.exchange(false)) { subs.clear(); for (auto s : mgr.GetSessions()) { Sub u; u.s = s; u.stale = std::make_shared<std::atomic<bool>>(true); auto f = u.stale; u.a = s.MediaPropertiesChanged(winrt::auto_revoke, [h, f](auto&&, auto&&) { *f = true; SetEvent(h->ev); }); u.b = s.PlaybackInfoChanged(winrt::auto_revoke, [h](auto&&, auto&&) { SetEvent(h->ev); }); u.c = s.TimelinePropertiesChanged(winrt::auto_revoke, [h](auto&&, auto&&) { SetEvent(h->ev); }); subs.push_back(std::move(u)); } }
        Ses cur = mgr.GetCurrentSession(); wstring cid = cur ? wstring(cur.SourceAppUserModelId()) : L""; Sub* best = 0; int bs = -1;
        for (auto& u : subs) try { if (u.stale->exchange(false)) props(u); timeline(u); if (!u.music) continue; int sc = (u.t.playing ? 4 : 0) + (last.has && u.t.app == last.t.app ? 2 : 0) + (u.t.app == cid ? 1 : 0); if (sc > bs) { bs = sc; best = &u; } } catch (...) {}
        vector<std::pair<int, i64>> cs; { std::lock_guard<std::mutex> l(h->m); cs.swap(h->cmds); }
        if (best) for (auto& c : cs) { if (c.first == M_TOGGLE) best->s.TryTogglePlayPauseAsync(); else if (c.first == M_PREV) best->s.TrySkipPreviousAsync(); else if (c.first == M_NEXT) best->s.TrySkipNextAsync(); else best->s.TryChangePlaybackPositionAsync(c.second * 10000); }
        MediaMsg n; n.has = best; if (best) { n.t = best->t; n.artNew = best->art != art; } auto& a = n.t; auto& b = last.t;
        if (first || n.has != last.has || n.artNew || a.key() != b.key() || a.app != b.app || a.playing != b.playing || a.pos != b.pos || a.dur != b.dur || a.at != b.at) { auto o = new MediaMsg(n); if (n.artNew) o->art = art = best->art; post(o); last = n; first = false; }
      } catch (...) {}
    }
  } catch (...) {} winrt::uninit_apartment();
}
void Media::start() { if (sh) return; sh = std::make_shared<Sh>(); th = std::thread(run, sh, post); }
void Media::stop() { if (!sh) return; sh->quit = true; SetEvent(sh->ev); th.join(); sh.reset(); }
void Media::cmd(int c, i64 v) { if (!sh) return; { std::lock_guard<std::mutex> l(sh->m); sh->cmds.push_back({ c, v }); } SetEvent(sh->ev); }
