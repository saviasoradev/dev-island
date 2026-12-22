#pragma once
#include "data.h"
#include <memory>
#include <functional>
struct Proc { // CLI child process, closed together with the island
  HANDLE h = 0, in = 0, out = 0; ~Proc(); void closeIn(); void kill(); bool write(const std::string&);
  void lines(const std::function<bool(const J&)>&); std::string all();
};
std::shared_ptr<Proc> spawn(const wchar_t* exe, const std::vector<std::wstring>& args, const std::wstring& cwd, bool alone = false, bool calm = false);
Limits fetchLimits(int prov, const std::wstring& cwd);
struct ChatEvent { int gen; char type; std::string text; }; // d: text, e: finished, i: conversation id, x: process exited
class Chat {
  std::shared_ptr<Proc> proc; int gen = 0, prov = -1; std::string model, agyId, question; std::vector<std::pair<std::string, std::string>> turns;
  std::string withHistory(const std::string&); void finish(std::string err); std::shared_ptr<Proc> run(const wchar_t*, const std::vector<std::wstring>&);
public:
  std::wstring cwd; bool busy = false; std::string answer, error; std::function<void(ChatEvent*)> post;
  void ask(int prov, const std::string& model, const std::string& text); void reset(); void stop(); void on(const ChatEvent&);
  void fail(const std::string& e) { bool b = busy; stop(); if (b) error = e; }
};
