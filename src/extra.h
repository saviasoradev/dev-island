// Data side of the extra features: weather, GitHub, reading text on screen, shelf and small saved state.
#pragma once
#include "data.h"
#include <functional>
bool httpsGet(const wchar_t* host, const std::wstring& path, J& out); std::wstring urlEnc(const std::wstring&); // media.cpp
enum { ST_NONE, ST_OK, ST_ERR, ST_MISSING };
struct Weather {
  struct Day { int wday, code, rain; double lo, hi; }; struct Hour { int h, code; double t; bool day; };
  int state = ST_NONE; std::wstring city; double lat = 0, lon = 0, t = 0, feels = 0, wind = 0; int hum = 0, code = 0; bool day = true; std::vector<Day> days; std::vector<Hour> hours; i64 at = 0;
};
bool parseWeather(const J&, Weather&); Weather fetchWeather(Weather base, const std::wstring& search); const wchar_t* weatherName(int code); int weatherKind(int code); // 0 clear 1 partly 2 cloud 3 fog 4 rain 5 snow 6 storm
struct GhItem { int kind; std::string title, repo, url; int number; }; // 0 my PR, 1 waiting for my review, 2 issue assigned to me
struct GitHub { int state = ST_NONE; std::string login, err; std::vector<GhItem> v; std::vector<int> days; int total = 0, counts[3] = {}; i64 at = 0; };
bool parseGitHub(const J&, GitHub&); GitHub fetchGitHub(const std::wstring& cwd);
struct Word { std::wstring t; RECT r; }; struct ScreenText { int state = ST_NONE; std::vector<std::vector<Word>> lines; };
static const int OCR_SCALE = 2; ScreenText readBitmap(HDC src, int w, int h, int scale); ScreenText readScreen(RECT monitor); std::wstring lineText(const std::vector<Word>&);
struct Match { RECT r; int line; }; std::vector<Match> findText(const ScreenText&, const std::wstring& q); std::wstring fold(const std::wstring&);
struct Store { // state.json
  std::wstring city; double lat = 0, lon = 0; int water = 0, goal = 8, waterDay = 0; bool hydro = false; int every = 60; i64 counter = 0; std::vector<std::wstring> shelf; std::vector<int> bar;
  std::string json() const; void read(const J&);
};
int today(); int daysIn(int y, int m); int weekday(int y, int m, int d); // m 1-12, Monday is 0
struct Download { std::wstring name; i64 size; }; std::vector<Download> downloads(const std::wstring& dir);
