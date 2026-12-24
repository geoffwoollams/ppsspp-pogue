#include "settings.h"

#include "names.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace pogue {

namespace {

struct Setting
{
  const char* name;
  const char* fallback;
  std::vector<const char*> values; // empty: a number from `least` to `most`, or any text if those are both 0, or a name if `most` is less
  int least, most;
  const char* about;
};

const std::vector<const char*> SWITCH = {"on", "off"};

const Setting SETTINGS[] = {
  {"resolution", "auto", {"auto", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"}, 0, 0,
   "Times the console's resolution games are drawn at; auto goes by the graphics card and the display"},
  {"texture_filter", "auto", {"auto", "best", "smooth", "sharp"}, 0, 0,
   "auto: as the game wants it; best: that and finer from afar; smooth and sharp: all of them"},
  {"picture", "smooth", {"smooth", "sharp"}, 0, 0, "How the picture is made larger"},
  {"stretch", "off", SWITCH, 0, 0, "The picture fills the window, whatever its shape"},
  {"right_stick", "off", {"off", "buttons", "direction_pad", "shoulders"}, 0, 0,
   "What the right stick presses, as the console has none: the four buttons, the direction pad, or L and R to its left and right"},
  {"language", "auto", {"auto", "ja", "en", "fr", "es", "de", "it", "nl", "pt", "ru", "ko", "zh-TW", "zh-CN"}, 0, 0,
   "The console's language; auto: the desktop's. Games without it are in English"},
  {"ad_hoc", "on", SWITCH, 0, 0, "Games that could play with consoles near them find others on the networks this computer is on, VPNs too"},
  {"lan_peers", "", {}, 0, 0, "Where else to look for them: addresses or names, separated by commas"},
  {"player_name", "", {}, 0, -1,
   "The player's name, for games that take one from the console: up to 15 letters without accents, digits and single spaces, "
   "a letter first. Without it a word is drawn from a list and kept"},
  {"show_fps", "off", SWITCH, 0, 0, "Frames a second in a corner of the picture"},
  {"volume", "last", {}, 0, 100, "0 to 100; without it, as it was last time"},
  {"graphics_card", "auto", {"auto", "fast", "saving"}, 0, 0, "With two of them: the fast one, or the one that saves power; auto: the fast one"},
};

std::map<std::string, std::string> g_set;

const Setting* Find(const std::string& name)
{
  for (const Setting& setting : SETTINGS)
    if (name == setting.name) return &setting;
  return nullptr;
}

} // namespace

std::string Set(const std::string& text)
{
  const size_t equals = text.find('=');
  if (equals == text.npos) return "--set takes NAME=VALUE, not " + text;
  const std::string name = text.substr(0, equals), value = text.substr(equals + 1);
  const Setting* setting = Find(name);
  if (!setting) return "there is no setting " + name;
  if (!setting->values.empty())
  {
    if (std::none_of(setting->values.begin(), setting->values.end(), [&](const char* v) { return value == v; }))
      return name + " can't be " + value;
  }
  else if (setting->most < 0)
  {
    if (!value.empty() && !names_valid(value.c_str())) return name + " can't be " + value;
  }
  else if (!setting->most)
  {
    if (value.size() > 2000 || std::any_of(value.begin(), value.end(), [](unsigned char c) { return c < ' ' || c > '~'; })) return name + " can't be that";
  }
  else if (value.empty() || value.size() > 3 || value.find_first_not_of("0123456789") != value.npos ||
           std::atoi(value.c_str()) < setting->least || std::atoi(value.c_str()) > setting->most)
    return name + " can't be " + value;
  g_set[name] = value;
  return {};
}

const std::string& Get(const std::string& name)
{
  const auto it = g_set.find(name);
  if (it == g_set.end()) return g_set[name] = Find(name)->fallback;
  return it->second;
}

bool On(const std::string& name) { return Get(name) == "on"; }

int PrintSettings()
{
  Json json;
  json.Open('[');
  for (const Setting& setting : SETTINGS)
  {
    json.Open('{').Key("name").Text(setting.name).Key("default").Text(setting.fallback);
    if (setting.values.empty() && setting.most <= 0) json.Key("text").Bool(true);
    else if (setting.values.empty()) json.Key("least").Number(setting.least).Key("most").Number(setting.most);
    else
    {
      json.Key("values").Open('[');
      for (const char* value : setting.values) json.Text(value);
      json.Close(']');
    }
    json.Key("about").Text(setting.about).Close('}');
  }
  // Not for --set: a program that lists it takes this option of launch
  json.Open('{').Key("name").Text("--only-players").Key("default").Text("off").Key("option").Bool(true);
  json.Key("about").Text("Devices that --player doesn't name are ignored, the keyboard and mouse included").Close('}');
  json.Close(']').Print();
  return 0;
}

} // namespace pogue
