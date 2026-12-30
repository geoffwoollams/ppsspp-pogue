<p align="center"><img src=".github/ppsspp-pogue.svg" width="128" alt=""></p>

<h1 align="center">ppsspp-pogue</h1>

<p align="center"><i>PSP games for Pogue.</i></p>

Runs PSP games for [Pogue](https://github.com/geoffwoollams/pogue), without a launcher or settings window. The game opens in a window of
its own, with its own name, and the program ends when the game does.

It is one program for 64-bit Linux (glibc 2.35 or later) on x86-64. It needs OpenGL 3.3, in software if
need be, and nothing from a PSP.

## Using it

```
ppsspp-pogue launch "My Game.iso" --set stretch=on
```

It plays `.iso`, `.cso`, `.chd` and `.pbp` files, and folders with an `EBOOT.PBP`. The other commands, the keys and the buttons are in
[Using it without Pogue](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Using-it-without-Pogue), and all the settings in
[Settings](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Settings).

Downloadable content and updates are used from where they are, and never changed: `.pkg` files, or folders as in the memory stick's
`PSP/GAME`. Give each with `--content PATH` when a game is started, or a folder with several. `ppsspp-pogue content list PATH` says what
is there, and with `--game GAME` whether it fits that game. In Pogue, drop them on the window.

`ppsspp-pogue update` gets the newest release and puts it in place of this one; saves, states and settings stay. Pogue updates
the copy it has by itself.

The menu (save and load state, volume, screenshot, quit) opens with View+B on a controller or Shift+Esc. F11 or Alt+Enter goes in and out
of full screen.

Games that play between several PSPs beside each other (ad hoc mode) play together by themselves, between copies on one computer, on a local
network, or over a VPN such as Tailscale: choose the game's own ad hoc or wireless mode on each. A firewall has to let UDP ports 47710 to
47717 through. More is in [Playing together](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Playing-together).

Saves, states and `log.txt` live in `~/.local/share/pogue/runnerdata/ppsspp-pogue/`. Nothing is ever written beside a game. When something goes wrong, see
[Troubleshooting](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Troubleshooting).

## Compared to PPSSPP

- Ad hoc play needs no server: copies find each other by themselves, on one computer, a local network or a VPN.
- If a game's save isn't written to its end, the save that was there before is put back.
- What arrives over the network is limited, and nobody can take another console's place by repeating its greeting.
- A damaged description in a game file can't take a large amount of memory.
- The list of shaders is written only when it has changed, and the old one stays until the new one is whole.
- Less is written to the disk, and waiting in the background wakes the processor less often.
- A smaller program, and controllers are found sooner at the start.

## Thanks

Thank you to Henrik Rydgård and the [PPSSPP](https://www.ppsspp.org) project, whose work this is built on. Thanks too to Katharine Chui
for [aemu_postoffice](https://github.com/Kethen/aemu_postoffice), to the developers of [SDL](https://libsdl.org) and [FFmpeg](https://ffmpeg.org), and to
the [Noto](https://notofonts.github.io) project for the fonts.

## Licences

ppsspp-pogue's own work is under the GNU General Public License 3.0 or later ([LICENSE](LICENSE)). PPSSPP is under version 2.0 or later,
and the program as a whole under version 3.0. A release has the licences of everything in it in `THIRD-PARTY`, and all the source beside it.

One term is added under section 7(b) of the GPL 3: the attribution **"Based on ppsspp-pogue by Geoff Woollams,
https://github.com/geoffwoollams/ppsspp-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where. It is for ppsspp-pogue's own work, not PPSSPP's.

The source of all it is made from is in `upstream/`, as its authors have it but without parts that aren't needed, each under its own
licence. Our changes to it are in `patches/`.

In place of the PSP's fonts it has [Noto](https://notofonts.github.io) fonts, under the
[SIL Open Font License](src/assets/font/OFL.txt). No games and no
system software are included. PSP and PlayStation are trademarks of Sony Interactive Entertainment, which has no part in this project.
