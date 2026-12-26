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

The menu (save and load state, volume, screenshot, quit) opens with View+B on a controller or Shift+Esc. F11 or Alt+Enter goes in and out
of full screen.

Games that play between several PSPs beside each other (ad hoc mode) play together by themselves, between copies on one computer, on a local
network, or over a VPN such as Tailscale: choose the game's own ad hoc or wireless mode on each. A firewall has to let UDP ports 47710 to
47717 through. More is in [Playing together](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Playing-together).

Saves, states and `log.txt` live in `~/.local/share/pogue/runnerdata/ppsspp-pogue/`. Nothing is ever written beside a game. When something goes wrong, see
[Troubleshooting](https://github.com/geoffwoollams/ppsspp-pogue/wiki/Troubleshooting).

## Thanks and licences

ppsspp-pogue is built on [PPSSPP](https://www.ppsspp.org), by Henrik Rydgård and the PPSSPP project, which does the work of being the
console.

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
