#include "game.h"

#include "audio.h"
#include "content.h"
#include "core.h"
#include "crash.h"
#include "games.h"
#include "graphics.h"
#include "input.h"
#include "mesh.h"
#include "names.h"
#include "saves.h"
#include "script.h"
#include "settings.h"
#include "states.h"
#include "video.h"
#include "watch.h"

#include <pogue_overlay_sdl3.h>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>

extern const char* PPSSPP_GIT_VERSION; // (git-version.cpp, which PPSSPP makes)

namespace pogue {

namespace {

constexpr uint64_t SECOND = 1'000'000'000;
constexpr uint64_t MOUSE_IDLE = 3000; // milliseconds

std::string s_hang; // for tests: where the main thread gets stuck, as by a mistake in the core or a driver
int s_hang_seconds; // 0: for ever

struct Runner
{
  PogueOverlay* overlay = nullptr;
  PogueOverlaySDL3* helper = nullptr;
  std::string name; // for screenshots
  std::string icon;
  bool running = true, paused = false;
  bool wants_pause = false; // the menu does
  bool menu = true; // there is one
  uint64_t mouse_at = 0;
  bool mouse_hidden = false;

  // Whether the pictures go with the display
  bool vsync = false, vsync_failed = false, vsync_chosen = false;
  uint64_t slow_since = 0;
  uint64_t longest = 0, last_frame = 0; // nanoseconds between two pictures
};
Runner r;

void Crashed(int number, siginfo_t* info, void* context)
{
  crashed::Where(number, info, context);
  if (!watch::Ending()) graphics::TryAnother("its driver crashed");
  StopRunning();
  static const char log[] = "error crashed: the game's program stopped by mistake\n";
  static const char json[] = "{\"error\": {\"code\": \"crashed\", \"message\": \"the emulator stopped by mistake\"}}\n";
  [[maybe_unused]] ssize_t wrote = write(LogFile(), log, sizeof log - 1);
  wrote = write(STDOUT_FILENO, json, sizeof json - 1);
  crashed::Callers();
  std::signal(number, SIG_DFL);
  raise(number);
}

void HandleSignals()
{
  struct sigaction end{};
  end.sa_handler = [](int) { watch::End(); };
  for (const int number : {SIGTERM, SIGINT, SIGHUP}) sigaction(number, &end, nullptr);
  struct sigaction late{};
  late.sa_handler = [](int) { if (!watch::Ending()) graphics::TryAnother("its driver doesn't answer"); };
  sigaction(SIGALRM, &late, nullptr);
  static uint8_t stack[1 << 16];
  const stack_t alternate{stack, 0, sizeof stack};
  sigaltstack(&alternate, nullptr);
  crashed::Ready();
  // PPSSPP puts one of its own before that for SIGSEGV, and passes on what isn't its
  struct sigaction crash{};
  crash.sa_sigaction = Crashed;
  crash.sa_flags = SA_ONSTACK | SA_NODEFER | SA_SIGINFO;
  for (const int number : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) sigaction(number, &crash, nullptr);
}

int StoredVolume()
{
  const std::string& chosen = Get("volume");
  if (chosen != "last") return std::atoi(chosen.c_str());
  const auto text = ReadFile(DataFolder() / "volume", 8);
  return text && !text->empty() ? std::clamp(std::atoi(std::string(text->begin(), text->end()).c_str()), 0, 100) : 100;
}

void SetVolume(int percent)
{
  audio::SetVolume(percent);
  if (Get("volume") != "last") return;
  const std::string text = std::to_string(percent);
  WriteFile(DataFolder() / "volume", text.data(), text.size(), false); // the game would stand still until it is on the disk
}

void ShowSlot(int slot)
{
  const std::lock_guard<std::mutex> lock(video::overlay_lock);
  pogue_overlay_set_slot(r.overlay, slot, states::Time(slot));
}

bool SaveState(int slot)
{
  const uint64_t start = SDL_GetTicks();
  const bool worked = [slot] { const watch::Away away; return states::Save(slot); }();
  Log("state %d: %s in %d ms", slot + 1, worked ? "saved" : "error not saved", int(SDL_GetTicks() - start));
  ShowSlot(slot);
  return worked;
}

bool LoadState(int slot)
{
  if (mesh::InMatch())
  {
    Log("state %d: not loaded during a match", slot + 1);
    return false;
  }
  const uint64_t start = SDL_GetTicks();
  const bool worked = [slot] { const watch::Away away; return states::Load(slot); }();
  Log("state %d: %s in %d ms", slot + 1, worked ? "loaded" : "error not loaded", int(SDL_GetTicks() - start));
  return worked;
}

video::Rect PictureArea()
{
  video::Rect area{};
  pogue_overlay_picture_rect(r.overlay, &area.x, &area.y, &area.width, &area.height);
  return area;
}

bool KeepPicture(const fs::path& path, bool window)
{
  const watch::Away away;
  video::Keep(path, window);
  core::Redraw();
  return video::Kept();
}

bool Screenshot()
{
  const char* folder = SDL_GetUserFolder(SDL_FOLDER_SCREENSHOTS);
  if (!folder) folder = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
  const fs::path in = folder ? fs::path(folder) : DataFolder() / "screenshots";
  std::error_code error;
  fs::create_directories(in, error);
  char time[32];
  const std::time_t now = std::time(nullptr);
  std::strftime(time, sizeof time, " %Y-%m-%d %H-%M-%S", std::localtime(&now));
  std::string name = r.name.substr(0, 200);
  while (!ValidUtf8(name)) name.pop_back();
  for (char& c : name)
    if (c == '/' || uint8_t(c) < ' ') c = '_';
  if (name.empty() || name[0] == '.') name = "PSP" + name;
  fs::path path = in / (name + time + ".png");
  for (int i = 2; fs::exists(path, error); ++i) path = in / (name + time + " " + std::to_string(i) + ".png");
  return KeepPicture(path, false);
}

// Without the lock: these wait for pictures
void DoActions()
{
  std::vector<PogueOverlayAction> actions;
  {
    const std::lock_guard<std::mutex> lock(video::overlay_lock);
    PogueOverlayAction action;
    while (pogue_overlay_sdl3_next_action(r.helper, &action)) actions.push_back(action);
  }
  for (const PogueOverlayAction& action : actions)
  {
    switch (action.type)
    {
      case POGUE_OVERLAY_MENU_OPENED: input::LetGo(); break;
      case POGUE_OVERLAY_MENU_CLOSED: input::TakeUp(); break;
      case POGUE_OVERLAY_SET_PAUSED: r.wants_pause = action.a; break;
      case POGUE_OVERLAY_SAVE_STATE:
      case POGUE_OVERLAY_LOAD_STATE:
      {
        const bool worked = action.type == POGUE_OVERLAY_SAVE_STATE ? SaveState(action.a) : LoadState(action.a);
        const std::lock_guard<std::mutex> lock(video::overlay_lock);
        pogue_overlay_state_result(r.overlay, worked);
        break;
      }
      case POGUE_OVERLAY_SET_VOLUME: SetVolume(action.a); break;
      case POGUE_OVERLAY_SCREENSHOT:
      {
        const bool worked = Screenshot();
        const std::lock_guard<std::mutex> lock(video::overlay_lock);
        pogue_overlay_screenshot_result(r.overlay, worked);
        break;
      }
      case POGUE_OVERLAY_QUIT: r.running = false; break;
      default: break;
    }
  }
}

void DoEvent(const SDL_Event& event)
{
  // Controllers come and go whether or not the menu is open
  if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED) input::Event(event);
  if (!input::Ours(event)) return;
  if (event.type == SDL_EVENT_MOUSE_MOTION)
  {
    r.mouse_at = SDL_GetTicks();
    if (r.mouse_hidden) SDL_ShowCursor(), r.mouse_hidden = false;
  }
  // Another display can have another rate
  if (event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
      event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN)
    r.vsync_failed = r.vsync_chosen = false;
  if (event.type == SDL_EVENT_KEY_DOWN && (event.key.scancode == SDL_SCANCODE_F11 ||
                                           (event.key.scancode == SDL_SCANCODE_RETURN && event.key.mod & SDL_KMOD_ALT)))
  {
    if (!event.key.repeat && !video::Inside()) SDL_SetWindowFullscreen(video::Window(), !(SDL_GetWindowFlags(video::Window()) & SDL_WINDOW_FULLSCREEN));
    return;
  }
  {
    const std::lock_guard<std::mutex> lock(video::overlay_lock);
    if (pogue_overlay_sdl3_event(r.helper, &event)) return;
  }
  if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) r.running = false;
  if (event.type != SDL_EVENT_GAMEPAD_ADDED && event.type != SDL_EVENT_GAMEPAD_REMOVED) input::Event(event);
}

// A display that is slower than the console would slow the game, and a hidden window can be held back, which others in a match
// would have to wait for
void ChooseVsync()
{
  const bool match = mesh::InMatch();
  static bool last_match;
  if (r.vsync_chosen && match == last_match) return;
  r.vsync_chosen = true, last_match = match;
  const double display = video::DisplayRate();
  r.vsync = display > 59.5 && !r.vsync_failed && !match;
  core::SetVsync(r.vsync);
  Log("pace: the display %.3f, %s", display, r.vsync ? "with it" : "by the clock");
}

void MeasurePace()
{
  const uint64_t now = SDL_GetTicksNS();
  // The program was stopped for a while, or the computer slept
  if (r.last_frame && now - r.last_frame > SECOND) r.slow_since = now;
  if (r.last_frame) r.longest = std::max(r.longest, now - r.last_frame);
  r.last_frame = now;
  double console, game;
  core::Speed(&console, &game);
  static const bool shown = On("show_fps");
  if (shown) video::ShowNumber(int(std::lround(game)));
  // The display doesn't keep the rate it said, or a hidden window is held back
  if (!r.vsync || console <= 0 || console > 58.5) r.slow_since = now;
  else if (now - r.slow_since > 3 * SECOND)
  {
    Log("warning pace: %.2f frames a second with the display", console);
    r.vsync_failed = true, r.vsync_chosen = false;
  }
}

void HangHere(const char* place)
{
  if (s_hang != place) return;
  s_hang.clear();
  Log("hang: %s", place);
  const uint64_t until = SDL_GetTicks() + uint64_t(s_hang_seconds) * 1000;
  while (SDL_GetTicks() < until || !s_hang_seconds) {}
}

// For tests: what the player does while the main thread is stuck, and so can't run the script
void DoLater(const std::string& what, double seconds)
{
  static std::string action;
  action = what;
  SDL_AddTimer(Uint32(seconds * 1000), [](void*, SDL_TimerID, Uint32) -> Uint32 {
    SDL_Event event{};
    const SDL_WindowID window = SDL_GetWindowID(video::Window());
    if (action == "close")
    {
      event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
      event.window.windowID = window;
      SDL_PushEvent(&event);
    }
    else if (action == "button")
    {
      int width, height;
      SDL_GetWindowSize(video::Window(), &width, &height);
      for (const bool down : {true, false})
      {
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = window;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = down;
        event.button.x = float(width - 10), event.button.y = 10;
        SDL_PushEvent(&event);
      }
    }
    else if (action == "keys")
      for (const SDL_Scancode code : {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_ESCAPE})
      {
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = window;
        event.key.scancode = code;
        event.key.mod = SDL_KMOD_LSHIFT;
        event.key.down = true;
        SDL_PushEvent(&event);
      }
    return 0;
  }, nullptr);
}

void DoScript(const std::vector<std::string>& words)
{
  const std::string &what = words[0], &value = words.size() > 1 ? words[1] : what;
  const int number = std::atoi(value.c_str());
  if (what == "quit") r.running = false;
  else if (what == "shot") KeepPicture(value, false);
  else if (what == "window")
    KeepPicture(value, true);
  else if (what == "save") SaveState(number - 1);
  else if (what == "load") LoadState(number - 1);
  else if (what == "menu") {
    const std::lock_guard<std::mutex> lock(video::overlay_lock);
    pogue_overlay_open(r.overlay);
  }
  else if (what == "crash") *static_cast<volatile int*>(nullptr) = 0;
  else if (what == "term") raise(SIGTERM);
  else if (what == "hang")
  {
    const int seconds = words.size() > 2 ? std::atoi(words[2].c_str()) : 0;
    if (value == "sound") audio::Hang(), Log("hang: sound");
    else if (value == "picture") video::Hang(seconds);
    else s_hang = value, s_hang_seconds = seconds;
  }
  else if (what == "later" && words.size() > 2) DoLater(words[2], std::atof(value.c_str()));
  else if (what == "held")
  {
    const Pad pad = input::Now();
    const std::lock_guard<std::mutex> lock(video::overlay_lock);
    Log("held: %x %.2f %.2f, %s%s", unsigned(pad.buttons), double(pad.left[0]), double(pad.left[1]), pogue_overlay_has_input(r.overlay) ? "menu" : "game",
        SDL_GetKeyboardFocus() ? "" : ", not in front");
  }
  else if (what == "report")
  {
    const audio::Report sound = audio::Measure();
    double console, game;
    core::Speed(&console, &game);
    Log("report: %.2f frames a second, %.2f of the game, longest %.1f ms; sound waiting %.1f/%.1f/%.1f ms, ran out %d times", console, game,
        double(r.longest) / 1e6, sound.lowest, sound.average, sound.highest, sound.ran_out);
    r.longest = 0;
    mesh::Report();
  }
  else Log("error script: %s?", what.c_str());
}

// The main thread is stuck, and a second one looks at what the player does. All of it is dealt with as ever if the main
// thread comes back, so this only looks for the wish to end
bool WantsOut(uint64_t stuck)
{
  constexpr uint64_t FROZEN = 10'000; // no disk or driver takes that long, so the menu won't open any more
  constexpr uint64_t FOR_MENU = 2'500;
  constexpr float BAR = 32, BUTTON = 46; // the title bar's, before its scale
  static SDL_Event events[256];
  if (SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) return true;
  const bool keyboard = input::HasKeyboard();
  int count = !keyboard ? 0 : SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_MOUSE_BUTTON_UP, SDL_EVENT_MOUSE_BUTTON_UP);
  int width, height;
  SDL_GetWindowSizeInPixels(video::Window(), &width, &height);
  const std::unique_lock<std::mutex> lock(video::overlay_lock, std::try_to_lock);
  if (!lock) count = 0; // the thread that draws is stuck with it
  const float density = SDL_GetWindowPixelDensity(video::Window()), bar = !lock ? 0 : float(pogue_overlay_bar_height(r.overlay));
  for (int i = 0; i < count; ++i)
  {
    const SDL_MouseButtonEvent& button = events[i].button;
    const float x = button.x * density, y = button.y * density;
    if (button.button == SDL_BUTTON_LEFT && x >= float(width) - bar * BUTTON / BAR &&
        pogue_overlay_spot(r.overlay, x, y) == POGUE_OVERLAY_SPOT_BUTTON)
      return true;
  }
  if (!r.menu || stuck < FROZEN) return false;
  // What opens the menu, where quitting is
  const uint64_t now = SDL_GetTicksNS();
  const auto waited = [now](uint64_t at) { return now >= at + FOR_MENU * 1'000'000; };
  count = !keyboard ? 0 : SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
  for (int i = 0; i < count; ++i)
    if (events[i].key.scancode == SDL_SCANCODE_ESCAPE && events[i].key.mod & SDL_KMOD_SHIFT && waited(events[i].key.timestamp)) return true;
  count = SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP);
  std::map<SDL_JoystickID, unsigned> held;
  for (int i = 0; i < count; ++i)
  {
    const SDL_GamepadButtonEvent& button = events[i].gbutton;
    const unsigned bit = button.button == SDL_GAMEPAD_BUTTON_BACK ? 1 : button.button == SDL_GAMEPAD_BUTTON_EAST ? 2 : 0;
    unsigned& now_held = held[button.which];
    now_held = button.down ? now_held | bit : now_held & ~bit;
    if (now_held == 3 && waited(button.timestamp)) return true;
  }
  return false;
}

// What the window and the menu are told. True: the menu has the player's hands
bool Attend()
{
  SDL_Event event;
  if (r.paused)
  {
    // Nothing moves but the menu
    int32_t change;
    {
      const std::lock_guard<std::mutex> lock(video::overlay_lock);
      change = pogue_overlay_next_change(r.overlay);
    }
    if (SDL_WaitEventTimeout(&event, script::Active() ? 15 : change < 0 ? 100 : std::clamp(change, 8, 100))) DoEvent(event);
  }
  while (SDL_PollEvent(&event)) DoEvent(event);
  {
    const std::lock_guard<std::mutex> lock(video::overlay_lock);
    pogue_overlay_sdl3_update(r.helper);
  }
  DoActions();
  const std::lock_guard<std::mutex> lock(video::overlay_lock);
  core::SetArea(PictureArea());
  return pogue_overlay_has_input(r.overlay);
}

// Until the game is closed; false if it can't go on
bool Loop(uint64_t started)
{
  core::State state = core::State::STARTING;
  bool ran = false;
  int frames = 0;
  while (r.running && !watch::Ending())
  {
    if (state == core::State::RUNNING)
    {
      const int now = core::Frames();
      script::Run(r.paused ? 1 : std::clamp(now - frames, 0, 60), DoScript);
      frames = now;
      if (!r.running) break;
    }
    const bool menu = Attend();
    if (!r.running) break;
    if (const bool pause = r.wants_pause && !mesh::InMatch(); pause != r.paused)
    {
      r.paused = pause;
      audio::SetPaused(pause);
    }
    if (!r.mouse_hidden && !menu && SDL_GetTicks() - r.mouse_at > MOUSE_IDLE) SDL_HideCursor(), r.mouse_hidden = true;
    ChooseVsync();
    {
      const watch::Away away;
      HangHere("frame");
      if (state == core::State::STARTING) state = core::Starting();
      else if (r.paused) core::Redraw();
      else state = core::RunFrame(input::Now());
    }
    if (state == core::State::FAILED)
    {
      if (!ran) graphics::TryAnother("the game doesn't start with it");
      return false;
    }
    if (state == core::State::ENDED) break;
    if (state != core::State::RUNNING) continue;
    if (!ran) Log("started in %d ms", int(SDL_GetTicks() - started));
    ran = true;
    graphics::Works();
    if (r.paused) r.last_frame = 0, r.slow_since = SDL_GetTicksNS();
    else MeasurePace();
  }
  return true;
}

void MakeOverlay(const Launch& launch)
{
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  if (!launch.title.empty() || !settings.title) settings.title = r.name.c_str();
  else r.name = settings.title;
  r.menu = settings.menu;
  if (video::Inside()) settings.bar = false;
  settings.log = [](void*, const char* line) { Log("menu: %s", line); };
  r.overlay = pogue_overlay_new(&settings);
  if (settings.icon) r.icon = settings.icon;
}

// What the desktop knows the window by: POGUE_OVERLAY_APP_ID, the name of the game's own desktop entry, else "pogue-game".
// Not Pogue's own, as its entry's picture would then stand for every game
const char* AppId()
{
  const char* given = std::getenv("POGUE_OVERLAY_APP_ID");
  const size_t length = given ? std::strlen(given) : 0;
  const auto fine = [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-' || c == '_'; };
  const bool fits = length && length <= 200 && std::all_of(given, given + length, fine);
  return fits ? given : "pogue-game";
}

void SetIcon()
{
  if (SDL_Surface* icon = r.icon.empty() ? nullptr : SDL_LoadPNG(r.icon.c_str()))
  {
    SDL_SetWindowIcon(video::Window(), icon);
    SDL_DestroySurface(icon);
  }
}

int End(int status)
{
  watch::End(status);
  HangHere("end");
  watch::At("the controllers");
  input::Close();
  watch::At("the sound");
  audio::Close();
  watch::At("the menu");
  video::SetOverlay(nullptr);
  if (r.helper) pogue_overlay_sdl3_detach(r.helper);
  if (r.overlay) pogue_overlay_free(r.overlay);
  watch::At("the window");
  video::Close();
  watch::At("SDL");
  if (!video::Gone()) SDL_Quit();
  return status;
}

} // namespace

int Play(const Launch& launch)
{
  const uint64_t started = SDL_GetTicks();
  std::error_code error;
  const fs::path data = DataFolder();
  Problem problem;
  std::vector<Game> games = FindGames(launch.path, &problem);
  if (games.empty()) return Fail(problem.code.c_str(), problem.message);
  if (games.size() > 1) return Fail("several-games", "there are several games in " + launch.path + ": info gives the path of each");
  Game& game = games[0];
  if (!script::Read()) return Fail("bad-script", "PPSSPP_POGUE_SCRIPT can't be read");
  const fs::path states_folder = data / "states" / game.id;
  for (const fs::path& folder : {states_folder, saves::Card() / "PSP/SAVEDATA"})
  {
    fs::create_directories(folder, error);
    if (error || access(folder.c_str(), W_OK)) return Fail("data-folder", "can't write to " + data.string());
  }
  // It is held until the program is gone, however that ends
  int waited = 0;
  if (!StartRunning(states_folder / "running", &waited)) return Fail("already-running", "the game is running already");
  StartLog(graphics::AnotherTry());
  Log("ppsspp-pogue %s, core %s", PPSSPP_POGUE_VERSION, PPSSPP_GIT_VERSION);
  if (waited) Log("the game was still ending: waited %d ms for it", waited);
  saves::Open(game.id);
  if (game.homebrew && !Install(&game)) return Fail("data-folder", "the game can't be copied to " + DataFolder().string());
  UseContent(launch.content, game);
  r.name = !launch.title.empty() ? launch.title : game.name;

  watch::Start();
  HandleSignals();
  NamesSetup names{};
  const std::string given = Get("player_name"), folder = data.string();
  names.given = given.c_str(), names.folder = folder.c_str(), names.id = uint64_t(getpid()), names.players = 1;
  names.log = [](const char* line) { Log("%s", line); };
  names_start(&names);
  core::Prepare(game.id);
  graphics::Choose();
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  SDL_SetAppMetadata(r.name.c_str(), nullptr, AppId());
  input::Prepare();
  if (!SDL_Init(SDL_INIT_VIDEO)) return Fail("no-window", std::string("no window can be shown: ") + SDL_GetError());
  MakeOverlay(launch);
  if (!video::Open(r.name, launch.windowed, pogue_overlay_sdl3_window_flags(r.overlay)))
  {
    const std::string reason = SDL_GetError();
    graphics::TryAnother(reason.c_str());
    return Fail("no-window", "no window with OpenGL 3.3 can be shown: " + reason), End(1);
  }
  SetIcon();
  r.helper = pogue_overlay_sdl3_attach(r.overlay, video::Window());
  input::Share(r.helper);
  video::SetOverlay(r.overlay);
  graphics::Opened();
  if (!video::Accelerated()) graphics::TryAnother("the processor draws in its place");

  // After the menu, which opens all it finds as it starts, and from here on those it is told of
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) Log("warning controllers: %s", SDL_GetError());
  script::Start();
  input::Open();
  const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(video::Window()));
  int lines = mode ? int(float(mode->h) * mode->pixel_density) : 1080;
  if (video::Inside())
  {
    // As high as the picture is in a part of the screen, which can be narrower than it
    int width;
    SDL_GetWindowSizeInPixels(video::Window(), &width, &lines);
    lines = std::min(lines, width * 272 / 480);
  }
  core::ChooseResolution(lines);
  Log("game: %s, %s, %d times the resolution", game.id.c_str(), game.name.c_str(), core::Resolution());
  audio::Open();
  const int volume = StoredVolume();
  audio::SetVolume(volume);
  states::Open(states_folder);
  {
    const std::lock_guard<std::mutex> menu(video::overlay_lock);
    pogue_overlay_set_state_slots(r.overlay, states::SLOTS);
    pogue_overlay_set_volume(r.overlay, volume);
    pogue_overlay_set_screenshot(r.overlay, true);
    core::SetArea(PictureArea());
  }
  for (int slot = 0; slot < states::SLOTS; ++slot) ShowSlot(slot);
  r.mouse_at = SDL_GetTicks();
  mesh::Prepare(Get("lan_peers"));
  core::Start(game);
  watch::Look(WantsOut);
  const bool good = Loop(started);
  Log(watch::Ending() ? "told to end" : "ended");
  watch::End();
  watch::At("the core");
  core::Stop();
  watch::At("the network");
  mesh::Close();
  if (!good) return Fail("core-failed", "the game can't go on: log.txt says why"), End(1);
  return End(0);
}

} // namespace pogue
