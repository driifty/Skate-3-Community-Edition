#!/bin/bash
# Trick parity matrix runner (research/TRICK_PARITY.md). Hidden, Easy (the viewer default), University.
# usage: run_cases.sh OUTDIR CASEFILE [extra viewer args...]
#   CASEFILE: blocks "== name" followed by deck viewer script lines (script_input.hpp); each block
#   becomes OUTDIR/name.txt and runs once. ADV=N overrides --advance-ticks (default 60; the drop cases
#   use ADV=0 so the spawn drop is the air). PAR=N runs N viewers at once (default 6; PAR=1 while someone is playing). Prints, per case, the SCRIPT_DONE outcome, the selected
#   physics states, the recognized gestures and the motion graph nodes reached (riding idle / push /
#   anticipation / plain air / plain landing filtered out).
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$1"; cases="$2"; shift 2
mkdir -p "$out"; out="$(cd "$out" && pwd)"
awk -v out="$out" '/^== /{f=out"/"$2".txt"; next} f{print > f}' "$cases"
cd "$root" || exit 1
exe="build-vulkan-debug/tools/deck_viewer/Release/skate3_deck_viewer.exe"
map="../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate"
names=$(awk '/^== /{print $2}' "$cases")
i=0
for n in $names; do
  "$exe" private/board-v4.s3deck "$map" --physical-skater --no-vsync --no-menu --no-controller --advance-ticks "${ADV:-60}" \
    --script-input "$out/$n.txt" --frames 3 --hidden "$@" > "$out/$n.log" 2>&1 &
  i=$((i+1)); if (( i % ${PAR:-6} == 0 )); then wait; fi
done; wait
for n in $names; do
  L="$out/$n.log"
  g=$(grep -oE "^GESTURE [A-Za-z0-9_]+ stick[01]" "$L" | awk '{print $2"/"$3}' | awk '!s[$0]++' | tr '\n' ',' | sed 's/,$//')
  nodes=$(grep -E "^ANIM tick" "$L" | grep -oE "Motion\.[A-Za-z0-9_.]+" | grep -vE "Riding\.Turning\.(Idle|Push|Anticipation)|InAirStatic\.Air\.Default|Land\.Normal" | sed -E 's/Motion\.OnBoard\.//' | awk '!s[$0]++' | tr '\n' ' ')
  ids=$(grep -oE "selected ids: .*" "$L" | sed 's/selected ids: //')
  d=$(grep -E "^SCRIPT_DONE" "$L" | grep -oE "phase=[a-z]+ launches=[0-9]+ landings=[0-9]+ graph_diagnostics=[0-9]+")
  echo "### $n | $d | ids $ids"
  echo "    gestures: $g"
  echo "    nodes: $nodes"
done
