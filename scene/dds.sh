#!/bin/bash
# dds.sh <in.png> <out.dds> [<in.png> <out.dds>...]: PNG to the PS5's picture format (BC7), side by side.
h=$(dirname "$(realpath "$0")"); I=${ANYDEVKIT:?set it to your AnyDevKit folder}/core/AppMeta/IconBuilder; b=${TMPDIR:-/tmp}/blockpit-dds
[ "$b" -nt "$h/dds.cpp" ] || g++ -std=c++20 -O2 -I$I/include "$h/dds.cpp" $I/src/Encoder/*.cpp $I/src/Writer/*.cpp $I/src/Validator/*.cpp -o "$b" || exit 1
while [ $# -ge 2 ]; do convert "$1" -depth 8 RGBA:- | "$b" $(identify -format '%w %h' "$1") "$2" & shift 2; done; wait
