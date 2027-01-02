#!/usr/bin/env bash
# This launcher keeps active playtests isolated from later compiles and imports.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
project_root="$PWD"
engine="${UE_ROOT:-$HOME/Applications/UE_5.9.0}/Engine"
play="$PWD/Saved/Play"
mkdir -p "$play"
offline='-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'

build_game() {
    "$engine/Build/BatchFiles/Linux/Build.sh" OrcenEditor Linux Development \
        -Project="$project_root/Orcen.uproject" -WaitMutex -NoHotReloadFromIDE -NoHotReload
}

verify_game() {
    local folder="$1"
    local test="$2"
    local log="$folder/Saved/$test.log"
    local seconds=60
    local encounter="Abbey courtyard"
    if [[ "$test" == Gallery || "$test" == Search || "$test" == Priest || "$test" == Stair || "$test" == Traversal || "$test" == Ladder ]]; then seconds=100; fi
    local args=(-benchmark -fps=60 "-benchmarkseconds=$seconds" "-Orcen${test}Test")
    # Most abbey fixtures rely on the original guard IDs and patrol routes.
    case "$test" in
        Hills) encounter=Hills ;;
        Menu|Bystander|Bell|BellScene|Hide) ;;
        *) args+=(-OrcenDemoRoster) ;;
    esac
    mkdir -p "$folder/Saved"
    "$engine/Binaries/Linux/UnrealEditor-Cmd" "$folder/Orcen.uproject" \
        -game -nullrhi -nosound -unattended -NoAnalytics -NoCrashDialog -NoSplash -NoTraceServer \
        -NoZenAutoLaunch '-DDC=(Local)' -LocalDataCachePath="$project_root/DerivedDataCache" \
        -DDC-ForceMemoryCache -NoCrashReportClient "$offline" \
        -stdout -FullStdOutLogOutput "${args[@]}" >"$log" 2>&1 || { grep -E "Fatal error|Ensure condition failed|Log[^:]+: Error:" "$log" || tail -60 "$log"; return 1; }
    grep -F "Orcen | $encounter encounter started" "$log" || { grep -E "Fatal error|Ensure condition failed|Log[^:]+: Error:" "$log" || tail -60 "$log"; return 1; }
    if grep -E "Fatal error|Ensure condition failed|Log[^:]+: Error:" "$log"; then return 1; fi
    grep -F "ORCEN_${test^^}_TEST PASS" "$log"
}

test_game() {
    verify_game "$1" Menu
    verify_game "$1" Camera
    verify_game "$1" Orbit
    verify_game "$1" Combat
    verify_game "$1" Knife
    verify_game "$1" Approach
    verify_game "$1" Chase
    verify_game "$1" Sprint
    verify_game "$1" Opening
    verify_game "$1" Caster
    verify_game "$1" Priest
    verify_game "$1" Heavy
    verify_game "$1" Corner
    verify_game "$1" Detection
    verify_game "$1" Relay
    verify_game "$1" Controls
    verify_game "$1" Climb
    verify_game "$1" Traversal
    verify_game "$1" Ladder
    verify_game "$1" Gallery
    verify_game "$1" Stair
    verify_game "$1" Communication
    verify_game "$1" Party
    verify_game "$1" Coordination
    verify_game "$1" Bystander
    verify_game "$1" Bell
    verify_game "$1" BellScene
    verify_game "$1" Hide
    verify_game "$1" Body
    verify_game "$1" Search
    verify_game "$1" Cover
    verify_game "$1" LowCover
    verify_game "$1" Crowd
    verify_game "$1" Hills
}

snapshot_game() {
    local next
    next=$(mktemp -d "$play/$(date +%Y%m%d-%H%M%S)-XXXX")
    cp -a --reflink=auto Orcen.uproject Config Content Binaries "$next/"
    test_game "$next"
    printf '%s\n' "${next##*/}" > "$play/current-$$"
    mv -f "$play/current-$$" "$play/current"
    printf 'Playable checkpoint %s\n' "$next"
}

# The trace server inherits the terminal and outlives the game. Only allow
# Unreal to start it when the caller explicitly requests tracing.
trace=(-NoTraceServer)
scene=()
verbose=false
args=()
for arg in "$@"; do
    case "${arg,,}" in
        --verbose) verbose=true; continue ;;
        --hills) scene=(-OrcenHills); continue ;;
        -stdout|-fullstdoutlogoutput) verbose=true ;;
        -trace*) trace=() ;;
    esac
    args+=("$arg")
done
set -- "${args[@]}"
case "${1:-}" in
    --checkpoint) build_game; snapshot_game; exit ;;
    --snapshot) snapshot_game; exit ;;
    --smoke|--test)
        candidate=$(mktemp -d "$play/test-XXXXXX")
        cp -a --reflink=auto Orcen.uproject Config Content Binaries "$candidate/"
        printf 'Test logs in %s/Saved\n' "$candidate"
        if [[ "$1" == --smoke ]]; then
            verify_game "$candidate" Menu
        else
            test_game "$candidate"
        fi
        exit ;;
    --live) folder="$project_root"; shift ;;
    *)
        if [[ ! -f "$play/current" ]]; then build_game; snapshot_game; fi
        folder="$play/$(<"$play/current")" ;;
esac

# Keep three completed sessions across checkpoints and --live. Serialize
# simultaneous exits and skip any log still locked by a running game.
rotate_launch_logs() {
    local file kept=0
    flock 8 || return
    while IFS= read -r -d '' file; do
        {
            flock -n 9 || continue
            if (( ++kept > 3 )); then rm -f -- "$file"; fi
        } 9<"$file"
    done < <(find "$logs" -maxdepth 1 -type f -regextype posix-extended \
        -regex '.*/play-[a-zA-Z0-9]{6}\.log' -printf '%T@ %p\0' | sort -zrn | cut -zd' ' -f2-)
} 8<"$logs"

# Capture the full console once, without a second Orcen.log and backups.
game=("$engine/Binaries/Linux/UnrealEditor" "$folder/Orcen.uproject" -game "$offline"
      "-OrcenPreset=$project_root/Saved/OrcenTuning.ini"
      "-OrcenCaptureDir=$project_root/Saved/Captures" "${trace[@]}" "${scene[@]}" "$@"
      -NoDefaultLog -stdout -FullStdOutLogOutput)
logs="$project_root/Saved/Logs"
mkdir -p "$logs"
log=$(mktemp "$logs/play-XXXXXX.log")
exec 9>>"$log"
flock 9
status=0
if "$verbose"; then
    "${game[@]}" 2>&1 | tee "$log" || status=${PIPESTATUS[0]}
else
    printf 'Launching Orcen  •  %s\n' "$log"
    "${game[@]}" >&9 2>&1 || status=$?
fi
if (( status )); then
    if ! "$verbose"; then tail -40 "$log" >&2; fi
    printf 'Orcen exited with status %d. See %s\n' "$status" "$log" >&2
fi
exec 9>&-
rotate_launch_logs || true
exit "$status"
