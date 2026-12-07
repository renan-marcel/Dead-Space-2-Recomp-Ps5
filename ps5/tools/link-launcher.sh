#!/usr/bin/env bash
# PS5: CMake's link step for the title target (RULE_LAUNCH_LINK, ps5/title.cmake).
#
#   link-launcher.sh SCE_SYS_DIR DIST_DIR -- <the link command CMake would run>
#
# Takes the objects, static archives and link-order flags out of CMake's command, in their order, and links
# them with RADV through ps5/tools/link.sh (the compiler driver's own link cannot make a title). The output
# CMake names (-o) is touched so the build knows the step ran; the title is DIST_DIR/<titleId>/.
set -euo pipefail
sce_sys=$1 dist=$2
shift 2
[[ ${1:-} == -- ]] && shift
inputs=() output=

take() {
    case $1 in
        # zlib: RADV's archive (linked --whole-archive) already holds one; a second copy duplicates every symbol
        */libz.a | */libzlib.a | */libzlibstatic.a) echo "link-launcher: dropped $1 (RADV carries zlib)" >&2 ;;
        *.o | *.obj | *.a) inputs+=("$1") ;;
        # rexglue_configure_target links the GPU plugin whole: its static registration has no other reference
        -Wl,*)
            local IFS=,
            local flag
            for flag in ${1#-Wl,}; do
                case $flag in
                    --whole-archive | --no-whole-archive | --start-group | --end-group) inputs+=("$flag") ;;
                esac
            done ;;
    esac
}

while (( $# )); do
    case $1 in
        -o) output=$2; shift ;;
        @*)   # a response file: its arguments in order
            while IFS= read -r -d '' arg; do take "$arg"; done < <(xargs printf '%s\0' < "${1#@}") ;;
        *) take "$1" ;;
    esac
    shift
done
[[ -n $output ]] || { echo "link-launcher: no -o in the link command" >&2; exit 2; }
work="$output.ps5link"
mkdir -p "$work"
printf '%s\n' "${inputs[@]}" > "$work/inputs.txt"
bash "$(dirname -- "${BASH_SOURCE[0]}")/link.sh" "$work" "$sce_sys" "$dist" "${inputs[@]}"
touch "$output"
