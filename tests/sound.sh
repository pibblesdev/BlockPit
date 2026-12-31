#!/bin/bash
# Renders the game's music and effects to build/sound.wav (and a picture of it), and checks memory use and levels. No PS5, no Unreal.
set -e; cd "$(dirname "$0")"; I=../Source/BlockPit; R=../Content/Raw; mkdir -p ../build; M="$R/nightdrive.mp3 $R/coldnight.mp3 $R/calmrelax.mp3"; t=$(mktemp -d); trap 'rm -rf $t' EXIT; W="-std=c++20 -Wall -Wextra -Wshadow -Wno-misleading-indentation -Werror -I$I"
g++ $W -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all sound.cpp -o $t/a & g++ $W -O2 sound.cpp -o $t/b & wait
$t/a $t/a.wav $M > $t/a.txt & p=$!; $t/b ../build/sound.wav $M; wait $p; cat $t/a.txt; cmp $t/a.wav ../build/sound.wav && echo "checked build renders the same"
ffmpeg -loglevel error -y -i ../build/sound.wav -lavfi "showspectrumpic=s=1200x500:scale=log:stop=12000" ../build/sound.png
for r in 2:6:nightdrive 17:2:clear 29:5:cold_night 35:3:calm_relax 39:3:paused; do IFS=: read a d n <<< $r; echo "$n $(ffmpeg -hide_banner -ss $a -t $d -i ../build/sound.wav -af volumedetect -f null - 2>&1 | grep -oE '(mean|max)_volume: [-0-9.]+ dB' | tr '\n' ' ')"; done
