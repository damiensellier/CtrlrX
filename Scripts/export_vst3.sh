#!/bin/bash
# Exports every *.panel in the specified folder as a restricted VST3 (no menus, no edit mode).
# Needs the standalone and the VST3 build of CtrlrX. Runs in a throw-away HOME,
# so your own CtrlrX settings, recent panels and MIDI ports are not touched.
# Panels listed in DIRECT_PANELS can talk to their hardware directly (audio tracks without MIDI routing).
# The MIDI ports saved in those .panel files are kept in the export as the default of a new plugin instance;
# the "MIDI" selector in the panel header switches between "Host (MIDI track)" and a hardware port.
# Close your own CtrlrX first only if you want to be sure nothing else writes the .panel files.
#
# The cache refresh runs after copying the exported bundles to their VST3 folder.
# The plugin IDs stay the same (panelInstanceUID / panelInstanceManufacturerID of the panel), but Mixbus
# only reads its plugin cache on start and ignores a plugin whose .so is newer than the cache entry, so a
# session shows it as missing. This rescans the installed bundles with the ardour-vst3-scanner of every
# Mixbus/Ardour installed in /opt whose cache already knows the plugin.
set -u

usage() {
    cat <<EOF
Usage: $(basename "$0") [--copy | --refresh-cache | --all] [--user] [panel directory]

Export panels from the directory (default: current directory) to its vst3 subdirectory.
  --copy           Install exported bundles, replacing existing bundles with the same names.
  --refresh-cache  Refresh Ardour/Mixbus caches for installed bundles.
  --all            Export, install, and refresh caches.
  --user           Install to ~/.vst3 instead of /usr/lib/vst3 (with --copy or --all).
  -h, --help       Show this help.
EOF
}

panel_dir=""
mode=export
install_user=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --copy|--refresh-cache|--all)
            if [ "$mode" != export ]; then
                echo "Only one of --copy, --refresh-cache, or --all may be specified." >&2
                exit 2
            fi
            mode="${1#--}"
            ;;
        --user) install_user=1 ;;
        --) shift; break ;;
        -*) echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
        *)
            if [ -n "$panel_dir" ]; then
                echo "Only one panel directory may be specified." >&2
                usage >&2
                exit 2
            fi
            panel_dir="$1"
            ;;
    esac
    shift
done
if [ "$#" -gt 0 ]; then
    if [ "$#" -ne 1 ] || [ -n "$panel_dir" ]; then
        echo "Only one panel directory may be specified." >&2
        usage >&2
        exit 2
    fi
    panel_dir="$1"
fi

if [ "$install_user" = 1 ] && [ "$mode" != copy ] && [ "$mode" != all ]; then
    echo "--user requires --copy or --all." >&2
    exit 2
fi

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)" || exit 1
HERE="$(cd -- "${panel_dir:-.}" && pwd)" || exit 1
echo "Current directory: $HERE"
cd "$HERE" || exit 1

refresh_ardour_mixbus_caches() {
    local status=0 found=0 panel name bundle module cache key product scanner
    local cache_root="${XDG_CACHE_HOME:-$HOME/.cache}"

    for panel in "$HERE"/*.panel; do
        name="$(grep -o ' name="[^"]*"' "$panel" | head -1 | sed 's/^ name="//; s/"$//; s#/#_#g')"
        for bundle in "$HOME/.vst3/$name.vst3" "/usr/local/lib/vst3/$name.vst3" "/usr/lib/vst3/$name.vst3"; do
            module="$bundle/Contents/x86_64-linux/$name.so"
            [ -f "$module" ] || continue
            found=1
            # the cache entry of a plugin is <cache dir>/vst/<sha1 of the module path>.v3i
            key="$(printf %s "$module" | sha1sum | cut -d' ' -f1)"
            for cache in "$cache_root"/*/vst/"$key".v3i; do
                [ -f "$cache" ] || continue
                # cache dir "mixbus12" belongs to /opt/Mixbus-12.*, "mixbus32c9" to /opt/Mixbus32C-9.*, "ardour8" to /opt/Ardour-8.*
                product="$(basename "$(dirname "$(dirname "$cache")")")"
                scanner="$(ls -d /opt/*/lib/ardour-vst3-scanner 2>/dev/null | while read -r s; do
                    dir="$(basename "$(dirname "$(dirname "$s")")")"
                    p="$(echo "${dir%%-*}" | tr '[:upper:]' '[:lower:]')"; v="${dir#*-}"
                    [ "$p${v%%.*}" = "$product" ] && echo "$s"
                done | sort -V | tail -1)"
                # caches of hosts that are no longer installed are left alone
                [ -n "$scanner" ] || continue
                if LD_LIBRARY_PATH="$(dirname "$scanner")" timeout 120 "$scanner" -f -q "$bundle" >/dev/null 2>&1; then
                    echo "OK      $product: $bundle"
                else
                    echo "FAILED  $product: $bundle"
                    status=1
                fi
            done
        done
    done
    [ $found = 1 ] || echo "No installed bundles found in ~/.vst3, /usr/local/lib/vst3 or /usr/lib/vst3"
    return $status
}

BUILD="${CTRLRX_BUILD:-$SCRIPT_DIR/../build/CtrlrX_artefacts/RELEASE}"
STANDALONE="$BUILD/Standalone/CtrlrX"
TEMPLATE="$BUILD/VST3/CtrlrX.vst3/Contents/x86_64-linux/CtrlrX.so"
OUT="$HERE/vst3"
DIRECT_PANELS="LXP-1 LXP-5"

install_command() {
    if [ "$install_user" = 1 ] || [ "$EUID" = 0 ]; then
        "$@"
    else
        sudo -A -- "$@"
    fi
}

copy_bundles() {
    local destination panel name bundle found=0
    if [ "$install_user" = 1 ]; then
        destination="$HOME/.vst3"
    else
        destination="/usr/lib/vst3"
    fi

    for panel in "$HERE"/*.panel; do
        [ -f "$panel" ] || continue
        found=1
        name="$(grep -o ' name="[^"]*"' "$panel" | head -1 | sed 's/^ name="//; s/"$//; s#/#_#g')"
        bundle="$OUT/$name.vst3"
        if [ -z "$name" ] || [ ! -d "$bundle" ]; then
            echo "Exported bundle not found for $panel: $bundle" >&2
            return 1
        fi
    done
    if [ "$found" = 0 ]; then
        echo "No panels found in $HERE" >&2
        return 1
    fi

    install_command mkdir -p -- "$destination" || return 1
    if [ "$OUT" -ef "$destination" ]; then
        echo "Export and installation directories are the same: $destination" >&2
        return 1
    fi
    for panel in "$HERE"/*.panel; do
        [ -f "$panel" ] || continue
        name="$(grep -o ' name="[^"]*"' "$panel" | head -1 | sed 's/^ name="//; s/"$//; s#/#_#g')"
        bundle="$OUT/$name.vst3"
        install_command rm -rf -- "$destination/$name.vst3" || return 1
        install_command cp -a -- "$bundle" "$destination/" || return 1
        echo "Installed $destination/$name.vst3"
    done
}

export_bundles() {
WORK="$(mktemp -d /tmp/ctrlrx-export.XXXXXX)" || return 1
XPID=""
echo "Generating VST3 bundles from $HERE in $OUT"
cleanup() { [ -n "$XPID" ] && kill "$XPID" 2>/dev/null; rm -rf "$WORK"; }
trap cleanup EXIT

[ -x "$STANDALONE" ] && [ -f "$TEMPLATE" ] || { echo "CtrlrX standalone/VST3 build not found in $BUILD" >&2; return 1; }
mkdir -p "$OUT" "$WORK/home/CtrlrX" || return 1

# Use a private X server if possible so no window shows up on the desktop
DISP="${DISPLAY:-:0}"
if command -v Xephyr >/dev/null; then
    Xephyr :97 -screen 1400x900 -ac -no-host-grab >/dev/null 2>&1 &
    XPID=$!
    sleep 2
    DISP=:97
fi

status=0
found=0
for panel in "$HERE"/*.panel; do
    [ -f "$panel" ] || continue
    found=1
    base="$(basename "$panel" .panel)"
    name="$(grep -o ' name="[^"]*"' "$panel" | head -1 | sed 's/^ name="//; s/"$//; s#/#_#g')"
    uid="$(grep -o 'panelUID="[^"]*"' "$panel" | head -1 | sed 's/^panelUID="//; s/"$//')"

    # Panel resources are read from ~/CtrlrX/<panelUID>/; the working copy has its MIDI ports cleared
    [ -d "$HOME/CtrlrX/$uid" ] && cp -r "$HOME/CtrlrX/$uid" "$WORK/home/CtrlrX/"
    sed -E 's/(panelMidi(Input|Output|Controller)Device)="[^"]*"/\1="-- None"/g' "$panel" > "$WORK/$base.panel"

    keep_in=""; keep_out=""
    if [[ " $DIRECT_PANELS " == *" $base "* ]]; then
        keep_in="$(grep -o 'panelMidiInputDevice="[^"]*"' "$panel" | head -1 | sed 's/^[^=]*="//; s/"$//')"
        keep_out="$(grep -o 'panelMidiOutputDevice="[^"]*"' "$panel" | head -1 | sed 's/^[^=]*="//; s/"$//')"
        [ "$keep_in" = "-- None" ] && keep_in=""
        [ "$keep_out" = "-- None" ] && keep_out=""
    fi

    rm -rf "$OUT/$name.vst3"
    result="$(HOME="$WORK/home" DISPLAY="$DISP" \
        CTRLRX_EXPORT_MIDI_INPUT="$keep_in" CTRLRX_EXPORT_MIDI_OUTPUT="$keep_out" \
        CTRLRX_EXPORT_TEMPLATE="$TEMPLATE" CTRLRX_EXPORT_OUTPUT="$OUT/$name.vst3" \
        timeout 120 "$STANDALONE" "$WORK/$base.panel" 2>&1 | grep -E "^EXPORT (OK|FAILED)")"

    if [ "$result" = "EXPORT OK" ]; then
        echo "OK      $OUT/$name.vst3"
    else
        echo "FAILED  $base: ${result:-no result}"
        status=1
    fi
done
if [ "$found" = 0 ]; then
    echo "No panels found in $HERE" >&2
    return 1
fi
return "$status"
}

case "$mode" in
    export)
        export_bundles || exit $?
        printf 'Install with: %q --copy %q\n' "$SCRIPT_DIR/$(basename "$0")" "$HERE"
        printf 'Then refresh with: %q --refresh-cache %q\n' "$SCRIPT_DIR/$(basename "$0")" "$HERE"
        ;;
    copy) copy_bundles ;;
    refresh-cache) refresh_ardour_mixbus_caches ;;
    all)
        export_bundles || exit $?
        copy_bundles || exit $?
        refresh_ardour_mixbus_caches
        ;;
esac
