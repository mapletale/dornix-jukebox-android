#!/bin/bash
# A few records of different formats for the emulator: music.sh FOLDER
set -e
to="$1"
song() { # file, pitch, seconds, title, artist, album, track, more options
  mkdir -p "$(dirname "$to/$1")"
  ffmpeg -v error -y -f lavfi -i "sine=frequency=$2:duration=$3:sample_rate=44100" -af "tremolo=f=2:d=0.8" -ac 2 \
    -metadata title="$4" -metadata artist="$5" -metadata album="$6" -metadata track="$7" -metadata date=1957 "${@:8}" "$to/$1"
}
for i in 1 2 3 4 5 6; do
  song "Anna/Album/0$i.flac" $((200 + i * 40)) 40 "Song number $i" "Anna" "Blue Album" $i
  song "Boris/Пластинка/0$i.mp3" $((300 + i * 40)) 40 "Песня номер $i" "Борис" "Красная пластинка" $i -b:a 192k
done
song "Clara/One/1.m4a" 440 4 "Short one" "Clara" "Clara" 1
song "Clara/One/2.wv" 500 4 "Short two" "Clara" "Clara" 2
song "Dora - Single.opus" 600 5 "Single" "Dora" "" 1
ffmpeg -v error -y -f lavfi -i "mandelbrot=size=600x600" -frames:v 1 "$to/Anna/Album/cover.jpg"
# One file and a CUE sheet
song "Emil/Whole/whole.flac" 350 30 "" "Emil" "Whole" 1
printf 'PERFORMER "Emil"\nTITLE "Whole"\nFILE "whole.flac" WAVE\n  TRACK 01 AUDIO\n    TITLE "First half"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE "Second half"\n    INDEX 01 00:15:00\n' > "$to/Emil/Whole/whole.cue"
