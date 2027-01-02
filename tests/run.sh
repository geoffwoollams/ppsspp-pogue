#!/bin/bash
# Tests dist/ppsspp-pogue with a small program of its own (tests/program): no games, no window, no sound. About a minute.
# usage: tests/run.sh [PART]...    (files content plays menu errors stuck share window together)
# SLOWER=N gives everything N times as long. What it made stays in build/tests/ to look at.
cd "$(dirname "$0")/.." || exit 1
parts=${*:-files content plays menu errors stuck share window together}
work=$PWD/build/${WORK:-tests} program=${PPSSPP_POGUE:-$PWD/dist/ppsspp-pogue} slower=${SLOWER:-1} failed=0 passed=0
rm -rf "$work"; mkdir -p "$work/games"
# no way to the real desktop, its D-Bus or its speakers, whatever a driver tries
export XDG_RUNTIME_DIR=$work/run; mkdir -m 700 "$XDG_RUNTIME_DIR"
export WAYLAND_DISPLAY=/nonexistent DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent PIPEWIRE_REMOTE=none PULSE_SERVER=unix:/nonexistent ALSA_CONFIG_PATH=/nonexistent
unset DISPLAY XAUTHORITY
# nor to a real controller: only the scripts' own
export SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0xffff/0xffff
# nor to a graphics card: Mesa's software OpenGL
export LIBGL_ALWAYS_SOFTWARE=1 EGL_LOG_LEVEL=fatal LP_NUM_THREADS=${LP_NUM_THREADS:-2}
for each in /usr/share/glvnd/egl_vendor.d/*mesa.json; do [ -e "$each" ] && export __EGL_VENDOR_LIBRARY_FILENAMES=$each; done
tests/program/build.sh build/program.elf && tests/program/build.sh build/update.elf -DUPDATE=1 || exit 1
python3 -I tests/images.py "$work/games" build/program.elf build/update.elf "$work/extras" || exit 1
command -v chdman > /dev/null && chdman createdvd -i "$work/games/Test Program (Europe).iso" -o "$work/games/packed.chd" > /dev/null 2>&1
before=$(cd "$work/games" && find . | sort | xargs -d '\n' stat -c '%n %s %Y' | sha256sum)
has() { [[ " $parts " == *" $1 "* ]]; }
ok() { passed=$((passed + 1)); }
bad() { failed=$((failed + 1)); echo "FAILED: $1"; }
# a value in JSON: json FILE EXPRESSION
json() { python3 -I -c 'import json, sys
d = json.load(open(sys.argv[1]))
print(eval(sys.argv[2]))' "$1" "$2" 2>&1 | tail -1; }
info() { # PATH EXPRESSION EXPECTED
    timeout $((30 * slower)) "$program" info "$work/games/$1" --icons "$work/icons" > "$work/info.json" 2> /dev/null
    local got; got=$(json "$work/info.json" "$2")
    [ "$got" = "$3" ] && ok || bad "info $1: $2 is $got, not $3"
}
mkdir "$work/icons"
if has files; then
info "Test Program (Europe).iso" 'd[0]["name"], d[0]["id"], d[0]["version"], len(d)' "('Test Program', 'TEST00001', '1.02', 1)"
info "Test Program (Europe).iso" '[open(d[0][x], "rb").read(4) for x in ("icon", "background")]' "[b'\\x89PNG', b'\\x89PNG']"
# pictures that are there already aren't written again, and one that is wrong is
echo x > "$work/icons/TEST00001.icon.png"; was=$(stat -c '%i %y' "$work/icons/TEST00001.background.png")
info "Test Program (Europe).iso" '[open(d[0][x], "rb").read(4) for x in ("icon", "background")]' "[b'\\x89PNG', b'\\x89PNG']"
[ "$(stat -c '%i %y' "$work/icons/TEST00001.background.png")" = "$was" ] && ok || bad "a picture was written again"
info packed.cso 'd[0]["id"]' TEST00001
[ -f "$work/games/packed.chd" ] && info packed.chd 'd[0]["id"]' TEST00001
info homebrew 'd[0]["name"], d[0]["id"]' "('Homebrew', 'TEST00002')"
info homebrew/EBOOT.PBP 'd[0]["id"]' TEST00002
info alone.pbp 'd[0]["id"]' TEST00002
info . 'len(d) >= 4' True
for each in psx.pbp:psx-game psx.iso:psx-game cut.iso:damaged half.iso:damaged cut.cso:damaged empty.iso:damaged noise.iso:damaged noise.cso:damaged noise.pbp:damaged noise.chd:damaged \
    other.iso:not-psp text.txt:unsupported-image nothing-here.iso:missing; do
    info "odd/${each%:*}" 'd["error"]["code"]' "${each#*:}"
done
info odd/nothing 'd' '[]'
info alone.pbp 'd[0]["system"]' psp
"$program" settings > "$work/options.json" 2> /dev/null; [ "$(json "$work/options.json" 'len(d) > 5')" = True ] && ok || bad "settings"
"$program" controllers > "$work/controllers.json" 2> /dev/null; [ "$(json "$work/controllers.json" 'type(d).__name__')" = list ] && ok || bad "controllers"
[ "$("$program" version 2> /dev/null | wc -l)" -ge 1 ] && ok || bad "version"
fi

"$program" update now 2> /dev/null; [ $? = 2 ] && ok || bad "update takes nothing else"
mkdir -p "$work/pogue/a/runtime"; cp "$program" "$work/pogue/a/runtime/ppsspp-pogue"
got=$("$work/pogue/a/runtime/ppsspp-pogue" update 2>&1); [ "$? $got" = "1 ppsspp-pogue: this one belongs to Pogue, which updates it" ] && ok || bad "update of Pogue's own copy: $got"
# play NAME PATH EXPECTED-STATUS [OPTION...] < SCRIPT, whose @ is the test's own folder
play() {
    local name=$1 path=$2 status=$3; shift 3
    local dir=$work/$name; mkdir -p "$dir"; sed "s#@#$dir/#g" > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" PPSSPP_POGUE_DATA="${DATA:-$dir/data}" \
        PPSSPP_POGUE_SCRIPT="$dir/script" timeout -k 5 $((60 * slower)) "$program" launch "$path" --windowed "$@" > "$dir/out" 2> "$dir/err"
    local got=$?
    [ $got = "$status" ] && ok || bad "$name: exit status $got, not $status: $(head -3 "$dir/err")"
}
code() { local got; got=$(json "$work/$1/out" 'd["error"]["code"]'); [ "$got" = "$2" ] && ok || bad "$1: code $got, not $2"; }
# the colour in the middle of a PNG, as red green blue
colour() { python3 -I tests/colour.py "$1" 2> /dev/null; }
log() { grep -q "$2" "$work/$1/data/log.txt" && ok || bad "$1: no \"$2\" in log.txt"; }
without() { grep -q "$2" "$work/$1/data/log.txt" && bad "$1: \"$2\" in log.txt" || ok; }
said() { grep -qx "$2" "$work/$1/data/memstick/result.txt" 2> /dev/null && ok || bad "$1: the program didn't say \"$2\": $(tr '\n' ',' < "$work/$1/data/memstick/result.txt" 2> /dev/null)"; }
game="$work/games/Test Program (Europe).iso"
saves="data/memstick/PSP/SAVEDATA/TEST000010000"

# Downloadable content and updates that stay where they are
unchanged=$(cd "$work/extras" && find . | sort | xargs -d '\n' stat -c '%n %s %Y' | sha256sum)
has content && { passed=0 failed=0
listed() { # PATH EXPRESSION EXPECTED [GAME]
    timeout $((30 * slower)) "$program" content list "$work/extras/$1" ${4:+--game "$4"} > "$work/listed.json" 2> /dev/null
    local got; got=$(json "$work/listed.json" "$2")
    [ "$got" = "$3" ] && ok || bad "content list $1: $2 is $got, not $3"
}
all='[(x["kind"], x["title_id"], x["name"], x["whole"], x["fits"], x["why"]) for x in d]'
listed folder "$all" "[('dlc', 'TEST00001', 'More Words', True, 'yes', '')]" "$game"
listed folder/TEST00001 "d[0]['path'].endswith('/folder/TEST00001'), d[0]['fits'], d[0]['size'] > 5000" "(True, 'unknown', True)"
listed words.pkg "$all" "[('dlc', 'TEST00001', 'Packed Words', True, 'yes', '')]" "$game"
listed update.pkg "$all" "[('update', 'TEST00001', 'Update 01.01', True, 'yes', '')]" "$game"
listed newer "$all" "[('update', 'TEST00001', 'Update 01.03', True, 'yes', '')]" "$game"
listed older/PBOOT.PBP "$all" "[('update', 'TEST00001', 'Update 01.00', True, 'no', 'not-newer')]" "$game"
listed other "$all" "[('update', 'TEST00009', 'Update 01.09', True, 'no', 'another-game')]" "$game"
listed alone "$all" "[('dlc', 'TEST00001', 'KEY', True, 'yes', '')]" "$game"
listed cut.pkg "$all" "[('dlc', 'TEST00001', '', False, 'unknown', '')]"
for each in whole-game.pkg another-console.pkg noise.pkg nothing-here ../games; do listed $each 'd' '[]'; done
listed . 'len(d)' 8
"$program" content list "$work/extras" --game "$work/nowhere" > "$work/listed.json" 2> /dev/null; [ "$(json "$work/listed.json" 'd["error"]["code"]')" = missing ] && ok || bad "content for a game that isn't there"
"$program" content nonsense "$work/extras" 2> /dev/null; [ $? = 2 ] && ok || bad "content takes nothing else"
info ../extras '[x["name"] for x in d]' "['Homebrew']"
info ../extras/newer 'd' '[]'
info ../extras/newer/TEST00001/PBOOT.PBP 'd["error"]["code"]' not-psp; info ../extras/words.pkg 'd["error"]["code"]' not-psp
listed folder/TEST00001/PARAM.PBP '[(x["title_id"], x["file"]) for x in d]' "[('TEST00001', 'TEST00001')]"; listed alone/KEY.EDAT '[x["file"] for x in d]' "['KEY.EDAT']"
for each in folder/TEST00001 words.pkg; do
    name=content-${each##*/}
    play "$name" "$game" 0 --content "$work/extras/$each" --content "$work/extras/cut.pkg" --content "$work/nowhere" <<'S'
30 press up
60 shot @1.png
70 save 1
90 load 1
100 press up
130 quit
S
    read -r _ _ blue <<< "$(colour "$work/$name/1.png")"; [ "${blue:-0}" -gt 240 ] && ok || bad "$name isn't read"
    [ "$(head -7 "$work/$name/data/memstick/result.txt" | tr '\n' ' ')" = "content 5000 read 3999 wrong 0 names 2 removed 0 written 0 new 10 " ] && ok || bad "$name: $(tr '\n' ',' < "$work/$name/data/memstick/result.txt")"
    [ "$(tail -7 "$work/$name/data/memstick/result.txt" | head -3 | tr '\n' ' ')" = "content 5000 read 3999 wrong 0 " ] && ok || bad "$name after a state: $(tr '\n' ',' < "$work/$name/data/memstick/result.txt")"
    [ "$(cd "$work/$name/data/memstick/PSP/GAME" && find . -type f)" = ./TEST00001/extra/new.bin ] && ok || bad "$name: more than what the game wrote is on the memory stick"
    log "$name" "nothing at .*nowhere"; log "$name" "left out, as it is damaged"
done
# without the content the state still loads, and the game goes on; and what is on the memory stick comes first
DATA=$work/content-words.pkg/data play content-away "$game" 0 <<'S'
30 load 1
40 press up
70 shot @1.png
80 quit
S
[ -s "$work/content-away/1.png" ] && ok || bad "a state whose content is away"
mkdir -p "$work/first/PSP/GAME/TEST00001/extra" "$work/content-first/data"; echo own > "$work/first/PSP/GAME/TEST00001/extra/WORDS.BIN"; mv "$work/first" "$work/content-first/data/memstick"
play content-first "$game" 0 --content "$work/extras/words.pkg" <<< "30 press up
60 quit"
said content-first "content 4"
# updates: the newest that fits starts instead of the disc's program, with the content of others
play update-newest "$game" 0 --content "$work/extras" <<< "30 press up
60 quit"
said update-newest "update 1"; said update-newest "read 3999"; log update-newest "used where it is: .*/newer/TEST00001"
play update-packed "$game" 0 --content "$work/extras/update.pkg" <<< "30 press square
100 save 1
130 quit"
said update-packed "update 1"; said update-packed "saved 0"
[ -s "$work/update-packed/$saves/DATA.BIN" ] && [ ! -e "$work/update-packed/data/memstick/PSP/GAME/TEST00001/PBOOT.PBP" ] && ok || bad "an update's save, or it was copied"
DATA=$work/update-packed/data play update-away "$game" 0 <<< "30 load 1
60 shot @1.png
70 press triangle
150 quit"
read -r red _ _ <<< "$(colour "$work/update-away/1.png")"; [ "${red:-0}" -gt 240 ] && ok || bad "a state whose update is away"
# one file of its own; and an update that isn't needed, with content beside it
play update-file "$game" 0 --content "$work/extras/newer/TEST00001/PBOOT.PBP" --content "$work/extras/alone/KEY.EDAT" <<< "30 press square
90 quit"
said update-file "update 1"; grep -q 'used where it is: .*KEY.EDAT' "$work/update-file/data/log.txt" && ok || bad "a file of content by itself"
mkdir -p "$work/beside/TEST00001"; cp -r "$work/extras/older/PBOOT.PBP" "$work/extras/folder/TEST00001/extra" "$work/beside/TEST00001"
play update-beside "$game" 0 --content "$work/beside" <<< "30 press up
90 quit"
said update-beside "content 5000"; ! grep -q 'update 1' "$work/update-beside/data/memstick/result.txt" && ok || bad "an update that is no newer was used"
play update-unfit "$game" 0 --content "$work/extras/older" --content "$work/extras/other" <<< "30 press square
100 quit"
grep -q update "$work/update-unfit/data/memstick/result.txt" && bad "an update that doesn't fit was used" || ok
log update-unfit "the game is as new"; log update-unfit "belongs to another game"
echo "$passed $failed" > "$work/content.count"; } > "$work/content.log" 2>&1 &

has plays && { passed=0 failed=0
play starts "$game" 0 --title "A Game" <<'S'
100 shot @1.png
110 save 3
300 shot @2.png
310 load 3
311 shot @3.png
320 press l1
400 shot @4.png
410 press square
520 press r1
S
# the program's screen is red with some green, and more green later; a state goes back; blue once letters have been drawn
read -r red green blue <<< "$(colour "$work/starts/1.png")"; read -r _ later _ <<< "$(colour "$work/starts/2.png")"
read -r _ back _ <<< "$(colour "$work/starts/3.png")"; read -r _ _ letters <<< "$(colour "$work/starts/4.png")"
[ "$red" -gt 240 ] && [ "$blue" -lt 60 ] && [ "$later" -gt "$green" ] && ok || bad "the picture: $red $green $blue, then $later"
[ $((back - green)) -ge -12 ] && [ $((back - green)) -le 12 ] && ok || bad "a loaded state's picture: $back, not about $green"
[ "$letters" -gt 240 ] && ok || bad "the fonts"; said starts "letters 1"; said starts "saved 0"
[ -s "$work/starts/data/states/TEST00001/slot3.state" ] && ok || bad "no state's file"
[ -s "$work/starts/$saves/DATA.BIN" ] && [ -s "$work/starts/$saves/PARAM.SFO" ] && ok || bad "no save"
# what `saves` says is there
PPSSPP_POGUE_DATA=$work/starts/data "$program" saves "$game" > "$work/saves.json" 2> /dev/null
[ "$(json "$work/saves.json" 'd["saves"], d["shared"]')" = "(['memstick/PSP/SAVEDATA/TEST000010000'], False)" ] && ok || bad "saves: $(tr -d '\n' < "$work/saves.json")"
# carrying on in a new start
DATA=$work/starts/data play goes-on "$game" 0 <<< "30 press triangle
120 shot @1.png
130 quit"
read -r _ green blue <<< "$(colour "$work/goes-on/1.png")"; [ "$green" -gt 45 ] && [ "$blue" -gt 240 ] && ok || bad "the save isn't carried on with: $green $blue"
# one that was cut short is as it was before
data=$work/starts/data; mkdir -p "$data/states/TEST00001/saving"
cp -r "$work/starts/$saves" "$data/states/TEST00001/saving/"; echo x > "$work/starts/$saves/DATA.BIN"; rm "$work/starts/$saves/PARAM.SFO"
DATA=$data play cut-short "$game" 0 <<< "30 press triangle
120 shot @1.png
130 quit"
read -r _ _ blue <<< "$(colour "$work/cut-short/1.png")"; [ "$blue" -gt 240 ] && [ ! -e "$data/states/TEST00001/saving/TEST000010000" ] && ok || bad "a save that was cut short isn't put back"
# the graphics chip draws, and a message in all the fonts. The list of its shaders is written once, and again if it is damaged
play message "$game" 0 <<'S'
30 press start
100 shot @1.png
110 press circle
160 quit
S
read -r red green blue <<< "$(colour "$work/message/1.png")"; [ "${green:-0}" -gt 120 ] && [ "${blue:-0}" -gt 60 ] && ok || bad "the message's picture: $red $green $blue"
said message "message 0"
# (a letter that no font has is a question mark, which is narrow)
wide=$(python3 -I tests/colour.py "$work/message/1.png" text); [ "${wide:-0}" -gt 145 ] && [ "$wide" -lt 190 ] && ok || bad "the message's letters: $wide wide"
shaders=$work/message/data/memstick/PSP/SYSTEM/CACHE/TEST00001.glshadercache; list=$(sha256sum < "$shaders"); was=$(stat -c '%i %y' "$shaders")
DATA=$work/message/data play message-again "$game" 0 <<< "30 press start
100 press circle
150 quit"
[ -s "$shaders" ] && [ "$(stat -c '%i %y' "$shaders")" = "$was" ] && ok || bad "the list of shaders was written again"
log message "started in"; grep -q "linked 2 programs" "$work/message/data/log.txt" && ok || bad "the shaders weren't made ready"
echo damaged > "$shaders"
DATA=$work/message/data play message-damaged "$game" 0 <<< "30 press start
100 press circle
150 quit"
[ "$(sha256sum < "$shaders")" = "$list" ] && [ ! -e "$shaders.new" ] && ok || bad "a damaged list of shaders isn't written afresh"
echo "$passed $failed" > "$work/plays.count"; } > "$work/plays.log" 2>&1 &

has menu && { passed=0 failed=0
# Presses are short, as the menu repeats one that is held
play menu "$game" 0 --title "A Game" <<'S'
50 menu
70 press down 1
80 press down 1
90 press down 1
100 press down 1
110 press down 1
120 press cross 2
150 window @menu.png
160 press circle 2
190 quit
S
[ "$(find "$work/menu" -name 'A Game *.png' | wc -l)" = 1 ] && ok || bad "the menu's screenshot"
for f in homebrew alone.pbp packed.cso packed.chd; do
    [ -e "$work/games/$f" ] || continue
    play "kind-$f" "$work/games/$f" 0 <<< "60 shot @1.png
61 quit"
    read -r red _ blue <<< "$(colour "$work/kind-$f/1.png")"; [ "$red" -gt 240 ] && [ "$blue" -lt 60 ] && ok || bad "$f's picture"
done
# what homebrew writes beside itself stays in the data folder, and a new start doesn't take it away
[ -s "$work/kind-homebrew/data/memstick/PSP/GAME/homebrew/EBOOT.PBP" ] && [ -s "$work/kind-alone.pbp/data/memstick/PSP/GAME/alone/EBOOT.PBP" ] && ok || bad "homebrew isn't on the memory card"
echo x > "$work/kind-homebrew/data/memstick/PSP/GAME/homebrew/scores"; was=$(stat -c '%i %y' "$work/kind-homebrew/data/homebrew")
DATA=$work/kind-homebrew/data play again "$work/games/homebrew" 0 <<< "10 quit"
[ "$(stat -c '%i %y' "$work/kind-homebrew/data/homebrew")" = "$was" ] && ok || bad "the list of homebrew was written again"
PPSSPP_POGUE_DATA=$work/kind-homebrew/data "$program" saves "$work/games/homebrew" > "$work/written.json" 2> /dev/null
[ "$(json "$work/written.json" 'd["saves"]')" = "['memstick/PSP/GAME/homebrew/scores']" ] && ok || bad "homebrew's saves: $(tr -d '\n' < "$work/written.json")"
play term "$game" 0 --set show_fps=on --set resolution=2 --set texture_filter=sharp --set picture=sharp --set stretch=on <<< "60 term"
log term "told to end"; log term "2 times the resolution"
# the program jumps to where nothing is
play lost "$game" 1 <<< "30 press select
200 quit"; code lost core-failed
echo "$passed $failed" > "$work/menu.count"; } > "$work/menu.log" 2>&1 &

has errors && { passed=0 failed=0
play crash "$game" 139 <<< "10 crash"; code crash crashed
play psx "$work/games/odd/psx.pbp" 1 <<< "1 quit"; code psx psx-game
play several "$work/games" 1 <<< "1 quit"; code several several-games
play broken-game "$work/games/odd/cut.iso" 1 <<< "1 quit"; code broken-game damaged
play no-program "$work/games/odd/no-program.iso" 1 <<< "1 quit"; code no-program core-failed
play setting "$game" 1 --set resolution=99 <<< "1 quit"; code setting bad-setting
play setting2 "$game" 1 --set nothing=1 <<< "1 quit"; code setting2 bad-setting
play player "$game" 1 --player keyboard=9 <<< "1 quit"; code player bad-player
DATA=/proc/nothing play folder "$game" 1 <<< "1 quit"; code folder data-folder
play option "$game" 2 --nonsense x <<< "1 quit"
mkdir -p "$work/window"
env SDL_VIDEO_DRIVER=nonsense PPSSPP_POGUE_DATA="$work/window/data" timeout $((20 * slower)) "$program" launch "$game" > "$work/window/out" 2> /dev/null; code window no-window
# the same game twice, with the same saves
DATA=$work/twice play twice-1 "$game" 0 <<< "400 quit" &
for ((i = 0; i < 300 * slower; i++)); do grep -qs "^started" "$work/twice/log.txt" && break; sleep 0.1; done
DATA=$work/twice play twice-2 "$game" 1 <<< "1 quit"; code twice-2 already-running; wait $!
# started again while the one before is still ending
DATA=$work/soon play soon-1 "$game" 0 <<< "50 hang end
51 quit" &
for ((i = 0; i < 300 * slower; i++)); do grep -qs "^ended" "$work/soon/log.txt" && break; sleep 0.05; done
DATA=$work/soon play soon-2 "$game" 0 <<< "1 quit"; wait $!
grep -q "was still ending" "$work/soon/log.txt" && ok || bad "soon-2: it didn't wait"
# files of the player's that are broken
mkdir -p "$work/broken/data/states/TEST00001" "$work/broken/$saves"
echo x > "$work/broken/data/states/TEST00001/slot1.state"; echo x > "$work/broken/$saves/PARAM.SFO"; echo x > "$work/broken/$saves/DATA.BIN"
head -c 200000 /dev/urandom > "$work/broken/data/states/TEST00001/slot2.state"
play broken "$game" 0 <<< "10 load 1
20 load 2
30 load 3
40 press triangle
200 shot @1.png
201 quit"
read -r red _ blue <<< "$(colour "$work/broken/1.png")"; [ "$red" -gt 240 ] && [ "$blue" -lt 60 ] && ok || bad "the game goes on after a broken state and save"
# a good state with its middle changed, and one that is cut short
play changed "$game" 0 <<< "30 save 1
40 quit"
state=$work/changed/data/states/TEST00001/slot1.state size=$(stat -c %s "$work/changed/data/states/TEST00001/slot1.state")
head -c $((size / 2)) "$state" > "${state/slot1/slot2}"
python3 -I -c 'import random, sys
data = bytearray(open(sys.argv[1], "rb").read()); random.seed(1)
for _ in range(400): data[random.randrange(len(data) // 20, len(data))] = random.randrange(256)
open(sys.argv[2], "wb").write(data)' "$state" "${state/slot1/slot3}"
play changed "$game" 0 <<< "20 load 2
40 load 3
70 shot @1.png
80 quit"
read -r red _ _ <<< "$(colour "$work/changed/1.png")"; [ "$red" -gt 240 ] && ok || bad "the game goes on after a changed state"
echo "$passed $failed" > "$work/errors.count"; } > "$work/errors.log" 2>&1 &

# The main thread gets stuck, and the game is told to end: it has to be gone in MOST milliseconds, counted from the signal, or
# from the "hang" in the log where the script does what the player does.
# stuck NAME MOST term|script < SCRIPT
stuck() {
    local name=$1 most=$2 how=$3 dir=$work/$1; mkdir -p "$dir"; cat > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" PPSSPP_POGUE_DATA="$dir/data" PPSSPP_POGUE_SCRIPT="$dir/script" \
        "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err" &
    local pid=$! start took got
    for ((i = 0; i < 600 * slower; i++)); do grep -qs "^hang" "$dir/data/log.txt" && break; sleep 0.05; done
    if [ "$how" = term ]; then sleep 0.5; start=${EPOCHREALTIME/./}; kill -TERM $pid; else start=${EPOCHREALTIME/./}; fi
    while kill -0 $pid 2> /dev/null; do [ $(((${EPOCHREALTIME/./} - start) / 1000)) -lt $((30000 * slower)) ] || kill -9 $pid; sleep 0.02; done
    wait $pid; got=$?; took=$(((${EPOCHREALTIME/./} - start) / 1000))
    grep -qs "^hang" "$dir/data/log.txt" || { bad "$name: nothing got stuck"; return; }
    echo "$name: gone after $took ms" >> "$work/times"
    [ $got = 0 ] && [ $took -lt $((most * slower)) ] && echo "$name" >> "$work/in-time" || bad "$name: exit status $got after $took ms"
}
has stuck && { passed=0 failed=0
stuck healthy 1500 term <<< "50 hang picture 1" &
stuck frame 3000 term <<< "50 hang frame" &
stuck picture 3000 term <<< "50 hang picture" &
wait; sleep 0.1
stuck sound 3000 term <<< "50 hang sound" &
stuck ending 3000 script <<< "50 hang end
51 quit" &
stuck button 4500 script <<< "50 later 1 button
50 hang frame" &
wait
log frame "ended by force"
# what is being written when the game is told to end is finished, though the disk takes three seconds
if cc -shared -fPIC tests/slow.c -o "$work/slow.so" -ldl; then
    for each in state save; do
        dir=$work/slow-$each; mkdir -p "$dir"
        [ $each = state ] && echo "50 save 2" > "$dir/script" || echo "50 press square" > "$dir/script"
        env LD_PRELOAD="$work/slow.so" SLOW=$each SLOW_FILE="$dir/slow" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" PPSSPP_POGUE_DATA="$dir/data" \
            PPSSPP_POGUE_SCRIPT="$dir/script" "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err" & pid=$!
        for ((i = 0; i < 600 * slower; i++)); do [ -e "$dir/slow" ] && break; sleep 0.05; done
        sleep 0.2; kill -TERM $pid
        for ((i = 0; i < 300 * slower; i++)); do kill -0 $pid 2> /dev/null || break; sleep 0.1; done
        kill -9 $pid 2> /dev/null; wait $pid; got=$?
        [ -e "$dir/slow" ] && [ $got = 0 ] && ok || bad "slow-$each: exit status $got"
        grep -q "by force" "$dir/data/log.txt" && bad "slow-$each: ended by force" || ok
    done
    [ -s "$work/slow-state/data/states/TEST00001/slot2.state" ] && [ ! -e "$work/slow-state/data/states/TEST00001/slot2.state.new" ] && ok || bad "slow-state: no whole state"
    [ -s "$work/slow-save/$saves/DATA.BIN" ] && [ -s "$work/slow-save/$saves/PARAM.SFO" ] && [ -z "$(ls -A "$work/slow-save/data/states/TEST00001/saving")" ] && ok || bad "slow-save: the save isn't whole"
else bad "tests/slow.c doesn't compile"; fi
# (each of them ran in a shell of its own, which can't count here)
in_time=$(wc -l < "$work/in-time" 2> /dev/null); passed=$((passed + ${in_time:-0})) failed=$((failed + 6 - ${in_time:-0}))
echo "$passed $failed" > "$work/stuck.count"; } > "$work/stuck.log" 2>&1 &
wait # those before are timed

# Several copies share the controllers: three of one model and the keyboard, all used at the same time
model=ff00c23affff0000ffff000000007601
has share && { passed=0 failed=0
share() { # NAME WHAT-IS-HELD [OPTION...]
    local name=$1 want=$2 got; shift 2
    play "$name" "$game" 0 --set ad_hoc=off "$@" <<'S'
pads 3 alike
20 hold 1:cross
20 hold 2:circle
20 hold 3:square
26 held
27 release 1:cross
27 release 2:circle
27 release 3:square
30 unplug 1
40 plug 1
50 hold 1:cross
56 held
57 release 1:cross
60 quit
S
    got=$(sed -n 's/^held: \([0-9a-f]*\) .*/\1/p' "$work/$name/data/log.txt" | tr '\n' ' ')
    [ "$got" = "$want " ] && ok || bad "$name: $got, not $want"
}
share all "e000 4000"
share first "4000 4000" --only-players --player $model=1
share next "2000 0" --only-players --player "$model#2=1"
share nobody "0 0" --only-players
echo "$passed $failed" > "$work/share.count"; } > "$work/share.log" 2>&1 &

# In a window of another program, on an X11 display that nobody sees
has window && { passed=0 failed=0
if ! command -v xvfb-run > /dev/null; then echo "no xvfb-run here: a part of a screen isn't tested"
else
    mkdir "$work/part"
    env SDL_VIDEO_DRIVER=x11 xvfb-run -a -s "-screen 0 1920x1080x24" python3 -I tests/part.py "$program" "$game" "$work/part" "$slower" > "$work/part/said" 2>&1
    grep -v '^[0-9]* [0-9]*$' "$work/part/said"
    read -r passed failed <<< "$(tail -n 1 "$work/part/said")"
    [[ $passed$failed =~ ^[0-9]+$ ]] || passed=0 failed=1
fi
# where libdecor draws the window's frame, and another thread has read the window's first event before it looks
lavapipe=$(ls /usr/share/vulkan/icd.d/lvp*.json 2> /dev/null | head -1)
if ! command -v gamescope > /dev/null || [ -z "$lavapipe" ]; then echo "no gamescope here: a late event isn't tested"
elif ! cc -shared -fPIC tests/late.c -o "$work/late.so" -ldl; then bad "tests/late.c doesn't compile"
else
    mkdir "$work/late"; echo "60 quit" > "$work/late/script"
    env VK_DRIVER_FILES="$lavapipe" SDL_AUDIO_DRIVER=dummy HOME="$work/late" PPSSPP_POGUE_DATA="$work/late/data" PPSSPP_POGUE_SCRIPT="$work/late/script" LATE_FILE="$work/late/late" \
        timeout -k 5 $((60 * slower)) tests/hidden-desktop.sh wayland env LD_PRELOAD="$work/late.so" "$program" launch "$game" --windowed > "$work/late/out" 2> "$work/late/err"
    got=$?; [ $got = 0 ] && ok || bad "late: exit status $got, not 0: $(head -3 "$work/late/err")"
    [ -s "$work/late/late" ] && ok || bad "late: nothing was late"
fi
echo "$passed $failed" > "$work/window.count"; } > "$work/window.log" 2>&1 &
wait

# Consoles beside each other: the program sends all others packets of two sizes and a stream of 200000 bytes, and gets theirs. Two
# computers are two network namespaces.
# one NAME GAME [OPTION...] < SCRIPT. It stays in the group of processes it is started from, by which two started together know each other
one() {
    local dir=$work/$1 path=$work/games/$2; shift 2; mkdir -p "$dir"; sed "s#@#$dir/#g" > "$dir/script"
    env SDL_VIDEO_DRIVER=${DRIVER:-offscreen} SDL_AUDIO_DRIVER=dummy HOME="$dir" PPSSPP_POGUE_DATA="$dir/data" PPSSPP_POGUE_SCRIPT="$dir/script" \
        timeout --foreground -k 5 $((60 * slower)) "$program" launch "$path" --windowed "$@" > "$dir/out" 2> "$dir/err"
    echo $? > "$dir/status"
}
air() { # COMMANDS here, then with `there` on the other computer
    unshare --map-current-user --keep-caps -mn bash -c '
    ip link set lo up
    unshare -n sleep '$((100 * slower))' & other=$!
    while [ "$(readlink /proc/$other/ns/net)" = "$(readlink /proc/self/ns/net)" ]; do sleep 0.02; done
    ip link add here type veth peer name there netns $other; ip addr add 10.9.0.1/${BITS:-24} brd + dev here; ip link set here up
    nsenter -t $other -n bash -c "ip link set lo up; ip addr add 10.9.0.2/${BITS:-24} brd + dev there; ip link set there up"
    [ -z "$BITS" ] || { ip route add 10.9.0.2 dev here; nsenter -t $other -n ip route add 10.9.0.1 dev there; }
    there() { nsenter -t $other -n bash -c "$*"; }
    '"$1"'; kill $other' 2> /dev/null
}
export -f one; export model work program slower LAN_TEST_TAILSCALE=/nonexistent
disc="Test Program (Europe).iso"; export disc
export meets='30 press circle
600 shot @1.png'
one_by_one() { [ "$slower" = 1 ] || wait; }
has together && ( passed=0 failed=0
if ! unshare --map-current-user --keep-caps -mn true 2> /dev/null; then echo "no network namespaces here: playing together isn't tested"
else
# one leaves and comes back; the menu holds nobody up, and no state is loaded in a match
air 'one stays "$disc" <<< "$meets
610 save 1
620 load 1
630 menu
1300 quit" & a=$!
    there "one leaves \"\$disc\" <<< \"\$meets
620 quit\"; one leaves \"\$disc\" <<< \"30 press circle
600 shot @2.png
610 quit\""; wait $a' &
one_by_one
# one crashes; the other one goes on
air 'one survives "$disc" <<< "$meets
1700 shot @2.png
1710 quit" & a=$!
    there "one crashes \"\$disc\" <<< \"\$meets
620 crash\""; wait $a' &
one_by_one
# nothing is broadcast, and one knows the other's address
BITS=32 air 'one named "$disc" --set lan_peers=nowhere.invalid,10.9.0.2 <<< "$meets
610 quit" & a=$!
    there "one called \"\$disc\" <<< \"\$meets
610 quit\""; wait $a' &
one_by_one
wait
# 30 ms each way with some loss
air 'tc qdisc add dev here root netem delay 30ms 8ms loss 2%; nsenter --keep-caps -t $other -n tc qdisc add dev there root netem delay 30ms 8ms loss 2%
    one far-1 "$disc" <<< "$meets
1300 shot @2.png
1310 quit" & a=$!
    there "one far-2 \"\$disc\" <<< \"\$meets
1300 shot @2.png
1310 quit\""; wait $a' &
one_by_one
# three on one computer, and one that has it switched off
air 'for n in 1 2 3; do one "three-$n" "$disc" <<< "$meets
800 shot @2.png
810 quit" & p="$p $!"; done
    one off "$disc" --set ad_hoc=off <<< "$meets
610 quit" & p="$p $!"; wait $p' &
one_by_one
# what comes from strangers does nothing
air 'python3 -I tests/stranger.py $((40 * slower)) > $work/stranger & s=$!
    for n in 1 2; do one "hostile-$n" "$disc" <<< "${meets/30/$((n * 100 - 70))}
800 shot @2.png
810 quit" & p="$p $!"; done; wait $p; kill $s; wait $s' &
one_by_one
# the end is quick, with one there and with none; and a port is there only once the game asks for it
air 'for n in 1 2; do one "ends-$n" "$disc" <<< "$meets
610 term" & p="$p $!"; done; wait $p; one waiting "$disc" <<< "30 press circle
200 term"; one quiet "$disc" <<< "100 quit"' &
one_by_one
# one is stopped for longer than the others wait for it, and goes on
air 'one stopped-1 "$disc" <<< "$meets
2700 shot @2.png
2710 quit" & p=$!
    one stopped-2 "$disc" --title stopped-2 <<< "$meets
1500 shot @2.png
1510 report
1511 quit" & p="$p $!"
    until [ -e "$work/stopped-2/1.png" ] || ! kill -0 $!; do sleep 0.1; done
    it=$(pgrep -nf "[t]itle stopped-2"); kill -STOP $it; sleep 20; kill -CONT $it; wait $p' &
one_by_one
# two copies started together on each of two computers: each pair keeps to itself
if command -v xvfb-run > /dev/null; then
    # with `one` in it, as xvfb-run's shell doesn't pass functions on
    export pairs="$(declare -f one)"'
    export DRIVER=x11 POGUE_WINDOW_PARENT=$(python3 -Ic "
import ctypes as c
x = c.CDLL(\"libX11.so.6\"); x.XOpenDisplay.restype = c.c_void_p; x.XDefaultRootWindow.argtypes = [c.c_void_p]; x.XDefaultRootWindow.restype = c.c_ulong
print(x.XDefaultRootWindow(x.XOpenDisplay(None)))")
    for n in 1 2; do one pair-$0-$n "$disc" <<< "$meets
610 quit" & p="$p $!"; done; wait $p'
    air 'setsid xvfb-run -a bash -c "$pairs" here & a=$!
    there "setsid xvfb-run -a bash -c \"\$pairs\" there"; wait $a' &
fi
wait
ended() { local got; got=$(cat "$work/$1/status" 2> /dev/null); [ "$got" = "$2" ] && ok || bad "$1: exit status $got, not $2"; }
sees() { local blue; read -r _ _ blue <<< "$(colour "$work/$1.png")"; [ "${blue:-0}" -gt 240 ] && ok || bad "$1: not everything has come"; }
for name in stays leaves survives named called three-1 three-2 three-3 hostile-1 hostile-2 ends-1 ends-2; do ended $name 0; sees $name/1; said $name "played, wrong bytes 0"; done
for name in far-1 far-2; do ended $name 0; sees $name/2; said $name "played, wrong bytes 0"; done
for name in off waiting quiet; do ended $name 0; done
ended crashes 139
sees leaves/2; said stays "others 0"; [ "$(grep -cx "others 1" "$work/stays/data/memstick/result.txt")" = 2 ] && ok || bad "stays: the other one hasn't come back"
said survives "others 0"
grep -q "state 1: .*not" "$work/stays/data/log.txt" && ok || bad "stays: a state was loaded in a match"
for name in three-1 three-2 three-3; do said $name "others 2"; done
for name in stopped-1 stopped-2; do ended $name 0; sees $name/2; said $name "played, wrong bytes 0"; done
[ "$(grep -cx "others 1" "$work/stopped-1/data/memstick/result.txt")" = 2 ] && ok || bad "stopped: it hasn't come back"
without off "ad hoc: "; without quiet "ad hoc: port"
if command -v xvfb-run > /dev/null; then
    for name in here-1 here-2 there-1 there-2; do ended pair-$name 0; sees pair-$name/1; said pair-$name "others 1"; grep -q "others 2" "$work/pair-$name/data/memstick/result.txt" && bad "pair-$name: with the other computer" || ok; done
fi
read -r sent _ heard _ _ believed _ < "$work/stranger"
[ "$sent" -gt 1000 ] && [ "$heard" -gt 0 ] && [ "$believed" = 3 ] && ok || bad "strangers: $sent sent, $heard heard, $believed believed"
fi
echo "$passed $failed" > "$work/together.count" ) > "$work/together.log" 2>&1

[ "$(cd "$work/games" && find . | sort | xargs -d '\n' stat -c '%n %s %Y' | sha256sum)" = "$before" ] && ok || bad "something in the games' folders has changed"
[ "$(cd "$work/extras" && find . | sort | xargs -d '\n' stat -c '%n %s %Y' | sha256sum)" = "$unchanged" ] && ok || bad "something in the content's folders has changed"
for each in $parts; do
    [ $each != files ] || continue
    cat "$work/$each.log"
    read -r good wrong < "$work/$each.count" || { good=0 wrong=1; echo "FAILED: part $each didn't end"; }
    passed=$((passed + good)) failed=$((failed + wrong))
done
# Several copies side by side: each made-up controller (pads.c) is for one of them
if ! command -v xvfb-run > /dev/null || ! command -v cc > /dev/null; then echo "no xvfb-run or no C compiler here: whose the controllers are isn't tested"
elif ! cc -shared -fPIC -O1 -o "$work/pads.so" tests/pads.c; then bad "tests/pads.c doesn't compile"
else
    mkdir "$work/players"
    env -u VK_DRIVER_FILES SCREEN=1920x1080 timeout -k 5 $((300 * slower)) tests/hidden-desktop.sh x11 env __GLX_VENDOR_LIBRARY_NAME=mesa LIBGL_ALWAYS_SOFTWARE=1 \
        python3 -I tests/players.py "$program" "$game" "$work/players" "$work/pads.so" > "$work/players.log" 2>&1
    grep -v '^[0-9]* [0-9]*$' "$work/players.log"
    read -r good wrong <<< "$(grep '^[0-9]* [0-9]*$' "$work/players.log" || echo "0 1")"
    passed=$((passed + good)) failed=$((failed + wrong))
fi
# The picture of the window and what the desktop knows it by
mkdir -p "$work/icon"
env -u VK_DRIVER_FILES HOME="$work/icon" XDG_CONFIG_HOME="$work/icon" XDG_CACHE_HOME="$work/icon/cache" SDL_AUDIO_DRIVER=dummy PPSSPP_POGUE_DATA="$work/icon/data" \
    timeout -k 5 $((400 * ${slower:-1})) tests/hidden-desktop.sh x11 python3 -I tests/icon.py "$program" launch "$game" --windowed
case $? in 0) ok ;; 77) echo "(not tried: the window's picture or what the desktop knows it by, which needs an X server with xprop and xwininfo)" ;; *) bad "the window's picture or what the desktop knows it by" ;; esac
echo "$passed passed, $failed failed"
[ $failed = 0 ]
