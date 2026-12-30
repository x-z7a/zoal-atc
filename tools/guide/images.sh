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
  panel_only "$name" "$tab" "$@"
  png "$work/$name.ppm" "$name"
}

# panel without the PNG, for a shot that is cropped before it is written.
panel_only() { # name tab [extra args...]
  local name=$1 tab=$2
  shift 2
  "$preview" "$fonts" "$work/$name.ppm" "$tab" graphite 1120 740 1 "$@"
}

# The HUD as it comes: the vertical layout, down the right of the screen. The
# canvas is tall enough for the bar, the typing line, five buttons and the
# longest exchange a scene holds, and the empty sky to its left is cut off.
# Check the size when a scene gets a longer exchange.
hud() { # name scene [open-choice] [typed]
  local name=$1 scene=$2
  shift 2
  "$preview" "$fonts" "$work/$name.ppm" hud graphite 620 500 1 "$scenes/$scene.json" "$@"
  crop "$name" 440x500+180+0
  png "$work/$name.ppm" "$name"
}

# The horizontal layout, for the one shot that shows the choice.
hud_horizontal() { # name scene
  local name=$1 scene=$2
  "$preview" "$fonts" "$work/$name.ppm" hud graphite 760 330 1 "$scenes/$scene.json" "" "" full horizontal
  png "$work/$name.ppm" "$name"
}

panel panel-home home
panel panel-traffic traffic
panel traffic-tcas-held traffic tcas-held
panel panel-logbook logbook
panel panel-logbook-flight logbook flight

# The tags over other aircraft, on the preview's stand-in sky, cut below the
# lowest tag.
panel_only traffic-tags labels
crop traffic-tags 1120x620+0+0
png "$work/traffic-tags.ppm" traffic-tags

# Settings keeps a section to about a screen now, so each shot is a whole
# render cut below the mast and tabs. Each band ends on the last complete line
# of the section it shows; check them when the section list or the row height
# changes, since the sidebar rows move with it.
panel_only panel-flight-plan settings "Flight plan"
crop panel-flight-plan 1120x400+0+0
png "$work/panel-flight-plan.ppm" panel-flight-plan

# The HUD section, cut after Layout: the busiest section, and the one that
# shows a row is label and control on one line with its help underneath.
panel_only panel-settings-hud settings "HUD"
crop panel-settings-hud 1120x372+0+0
png "$work/panel-settings-hud.ppm" panel-settings-hud

# The search narrowed in place, which a section shot cannot show.
panel_only panel-settings-search settings "HUD:whisper"
crop panel-settings-search 1120x400+0+0
png "$work/panel-settings-search.ppm" panel-settings-search

# The typed call is short enough to be read whole on the vertical HUD's line.
hud hud-typing 2-ground "" "Ground, TEST123, ready to taxi"
hud_horizontal hud-horizontal 3-tower
for scene in "$scenes"/*.json; do
  name=$(basename "$scene" .json)
  hud "hud-${name#*-}" "$name"
done
