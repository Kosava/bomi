#!/usr/bin/env bash
# Run from repository root in a graphical session.
set -eu
cmake -G Ninja -S . -B build/gui -DBOMI_GUI_TEST=ON
cmake --build build/gui --target bomi-check
dir=$(mktemp -d)
trap 'rm -f "$dir/scan.mp4" "$dir/scan.srt" "$dir/test.mp4" "$dir/pq.mp4"; rmdir "$dir"' EXIT
ffmpeg -loglevel error -f lavfi -i testsrc2=size=320x180:rate=25 -f lavfi -i anullsrc \
    -t 2 -c:v mpeg4 -c:a aac "$dir/test.mp4"
ffmpeg -loglevel error -stream_loop 9 -i "$dir/test.mp4" \
    -vf 'drawbox=color=black:t=fill:enable=between(t\,9\,10)' -c:v mpeg4 -c:a copy "$dir/scan.mp4"
cat > "$dir/scan.srt" <<'SRT'
1
00:00:00,000 --> 00:00:04,000
Bomi test

2
00:00:05,000 --> 00:00:10,000
Druga replika
SRT
ffmpeg -loglevel error -f lavfi -i testsrc2=size=3840x2160:rate=12 -t 3 -pix_fmt yuv420p10le -c:v libx265 -preset ultrafast -x265-params log-level=error:pools=4:colorprim=9:transfer=16:colormatrix=9 "$dir/pq.mp4"
dbus-run-session --config-file=src/qt6/test-bus.conf -- timeout 65s build/gui/bomi-check "$dir/scan.mp4" "$dir/test.mp4" "$dir/pq.mp4"
