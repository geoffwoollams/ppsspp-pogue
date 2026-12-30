#include "games.h"
#include "content.h"
#include "saves.h"

#include "Core/ELF/PBPReader.h"
#include "Core/ELF/ParamSFO.h"
#include "Core/FileSystems/BlockDevices.h"
#include "Core/FileSystems/ISOFileSystem.h"
#include "Core/Loaders.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>

namespace pogue {

namespace {

constexpr size_t MOST_PICTURE = 4 << 20;
constexpr int DEEPEST = 12; // folders

bool HasEnding(const fs::path& path, std::initializer_list<const char*> endings)
{
  const std::string ending = Lower(path.extension().string());
  return std::any_of(endings.begin(), endings.end(), [&](const char* each) { return ending == each; });
}

bool IsPng(const std::vector<uint8_t>& data) { return data.size() > 8 && !std::memcmp(data.data(), "\x89PNG\r\n\x1a\n", 8); }

std::vector<uint8_t> ReadFrom(ISOFileSystem& disc, const char* name, size_t most)
{
  const PSPFileInfo info = disc.GetFileInfo(name);
  if (!info.exists || info.type != FILETYPE_NORMAL || info.size <= 0 || uint64_t(info.size) > most) return {};
  const int file = disc.OpenFile(name, FILEACCESS_READ);
  if (file < 0) return {};
  std::vector<uint8_t> data(size_t(info.size));
  const size_t got = disc.ReadFile(u32(file), data.data(), info.size);
  disc.CloseFile(u32(file));
  if (got != data.size()) return {};
  return data;
}

std::string Region(const std::string& id)
{
  switch (DetectGameRegionFromID(id))
  {
    case GameRegion::JAPAN: return "Japan";
    case GameRegion::USA: return "America";
    case GameRegion::EUROPE: return "Europe";
    case GameRegion::HONGKONG:
    case GameRegion::ASIA: return "Asia";
    case GameRegion::KOREA: return "Korea";
    default: return {};
  }
}

// Titles have line breaks for the console's menu, and more than one space
std::string OneLine(const std::string& text)
{
  std::string line;
  for (const char c : text)
    if (uint8_t(c) > ' ') line += c;
    else if (!line.empty() && line.back() != ' ') line += ' ';
  while (!line.empty() && line.back() == ' ') line.pop_back();
  return line;
}

bool ValidId(const std::string& id)
{
  return !id.empty() && id.size() <= 32 && std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}

bool Describe(ParamSFOData& sfo, Game* game)
{
  game->name = OneLine(sfo.GetValueString("TITLE"));
  if (!ValidUtf8(game->name)) game->name.clear();
  const fs::path plain = game->path.has_filename() ? game->path : game->path.parent_path();
  if (game->name.empty()) game->name = (fs::is_directory(plain) ? plain.filename() : plain.stem()).string();
  game->id = sfo.GetDiscID();
  if (!ValidId(game->id)) game->id = sfo.GenerateFakeID(Path(plain.string()));
  game->region = Region(game->id);
  game->version = OneLine(sfo.GetValueString("DISC_VERSION"));
  game->app_version = sfo.GetValueString("APP_VER");
  return ValidId(game->id);
}

bool DescribeDisc(FileLoader* file, Game* game, Problem* problem)
{
  const std::string damaged = game->path.string() + " is damaged or isn't complete";
  std::string error;
  std::shared_ptr<BlockDevice> blocks(ConstructBlockDevice(file, &error));
  if (!blocks)
  {
    *problem = {"damaged", damaged};
    return false;
  }
  SequentialHandleAllocator handles;
  ISOFileSystem disc(&handles, blocks);
  const std::vector<uint8_t> about = ReadFrom(disc, "/PSP_GAME/PARAM.SFO", 1 << 20);
  ParamSFOData sfo;
  if (about.empty() || !sfo.ReadSFO(about) || !Describe(sfo, game))
  {
    *problem = {"damaged", damaged};
    return false;
  }
  // The program is all there, and so is the end of what is packed
  uint8_t block[2048];
  bool whole = blocks->GetNumBlocks() > 0 && blocks->ReadBlock(int(blocks->GetNumBlocks() - 1), block);
  // PPSSPP leaves out a file that is past the end, and shortens one that goes over it
  uint8_t about_disc[2048];
  uint32_t should_be = 0;
  if (blocks->ReadBlock(16, about_disc)) std::memcpy(&should_be, about_disc + 80, 4);
  const uint64_t end = uint64_t(blocks->GetNumBlocks()) * 2048;
  bool program = false;
  for (const char* name : {"/PSP_GAME/SYSDIR/EBOOT.BIN", "/PSP_GAME/SYSDIR/BOOT.BIN"})
    if (const PSPFileInfo file = disc.GetFileInfo(name); file.exists && file.size > 0)
    {
      whole = whole && !(should_be > blocks->GetNumBlocks() && uint64_t(file.startSector) * 2048 + uint64_t(file.size) >= end);
      program = true;
    }
  if (!whole || !program)
  {
    *problem = {"damaged", damaged};
    return false;
  }
  game->icon = ReadFrom(disc, "/PSP_GAME/ICON0.PNG", MOST_PICTURE);
  game->background = ReadFrom(disc, "/PSP_GAME/PIC1.PNG", MOST_PICTURE);
  return true;
}

bool DescribePbp(FileLoader* file, Game* game, Problem* problem)
{
  PBPReader pbp(file);
  std::vector<uint8_t> about;
  ParamSFOData sfo;
  if (pbp.IsValid() && !pbp.IsELF() && pbp.GetSubFileSize(PBP_PARAM_SFO) <= 1 << 20 && pbp.GetSubFile(PBP_PARAM_SFO, &about) && !about.empty()) sfo.ReadSFO(about);
  else if (!pbp.IsELF())
  {
    *problem = {"damaged", game->path.string() + " is damaged or isn't complete"};
    return false;
  }
  if (pbp.IsValid())
  {
    if (pbp.GetSubFileSize(PBP_ICON0_PNG) <= MOST_PICTURE) pbp.GetSubFile(PBP_ICON0_PNG, &game->icon);
    if (pbp.GetSubFileSize(PBP_PIC1_PNG) <= MOST_PICTURE) pbp.GetSubFile(PBP_PIC1_PNG, &game->background);
  }
  game->homebrew = true;
  return Describe(sfo, game);
}

// PPSSPP goes by the size, and there are small ones
bool IsPs2(FileLoader* file)
{
  std::string error;
  std::shared_ptr<BlockDevice> blocks(ConstructBlockDevice(file, &error));
  if (!blocks) return false;
  SequentialHandleAllocator handles;
  ISOFileSystem disc(&handles, blocks);
  const std::vector<uint8_t> text = ReadFrom(disc, "/SYSTEM.CNF", 1 << 16);
  return std::string(text.begin(), text.end()).find("BOOT2") != std::string::npos;
}

bool Look(const fs::path& path, Game* game, Problem* problem)
{
  std::string error;
  std::unique_ptr<FileLoader> file(ConstructFileLoader(Path(path.string())));
  game->path = path;
  if (IsContentProgram(path) || HasEnding(path, {".pkg", ".edat"}))
  {
    *problem = {"not-psp", "it belongs to a game, and is none itself: " + path.string()};
    return false;
  }
  const IdentifiedFileType type = Identify_File(file.get(), &error);
  bool good = false;
  switch (type)
  {
    case IdentifiedFileType::PSP_ISO:
    case IdentifiedFileType::PSP_ISO_NP: good = DescribeDisc(file.get(), game, problem); break;
    case IdentifiedFileType::PSP_PBP:
    case IdentifiedFileType::PSP_ELF: good = DescribePbp(file.get(), game, problem); break;
    case IdentifiedFileType::PSP_PBP_DIRECTORY:
      file.reset(ConstructFileLoader(Path((path / "EBOOT.PBP").string())));
      if (Identify_File(file.get(), &error) == IdentifiedFileType::PSP_PS1_PBP) *problem = {"psx-game", "it is a PlayStation 1 game: " + path.string()};
      else good = DescribePbp(file.get(), game, problem);
      break;
    case IdentifiedFileType::PSP_PS1_PBP:
    case IdentifiedFileType::PSX_ISO:
      *problem = IsPs2(file.get()) ? Problem{"not-psp", "it is a game for a later PlayStation: " + path.string()}
                                   : Problem{"psx-game", "it is a PlayStation 1 game: " + path.string()};
      break;
    case IdentifiedFileType::PS2_ISO:
    case IdentifiedFileType::PS3_ISO: *problem = {"not-psp", "it is a game for a later PlayStation: " + path.string()}; break;
    case IdentifiedFileType::PSP_UMD_VIDEO_ISO: *problem = {"not-psp", "it is a film, not a game: " + path.string()}; break;
    case IdentifiedFileType::UNKNOWN_ISO:
      // A disc of something else can be read
      if (std::unique_ptr<BlockDevice> blocks(ConstructBlockDevice(file.get(), &error)); blocks)
      {
        uint8_t block[2048]{};
        if (blocks->ReadBlock(16, block) && !std::memcmp(block + 1, "CD001", 5))
        {
          *problem = {"not-psp", "it is not a PSP game: " + path.string()};
          break;
        }
      }
      [[fallthrough]];
    default:
      if (HasEnding(path, {".iso", ".cso", ".chd", ".pbp"})) *problem = {"damaged", path.string() + " is damaged or isn't a PSP game"};
      else *problem = {"unsupported-image", "it is not a PSP game: .iso, .cso, .chd or .pbp, or a folder with an EBOOT.PBP: " + path.string()};
  }
  if (!IsPng(game->icon)) game->icon.clear();
  if (!IsPng(game->background)) game->background.clear();
  return good;
}

// The path of a folder's EBOOT.PBP, in whatever case it is written
bool IsGameFolder(const fs::path& folder)
{
  std::error_code error;
  return fs::is_regular_file(folder / "EBOOT.PBP", error) && !IsContentProgram(folder / "EBOOT.PBP");
}

void Search(const fs::path& folder, int depth, std::vector<Game>* games, Problem* problem)
{
  std::error_code error;
  std::vector<fs::path> inside;
  for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
    inside.push_back(it->path());
  std::sort(inside.begin(), inside.end());
  for (const fs::path& path : inside)
  {
    if (path.filename().string()[0] == '.') continue;
    const bool is_folder = fs::is_directory(path, error);
    if (is_folder && !IsGameFolder(path))
    {
      if (depth < DEEPEST) Search(path, depth + 1, games, problem);
      continue;
    }
    if (!is_folder && (!HasEnding(path, {".iso", ".cso", ".chd", ".pbp"}) || !fs::is_regular_file(path, error) || IsContentProgram(path))) continue;
    Game game;
    Problem why;
    if (Look(path, &game, &why)) games->push_back(std::move(game));
    else if (problem->code.empty() || problem->code == "not-psp") *problem = why;
  }
}

} // namespace

std::vector<Game> FindGames(const std::string& given, Problem* problem)
{
  std::error_code error;
  fs::path path = fs::absolute(given, error).lexically_normal();
  if (!path.has_filename()) path = path.parent_path();
  if (!fs::exists(path, error))
  {
    *problem = {"missing", "there is nothing at " + path.string()};
    return {};
  }
  std::vector<Game> games;
  if (!fs::is_directory(path, error) || IsGameFolder(path))
  {
    Game game;
    if (Look(path, &game, problem)) games.push_back(std::move(game));
    return games;
  }
  Problem why;
  Search(path, 0, &games, &why);
  if (games.empty()) *problem = !why.code.empty() ? why : Problem{"missing", "there is no PSP game in " + path.string()};
  return games;
}

namespace {

// Copies what is newer or missing. False if a file can't be copied
bool CopyNewer(const fs::path& from, const fs::path& to)
{
  std::error_code error, none;
  const auto when = fs::last_write_time(from, error);
  if (error) return false;
  if (fs::exists(to, none) && fs::last_write_time(to, none) >= when) return true;
  // Under another name first: half of a file would look newer than the whole one
  fs::path part = to;
  part += ".part";
  fs::copy_file(from, part, fs::copy_options::overwrite_existing, error);
  if (error) return false;
  fs::permissions(part, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::add, none);
  fs::last_write_time(part, when, none);
  fs::rename(part, to, error);
  return !error;
}

// The folders homebrew was copied to, and where from
std::map<std::string, std::string> Installed()
{
  std::map<std::string, std::string> known;
  std::ifstream list(DataFolder() / "homebrew");
  for (std::string key, value; std::getline(list, key) && std::getline(list, value);) known[key] = value;
  return known;
}

} // namespace

std::vector<fs::path> WrittenByHomebrew(const Game& game)
{
  std::vector<fs::path> written;
  std::error_code error;
  const fs::path whole = fs::canonical(game.path, error);
  const fs::path from = fs::is_directory(whole, error) ? whole : whole.parent_path();
  for (const auto& [name, source] : Installed())
  {
    if (source != from.string()) continue;
    const fs::path to = saves::Card() / "PSP/GAME" / name;
    for (fs::recursive_directory_iterator i(to, error), end; !error && i != end; i.increment(error))
    {
      std::error_code missing, none;
      const fs::path inside = i->path().lexically_relative(to);
      if (!i->is_regular_file() || inside == "EBOOT.PBP" || i->path().extension() == ".part") continue;
      const auto when = fs::last_write_time(from / inside, missing);
      if (missing || i->last_write_time(none) > when) written.push_back(i->path());
    }
  }
  return written;
}

bool Install(Game* game)
{
  constexpr uintmax_t MOST = uintmax_t(2) << 30; // more than that, or more files, isn't one program's folder
  constexpr int MOST_FILES = 20'000;
  std::error_code error;
  const fs::path whole = fs::canonical(game->path, error);
  if (error) return false;
  const bool folder = fs::is_directory(whole, error);
  const fs::path program = folder ? whole / "EBOOT.PBP" : whole;
  const bool alone = !folder && Lower(whole.filename().string()) != "eboot.pbp";
  const fs::path from = program.parent_path(), card = saves::Card() / "PSP/GAME";
  if (from.parent_path() == fs::weakly_canonical(card, error)) return true; // it is there already

  std::vector<fs::path> files, folders;
  uintmax_t size = 0;
  if (!alone)
    for (fs::recursive_directory_iterator i(from, fs::directory_options::skip_permission_denied, error), end; !error && i != end; i.increment(error))
    {
      if (i->is_symlink()) continue;
      const fs::path name = i->path().lexically_relative(from);
      if (i->is_directory()) folders.push_back(name);
      else if (i->is_regular_file()) files.push_back(name), size += i->file_size();
      if (size > MOST || files.size() + folders.size() > MOST_FILES) break;
    }
  if (alone || size > MOST || files.size() + folders.size() > MOST_FILES)
  {
    if (!alone) Log("homebrew: only the program itself, as there is too much beside it");
    files = {program.filename()}, folders.clear();
  }

  // The folder's name, which some programs count on, and the id where another program has that one
  std::string name = alone ? program.stem().string() : from.filename().string();
  if (name.empty() || name[0] == '.') name = game->id;
  fs::path to = card / name;
  std::map<std::string, std::string> known = Installed();
  const auto taken = known.find(name);
  if (taken != known.end() ? taken->second != from.string() : fs::exists(to, error)) name += "-" + game->id, to = card / name;
  if (std::string& source = known[name]; source != from.string() && (from.string() + name).find('\n') == std::string::npos)
  {
    // Whole or not at all: without it nobody knows whose the files on the card are
    source = from.string();
    std::string list;
    for (const auto& [key, value] : known) list += key + '\n' + value + '\n';
    if (!WriteFile(DataFolder() / "homebrew", list.data(), list.size())) Log("error homebrew: the list of it can't be written");
  }

  fs::create_directories(to, error);
  for (const fs::path& each : folders) fs::create_directories(to / each, error);
  for (const fs::path& each : files)
    if (!CopyNewer(from / each, alone ? to / "EBOOT.PBP" : to / each))
    {
      Log("error homebrew: %s can't be copied to %s", (from / each).c_str(), to.c_str());
      return false;
    }
  Log("homebrew: %d files in %s", int(files.size()), to.c_str());
  // The name as it is written there: a folder may have eboot.pbp
  game->path = to / (alone ? fs::path("EBOOT.PBP") : program.lexically_relative(from));
  return true;
}

// A picture that is there already is left alone
bool WritePicture(const fs::path& file, const std::vector<uint8_t>& picture)
{
  const auto there = ReadFile(file, picture.size());
  return (there && *there == picture) || WriteFile(file, picture.data(), picture.size(), false);
}

int PrintGames(const std::string& path, const std::string& icons)
{
  Problem problem;
  const std::vector<Game> games = FindGames(path, &problem);
  std::error_code error;
  // A folder with none of ours in it is nothing wrong
  const bool folder = fs::is_directory(path, error) && !IsGameFolder(path);
  if (games.empty() && !folder) return Fail(problem.code.c_str(), problem.message);
  if (!icons.empty())
  {
    fs::create_directories(icons, error);
    if (error) return Fail("data-folder", "can't write to " + icons);
  }
  Json json;
  json.Open('[');
  for (const Game& game : games)
  {
    json.Open('{').Key("system").Text("psp").Key("path").Text(game.path.string()).Key("name").Text(game.name).Key("id").Text(game.id);
    json.Key("region").Text(game.region).Key("version").Text(game.version);
    for (const auto& [name, picture] : {std::pair("icon", &game.icon), std::pair("background", &game.background)})
    {
      const fs::path file = fs::absolute(icons, error) / (game.id + "." + name + ".png");
      json.Key(name);
      if (!icons.empty() && !picture->empty() && WritePicture(file, *picture)) json.Text(file.string());
      else json.Null();
    }
    json.Close('}');
  }
  json.Close(']').Print();
  return 0;
}

} // namespace pogue
