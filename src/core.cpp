#include "core.h"

#include "assets.h"
#include "names.h"
#include "saves.h"
#include "settings.h"
#include "watch.h"

#include "Common/CPUDetect.h"
#include "Common/Data/Text/I18n.h"
#include "Common/File/VFS/VFS.h"
#include "Common/GPU/GraphicsContext.h"
#include "Common/GPU/thin3d.h"
#include "Common/Log/LogManager.h"
#include "Common/Math/geom2d.h"
#include "Common/System/Display.h"
#include "Common/Thread/ThreadManager.h"
#include "Common/TimeUtil.h"
#include "Core/Config.h"
#include "Core/Core.h"
#include "Core/CoreParameter.h"
#include "Core/FrameTiming.h"
#include "Core/HLE/sceCtrl.h"
#include "Core/HLE/sceDisplay.h"
#include "Core/HLE/sceUtility.h"
#include "Core/HW/Display.h"
#include "Core/SaveState.h"
#include "Core/System.h"
#include "Core/Util/PathUtil.h"
#include "GPU/Common/PresentationCommon.h"
#include "GPU/GPUCommon.h"

#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>
#include <xxhash.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <thread>

namespace pogue::core {

namespace {

Game s_game;
video::Rect s_area;
int s_scale = 1;
bool s_running;

void HearLog(const LogMessage& message, void*)
{
  // Addresses in games are of no use to anyone here, and some games have thousands of them a second
  static thread_local double since;
  static thread_local int count;
  const double now = time_now_d();
  if (now - since > 1)
  {
    if (count > 100) Log("(%d lines more)", count - 100);
    since = now, count = 0;
  }
  if (++count > 100) return;
  std::string text = message.msg;
  while (!text.empty() && text.back() == '\n') text.pop_back();
  Log("%s%s", message.level == LogLevel::LERROR ? "core error: " : message.level == LogLevel::LWARNING ? "core warning: " : "core: ", text.c_str());
}

struct Language
{
  const char *name, *texts; // as --set has it, and as PPSSPP's file of texts is called
  int console;
};
const Language LANGUAGES[] = {
  {"en", "en_US", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},  {"ja", "ja_JP", PSP_SYSTEMPARAM_LANGUAGE_JAPANESE},
  {"fr", "fr_FR", PSP_SYSTEMPARAM_LANGUAGE_FRENCH},   {"es", "es_ES", PSP_SYSTEMPARAM_LANGUAGE_SPANISH},
  {"de", "de_DE", PSP_SYSTEMPARAM_LANGUAGE_GERMAN},   {"it", "it_IT", PSP_SYSTEMPARAM_LANGUAGE_ITALIAN},
  {"nl", "nl_NL", PSP_SYSTEMPARAM_LANGUAGE_DUTCH},    {"pt", "pt_PT", PSP_SYSTEMPARAM_LANGUAGE_PORTUGUESE},
  {"ru", "ru_RU", PSP_SYSTEMPARAM_LANGUAGE_RUSSIAN},  {"ko", "ko_KR", PSP_SYSTEMPARAM_LANGUAGE_KOREAN},
  {"zh-TW", "zh_TW", PSP_SYSTEMPARAM_LANGUAGE_CHINESE_TRADITIONAL},
  {"zh-CN", "zh_CN", PSP_SYSTEMPARAM_LANGUAGE_CHINESE_SIMPLIFIED},
  // The console has none of these: only its own windows are in them, and games are in the nearest
  {"pt-BR", "pt_BR", PSP_SYSTEMPARAM_LANGUAGE_PORTUGUESE}, {"pl", "pl_PL", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
  {"uk", "uk_UA", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},  {"tr", "tr_TR", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
  {"mi", "mi_NZ", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
  {"id", "id_ID", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},  {"vi", "vi_VN", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
  {"hi", "hi_IN", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},  {"th", "th_TH", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
  {"ar", "ar_AE", PSP_SYSTEMPARAM_LANGUAGE_ENGLISH},
};

const Language& ChooseLanguage()
{
  std::string wanted = Get("language");
  if (wanted == "auto")
  {
    // The menu's, or else the desktop's
    for (const char* name : {"POGUE_OVERLAY_LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"})
      if (const char* value = std::getenv(name); value && *value)
      {
        wanted = value;
        break;
      }
    std::replace(wanted.begin(), wanted.end(), '_', '-');
    wanted = wanted.substr(0, wanted.find_first_of(".@"));
    if (wanted.compare(0, 2, "zh") == 0) wanted = wanted == "zh-TW" || wanted == "zh-HK" || wanted == "zh-MO" || wanted.compare(0, 7, "zh-Hant") == 0 ? "zh-TW" : "zh-CN";
    else if (wanted == "in" || wanted.compare(0, 3, "in-") == 0) wanted = "id";
    else if (wanted != "pt-BR") wanted = wanted.substr(0, wanted.find('-'));
  }
  for (const Language& each : LANGUAGES)
    if (wanted == each.name) return each;
  return LANGUAGES[0];
}

// This console's own number on the air. It stays the same between starts, and a folder that was copied, also to another
// computer, has another
std::string Address()
{
  const fs::path file = DataFolder() / "console";
  auto seed = ReadFile(file, 16);
  if (!seed || seed->size() != 16)
  {
    seed.emplace(16);
    if (getrandom(seed->data(), 16, 0) != 16) return "";
    WriteFile(file, seed->data(), seed->size());
  }
  std::string all(seed->begin(), seed->end());
  std::error_code error;
  all += fs::weakly_canonical(DataFolder(), error).string();
  if (const auto machine = ReadFile("/etc/machine-id", 64)) all.append(machine->begin(), machine->end());
  char host[256] = "";
  gethostname(host, sizeof host - 1);
  all += host;
  const uint64_t hash = XXH3_64bits(all.data(), all.size());
  uint8_t address[6];
  for (int i = 0; i < 6; ++i) address[i] = uint8_t(hash >> (8 * i));
  address[0] = uint8_t((address[0] & 0xFC) | 2); // of nobody's make, and for one
  char text[18];
  std::snprintf(text, sizeof text, "%02x:%02x:%02x:%02x:%02x:%02x", address[0], address[1], address[2], address[3], address[4], address[5]);
  return text;
}

const DisplayLayoutConfig& Layout()
{
  // A line that the window has too much for the console's shape isn't left black
  static DisplayLayoutConfig layout;
  layout = g_Config.GetDisplayLayoutConfig(DeviceOrientation::Landscape);
  const float width = float(s_area.width), height = float(s_area.height);
  if (std::abs(height - width * 272 / 480) < 1.5f || std::abs(width - height * 480 / 272) < 1.5f) layout.bDisplayStretch = true;
  return layout;
}

void UpdateSize()
{
  int width, height;
  SDL_GetWindowSizeInPixels(video::Window(), &width, &height);
  width = std::max(width, 1), height = std::max(height, 1);
  static int last_width, last_height;
  if (width != last_width || height != last_height)
  {
    last_width = width, last_height = height;
    g_display.Recalculate(width, height, 1, 1, 1);
    video::Context()->GetDrawContext()->HandleEvent(Draw::Event::GOT_BACKBUFFER, width, height);
    PSP_CoreParameter().pixelWidth = width;
    PSP_CoreParameter().pixelHeight = height;
    if (s_running && gpu) gpu->NotifyDisplayResized();
  }
  const Bounds bounds(float(s_area.x), float(s_area.y), float(s_area.width), float(s_area.height));
  SetOverrideScreenFrame(&bounds);
  FRect at;
  CalculateDisplayOutputRect(Layout(), &at, 480, 272, FRect{bounds.x, bounds.y, bounds.w, bounds.h}, ROTATION_LOCKED_HORIZONTAL);
  video::SetPicture({int(at.x + 0.5f), int(at.y + 0.5f), int(at.w + 0.5f), int(at.h + 0.5f)});
}

// One picture in the window: of the game, `run` on to its next one first or not, or black where it has none yet
void Picture(bool run)
{
  using namespace Draw;
  UpdateSize();
  DrawContext* draw = video::Context()->GetDrawContext();
  draw->BeginFrame(DebugFlags::NONE);
  const std::lock_guard<std::mutex> lock(g_frameMutex);
  const DisplayLayoutConfig& layout = Layout();
  g_frameTiming.ComputePresentMode(draw, false);
  if (s_running)
  {
    __DisplaySetDisplayLayoutConfig(layout);
    PSP_UpdateDebugStats(false);
    SaveState::Process();
    gpu->BeginHostFrame(layout);
    if (run)
    {
      PSP_RunLoopWhileState();
      if (coreState == CORE_NEXTFRAME) coreState = CORE_RUNNING_CPU;
    }
    gpu->PrepareCopyDisplayToOutput(layout);
    gpu->EndHostFrame();
  }
  draw->BindFramebufferAsRenderTarget(draw->GetPrimarySwapchain(), {RPAction::CLEAR, RPAction::CLEAR, RPAction::CLEAR, 0xFF000000}, "BackBuffer");
  if (s_running) gpu->CopyDisplayToOutput(layout);
  draw->EndFrame();
  g_frameTiming.PostSubmit();
  draw->Present(g_frameTiming.PresentMode());
}

// Has PPSSPP save or load, which it does between two frames and on another thread
bool Finish(bool (*start)(const Path&, SaveState::Callback), const fs::path& path)
{
  int result = -1;
  const auto done = [&result](SaveState::Status status, std::string_view message, std::string_view) {
    result = status != SaveState::Status::FAILURE;
    if (!message.empty()) Log("state: %.*s", int(message.size()), message.data());
  };
  if (!start(Path(path.string()), done)) return false;
  // (It has to be over before `result` is gone)
  while (result < 0)
  {
    Picture(false);
    if (result < 0) SDL_Delay(1);
  }
  return result == 1;
}

} // namespace

void Prepare(const std::string& id)
{
  g_logManager.Init(&g_Config.bEnableLogging);
  g_logManager.SetOutputsEnabled(LogOutput(0));
  g_logManager.SetAllLogLevels(LogLevel::LERROR);
  g_logManager.AddExternalLogCallback(HearLog, nullptr);
  MountAssets();
  g_Config.Init();
  const Path card(saves::Card().string());
  g_Config.memStickDirectory = card;
  g_Config.currentDirectory = card;
  // The console's own system is only what PPSSPP makes up: nothing is ever installed there
  g_Config.nandRootDirectory = Path((DataFolder() / "console-system").string());
  g_Config.Load("", "");
  g_logManager.SetAllLogLevels(LogLevel::LERROR);
  g_Config.bEnableLogging = true;
  g_Config.bAutoUpgradeFirmware = false;
  g_Config.bEnablePlugins = false;
  g_Config.bLoadPlugins = false;
  g_Config.bEnableCheats = false;
  g_Config.bCheckForNewVersion = false;
  g_Config.bDontDownloadInfraJson = true;
  g_Config.bDiscordRichPresence = false;
  g_Config.iAutoLoadSaveState = 0;
  g_Config.iGPUBackend = int(GPUBackend::OPENGL);
  g_Config.iFirmwareVersion = PSP_DEFAULT_FIRMWARE;
  const std::string& filter = Get("texture_filter");
  g_Config.iTexFiltering = filter == "best" ? TEX_FILTER_AUTO_MAX_QUALITY : filter == "smooth" ? TEX_FILTER_FORCE_LINEAR
                         : filter == "sharp" ? TEX_FILTER_FORCE_NEAREST : TEX_FILTER_AUTO;
  for (DisplayLayoutConfig* layout : {&g_Config.displayLayoutLandscape, &g_Config.displayLayoutPortrait})
  {
    layout->iDisplayFilter = Get("picture") == "sharp" ? SCALE_NEAREST : SCALE_LINEAR;
    layout->bDisplayStretch = On("stretch");
    layout->iInternalScreenRotation = ROTATION_LOCKED_HORIZONTAL;
  }
  const Language& language = ChooseLanguage();
  g_Config.iLanguage = language.console;
  g_Config.sLanguageIni = language.texts;
  g_i18nrepo.LoadIni(g_Config.sLanguageIni);
  const bool ad_hoc = On("ad_hoc");
  g_Config.bEnableWlan = ad_hoc;
  g_Config.bEnableAdhocServer = false;
  g_Config.sProAdhocServer = "localhost"; // the others find each other (mesh.cpp)
  g_Config.iAdhocServerRelayMode = int(AdhocServerRelayMode::AlwaysOn);
  g_Config.bEnableUPnP = false;
  g_Config.sMACAddress = Address();
  char name[NAMES_LONGEST + 1];
  names_player(1, name);
  g_Config.sNickName = *name ? name : "Player";
  CreateSysDirectories();
  g_threadManager.Init(cpu_info.num_cores, cpu_info.logical_cpu_count);
}

void ChooseResolution(int lines)
{
  const std::string& chosen = Get("resolution");
  // As many as the display has. A card that is a part of the processor shares its memory, and four times is 1080 lines
  s_scale = chosen != "auto" ? std::atoi(chosen.c_str()) : !video::Accelerated() ? 1 : std::clamp((lines + 271) / 272, 2, video::Shared() ? 4 : 8);
  g_Config.iInternalResolution = s_scale;
}

int Resolution() { return s_scale; }

void Start(const Game& game)
{
  s_game = game;
  Core_SetGraphicsContext(video::Context());
  UpdateSize();
  CoreParameter start{};
  start.cpuCore = CPUCore(g_Config.iCpuCore);
  start.bUseVertexDecoderJit = true;
  start.gpuCore = GPUCORE_GLES;
  start.graphicsContext = video::Context();
  start.enableSound = true;
  start.fileToStart = Path(game.path.string());
  start.loadGameConfigs = false;
  start.updateRecent = false;
  start.renderScaleFactor = s_scale;
  start.renderWidth = 480 * s_scale;
  start.renderHeight = 272 * s_scale;
  start.pixelWidth = g_display.pixel_xres;
  start.pixelHeight = g_display.pixel_yres;
  if (!PSP_InitStart(start)) Log("error the game can't be started");
}

State Starting()
{
  std::string error;
  const BootState state = PSP_InitUpdate(&error);
  if (state == BootState::Booting)
  {
    Picture(false);
    SDL_Delay(5);
    return State::STARTING;
  }
  if (state != BootState::Complete)
  {
    Log("error start: %s", error.c_str());
    return State::FAILED;
  }
  s_running = true;
  coreState = CORE_RUNNING_CPU;
  return State::RUNNING;
}

State RunFrame(const Pad& pad)
{
  constexpr uint32_t ALL = CTRL_SQUARE | CTRL_TRIANGLE | CTRL_CIRCLE | CTRL_CROSS | CTRL_UP | CTRL_DOWN | CTRL_LEFT | CTRL_RIGHT | CTRL_START | CTRL_SELECT |
                           CTRL_LTRIGGER | CTRL_RTRIGGER;
  __CtrlUpdateButtons(pad.buttons & ALL, ~pad.buttons & ALL);
  __CtrlSetAnalogXY(CTRL_STICK_LEFT, pad.left[0], pad.left[1]);
  __CtrlSetAnalogXY(CTRL_STICK_RIGHT, pad.right[0], pad.right[1]);
  Picture(true);
  if (SaveState::PollRestartNeeded())
  {
    // Half of a state was loaded: the game starts again
    Log("error state: it can't be used, and the game starts again");
    s_running = false;
    PSP_Shutdown(true);
    Start(s_game);
    return State::STARTING;
  }
  switch (coreState)
  {
    case CORE_RUNNING_CPU:
    case CORE_NEXTFRAME:
    case CORE_REENTER_DISPATCH: return State::RUNNING;
    case CORE_POWERDOWN: return State::ENDED;
    default: Log("error core: %s", CoreStateToString(coreState)); return State::FAILED;
  }
}

void Redraw() { Picture(false); }

void Stop()
{
  s_running = false;
  if (PSP_GetBootState() == BootState::Booting)
  {
    std::string error;
    while (PSP_InitUpdate(&error) == BootState::Booting)
    {
      Picture(false);
      SDL_Delay(5);
    }
  }
  if (PSP_GetBootState() != BootState::Off) PSP_Shutdown(true);
}

int Frames() { return s_running ? __DisplayGetNumVblanks() : 0; }

void Speed(double* console, double* game)
{
  float frames = 0, pictures = 0, own = 0;
  if (s_running) __DisplayGetFPS(&frames, &pictures, &own);
  *console = double(frames), *game = double(own);
}

void SetVsync(bool on) { g_Config.bVSync = on; }

void SetArea(const video::Rect& area) { s_area = area; }

// It is written beside the old one, and takes its place when it is whole
bool SaveState(const fs::path& path)
{
  const watch::Keeping keeping;
  const fs::path draft = path.string() + ".new";
  std::error_code error;
  if (!Finish([](const Path& to, SaveState::Callback done) { return SaveState::Save(to, -1, done); }, draft))
  {
    fs::remove(draft, error);
    return false;
  }
  // It is on the disk before it takes the old one's place. A slow disk doesn't hold up the pictures
  std::atomic<bool> done{false};
  std::thread sync([&] {
    if (const int file = open(draft.c_str(), O_RDONLY | O_CLOEXEC); file >= 0) fsync(file), close(file);
    done = true;
  });
  while (!done)
  {
    Picture(false);
    if (!done) SDL_Delay(1);
  }
  sync.join();
  fs::rename(draft, path, error);
  return !error;
}

bool LoadState(const fs::path& path)
{
  std::error_code error;
  if (!fs::exists(path, error)) return false;
  return Finish([](const Path& from, SaveState::Callback done) { return SaveState::Load(from, -1, done); }, path);
}

} // namespace pogue::core
