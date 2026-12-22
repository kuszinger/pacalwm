#!/usr/bin/env bash
set -e
Xephyr :4 -screen 1870x1170 &
XEPHYR_PID=$!
sleep 1
DISPLAY=:4 "$(dirname "$0")/pacalwm" &
WM_PID=$!
sleep 1
DISPLAY=:4 alacritty &
wait $WM_PID
kill $XEPHYR_PID 2>/dev/null || true
