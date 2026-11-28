#!/usr/bin/env bash
# Renders the pilot's guide screenshots (guide/images/*.png) with the plugin's
# own UI code, off-screen, no X-Plane: `make guide-images` builds panel_preview
# first and calls this.
#
# The panel shots come from panel_preview's scripted console. The HUD shots are
# drawn from tools/guide/scenes/*.json, which the console's controller tests
# write (`make guide-scenes`), so the words and buttons are the real
# controllers'. Neither is a live session, and the alt text says so.
#
# Images are rendered at scale 1 and quantized so each stays well under 200 KB:
# the site is served from GitHub Pages and read on slow connections.
#
#   tools/guide/images.sh <panel_preview> <fonts-dir> <scenes-dir> <out-dir>
set -euo pipefail

preview=$1
fonts=$2
scenes=$3
out=$4
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"

# png converts a PPM to a compressed PNG. ImageMagick quantizes to 256
# colours, which the flat UI survives untouched; sips (macOS) is the fallback
# and only converts.
png() {
  local ppm=$1 name=$2
  if command -v magick >/dev/null; then
    magick "$ppm" -strip +dither -colors 256 -define png:compression-level=9 "$out/$name.png"
  elif command -v sips >/dev/null; then
    sips -s format png "$ppm" --out "$out/$name.png" >/dev/null
  else
    echo "guide-images: need ImageMagick (magick) or sips to write PNGs" >&2
    exit 1
  fi
  echo "  $out/$name.png"
}

# crop keeps one band of a rendered PPM: crop name geometry
crop() {
  local name=$1 geometry=$2
  magick "$work/$name.ppm" -crop "$geometry" +repage "$work/$name.ppm"
}

panel() { # name tab [extra args...]
  local name=$1 tab=$2
  shift 2
  "$preview" "$fonts" "$work/$name.ppm" "$tab" graphite 1120 740 1 "$@"
  png "$work/$name.ppm" "$name"
}

hud() { # name scene [open-choice] [typed]
  local name=$1 scene=$2
  shift 2
  "$preview" "$fonts" "$work/$name.ppm" hud graphite 760 330 1 "$scenes/$scene.json" "$@"
  png "$work/$name.ppm" "$name"
}

panel panel-home home
panel traffic-tcas-held traffic tcas-held

# Settings is taller than the panel; the Flight plan section is at its foot,
# so it is drawn tall and cut out. Check the band when Settings changes.
"$preview" "$fonts" "$work/panel-flight-plan.ppm" settings graphite 1120 2600 1
crop panel-flight-plan 1120x290+0+2075
png "$work/panel-flight-plan.ppm" panel-flight-plan

hud hud-typing 2-ground "" "Ottawa Ground, TEST123, ready to taxi"
for scene in "$scenes"/*.json; do
  name=$(basename "$scene" .json)
  hud "hud-${name#*-}" "$name"
done
