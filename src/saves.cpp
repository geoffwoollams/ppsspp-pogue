#include "saves.h"

#include "games.h"
#include "watch.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <mutex>
#include <set>
#include <sstream>

namespace pogue {

namespace {

std::string s_id;
std::mutex s_lock;

fs::path Folder() { return saves::Card() / "PSP/SAVEDATA"; }
// The folders a game has written that aren't called after its id
fs::path List(const std::string& id) { return DataFolder() / "states" / id / "saves"; }
fs::path Before() { return DataFolder() / "states" / s_id / "saving"; }

std::set<std::string> ReadList(const std::string& id)
{
  std::set<std::string> names;
  const auto text = ReadFile(List(id), 1 << 20);
  std::istringstream lines(text ? std::string(text->begin(), text->end()) : "");
  for (std::string line; std::getline(lines, line);)
    if (!line.empty()) names.insert(line);
  return names;
}

// Of this one folder and no other
bool Plain(const std::string& name) { return !name.empty() && name[0] != '.' && name.find('/') == name.npos; }

void Sync(const fs::path& path)
{
  const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (file >= 0) fsync(file), close(file);
}

void SyncAll(const fs::path& folder)
{
  std::error_code error;
  for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) Sync(it->path());
  Sync(folder);
}

void PutBack(const std::string& name)
{
  std::error_code error;
  const fs::path before = Before() / name, now = Folder() / name;
  fs::remove_all(now, error);
  // An empty one: there was none
  if (fs::is_empty(before, error)) fs::remove(before, error);
  else fs::rename(before, now, error);
  Sync(Folder());
  Log("save %s: %s", name.c_str(), error ? "error can't be put back" : "wasn't written to its end, and is as before");
}

} // namespace

namespace saves {

fs::path Card() { return DataFolder() / "memstick"; }

void Open(const std::string& id)
{
  s_id = id;
  std::error_code error;
  std::vector<std::string> names;
  for (fs::directory_iterator it(Before(), error), end; !error && it != end; it.increment(error)) names.push_back(it->path().filename().string());
  for (const std::string& name : names)
    if (name[0] == '.') fs::remove_all(Before() / name, error); // not all of it was kept, so the save itself wasn't touched yet
    else PutBack(name);
}

void Begin(const std::string& name)
{
  watch::Keep(true); // until End, which always comes
  if (!Plain(name) || s_id.empty()) return;
  const std::lock_guard<std::mutex> lock(s_lock);
  std::error_code error;
  const fs::path draft = Before() / ("." + name), now = Folder() / name;
  fs::remove_all(draft, error);
  fs::create_directories(draft, error);
  if (fs::exists(now, error)) fs::copy(now, draft, error);
  if (error)
  {
    Log("warning save %s: no copy of it: %s", name.c_str(), error.message().c_str());
    fs::remove_all(draft, error);
    return;
  }
  SyncAll(draft);
  fs::remove_all(Before() / name, error);
  fs::rename(draft, Before() / name, error);
  Sync(Before());
}

void End(const std::string& name, bool worked)
{
  const struct Kept { ~Kept() { watch::Keep(false); } } kept;
  if (!Plain(name) || s_id.empty()) return;
  const std::lock_guard<std::mutex> lock(s_lock);
  std::error_code error;
  if (!worked)
  {
    if (fs::exists(Before() / name, error)) PutBack(name);
    return;
  }
  SyncAll(Folder() / name);
  Sync(Folder());
  // Gone at once, under a name that is never put back
  fs::rename(Before() / name, Before() / ("." + name), error);
  fs::remove_all(Before() / ("." + name), error);
  Log("save %s: written", name.c_str());
  if (name.compare(0, s_id.size(), s_id) == 0) return;
  std::set<std::string> names = ReadList(s_id);
  if (!names.insert(name).second) return;
  std::string text;
  for (const std::string& each : names) text += each + "\n";
  WriteFile(List(s_id), text.data(), text.size());
}

} // namespace saves

int PrintSaves(const std::string& path)
{
  Problem problem;
  const std::vector<Game> games = FindGames(path, &problem);
  if (games.empty()) return Fail(problem.code.c_str(), problem.message);
  if (games.size() > 1) return Fail("several-games", "there are several games in " + path + ": info gives the path of each");
  std::set<std::string> names = ReadList(games[0].id);
  std::error_code error;
  for (fs::directory_iterator it(Folder(), error), end; !error && it != end; it.increment(error))
    if (const std::string name = it->path().filename().string(); name.compare(0, games[0].id.size(), games[0].id) == 0) names.insert(name);
  Json json;
  json.Open('{').Key("saves").Open('[');
  for (const std::string& name : names)
    if (Plain(name) && fs::is_directory(Folder() / name, error)) json.Text((Folder() / name).lexically_relative(DataFolder()).string());
  if (games[0].homebrew)
    for (const fs::path& each : WrittenByHomebrew(games[0])) json.Text(each.lexically_relative(DataFolder()).string());
  json.Close(']').Key("shared").Bool(false).Close('}').Print();
  return 0;
}

} // namespace pogue
