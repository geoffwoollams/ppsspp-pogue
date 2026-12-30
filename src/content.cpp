#include "content.h"

#include "saves.h"

#include "Core/ELF/PBPReader.h"
#include "Core/ELF/ParamSFO.h"
#include "Core/FileSystems/LooseContent.h"
#include "Core/Loaders.h"
#include "Core/Util/PkgUnpack.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <memory>

namespace pogue {

namespace {

constexpr int DEEPEST = 12; // folders in folders that are looked in

struct Item
{
  fs::path path; // a package, a folder, or one file of its own
  bool update = false, whole = false;
  bool more = false; // an update with content beside it, which is of use without the update too
  std::string id, version, name;
};

std::string Called(const fs::path& path) { return Lower(path.filename().string()); }
bool Ends(const fs::path& path, const char* ending) { return Lower(path.extension().string()) == ending; }
bool IsDisc(const fs::path& path) { return Ends(path, ".iso") || Ends(path, ".cso") || Ends(path, ".chd"); }

// Four letters and five digits
bool IsId(const std::string& text)
{
  if (text.size() != 9) return false;
  for (size_t i = 0; i < 9; ++i)
    if (i < 4 ? !(text[i] >= 'A' && text[i] <= 'Z') && !(text[i] >= 'a' && text[i] <= 'z') : !(text[i] >= '0' && text[i] <= '9')) return false;
  return true;
}

std::string Id(std::string text)
{
  for (char& c : text) c = char(std::toupper(static_cast<unsigned char>(c)));
  return IsId(text) ? text : std::string();
}

// As in "JP0177-ULJM05681_00-NAME"
std::string IdIn(const std::string& content) { return content.size() > 16 && content[6] == '-' ? Id(content.substr(7, 9)) : std::string(); }

std::vector<uint8_t> Start(const fs::path& path, size_t size)
{
  std::vector<uint8_t> data(size);
  std::ifstream file(path, std::ios::binary);
  file.read(reinterpret_cast<char*>(data.data()), std::streamsize(size));
  data.resize(size_t(std::max<std::streamsize>(file.gcount(), 0)));
  return data;
}

std::string Text(const std::vector<uint8_t>& data, size_t at, size_t most)
{
  std::string text;
  for (size_t i = at; i < data.size() && i < at + most && data[i]; ++i) text += char(data[i]);
  return text;
}

std::string Title(const std::string& text)
{
  std::string line;
  for (const char c : text)
    if (uint8_t(c) > ' ') line += c;
    else if (!line.empty() && line.back() != ' ') line += ' ';
  return ValidUtf8(line) ? line : std::string();
}

bool ReadAbout(const fs::path& program, ParamSFOData* sfo)
{
  std::unique_ptr<FileLoader> file(ConstructFileLoader(Path(program.string())));
  PBPReader pbp(file.get());
  std::vector<uint8_t> about;
  return pbp.IsValid() && !pbp.IsELF() && pbp.GetSubFileSize(PBP_PARAM_SFO) <= 1 << 20 && pbp.GetSubFile(PBP_PARAM_SFO, &about) && !about.empty() && sfo->ReadSFO(about);
}

// A PSP game's package. PlayStation 3 packages have the same ending
std::optional<Item> ReadPackage(const fs::path& path)
{
  const std::vector<uint8_t> start = Start(path, 0x100);
  if (start.size() < 0x100 || std::memcmp(start.data(), "\x7fPKG", 4) || start[6] || start[7] != 2 || (start[0xE7] & 7) != 1) return {};
  Item item;
  item.path = path;
  item.id = IdIn(Text(start, 0x30, 0x30));
  std::unique_ptr<FileLoader> file(ConstructFileLoader(Path(path.string())));
  PkgReader package;
  std::string error;
  if (!package.Open(file.get(), &error))
  {
    // One for another console is none of ours
    if (error.find("content type") != error.npos) return {};
    return item.id.empty() ? std::nullopt : std::optional(item);
  }
  const PkgInfo& info = package.Info();
  bool files = false;
  for (const PkgItem& each : info.items)
  {
    const std::string name = PkgItemInstallPath(each);
    files = files || (!name.empty() && !each.IsDirectory());
    // A whole game, which isn't content
    if (Lower(name) == "eboot.pbp" && !info.isGameUpdate) return {};
  }
  item.update = info.isGameUpdate;
  const std::string id = Id(item.update ? info.discId : info.titleId);
  if (!id.empty()) item.id = id;
  item.version = info.appVer;
  item.name = Title(item.update && !info.pbootTitle.empty() ? info.pbootTitle : info.title);
  item.whole = files;
  return item.id.empty() ? std::nullopt : std::optional(item);
}

bool IsPart(const fs::path& file)
{
  const std::string name = Called(file);
  return name == "pboot.pbp" || name == "param.pbp" || Ends(file, ".edat") || (name == "eboot.pbp" && IsContentProgram(file));
}

// What a file of content says by itself
void ReadPart(const fs::path& file, Item* item)
{
  if (Ends(file, ".edat"))
  {
    const std::vector<uint8_t> start = Start(file, 0x40);
    if (start.size() == 0x40 && !std::memcmp(start.data(), "\0PSPEDAT", 8) && item->id.empty()) item->id = IdIn(Text(start, 0x10, 0x30));
    return;
  }
  ParamSFOData sfo;
  const bool update = Called(file) == "pboot.pbp", read = ReadAbout(file, &sfo);
  if (update) item->update = true, item->whole = read;
  if (!read) return;
  const std::string id = Id(sfo.GetValueString("DISC_ID"));
  if (!id.empty() && (update || item->id.empty())) item->id = id;
  if (update) item->version = sfo.GetValueString("APP_VER");
  std::string name = Title(sfo.GetValueString("PBOOT_TITLE"));
  if (name.empty()) name = Title(sfo.GetValueString("TITLE"));
  if (!name.empty() && (update || item->name.empty())) item->name = name;
}

std::optional<Item> ReadPlainFile(const fs::path& file)
{
  if (!IsPart(file)) return {};
  Item item;
  item.path = file, item.whole = true;
  ReadPart(file, &item);
  if (item.id.empty()) item.id = Id(file.parent_path().filename().string());
  if (item.name.empty()) item.name = file.stem().string();
  return item.id.empty() ? std::nullopt : std::optional(item);
}

struct Inside
{
  std::vector<fs::path> files, folders;
};

Inside List(const fs::path& folder)
{
  Inside inside;
  std::error_code error;
  for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
  {
    std::error_code each;
    if (Called(it->path())[0] == '.' || !ValidUtf8(it->path().string())) continue;
    if (it->is_directory(each)) { if (!it->is_symlink(each)) inside.folders.push_back(it->path()); }
    else if (it->is_regular_file(each)) inside.files.push_back(it->path());
  }
  std::sort(inside.files.begin(), inside.files.end());
  std::sort(inside.folders.begin(), inside.folders.end());
  return inside;
}

// Whether there is a game or a package in it
bool HasOthers(const Inside& inside, int depth)
{
  for (const fs::path& each : inside.files)
    if (IsDisc(each) || Ends(each, ".pkg") || (Ends(each, ".pbp") && !IsPart(each))) return true;
  return depth < DEEPEST && std::any_of(inside.folders.begin(), inside.folders.end(), [&](const fs::path& each) { return HasOthers(List(each), depth + 1); });
}

bool HasFiles(const Inside& inside, int depth)
{
  return !inside.files.empty() || (depth < DEEPEST && std::any_of(inside.folders.begin(), inside.folders.end(), [&](const fs::path& each) { return HasFiles(List(each), depth + 1); }));
}

// The whole folder, as it would be in PSP/GAME: it has a game's id, or an update with all that belongs to it
std::optional<Item> ReadFolder(const fs::path& folder, const Inside& inside)
{
  const std::string id = Id(folder.filename().string());
  const bool parts = std::any_of(inside.files.begin(), inside.files.end(), [](const fs::path& each) { return IsPart(each); });
  if ((id.empty() && !parts) || !HasFiles(inside, 0) || HasOthers(inside, 0)) return {};
  Item item;
  item.path = folder, item.id = id, item.whole = true;
  for (const fs::path& each : inside.files)
    if (IsPart(each)) ReadPart(each, &item);
  item.more = !inside.folders.empty() || std::any_of(inside.files.begin(), inside.files.end(), [](const fs::path& each) { return Called(each) != "pboot.pbp"; });
  if (item.name.empty()) item.name = folder.filename().string();
  return item.id.empty() ? std::nullopt : std::optional(item);
}

void Search(const fs::path& folder, int depth, std::vector<Item>* found)
{
  const Inside inside = List(folder);
  if (auto item = ReadFolder(folder, inside)) return found->push_back(std::move(*item));
  // What is beside a downloaded game's own program is the game's
  for (const fs::path& each : inside.files)
    if (Called(each) == "eboot.pbp" && !IsContentProgram(each)) return;
  for (const fs::path& each : inside.files)
    if (auto item = Ends(each, ".pkg") ? ReadPackage(each) : ReadPlainFile(each)) found->push_back(std::move(*item));
  if (depth < DEEPEST)
    for (const fs::path& each : inside.folders) Search(each, depth + 1, found);
}

std::vector<Item> At(const std::string& given)
{
  std::error_code error;
  fs::path path = fs::absolute(given, error).lexically_normal();
  if (!path.has_filename()) path = path.parent_path();
  std::vector<Item> found;
  // One file of a folder that has the game's id stands for all of it
  if (const fs::path folder = path.parent_path(); fs::is_regular_file(path, error) && IsPart(path) && !Id(folder.filename().string()).empty())
    if (auto item = ReadFolder(folder, List(folder))) return {std::move(*item)};
  if (fs::is_directory(path, error)) Search(path, 0, &found);
  else if (fs::is_regular_file(path, error))
    if (auto item = Ends(path, ".pkg") ? ReadPackage(path) : ReadPlainFile(path)) found.push_back(std::move(*item));
  return found;
}

uint64_t SizeOf(const fs::path& path)
{
  std::error_code error;
  if (!fs::is_directory(path, error)) return fs::file_size(path, error);
  uint64_t size = 0;
  for (fs::recursive_directory_iterator it(path, error), end; !error && it != end; it.increment(error))
    if (std::error_code each; it->is_regular_file(each)) size += it->file_size(each);
  return size;
}

// As PPSSPP looks at it: an update that isn't newer than the game does nothing
bool Newer(const Item& update, const Game& game)
{
  const int its = ParamSFOData::VersionToInt(update.version), own = ParamSFOData::VersionToInt(game.app_version);
  return !(its > 0 && own > 0 && its <= own);
}

} // namespace

// A few games had their update as a program that puts it in place
bool IsContentProgram(const fs::path& file)
{
  const std::string name = Called(file);
  if (name == "pboot.pbp" || name == "param.pbp") return true;
  if (name != "eboot.pbp") return false;
  const std::string folder = Id(file.parent_path().filename().string());
  ParamSFOData sfo;
  if (!folder.empty() && folder != "UCES00279" && folder != "UCUS98646") return false;
  if (!ReadAbout(file, &sfo)) return false;
  const std::string id = Id(sfo.GetValueString("DISC_ID"));
  return id == "UCES00279" || id == "UCUS98646";
}

int Content(const std::vector<std::string>& args)
{
  std::vector<std::string> rest;
  std::string game;
  for (size_t i = 0; i < args.size(); ++i)
  {
    if (args[i] == "--game" && i + 1 < args.size()) game = args[++i];
    else if (args[i].compare(0, 2, "--") == 0) return -1;
    else rest.push_back(args[i]);
  }
  if (rest.size() != 2 || rest[0] != "list") return -1;
  std::vector<Game> games;
  if (!game.empty())
  {
    Problem problem;
    games = FindGames(game, &problem);
    if (games.empty()) return Fail(problem.code.c_str(), problem.message);
  }
  Json json;
  json.Open('[');
  for (const Item& item : At(rest[1]))
  {
    const char *fits = "unknown", *why = "";
    if (!game.empty())
    {
      fits = "no", why = "another-game";
      for (const Game& each : games)
      {
        if (each.id != item.id) continue;
        if (!item.update || item.more || Newer(item, each)) { fits = "yes", why = ""; break; }
        why = "not-newer";
      }
    }
    json.Open('{').Key("kind").Text(item.update ? "update" : "dlc").Key("title_id").Text(item.id).Key("name").Text(item.name).Key("game").Text("");
    json.Key("path").Text(item.path.string()).Key("file").Text(item.path.filename().string()).Key("size").Number((long long)SizeOf(item.path));
    json.Key("whole").Bool(item.whole).Key("fits").Text(fits).Key("why").Text(why).Close('}');
  }
  json.Close(']').Print();
  return 0;
}

void UseContent(const std::vector<std::string>& paths, const Game& game)
{
  ClearLooseContent();
  std::vector<Item> all;
  for (const std::string& path : paths)
  {
    const std::vector<Item> found = At(path);
    if (found.empty()) Log("content: nothing at %s", path.c_str());
    all.insert(all.end(), found.begin(), found.end());
  }
  // Of several updates the newest, and one on the memory stick comes first
  std::stable_sort(all.begin(), all.end(), [](const Item& a, const Item& b) { return ParamSFOData::VersionToInt(a.version) > ParamSFOData::VersionToInt(b.version); });
  std::error_code error;
  bool updated = fs::exists(saves::Card() / "PSP/GAME" / game.id / "PBOOT.PBP", error);
  for (const Item& item : all)
  {
    std::string wrong;
    if (!item.whole) wrong = "it is damaged or incomplete";
    else if (item.id != game.id) wrong = "it belongs to another game";
    else if (item.update && !item.more && !Newer(item, game)) wrong = "the game is as new";
    else if (item.update && !item.more && updated) wrong = "there is another update";
    else if (AddLooseContent(Path(item.path.string()), game.id, &wrong)) wrong.clear(), updated = updated || item.update;
    else if (wrong.empty()) wrong = "it can't be read";
    if (!wrong.empty()) Log("content: left out, as %s: %s", wrong.c_str(), item.path.c_str());
    else Log("content: used where it is: %s", item.path.c_str());
  }
}

} // namespace pogue
