<p align="center"><img src=".github/ppsspp-pogue.svg" width="128" alt=""></p>

<h1 align="center">ppsspp-pogue</h1>

<p align="center"><i>PSP games for Pogue.</i></p>

Runs PSP games for [Pogue](https://github.com/geoffwoollams/pogue). It is [PPSSPP](https://www.ppsspp.org) without its menus,
settings window and online services. The game opens in a window of its own, with its own name, and the program ends when the game does.

It is one program for 64-bit Linux (glibc 2.35 or later), on x86-64, or on ARM64 (experimental). It needs OpenGL 3.3, in software if
need be, and nothing from a PSP.

## Using it

```
ppsspp-pogue launch "My Game.iso" --set stretch=on
```

It plays `.iso`, `.cso`, `.chd` and `.pbp` files, and folders with an `EBOOT.PBP`. `ppsspp-pogue settings` lists all the settings.

The left stick is the PSP's analogue stick. The menu (save and load state, volume, screenshot, quit) opens with View+B on a controller or
Shift+Esc. F11 or Alt+Enter goes in and out of full screen.

Saved games, states and `log.txt` live in `~/.local/share/ppsspp-pogue/`. Saved games are in `memstick/PSP/SAVEDATA` there, one folder
each, as on a memory stick. Nothing is ever written beside a game.

## Playing together

Games that play between several PSPs beside each other (ad hoc mode) work between computers on a local network or over a VPN such as
Tailscale, and between several copies on one computer. There is nothing to set up: start the same game on all of them, with the same version of
ppsspp-pogue, and choose the game's ad hoc or wireless mode. They find each other. One that isn't found, as over a VPN that doesn't
say who is on it, can be named with `--set lan_peers=ADDRESS`. A firewall has to let UDP ports 47710 to 47717 through.

Playing over the internet (infrastructure mode) isn't supported.

## Licences

ppsspp-pogue's own work is under the GNU General Public License 3.0 or later ([LICENSE](LICENSE)). PPSSPP is under version 2.0 or later,
and the program as a whole under version 3.0. A release has the licences of everything in it in `THIRD-PARTY`, and all the source beside it.

One term is added under section 7(b) of the GPL 3: the attribution **"Based on ppsspp-pogue by Geoff Woollams,
https://github.com/geoffwoollams/ppsspp-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where. It is for ppsspp-pogue's own work, not PPSSPP's.

The source of all it is made from is in `upstream/`, as its authors have it, each under its own licence. Our changes to it are in `patches/`.

In place of the PSP's fonts it has [Noto](https://notofonts.github.io) fonts, under the
[SIL Open Font License](src/assets/font/OFL.txt). No games and no
system software are included. PSP and PlayStation are trademarks of Sony Interactive Entertainment, which has no part in this project.
