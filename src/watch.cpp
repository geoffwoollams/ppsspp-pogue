#include "watch.h"

#include "common.h"

#include <SDL3/SDL_events.h>

#include <fcntl.h>
#include <semaphore.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>

namespace pogue::watch {

namespace {

constexpr long PATIENCE = 2000;   // milliseconds without any work on the end until it is done by force
constexpr long LONGEST = 7000;    // and with it
constexpr uint64_t STUCK = 1000;  // a frame that takes longer
constexpr long LOOK_EVERY = 100;

sem_t s_wanted;
std::atomic<bool> s_ending;
std::atomic<int> s_status, s_keeping;
std::atomic<const char*> s_at{"the game"};

// Held by the main thread, but for when it is Away
std::mutex s_desktop;
std::atomic<uint64_t> s_away_since; // 0: it isn't
std::atomic<bool (*)(uint64_t)> s_wants_out;

static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free);

uint64_t Now()
{
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return uint64_t(now.tv_sec) * 1000 + uint64_t(now.tv_nsec) / 1'000'000;
}

void Sleep(long milliseconds)
{
  timespec time{milliseconds / 1000, milliseconds % 1000 * 1'000'000};
  while (nanosleep(&time, &time) && errno == EINTR) {}
}

// The main thread may hold any lock there is, malloc's too: only what a signal handler may do from here on
void EndByForce()
{
  static const char log[] = "error ended by force, as this doesn't answer: ";
  const char* const at = s_at;
  [[maybe_unused]] ssize_t wrote = write(LogFile(), log, sizeof log - 1);
  wrote = write(LogFile(), at, std::strlen(at));
  wrote = write(LogFile(), "\n", 1);
  _exit(s_status);
}

// Whether the main thread waits for a disk or a driver, or the program has had one work for it since the last look: a slow one isn't
// a stuck one. The file has the main thread's state in field 3, and all threads' time in the system, in hundredths of a second, in 15
bool InSystem()
{
  static unsigned long before;
  char text[512];
  const int file = open("/proc/self/stat", O_RDONLY | O_CLOEXEC);
  if (file < 0) return false;
  const ssize_t size = read(file, text, sizeof text - 1);
  close(file);
  if (size <= 0) return false;
  text[size] = 0;
  const char* at = std::strrchr(text, ')');
  if (!at || !at[1] || !at[2]) return false;
  const char state = at[2];
  for (int field = 2; at && field < 15; ++field) at = std::strchr(at + 1, ' ');
  unsigned long time = 0;
  if (at)
    for (++at; *at >= '0' && *at <= '9'; ++at) time = time * 10 + (*at - '0');
  const unsigned long worked = time - before;
  before = time;
  return state == 'D' || worked >= LOOK_EVERY / 20;
}

void WaitForEnd()
{
  while (sem_wait(&s_wanted)) {}
  InSystem();
  // (in short steps: time the whole program was stopped for doesn't count)
  for (long all = 0, idle = 0; idle < PATIENCE && all < LONGEST; all += LOOK_EVERY)
  {
    Sleep(LOOK_EVERY);
    const bool works = InSystem();
    idle = works || s_keeping > 0 ? 0 : idle + LOOK_EVERY;
  }
  EndByForce();
}

// A thread of its own too, as reading events can get stuck where the main thread is
void WatchDesktop()
{
  for (;;)
  {
    // One that goes away from now on isn't stuck before this has slept
    const uint64_t since = s_away_since, now = Now(), away = since && now > since ? now - since : 0;
    Sleep(away < STUCK ? long(STUCK - away) : LOOK_EVERY);
    if (!since || s_away_since != since || Now() - since < STUCK || s_ending || !s_desktop.try_lock()) continue;
    // Still the same frame? The events stay where they are, for the main thread if it comes back
    const auto wants_out = s_wants_out.load();
    if (s_away_since == since && wants_out)
    {
      SDL_PumpEvents();
      if (wants_out(Now() - since)) End();
    }
    s_desktop.unlock();
  }
}

} // namespace

void Start()
{
  sem_init(&s_wanted, 0, 0);
  s_desktop.lock();
  // Signals are for the other threads
  sigset_t all, before;
  sigfillset(&all);
  for (const int crash : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) sigdelset(&all, crash);
  pthread_sigmask(SIG_SETMASK, &all, &before);
  std::thread(WaitForEnd).detach();
  std::thread(WatchDesktop).detach();
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
}

void End(int status)
{
  const int error = errno;
  s_status = status;
  s_ending = true;
  StopRunning();
  sem_post(&s_wanted);
  errno = error;
}

void At(const char* what) { s_at = what; }
bool Ending() { return s_ending; }
void Keep(bool begins) { s_keeping += begins ? 1 : -1; }

Away::Away()
{
  s_away_since = Now();
  s_desktop.unlock();
}

Away::~Away()
{
  s_desktop.lock();
  s_away_since = 0;
}

void Look(bool (*wants_out)(uint64_t stuck)) { s_wants_out = wants_out; }

} // namespace pogue::watch
