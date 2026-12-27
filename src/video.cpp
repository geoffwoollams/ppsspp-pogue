#include "video.h"

#include "watch.h"

#include "Common/GPU/GraphicsContext.h"
#include "Common/GPU/OpenGL/GLCommon.h"
#include "Common/GPU/OpenGL/GLFeatures.h"
#include "Common/GPU/OpenGL/GLRenderManager.h"
#include "Common/GPU/thin3d.h"
#include "Common/GPU/thin3d_create.h"
#include "Core/Config.h"
#include "Core/System.h"

#include <pogue_overlay_gl.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <thread>

// SDL's own pointer to the function in libdecor, which draws the window's frame where the desktop doesn't. Null without libdecor
extern "C" int (*WAYLAND_libdecor_dispatch)(struct libdecor*, int timeout);

namespace pogue::video {

std::mutex overlay_lock;

namespace {

int (*s_libdecor_dispatch)(struct libdecor*, int);

// SDL waits here for the window's first event without a time limit. When SDL's thread for the pointer has read that event already,
// libdecor handles it and then waits for another, which doesn't come. SDL looks again each time this returns
int DispatchLibdecor(struct libdecor* context, int timeout)
{
  return s_libdecor_dispatch(context, timeout < 0 ? 50 : timeout);
}

void LimitLibdecor()
{
  if (!WAYLAND_libdecor_dispatch || WAYLAND_libdecor_dispatch == DispatchLibdecor) return;
  s_libdecor_dispatch = WAYLAND_libdecor_dispatch;
  WAYLAND_libdecor_dispatch = DispatchLibdecor;
}

SDL_Window* s_window;
std::string s_card;
bool s_accelerated, s_shared;
PogueOverlay* s_overlay; // under overlay_lock

std::atomic<int> s_number = -1;
std::atomic<int> s_hang = -1;

// What the drawing thread is asked for and tells
std::mutex s_lock;
std::condition_variable s_told;
enum { STARTING, STARTED, FAILED } s_state = STARTING;
std::string s_failure;
Rect s_picture{};
int s_width, s_height;
fs::path s_keep;
bool s_keep_window, s_kept;

class Graphics : public GraphicsContext
{
public:
  void Resize() override {}
  bool NeedsSeparateEmuThread() const override { return true; }
  Draw::DrawContext* GetDrawContext() override { return draw; }
  Draw::DrawContext* draw = nullptr;
  GLRenderManager* manager = nullptr;
};
Graphics s_graphics;
std::thread s_thread;

const char* Parent()
{
  const char* parent = std::getenv("POGUE_WINDOW_PARENT");
  return parent && *parent ? parent : nullptr;
}

struct WindowError // Xlib's XErrorEvent
{
  int type;
  void* display;
  unsigned long id, serial;
  unsigned char code, request, minor;
};
std::atomic<unsigned long> s_inside_as;
std::atomic<bool> s_not_put_in, s_gone;

// The other program is gone, and this window with it: the game ends as if it was told to
void WindowIsGone()
{
  s_gone = true;
  watch::End();
}

int WindowFailed(void*, WindowError* error)
{
  constexpr int BAD_WINDOW = 3, BAD_DRAWABLE = 9;
  const unsigned long ours = s_inside_as;
  if (!ours) s_not_put_in = true;
  else if (error->id == ours && (error->code == BAD_WINDOW || error->code == BAD_DRAWABLE)) WindowIsGone();
  return 0;
}

struct WindowGone // Xlib's XDestroyWindowEvent
{
  int type;
  unsigned long serial;
  int sent;
  void* display;
  unsigned long told, window;
};

// Drawing into a window that is gone needn't fail
bool WindowEvent(void*, XEvent* event)
{
  constexpr int DESTROY_NOTIFY = 17;
  const auto* gone = reinterpret_cast<const WindowGone*>(event);
  if (gone->type == DESTROY_NOTIFY && gone->window == s_inside_as) WindowIsGone();
  return true;
}

// Puts the window into the other program's before it is ever seen
bool EnterParent()
{
  using Id = unsigned long;
  char* end = nullptr;
  const Id parent = std::strtoul(Parent(), &end, 10);
  if (!parent || *end) return SDL_SetError("POGUE_WINDOW_PARENT isn't a window's number: %s", Parent());
  const SDL_PropertiesID all = SDL_GetWindowProperties(s_window);
  void* display = SDL_GetPointerProperty(all, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
  const Id window = Id(SDL_GetNumberProperty(all, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  if (!display) return SDL_SetError("POGUE_WINDOW_PARENT is for X11 only");
  SDL_SharedObject* library = SDL_LoadObject("libX11.so.6"); // SDL has it open too
  const auto find = [&](const char* name) { return library ? SDL_LoadFunction(library, name) : nullptr; };
  using Handler = int (*)(void*, WindowError*);
  const auto handle = reinterpret_cast<Handler (*)(Handler)>(find("XSetErrorHandler"));
  const auto measure = reinterpret_cast<int (*)(void*, Id, Id*, int*, int*, unsigned*, unsigned*, unsigned*, unsigned*)>(find("XGetGeometry"));
  const auto move = reinterpret_cast<int (*)(void*, Id, Id, int, int)>(find("XReparentWindow"));
  const auto sync = reinterpret_cast<int (*)(void*, int)>(find("XSync"));
  if (!handle || !measure || !move || !sync) return SDL_SetError("libX11.so.6 can't be used");
  sync(display, 0);
  handle(WindowFailed);
  Id root;
  int x, y;
  unsigned width, height, border, depth;
  if (!measure(display, parent, &root, &x, &y, &width, &height, &border, &depth)) s_not_put_in = true;
  else move(display, window, parent, 0, 0);
  sync(display, 0);
  if (s_not_put_in) return SDL_SetError("there is no window %lu to be in", parent);
  s_inside_as = window;
  SDL_SetX11EventHook(WindowEvent, nullptr);
  // Its size is only known once it is there
  SDL_ShowWindow(s_window);
  SDL_SyncWindow(s_window);
  SDL_GetWindowSizeInPixels(s_window, &x, &y);
  Log("window: in %lu, %dx%d", parent, x, y);
  return true;
}

bool SavePixels(int x, int y, int width, int height, const fs::path& path)
{
  if (width <= 0 || height <= 0) return false;
  std::vector<uint8_t> pixels(size_t(width) * height * 3), turned(pixels.size());
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glPixelStorei(GL_PACK_ROW_LENGTH, 0);
  glReadPixels(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
  const size_t row = size_t(width) * 3;
  for (int i = 0; i < height; ++i) std::memcpy(&turned[i * row], &pixels[(height - 1 - i) * row], row);
  SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGB24, turned.data(), int(row));
  const bool saved = surface && SDL_SavePNG(surface, path.c_str());
  SDL_DestroySurface(surface);
  return saved;
}

void DrawNumber(const Rect& where, int window_height, int number)
{
  GLint box_before[4];
  GLfloat clear_before[4];
  glGetIntegerv(GL_SCISSOR_BOX, box_before);
  glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_before);
  const GLboolean cut = glIsEnabled(GL_SCISSOR_TEST);
  // Three by five dots each, a bit for each dot from the top left
  static const uint16_t digits[] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
  const std::string text = std::to_string(std::clamp(number, 0, 999));
  const int dot = std::max(where.height / 180, 2);
  const auto box = [&](int x, int y, int width, int height, float light) {
    glScissor(where.x + x, window_height - where.y - y - height, width, height);
    glClearColor(light, light, light, 1);
    glClear(GL_COLOR_BUFFER_BIT);
  };
  glEnable(GL_SCISSOR_TEST);
  box(dot, dot, dot * (int(text.size()) * 4 + 1), dot * 7, 0);
  for (size_t i = 0; i < text.size(); ++i)
    for (int bit = 0; bit < 15; ++bit)
      if (digits[text[i] - '0'] >> (14 - bit) & 1) box(dot * (2 + int(i) * 4 + bit % 3), dot * (2 + bit / 3), dot, dot, 1);
  if (!cut) glDisable(GL_SCISSOR_TEST);
  glScissor(box_before[0], box_before[1], box_before[2], box_before[3]);
  glClearColor(clear_before[0], clear_before[1], clear_before[2], clear_before[3]);
}

// PPSSPP's picture is in the window's back, and what it knows of OpenGL's state has to stay true
void Show(PogueOverlayGL* gl)
{
  std::unique_lock<std::mutex> lock(s_lock);
  const Rect picture = s_picture;
  const int width = s_width, height = s_height;
  const fs::path keep = s_keep;
  const bool window = s_keep_window;
  s_keep.clear();
  lock.unlock();

  GLint frame;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &frame);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  bool kept = false;
  if (!keep.empty() && !window) kept = SavePixels(picture.x, height - picture.y - picture.height, picture.width, picture.height, keep);
  if (const int number = s_number; number >= 0) DrawNumber(picture, height, number);
  {
    const std::lock_guard<std::mutex> menu(overlay_lock);
    if (s_overlay && gl) pogue_overlay_gl_draw(gl, s_overlay, width, height);
  }
  if (!keep.empty() && window) kept = SavePixels(0, 0, width, height, keep);
  if (!keep.empty())
  {
    lock.lock();
    s_kept = kept;
    lock.unlock();
    s_told.notify_all();
  }
  if (const int hang = s_hang.exchange(-1); hang >= 0)
  {
    Log("hang: picture");
    do SDL_Delay(hang ? hang * 1000 : 1000);
    while (!hang);
  }
  SDL_GL_SwapWindow(s_window);
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(frame));
}

SDL_GLContext MakeContext()
{
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  for (const auto& [major, minor] : {std::pair(4, 6), std::pair(4, 3), std::pair(3, 3)})
  {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    if (SDL_GLContext context = SDL_GL_CreateContext(s_window)) return context;
  }
  return nullptr;
}

void Tell(decltype(s_state) state, const std::string& failure = "")
{
  const std::lock_guard<std::mutex> lock(s_lock);
  s_state = state;
  s_failure = failure;
  s_told.notify_all();
}

// The thread that draws: everything of OpenGL is here
void DrawAll(SDL_GLContext context)
{
  if (!SDL_GL_MakeCurrent(s_window, context)) return Tell(FAILED, SDL_GetError());
  glewExperimental = true;
  // GLEW looks for X11's part of OpenGL too, and there is none with Wayland
  if (const GLenum error = glewInit(); error != GLEW_OK && error != GLEW_ERROR_NO_GLX_DISPLAY)
    return Tell(FAILED, reinterpret_cast<const char*>(glewGetErrorString(error)));
  while (glGetError() != GL_NO_ERROR) {}
  s_card = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  s_accelerated = s_card.find("llvmpipe") == s_card.npos && s_card.find("softpipe") == s_card.npos && s_card.find("SWR") == s_card.npos;
  Log("graphics: %s, OpenGL %s, %s", s_card.c_str(), glGetString(GL_VERSION), SDL_GetCurrentVideoDriver());
  SetGLCoreContext(true);
  CheckGLExtensions();
  // Intel's own cards are called Arc, and AMD's that are a part of the processor say so or have no model number
  s_shared = (gl_extensions.gpuVendor == GPU_VENDOR_INTEL && s_card.find("Arc(TM) A") == s_card.npos && s_card.find("Arc(TM) B") == s_card.npos) ||
             (gl_extensions.gpuVendor == GPU_VENDOR_AMD && s_card.find(" RX ") == s_card.npos && s_card.find(" Pro W") == s_card.npos);
  PogueOverlayGL* gl = pogue_overlay_gl_new(reinterpret_cast<PogueOverlayGLFunction (*)(const char*)>(SDL_GL_GetProcAddress));
  s_graphics.draw = Draw::T3DCreateGLContext(true);
  s_graphics.manager = reinterpret_cast<GLRenderManager*>(s_graphics.draw->GetNativeObject(Draw::NativeObject::RENDER_MANAGER));
  s_graphics.manager->SetInflightFrames(g_Config.iInflightFrames);
  SetGPUBackend(GPUBackend::OPENGL);
  if (!s_graphics.draw->CreatePresets()) return Tell(FAILED, "the first shaders can't be made");
  s_graphics.manager->SetSwapFunction([gl] { Show(gl); });
  s_graphics.manager->SetSwapIntervalFunction([](int frames) {
    if (!SDL_GL_SetSwapInterval(frames)) Log("warning vsync: %s", SDL_GetError());
  });
  SDL_GL_SetSwapInterval(0);
  s_graphics.manager->ThreadStart(s_graphics.draw);
  Tell(STARTED);
  while (s_graphics.manager->ThreadFrame()) {}
  s_graphics.manager->ThreadEnd();
  delete s_graphics.draw;
  s_graphics.draw = nullptr;
  if (gl) pogue_overlay_gl_free(gl);
  SDL_GL_MakeCurrent(s_window, nullptr);
}

SDL_GLContext s_context;

} // namespace

bool Open(const std::string& title, bool windowed, SDL_WindowFlags flags)
{
  LimitLibdecor();
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  // Two thirds of the display, where 720 lines are too few or too many
  int height = 720;
  SDL_Rect display;
  if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &display)) height = std::clamp(display.h * 2 / 3, 272, 1440);
  s_window = SDL_CreateWindow(title.c_str(), height * 480 / 272, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                              (Inside() ? SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS : windowed ? 0 : SDL_WINDOW_FULLSCREEN) | flags);
  if (!s_window) return false;
  if (Inside() && !EnterParent())
  {
    Close();
    return false;
  }
  SDL_GetWindowSizeInPixels(s_window, &s_width, &s_height);
  s_context = MakeContext();
  if (!s_context)
  {
    Close();
    return false;
  }
  SDL_GL_MakeCurrent(s_window, nullptr);
  s_thread = std::thread(DrawAll, s_context);
  std::unique_lock<std::mutex> lock(s_lock);
  s_told.wait(lock, [] { return s_state != STARTING; });
  const std::string failure = s_failure;
  const bool good = s_state == STARTED;
  lock.unlock();
  if (good) return true;
  Close();
  return SDL_SetError("%s", failure.c_str());
}

void Close()
{
  if (s_thread.joinable())
  {
    if (s_state == STARTED) s_graphics.manager->NotifyEmuThreadExit();
    s_thread.join();
  }
  if (s_context) SDL_GL_DestroyContext(s_context);
  // (SDL would wait for ever for word that it is hidden)
  if (s_window && !s_gone) SDL_DestroyWindow(s_window);
  s_context = nullptr, s_window = nullptr;
}

SDL_Window* Window() { return s_window; }
bool Inside() { return Parent(); }
bool Gone() { return s_gone; }
bool Accelerated() { return s_accelerated; }
const std::string& Card() { return s_card; }
bool Shared() { return s_shared; }
GraphicsContext* Context() { return &s_graphics; }

void SetOverlay(PogueOverlay* overlay)
{
  const std::lock_guard<std::mutex> lock(overlay_lock);
  s_overlay = overlay;
}

void ShowNumber(int number) { s_number = number; }
void Hang(int seconds) { s_hang = seconds; }

void SetPicture(const Rect& where)
{
  int width, height;
  SDL_GetWindowSizeInPixels(s_window, &width, &height);
  const std::lock_guard<std::mutex> lock(s_lock);
  s_picture = where;
  s_width = width, s_height = height;
}

void Keep(const fs::path& path, bool window)
{
  const std::lock_guard<std::mutex> lock(s_lock);
  s_keep = path;
  s_keep_window = window;
  s_kept = false;
}

bool Kept()
{
  std::unique_lock<std::mutex> lock(s_lock);
  s_told.wait_for(lock, std::chrono::seconds(1), [] { return s_keep.empty() && s_kept; });
  return s_kept;
}

double DisplayRate()
{
  const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(s_window));
  return mode ? mode->refresh_rate : 0;
}

} // namespace pogue::video
