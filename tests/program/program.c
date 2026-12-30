// The console's program the tests run. The screen has one colour: red always, green counts, and blue says how it goes.
// Square saves the count, triangle loads it, circle plays with others beside it, L draws a letter, R ends the program,
// up reads its downloadable content, select jumps to where there is nothing, start lets the graphics chip draw, and opens a message until circle closes it.
// What it finds is in ms0:/result.txt.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

// The console's functions: a table of numbers for each library, and room for a jump to each
#define LIBRARY(name) asm(".section .lib.stub,\"a\"\n.word 1f\n.half 0,0x4001\n.byte 5,0\n.half (3f-2f)/4\n.word 2f,4f\n" \
    ".section .rodata.names,\"a\"\n1: .asciz \"" name "\"\n.balign 4\n.section .rodata.numbers,\"a\"\n2:\n.section .stubs,\"ax\"\n4:\n");
#define FUNCTION(name, number) asm(".section .rodata.numbers,\"a\"\n.word " #number "\n.section .stubs,\"ax\"\n.globl " #name "\n.type " #name ",@function\n" #name ":\n.set noreorder\njr $31\nnop\n.set reorder\n");
#define END asm(".section .rodata.numbers,\"a\"\n3:\n.text\n");
LIBRARY("sceDisplay")
FUNCTION(sceDisplaySetMode, 0x0E20F177) FUNCTION(sceDisplaySetFrameBuf, 0x289D82FE) FUNCTION(sceDisplayWaitVblankStart, 0x984C27E7) END
LIBRARY("sceCtrl") FUNCTION(sceCtrlPeekBufferPositive, 0x3A622550) END
LIBRARY("IoFileMgrForUser")
FUNCTION(sceIoOpen, 0x109F50BC) FUNCTION(sceIoWrite, 0x42EC03AC) FUNCTION(sceIoClose, 0x810C4BC3) FUNCTION(sceIoRead, 0x6A638D83)
FUNCTION(sceIoLseek32, 0x68963324) FUNCTION(sceIoRemove, 0xF27A9C51) FUNCTION(sceIoDopen, 0xB29DDF9C) FUNCTION(sceIoDread, 0xE3EB004C)
FUNCTION(sceIoDclose, 0xEB092469) END
LIBRARY("LoadExecForUser") FUNCTION(sceKernelExitGame, 0x05572A5F) END
LIBRARY("ThreadManForUser") FUNCTION(sceKernelDelayThread, 0xCEADEB47) END
LIBRARY("sceUtility")
FUNCTION(sceUtilitySavedataInitStart, 0x50C4CD57) FUNCTION(sceUtilitySavedataGetStatus, 0x8874DBE0) FUNCTION(sceUtilitySavedataUpdate, 0xD4B95FFB)
FUNCTION(sceUtilitySavedataShutdownStart, 0x9790B33C) FUNCTION(sceUtilityMsgDialogInitStart, 0x2AD8E239) FUNCTION(sceUtilityMsgDialogGetStatus, 0x9A1C91D7)
FUNCTION(sceUtilityMsgDialogUpdate, 0x95FC253B) FUNCTION(sceUtilityMsgDialogShutdownStart, 0x67AF3428) END
LIBRARY("sceGe_user") FUNCTION(sceGeListEnQueue, 0xAB49E76A) FUNCTION(sceGeDrawSync, 0xB287BD61) END
LIBRARY("sceNet") FUNCTION(sceNetInit, 0x39AF39A6) FUNCTION(sceNetGetLocalEtherAddr, 0x0BF0A3AE) END
LIBRARY("sceNetAdhocctl")
FUNCTION(sceNetAdhocctlInit, 0xE26F226E) FUNCTION(sceNetAdhocctlConnect, 0x0AD043ED) FUNCTION(sceNetAdhocctlGetState, 0x75ECD386)
FUNCTION(sceNetAdhocctlGetPeerList, 0xE162CB14) END
LIBRARY("sceNetAdhoc")
FUNCTION(sceNetAdhocInit, 0xE1D621D7) FUNCTION(sceNetAdhocPdpCreate, 0x6F92741B) FUNCTION(sceNetAdhocPdpSend, 0xABED3790) FUNCTION(sceNetAdhocPdpRecv, 0xDFE53E03)
FUNCTION(sceNetAdhocPtpOpen, 0x877F6D66) FUNCTION(sceNetAdhocPtpConnect, 0xFC6FC07B) FUNCTION(sceNetAdhocPtpListen, 0xE08BDAC1)
FUNCTION(sceNetAdhocPtpAccept, 0x9DF81198) FUNCTION(sceNetAdhocPtpSend, 0x4DA4C788) FUNCTION(sceNetAdhocPtpRecv, 0x8BEA2B3E) FUNCTION(sceNetAdhocPtpClose, 0x157E6225) END
LIBRARY("sceLibFont")
FUNCTION(sceFontNewLib, 0x67F17ED7) FUNCTION(sceFontOpen, 0xA834319D) FUNCTION(sceFontGetCharInfo, 0xDCC80C2F) FUNCTION(sceFontGetCharGlyphImage, 0x980F4895)
FUNCTION(sceFontGetNumFontList, 0x27F6E642) FUNCTION(sceFontClose, 0x3AEA8CB6) END
int sceDisplaySetMode(int, int, int), sceDisplaySetFrameBuf(void*, int, int, int), sceDisplayWaitVblankStart(void), sceCtrlPeekBufferPositive(void*, int);
int sceIoRead(int, void*, int), sceIoLseek32(int, int, int), sceIoRemove(const char*), sceIoDopen(const char*), sceIoDread(int, void*), sceIoDclose(int);
int sceIoOpen(const char*, int, int), sceIoWrite(int, const void*, int), sceIoClose(int), sceKernelExitGame(void), sceKernelDelayThread(int);
int sceUtilitySavedataInitStart(void*), sceUtilitySavedataGetStatus(void), sceUtilitySavedataUpdate(int), sceUtilitySavedataShutdownStart(void);
int sceUtilityMsgDialogInitStart(void*), sceUtilityMsgDialogGetStatus(void), sceUtilityMsgDialogUpdate(int), sceUtilityMsgDialogShutdownStart(void);
int sceGeListEnQueue(const void*, void*, int, void*), sceGeDrawSync(int);
int sceNetInit(int, int, int, int, int), sceNetGetLocalEtherAddr(void*), sceNetAdhocctlInit(int, int, void*), sceNetAdhocctlConnect(const char*);
int sceNetAdhocctlGetState(int*), sceNetAdhocctlGetPeerList(int*, void*), sceNetAdhocInit(void), sceNetAdhocPdpCreate(void*, int, int, int);
int sceNetAdhocPdpSend(int, void*, int, void*, int, int, int), sceNetAdhocPdpRecv(int, void*, void*, void*, int*, int, int);
int sceNetAdhocPtpOpen(void*, int, void*, int, int, int, int, int), sceNetAdhocPtpConnect(int, int, int), sceNetAdhocPtpListen(void*, int, int, int, int, int, int);
int sceNetAdhocPtpAccept(int, void*, void*, int, int), sceNetAdhocPtpSend(int, void*, int*, int, int), sceNetAdhocPtpRecv(int, void*, int*, int, int), sceNetAdhocPtpClose(int, int);
u32 sceFontNewLib(void*, int*), sceFontOpen(u32, int, int, int*);
int sceFontGetCharInfo(u32, int, void*), sceFontGetCharGlyphImage(u32, int, void*), sceFontGetNumFontList(u32, int*), sceFontClose(u32);

extern char libraries[], libraries_end[];
__attribute__((section(".rodata.sceModuleInfo"), used)) const struct
{
  u16 attributes; u8 version[2]; char name[28]; void *gp, *exports, *exports_end, *imports, *imports_end;
} module = {0, {1, 0}, "test", 0, 0, 0, libraries, libraries_end};

static struct Save
{
  u32 size, language, swap, threads[4], result, rest[4], mode, bind, overwrite;
  char game[16], name[20];
  void* names;
  char file[16];
  void* data; u32 room, length;
  char title[128], save_title[128], detail[1024]; u32 level;
  struct { void* data; u32 room, length, unknown; } pictures[4];
  u32 more[3], infos[3]; u8 key[16]; u32 version, status, lists[3];
} save;
_Static_assert(sizeof(struct Save) == 1536, "the size the console wants");

static u32 count, blue, buttons, before;
static char text[2048];
static int written;
static u32 screens[2][512 * 272] __attribute__((aligned(64)));

static void copy(void* to, const void* from, int size) { for (int i = 0; i < size; ++i) ((u8*)to)[i] = ((const u8*)from)[i]; }
void* memcpy(void* to, const void* from, u32 size) { copy(to, from, size); return to; }
void* memset(void* to, int value, u32 size) { for (u32 i = 0; i < size; ++i) ((volatile u8*)to)[i] = value; return to; }
static void say(const char* what, int value)
{
  char number[12]; int i = 11; u32 rest = value < 0 ? -value : value;
  number[11] = 0;
  do number[--i] = '0' + rest % 10; while (rest /= 10);
  if (value < 0) number[--i] = '-';
  if (written > 1900) return;
  while (*what) text[written++] = *what++;
  text[written++] = ' ';
  while (number[i]) text[written++] = number[i++];
  text[written++] = '\n';
  const int file = sceIoOpen("ms0:/result.txt", 0x602, 0777);
  sceIoWrite(file, text, written);
  sceIoClose(file);
}

static void frame(void)
{
  struct { u32 time, buttons; u8 x, y, rest[6]; } pad;
  u32* screen = screens[count & 1];
  const u32 colour = 0xFF0000FF | (count / 4 % 256) << 8 | blue << 16;
  for (int i = 0; i < 512 * 272; ++i) screen[i] = colour;
  sceDisplaySetFrameBuf(screen, 512, 3, 1);
  sceDisplayWaitVblankStart();
  ++count;
  before = buttons;
  sceCtrlPeekBufferPositive(&pad, 1);
  buttons = pad.buttons;
}

static void saving(int mode)
{
  static u32 data[4];
  memset(&save, 0, sizeof save);
  save.size = sizeof save, save.language = 1, save.swap = 1, save.mode = mode, save.overwrite = 1;
  for (int i = 0; i < 4; ++i) save.threads[i] = 17 + i;
  copy(save.game, "TEST00001", 9), copy(save.name, "0000", 4), copy(save.file, "DATA.BIN", 8);
  copy(save.title, "Test Program", 12), copy(save.save_title, "A count", 7), copy(save.detail, "What the tests saved", 20);
  for (int i = 0; i < 16; ++i) save.key[i] = i + 1;
  data[0] = count, data[1] = ~count;
  save.data = data, save.room = save.length = sizeof data;
  int status = sceUtilitySavedataInitStart(&save);
  if (status) return say("saving can't start", status);
  while ((status = sceUtilitySavedataGetStatus()) != 0)
  {
    if (status == 2) sceUtilitySavedataUpdate(1);
    if (status == 3) sceUtilitySavedataShutdownStart();
    frame();
  }
  say(mode ? "saved" : "loaded", save.result);
  if (!mode && !save.result && data[1] == ~data[0]) count = data[0], blue = 255;
}

// Its downloadable content: 5000 bytes that count by seven, in a folder that has other things too
#define CONTENT "ms0:/PSP/GAME/TEST00001"
static int content;
static void look(void)
{
  static u8 data[8192];
  static struct { u32 mode, attributes, size; u8 rest[76]; char name[256]; void* own; u32 more; } entry __attribute__((aligned(16)));
  if (!content) content = sceIoOpen(CONTENT "/extra/words.bin", 1, 0777);
  say("content", content > 0 ? sceIoLseek32(content, 0, 2) : -1);
  int wrong = 0;
  sceIoLseek32(content, 1001, 0);
  const int got = content > 0 ? sceIoRead(content, data, sizeof data) : -1;
  for (int i = 0; i < got; ++i) wrong += data[i] != (u8)((i + 1001) * 7);
  say("read", got), say("wrong", wrong);
  int names = 0, folder = sceIoDopen(CONTENT);
  while (folder > 0 && memset(&entry, 0, sizeof entry) && sceIoDread(folder, &entry) > 0) names += entry.name[0] != '.';
  if (folder > 0) sceIoDclose(folder);
  say("names", names);
  say("removed", sceIoRemove(CONTENT "/extra/words.bin") >= 0);
  const int file = sceIoOpen(CONTENT "/extra/words.bin", 2, 0777);
  say("written", file >= 0);
  const int new = sceIoOpen(CONTENT "/extra/new.bin", 0x602, 0777);
  say("new", new > 0 ? sceIoWrite(new, data, 10) : -1);
  sceIoClose(new);
  if (got == 3999 && !wrong) blue = 255;
}

// The whole screen in green, drawn by the graphics chip in its own memory, with a message in letters of several languages over it
static void message(void)
{
  static struct { u32 colour; short x, y, z, rest; } corners[2] __attribute__((aligned(16))) = {{0xFF00FF00, 0, 0, 0, 0}, {0xFF00FF00, 480, 272, 0, 0}};
  static u32 list[16] __attribute__((aligned(16)));
  static struct { u32 size, language, swap, threads[4], result, rest[4], error, kind, number; char text[512]; u32 options, button; } window;
  _Static_assert(sizeof window == 580, "the size the console wants");
  static const char text[] = "Aa \xC3\xA9 \xE3\x81\x82 \xE4\xBD\xA0 \xEA\xB0\x80";
  const u32 at = (u32)corners, commands[] = {
    0x9C000000, 0x9D040000 | 512, 0xD2000003, 0xD3000000, 0xD4000000, 0xD5000000 | 271 << 10 | 479, 0x15000000, 0x16000000 | 271 << 10 | 479,
    0x12000000 | 1 << 23 | 2 << 7 | 7 << 2, 0x10000000 | (at >> 8 & 0xF0000), 0x01000000 | (at & 0xFFFFFF), 0x04000000 | 6 << 16 | 2, 0x0F000000, 0x0C000000};
  copy(list, commands, sizeof commands);
  memset(&window, 0, sizeof window);
  window.size = sizeof window, window.language = 1, window.swap = 1, window.kind = 1;
  for (int i = 0; i < 4; ++i) window.threads[i] = 17 + i;
  copy(window.text, text, sizeof text);
  int status = sceUtilityMsgDialogInitStart(&window);
  if (status) return say("no message", status);
  while ((status = sceUtilityMsgDialogGetStatus()) != 0)
  {
    sceGeListEnQueue(list, 0, -1, 0);
    sceGeDrawSync(0);
    if (status == 2) sceUtilityMsgDialogUpdate(1);
    if (status == 3) sceUtilityMsgDialogShutdownStart();
    sceDisplaySetFrameBuf((void*)0x44000000, 512, 3, 1);
    sceDisplayWaitVblankStart();
  }
  say("message", window.result);
}

static u8 heap[4 << 20] __attribute__((aligned(16)));
static u32 used;
static void* take(void* nothing, u32 size) { (void)nothing; if (used > sizeof heap / 2) used = 0; void* at = heap + used; used = (used + size + 15) & ~15; return used <= sizeof heap ? at : 0; }
static void give(void* nothing, void* what) { (void)nothing, (void)what; }
static void letter(void)
{
  static u8 picture[64 * 32];
  void* library[11] = {0, (void*)32, 0, take, give};
  struct { u32 format; int x, y; u16 width, height, line, rest; void* data; } image = {2, 0, 0, 64, 32, 64, 0, picture};
  int error = 1, number = 0, ink = 0;
  u32 info[16];
  const u32 fonts = sceFontNewLib(library, &error);
  number = sceFontGetNumFontList(fonts, &error);
  say("fonts", number);
  const int codes[] = {'A', 0x3042, 0xAC00};
  for (int i = 0; i < number; ++i)
  {
    const u32 font = sceFontOpen(fonts, i, 1, &error);
    if (error) return say("a font can't be opened", error);
    for (int j = i == 0 || i == number - 1 ? 0 : 2; j < 3; ++j)
    {
      ink = 0;
      memset(picture, 0, sizeof picture);
      const int code = i && j == 1 ? codes[2] : j == 2 ? 'A' : codes[j];
      if ((error = sceFontGetCharInfo(font, code, info)) || (error = sceFontGetCharGlyphImage(font, code, &image))) return say("no letter in a font", error);
      for (int k = 0; k < 64 * 32; ++k) ink += picture[k];
      if (ink < 1000 || info[0] < 4 || info[0] > 24 || info[1] < 6 || info[1] > 24) return say("a letter's ink", ink);
    }
    sceFontClose(font);
  }
  say("letters", 1);
  blue = 255;
}

// All send all others numbered packets, large and small, and between each two goes a stream
static void together(void)
{
  struct { u32 next; char name[128]; u8 mac[6]; u16 rest; u32 flags, heard[2]; } peers[8];
  struct { u8 mac[6]; int stream, here, sent, got, bad, started, packets, stop; } others[8];
  struct { int type; char game[9]; u8 rest[3]; } game = {0, "TEST00001", {0}};
  static u8 data[4096];
  u8 mine[8], from[8], asker[8];
  u16 port;
  int state = 0, known = 0, told = 0, listener = -1, longest = 0, accepted = 0, since = 0;
  memset(others, 0, sizeof others);
  sceNetInit(0x20000, 0x20, 0x1000, 0x20, 0x1000), sceNetAdhocInit();
  say("ad hoc", sceNetAdhocctlInit(0x2000, 0x30, &game));
  say("connect", sceNetAdhocctlConnect("TESTS"));
  for (int i = 0; i < 900 && state != 1; ++i) frame(), sceNetAdhocctlGetState(&state);
  sceNetGetLocalEtherAddr(mine);
  const int packets = sceNetAdhocPdpCreate(mine, 1000, 0x10000, 0);
  listener = sceNetAdhocPtpListen(mine, 2000, 0x8000, 200000, 7, 4, 0);
  say("listens", listener > 0);
  say("group", state);
  for (int i = 0;; ++i)
  {
    frame();
    if (buttons & ~before & 0x2000) break;
    int size = sizeof peers;
    if (sceNetAdhocctlGetPeerList(&size, peers) < 0) size = 0;
    const int there = size / (int)sizeof peers[0];
    if (there != told) say("others", told = there);
    // one that has gone starts afresh when it comes back
    for (int k = 0; k < known; ++k)
    {
      int here = 0;
      for (int j = 0; j < there; ++j)
      {
        int l = 0;
        while (l < 6 && others[k].mac[l] == peers[j].mac[l]) ++l;
        here |= l == 6;
      }
      others[k].here = here;
      if (here) continue;
      if (others[k].started) sceNetAdhocPtpClose(others[k].stream, 0);
      others[k].started = others[k].sent = others[k].got = others[k].packets = others[k].stop = 0;
    }
    for (int j = 0; j < there; ++j)
    {
      int k = 0, less = 0;
      for (; k < known; ++k)
      {
        int l = 0;
        while (l < 6 && others[k].mac[l] == peers[j].mac[l]) ++l;
        if (l == 6) break;
      }
      if (k == 8) continue;
      if (k == known) ++known, copy(others[k].mac, peers[j].mac, 6);
      // the packets
      if (i % 4 == 0)
      {
        const int length = i % 64 ? 32 : 3000;
        for (int l = 0; l < length; ++l) data[l] = l * 7;
        if (sceNetAdhocPdpSend(packets, peers[j].mac, 1000, data, length, 0, 1) < 0) ++others[k].bad;
      }
      // the stream: the lower one asks
      for (int l = 0; l < 6 && !less; ++l) less = mine[l] - peers[j].mac[l];
      if (!others[k].started && less < 0)
      {
        others[k].stream = sceNetAdhocPtpOpen(mine, 0, peers[j].mac, 2000, 0x8000, 200000, 7, 0);
        others[k].started = others[k].stream > 0 ? 1 : 0;
      }
      if (others[k].started == 1 && !(sceNetAdhocPtpConnect(others[k].stream, 0, 1))) others[k].started = 2;
    }
    // One may ask before this console was told that it is there: it is kept for some seconds, as nobody asks twice
    if (accepted <= 0) accepted = sceNetAdhocPtpAccept(listener, asker, &port, 0, 1), since = i;
    for (int k = 0; accepted > 0 && k < known; ++k)
    {
      int l = 0;
      while (l < 6 && others[k].mac[l] == asker[l]) ++l;
      if (l < 6 || !others[k].here) continue;
      others[k].stream = accepted, others[k].started = 2, others[k].sent = others[k].got = 0;
      accepted = 0;
    }
    if (accepted > 0 && i - since > 300) sceNetAdhocPtpClose(accepted, 0), accepted = 0;
    int all = known > 0;
    for (int k = 0; k < known; ++k)
    {
      for (int turn = 0; turn < 4 && others[k].started == 2; ++turn)
      {
        int length = 2000;
        for (int l = 0; l < length; ++l) data[l] = (others[k].sent + l) * 13 >> 3;
        if (others[k].sent < 200000 && !sceNetAdhocPtpSend(others[k].stream, data, &length, 0, 1)) others[k].sent += length;
        length = sizeof data;
        if (!sceNetAdhocPtpRecv(others[k].stream, data, &length, 0, 1))
        {
          for (int l = 0; l < length; ++l) others[k].bad += data[l] != (u8)((others[k].got + l) * 13 >> 3);
          others[k].got += length;
        }
      }
    }
    for (;;)
    {
      int length = sizeof data;
      if (sceNetAdhocPdpRecv(packets, from, &port, data, &length, 0, 1)) break;
      if (length > longest) longest = length;
      for (int k = 0; k < known; ++k)
      {
        int l = 0;
        while (l < 6 && others[k].mac[l] == from[l]) ++l;
        if (l < 6) continue;
        ++others[k].packets;
        for (l = 0; l < length; ++l) others[k].bad += data[l] != (u8)(l * 7);
      }
    }
    for (int k = 0; k < known; ++k)
    {
      const int done = others[k].packets >= 60 && others[k].got >= 200000 && others[k].sent >= 200000 && longest == 3000;
      if (done && !others[k].stop) others[k].stop = 1, say("played, wrong bytes", others[k].bad);
      if (!done) all = 0;
    }
    if (all) blue = 255;
  }
}

__attribute__((section(".text.start"))) void start(void)
{
  sceDisplaySetMode(0, 480, 272);
#ifdef UPDATE
  say("update", UPDATE);
#endif
  for (;;)
  {
    frame();
    const u32 pressed = buttons & ~before;
    if (pressed & 0x8000) saving(1);
    if (pressed & 0x1000) saving(0);
    if (pressed & 0x2000) together();
    if (pressed & 0x100) letter();
    if (pressed & 0x10) look();
    if (pressed & 8) message();
    if (pressed & 0x200) sceKernelExitGame();
    if (pressed & 1) ((void (*)(void))0x0BADC0DC)();
  }
}
