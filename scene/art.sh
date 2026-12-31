#!/bin/bash
# Makes the PS5 home screen pictures from art-home.png (rendered by shot.py): pic0 (home, with the logo), pic1 (while starting), pic2 (see-through logo over pic1).
# art.sh <folder for the three PNGs> [logo centre x] [logo centre y]
set -e; cd "$(dirname "$0")"; o=$1; x=${2:-1920}; y=${3:-900}; t=$(mktemp -d); trap 'rm -rf $t' EXIT
convert -size 3840x2160 xc:none -font fonts/Monoton.ttf -pointsize 430 -fill '#40e6ff' -gravity center -annotate +$((x-1920))+$((y-1080)) BLOCKPIT $t/word.png
convert $t/word.png -channel RGB -fill white -colorize 55 +channel $t/core.png
convert $t/word.png -channel A -blur 0x14 -level 0,55% +channel $t/near.png
convert $t/word.png -channel A -blur 0x60 -level 0,60% -evaluate multiply .8 +channel $t/far.png
convert $t/word.png -channel RGB -fill black -colorize 100 +channel -channel A -blur 0x70 -level 0,35% -evaluate multiply .72 +channel $t/shade.png
convert $t/shade.png -colorspace sRGB -type TrueColorAlpha -define png:color-type=6 PNG32:$t/shade2.png
convert PNG32:$t/shade2.png $t/far.png -composite $t/near.png -composite $t/core.png -composite PNG32:$o/pic2.png
convert art-home.png -alpha off $o/pic1.png
convert $o/pic1.png PNG32:$o/pic2.png -composite -alpha off $o/pic0.png
