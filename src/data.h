#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <map>
#include "json.h"
typedef long long i64;
enum Prov { CLAUDE, CODEX, ANTIGRAVITY, NPROV };
enum State { WAITING, RUNNING, DONE };
struct Limit { std::string group, label; double used = 0; i64 resets = 0; };
struct Limits { std::vector<Limit> v; std::string err; i64 at = 0, tried = 0; };
struct Rec { i64 ts; int prov; i64 in, out, cr, cw; };
struct Tokens { i64 in = 0, out = 0, cr = 0, cw = 0, total = 0, count = 0, week = 0, weekCount = 0, last5h = 0, days[7] = {}, dayT[7] = {}; };
struct Session { std::string id; int prov; std::string name; int state; std::string detail, ctx; i64 since; };
struct Snapshot { Tokens tok[2]; std::vector<Session> sessions; bool ready = false; };
struct FileState { int kind = 0; i64 offset = 0, mtime = 0; std::string id, cwd, detail; i64 context = 0, window = 0, since = 0, ended = 0; bool sub = false, running = false; };
typedef std::unordered_map<unsigned long long, Rec> Recs;

i64 nowMs(); extern i64 fakeNow; // only set while rendering demo clips
std::wstring W(const std::string&); std::string U(const std::wstring&);
std::string baseName(const std::string&);
i64 parseIso(const std::string&);
i64 parseReset(const std::string&, i64 now);
std::vector<Limit> claudeLimits(const std::string& text, i64 now);
std::vector<Limit> codexLimits(const J& result);
std::vector<Limit> antigravityLimits(const J& root);
void claudeLine(const J&, FileState&, Recs&);
void codexLine(const J&, FileState&, Recs&, const std::string& file);
Tokens summarize(const Recs&, int prov, i64 now);

class Scanner {
  std::wstring home, cache; std::map<std::wstring, FileState> files; Recs recs; bool dirty = false; i64 lastSave = 0, lastWalk = 0;
  std::vector<char> buf;
  void walk(const std::wstring& dir, int kind); void readNew(const std::wstring& f, FileState& st);
  void load(); void save();
public:
  Scanner(std::wstring home, std::wstring cache); Snapshot tick();
};
