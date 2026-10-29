#!/bin/bash
# Every distinct pattern of a stock PAT file as a flat-ground trick (research/TRICK_PARITY.md).
# usage: flip_matrix.sh OUTDIR [PATFILE] [extra viewer args...]
# One run per pattern name: push 90 ticks, anticipation (tail, or nose for N_ / Nollie names), the
# stock flick trace at 150, ride out to 400. Prints the gesture(s), the trick node, the outcome and
# the trick's clips (anticipation / riding / plain air / push filtered).
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$1"; shift
pat="${1:-skater.pat}"; shift || true
mkdir -p "$out"; out="$(cd "$out" && pwd)"
cd "$root" || exit 1
exe="build-vulkan-debug/tools/deck_viewer/Release/skate3_deck_viewer.exe"
map="../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate"
patdir="../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/assets/private/stock/data/joystick"
names=$(grep -iE '^\s*pattern' "$patdir/$pat" | awk '{print $2}' | tr -d '\r' | awk '!seen[$0]++')
run_one() {
  local n="$1"; shift
  local antic="0 -1"
  case "$n" in N_*|Nollie|*_N_*|*_Nollie) antic="0 1";; esac
  printf '0 hold A 90\n120 right %s 30\n150 flick %s %s\n400 end\n' "$antic" "$n" "$pat" > "$out/$n.txt"
  "$exe" private/board-v4.s3deck "$map" --physical-skater --no-vsync --no-menu --no-controller --advance-ticks 60 \
    --script-input "$out/$n.txt" --frames 3 --hidden "$@" > "$out/$n.log" 2>&1
}
i=0
for n in $names; do run_one "$n" "$@" & i=$((i+1)); if (( i % ${PAR:-6} == 0 )); then wait; fi; done; wait
for n in $names; do
  L="$out/$n.log"
  g=$(grep -oE "^GESTURE [A-Za-z0-9_]+" "$L" | awk '{print $2}' | grep -v Fingerflip | tr '\n' ',' | sed 's/,$//')
  t=$(grep -oE "Motion\.OnBoard\.Trick\.[A-Za-z]+\.[A-Za-z0-9_]+" "$L" | head -1 | sed 's/Motion.OnBoard.Trick.//')
  clips=$(grep -E "^ANIM tick" "$L" | grep -oE "\| B_[A-Z0-9_]+$" | sed 's/| //' | awk '!s[$0]++' | grep -vE "ANTIC|RIDING|AIR_CYC|PUSH" | tr '\n' ' ')
  d=$(grep -E "^SCRIPT_DONE" "$L" | grep -oE "phase=[a-z]+ launches=[0-9]+ landings=[0-9]+ graph_diagnostics=[0-9]+")
  w=$(grep -c "enter WipeoutGround" "$L")
  printf '%-22s gesture=%-18s trick=%-28s %s wipeouts=%s | %s\n' "$n" "${g:-NONE}" "${t:-NONE}" "$d" "$w" "$clips"
done
