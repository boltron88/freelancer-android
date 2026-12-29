#!/data/data/com.termux/files/usr/bin/env bash
# Regenerates the synthetic MP3-in-WAV host test fixture (no retail audio).
set -euo pipefail
OUT="${1:-$(dirname "$0")/../fixtures/sine440_0.5s_mp3.wav}"
ffmpeg -hide_banner -loglevel error -y \
  -f lavfi -i "sine=frequency=440:duration=0.5:sample_rate=22050,volume=8" \
  -ac 2 -c:a libmp3lame -b:a 64k -f wav "$OUT"
