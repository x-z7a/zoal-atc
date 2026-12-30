#!/usr/bin/env bash
set -euo pipefail

# The one assembler for every zoal-atc release tree.
#
# The plugin, its typeface and the two models always go in. The models are whisper's, which hears the pilot now that the console no
# longer transcribes, and Kokoro's voices, which are the controllers now that
# nothing else in the cockpit speaks; together about 560MB, and a plugin
# without either cannot be used. On Windows and Linux the speech runtime's
# shared libraries sit beside the .xpl, which is where the build leaves them.
#
# It never wipes the destination, because build-all-on-mac.sh merges three
# platforms into a single tree. Callers that want a clean tree remove it first.
# It does not verify either - scripts/verify-release-tree.sh is a separate step
# so a merged tree is checked once per platform rather than once per copy.

if [ "$#" -ne 3 ]; then
  echo "usage: package-release.sh <plugin-dir> <plugin> <release-dir>" >&2
  exit 2
fi

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
plugin_dir="$1"
plugin_source="$2"
release_dir="$3"

if [ ! -f "${plugin_source}" ]; then
  echo "Plugin artifact not found: ${plugin_source}" >&2
  exit 1
fi

cmake -E make_directory "${release_dir}/${plugin_dir}"

cmake -E copy "${plugin_source}" "${release_dir}/${plugin_dir}/zoal-atc.xpl"
plugin_build_dir="$(dirname "${plugin_source}")"
for runtime in sherpa-onnx-c-api.dll onnxruntime.dll onnxruntime_providers_shared.dll \
               libsherpa-onnx-c-api.so libonnxruntime.so; do
  if [ -f "${plugin_build_dir}/${runtime}" ]; then
    cmake -E copy "${plugin_build_dir}/${runtime}" "${release_dir}/${plugin_dir}/${runtime}"
  fi
done

# XPMP2's resources (aircraft type table, model matching, map icons) for the
# traffic layer, from the XPMP2 checkout the plugin build fetched. CSL models
# are not shipped: the plugin uses an installed package (IVAO, LiveTraffic,
# xPilot) or Resources/CSL.
xpmp2_resources="${plugin_build_dir}/_deps/xpmp2_src-src/Resources"
if [ -d "${xpmp2_resources}" ]; then
  cmake -E make_directory "${release_dir}/Resources/xpmp2"
  cmake -E copy_directory "${xpmp2_resources}" "${release_dir}/Resources/xpmp2"
fi

# The taxi route's lights (#1041): the lead-on light and the stop bar,
# loaded from objects/ beside the plugin. Without them the plugin
# does not declare taxi_route_v1.
cmake -E make_directory "${release_dir}/objects"
for asset in taxi_lead_on_green.obj taxi_lead_on_pulse.obj taxi_stop_bar.obj; do
  cmake -E copy "${repo_root}/resources/objects/${asset}" "${release_dir}/objects/${asset}"
done

models_dir="${ZOAL_ATC_MODELS:-${repo_root}/.cache/models}"
"${repo_root}/scripts/ensure-models.sh"
cmake -E make_directory "${release_dir}/models"
cmake -E copy "${models_dir}/ggml-small.en-q5_1.bin" "${release_dir}/models/ggml-small.en-q5_1.bin"
cmake -E copy_directory "${models_dir}/kokoro-multi-lang-v1_0" "${release_dir}/models/kokoro-multi-lang-v1_0"
# Each model's checksum beside it, which is how the plugin knows at startup,
# without reading 560MB, that these are the models it pins: the voices carry
# theirs from ensure-models.sh, and whisper's is its file's. A model whose
# marker does not match is checked and fetched again in the background.
stt_sum="$(cmake -E sha256sum "${release_dir}/models/ggml-small.en-q5_1.bin")"
printf '%s\n' "${stt_sum%% *}" > "${release_dir}/models/ggml-small.en-q5_1.bin.content-sha256"
# Skunkcrafts Updater: the config that points an installed plugin at the
# release branch, with the version this tree is. The release workflow sets
# ZOAL_ATC_VERSION to the tag; a local build says "dev", which the updater
# treats as older than every release.
version="${ZOAL_ATC_VERSION:-dev}"
sed "s/REPLACE_ME/${version}/g" "${repo_root}/skunkcrafts_updater.cfg" \
  > "${release_dir}/skunkcrafts_updater.cfg"
cmake -E make_directory "${release_dir}/licenses"
cmake -E copy "${repo_root}/licenses-third-party/THIRD-PARTY.txt" "${release_dir}/licenses/THIRD-PARTY.txt"
# Inter, the panel's and the HUD's typeface. The plugin finds it beside itself in fonts/
# and falls back to X-Plane's Roboto without it, so a missing font is ugly, not
# broken -- which is exactly why verify-release-tree.sh requires it.
inter_version="$(cut -d' ' -f1 "${repo_root}/scripts/inter-version.txt")"
inter_dir="${ZOAL_ATC_INTER:-${repo_root}/.cache/inter-${inter_version}}"
ZOAL_ATC_INTER="${inter_dir}" "${repo_root}/scripts/ensure-inter.sh"
cmake -E make_directory "${release_dir}/fonts" "${release_dir}/licenses/inter"
for weight in Inter-Regular.ttf Inter-SemiBold.ttf Inter-Bold.ttf; do
  cmake -E copy "${inter_dir}/${weight}" "${release_dir}/fonts/${weight}"
done
cmake -E copy "${inter_dir}/LICENSE.txt" "${release_dir}/licenses/inter/LICENSE.txt"

printf '%s\n' \
  'zoal-atc plugin release' \
  '' \
  'This archive contains the X-Plane plugin binary, the in-sim panel, and the' \
  'models it hears and speaks with: whisper for push-to-talk, and Kokoro for' \
  'the controllers, each position in a voice of its own on the COM radio.' \
  '' \
  '1. Drop this zoal-atc folder into X-Plane Resources/plugins.' \
  '2. Open the panel with Plugins > zoal-atc > Toggle Panel.' \
  '3. Bind the X-Plane command zoal_atc/ptt to your push-to-talk input.' \
  '' \
  'The pilot'"'"'s guide, with a first flight step by step, is at' \
  'https://x-z7a.github.io/zoal-atc/' \
  '' \
  'The plugin talks to the hosted zoal-atc console at wss://atc.zoal.app/plugin.' \
  'That is the default and needs no setup. To use a console you run yourself,' \
  'set url in <X-Plane>/Output/preferences/zoal_atc.cfg, which the plugin' \
  'writes on first run.' \
  > "${release_dir}/README.txt"
