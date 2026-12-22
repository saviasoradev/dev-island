// Silent fake player: tells Windows it is playing and prints the commands sent by the island. player artist song length start seconds
#include <windows.h>
#include <cstdio>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <systemmediatransportcontrolsinterop.h>
using namespace winrt::Windows::Media; using namespace std::chrono;
int wmain(int c, wchar_t** v) {
  if (c < 6) return 1; setvbuf(stdout, 0, _IONBF, 0); winrt::init_apartment(winrt::apartment_type::single_threaded); HWND w = CreateWindowW(L"STATIC", L"fake player", WS_POPUP, 0, 0, 1, 1, 0, 0, 0, 0);
  SystemMediaTransportControls s{ nullptr }; winrt::check_hresult(winrt::get_activation_factory<SystemMediaTransportControls, ISystemMediaTransportControlsInterop>()->GetForWindow(w, winrt::guid_of<SystemMediaTransportControls>(), winrt::put_abi(s)));
  s.IsEnabled(true); s.IsPlayEnabled(true); s.IsPauseEnabled(true); s.IsNextEnabled(true); s.IsPreviousEnabled(true); double base = _wtof(v[4]); ULONGLONG t0 = GetTickCount64(), start = t0; bool play = true;
  auto pos = [&] { return base + (play ? (GetTickCount64() - t0) / 1000. : 0); }; auto push = [&] { SystemMediaTransportControlsTimelineProperties t; t.EndTime(seconds(_wtoi(v[3]))); t.MaxSeekTime(t.EndTime()); t.Position(duration_cast<winrt::Windows::Foundation::TimeSpan>(duration<double>(pos()))); s.PlaybackStatus(play ? MediaPlaybackStatus::Playing : MediaPlaybackStatus::Paused); s.UpdateTimelineProperties(t); };
  auto d = s.DisplayUpdater(); d.Type(MediaPlaybackType::Music); d.MusicProperties().Artist(v[1]); d.MusicProperties().Title(v[2]); d.Update(); push(); DWORD th = GetCurrentThreadId();
  s.ButtonPressed([th](auto&&, auto&& e) { PostThreadMessageW(th, WM_APP, (WPARAM)e.Button(), 0); }); s.PlaybackPositionChangeRequested([th](auto&&, auto&& e) { PostThreadMessageW(th, WM_APP + 1, (WPARAM)duration_cast<milliseconds>(e.RequestedPlaybackPosition()).count(), 0); });
  ULONGLONG end = start + _wtoi(v[5]) * 1000ULL; MSG m; while (GetTickCount64() < end) { MsgWaitForMultipleObjects(0, 0, 0, 200, QS_ALLINPUT); while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) {
    if (m.message == WM_APP) { auto b = (SystemMediaTransportControlsButton)m.wParam; const char* n = b == SystemMediaTransportControlsButton::Play ? "play" : b == SystemMediaTransportControlsButton::Pause ? "pause" : b == SystemMediaTransportControlsButton::Next ? "next" : b == SystemMediaTransportControlsButton::Previous ? "prev" : "?"; printf("command %s\n", n); if (*n == 'p' && n[1] != 'r') { base = pos(); t0 = GetTickCount64(); play = n[1] == 'l'; push(); } }
    else if (m.message == WM_APP + 1) { base = m.wParam / 1000.; t0 = GetTickCount64(); push(); printf("command seek %.3f\n", base); } else DispatchMessageW(&m); } }
  return 0;
}
