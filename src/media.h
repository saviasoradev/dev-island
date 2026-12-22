// Now playing (Windows media sessions) and lyrics (lrclib.net).
#pragma once
#include "data.h"
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
struct LyricLine { i64 ms; std::wstring t; };
enum LyState { LY_SEARCH, LY_OK, LY_NONE, LY_ERR, LY_INSTR };
struct Lyrics { std::vector<LyricLine> v; bool synced = false; int state = LY_SEARCH; };
struct Track {
  std::wstring title, artist, album, app; i64 dur = 0, pos = 0, at = 0; double rate = 1; bool playing = false, seek = false;
  std::wstring key() const { return artist + L"\n" + title + L"\n" + album; }
  i64 now(i64 t) const { i64 p = pos + (playing ? (i64)((t - at) * rate) : 0); if (p < 0) p = 0; return dur > 0 && p > dur ? dur : p; }
};
struct MediaMsg { bool has = false, artNew = false; Track t; std::vector<unsigned char> art; };
std::vector<LyricLine> parseLrc(const std::string&);
int lineAt(const std::vector<LyricLine>&, i64 ms); // -1 before the first line
bool isMusic(const std::wstring& app, bool video, const std::wstring& title, const std::wstring& artist, const std::wstring& album);
void cleanSong(const std::wstring& app, std::wstring& title, std::wstring& artist);
Lyrics pickLyrics(const J& results, i64 durMs);
Lyrics fetchLyrics(const Track&);
enum MediaCmd { M_TOGGLE, M_PREV, M_NEXT, M_SEEK };
class Media {
  struct Sh; std::shared_ptr<Sh> sh; std::thread th; static void run(std::shared_ptr<Sh>, std::function<void(MediaMsg*)>);
public:
  std::function<void(MediaMsg*)> post; void start(); void stop(); void cmd(int c, i64 v = 0); ~Media() { stop(); }
};
