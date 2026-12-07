#!/usr/bin/env bash
# PS5: link the title with RADV and lay out its folder.
#
#   ps5/tools/link.sh WORK_DIR SCE_SYS_DIR DIST_DIR INPUT...
#
#   WORK_DIR     intermediate files (link/, eboot.elf.new)
#   SCE_SYS_DIR  the title's param.json (+ icon0.png, pic0.dds, pic1.dds when present)
#   DIST_DIR     where the title folder goes: DIST_DIR/<titleId>/ (eboot.bin, sce_sys/, sce_module/)
#   INPUT...     objects, static archives and the link-order flags --whole-archive / --no-whole-archive /
#                --start-group / --end-group, in CMake's order (ps5/tools/link-launcher.sh)
#
#   PS5_PAYLOAD_SDK  the payload SDK install (PS5_PayloadSDK 27d76d74)
#   PS5_VULKAN       the PS5_Vulkan checkout: link recipe, CRT, native tool, libc.prx
#   RADV_ARCHIVE     optional; default PS5_VULKAN/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a
#   PS5_CLANG        optional host clang with Linux x86-64 builtins (the recipe's __emutls_get_address)
#
# The PS5_Vulkan recipe (tools/radv-link.sh) links RADV --whole-archive: nothing that archive already
# contains (zlib) may be linked a second time. After it: the weak-symbol pass (weak references nothing
# exports are bound to 0, else the native tool takes each for an import), the null-import check, the
# ELF -> eboot.elf conversion and the fake-signed SELF.
set -euo pipefail
work=$1 sce_sys=$2 dist=$3
shift 3
inputs=("$@")
sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK} vulkan=${PS5_VULKAN:?set PS5_VULKAN}
archive=${RADV_ARCHIVE:-$vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a}
export PS5_CLANG=${PS5_CLANG:-$(command -v clang || command -v clang-18 || true)}
tool="$vulkan/build/host/ps5-native-tool"
native="$vulkan/tooling/native"
param="$sce_sys/param.json"
for file in "$archive" "$tool" "$param" "$sdk/bin/prospero-lld" "$vulkan/tools/radv-link.sh" \
        "$vulkan/runtime/libc.prx" "$native/app_crt.cpp"; do
    [[ -e $file ]] || { echo "link.sh: missing $file" >&2; exit 2; }
done
for input in "${inputs[@]}"; do
    [[ $input == --* || -e $input ]] || { echo "link.sh: missing input $input" >&2; exit 2; }
done
mkdir -p "$work/link/obj" "$work/link/stubs"

cc() { PS5_PAYLOAD_SDK="$sdk" sh "$vulkan/tooling/prospero-clang18" "$@"; }
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$work/link/obj/app_crt.o"
stub() {   # RADV calls AGC, which the SDK has no stubs for: these name its imports
    local library=$1 source=$2
    cc -std=c11 -O2 -fPIC -c "$vulkan/$source" -o "$work/link/obj/${library}_stub.o"
    "$sdk/bin/prospero-lld" --shared -soname "${library}.prx" -o "$work/link/stubs/${library}.so" \
        "$work/link/obj/${library}_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

# shellcheck source=/dev/null
source "$vulkan/tools/radv-link.sh"
radv_link_recipe "$vulkan" "$sdk" "$archive" || exit 2

# libc names a title defines itself stay local: the title converter refuses exported libc names
{
    printf '{\n    local:\n'
    for name in syscall isatty fork vfork setsid fchown strsignal backtrace_symbols readlinkat pathconf getcwd; do
        printf '        %s;\n' "$name"
    done
    printf '};\n'
} > "$work/link/local.map"

link() {
    "$sdk/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr "${radv_link_flags[@]}" "$@" \
        --version-script "$native/app-symbols.map" --version-script "$work/link/local.map" \
        --exclude-libs=ALL --gc-sections --error-limit=0 --undefined-version \
        -e _start -Map="$work/link/title.map" -o "$work/link/llvm-pie.elf" \
        "$work/link/obj/app_crt.o" "${inputs[@]}" \
        "$work/link/stubs/libSceAgc.so" "$work/link/stubs/libSceAgcDriver.so" \
        "${radv_link_inputs[@]}" \
        --as-needed "$sdk"/target/lib/*.so
}
link

# What the modules a title loads export: the SDK's stubs but libkernel_sys's and libScePosixForWebKit's, and AGC's
for library in "$sdk"/target/lib/*.so "$work/link/stubs/libSceAgc.so" "$work/link/stubs/libSceAgcDriver.so"; do
    case ${library##*/} in libkernel_sys.so | libScePosixForWebKit.so) continue ;; esac
    "$sdk/bin/llvm-nm" -D --defined-only "$library" 2>/dev/null | awk '{ print $NF }'
done | sort -u > "$work/link/exported.txt"

# Weak references nothing defines read as null; the native tool would take each for an import. Bound to 0.
"$sdk/bin/llvm-nm" -D --undefined-only "$work/link/llvm-pie.elf" |
    awk '$1 == "w" || $1 == "v" { sub(/@.*/, "", $2); print $2 }' | sort -u |
    comm -23 - "$work/link/exported.txt" | sed 's/.*/--defsym=&=0/' > "$work/link/weak.rsp"
if [[ -s $work/link/weak.rsp ]]; then
    echo "link.sh: $(wc -l < "$work/link/weak.rsp") weak symbols bound to 0 ($work/link/weak.rsp)"
    link @"$work/link/weak.rsp"
fi

null_imports=$(comm -23 \
    <("$sdk/bin/llvm-nm" -D --undefined-only "$work/link/llvm-pie.elf" | awk '$1 == "U" { sub(/@.*/, "", $2); print $2 }' | sort -u) \
    "$work/link/exported.txt")
if [[ -n $null_imports ]]; then
    echo "link.sh: imports that no module a title loads exports (null at run time): ${null_imports//$'\n'/ }" >&2
    exit 1
fi

"$tool" link --in "$work/link/llvm-pie.elf" --out "$work/eboot.elf.new" \
    --stub-dir "$sdk/target/lib" --stub "$work/link/stubs/libSceAgc.so" \
    --stub "$work/link/stubs/libSceAgcDriver.so" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf

title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$param")
app="$dist/$title_id"
mkdir -p "$app/sce_sys" "$app/sce_module"
"$tool" self --sign --in "$work/eboot.elf.new" --out "$app/eboot.bin" --magic 0x1D3D154F
"$tool" self --inspect --file "$app/eboot.bin" > /dev/null
cp "$param" "$app/sce_sys/param.json"
for asset in icon0.png pic0.dds pic1.dds; do
    [[ -f $sce_sys/$asset ]] && cp "$sce_sys/$asset" "$app/sce_sys/$asset"
done
# The owner's local param.json values (ps5/local/param_overrides.json, git-ignored): top-level keys replace the title's
local_param="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)/local/param_overrides.json"
if [[ -s $local_param ]]; then
    python3 - "$app/sce_sys/param.json" "$local_param" <<'EOF'
import json, sys
path, extra = sys.argv[1], json.load(open(sys.argv[2], encoding="utf-8"))
param = json.load(open(path, encoding="utf-8"))
param.update(extra)
json.dump(param, open(path, "w", encoding="utf-8"), indent=2, ensure_ascii=False)
print("link.sh: param.json values from ps5/local/param_overrides.json: " + ", ".join(sorted(extra)))
EOF
fi
(cd "$vulkan/runtime" && sha256sum --check --strict --quiet libc.prx.sha256)
cp "$vulkan/runtime/libc.prx" "$app/sce_module/libc.prx"
echo "link.sh: $app ($(( $(stat -c %s "$app/eboot.bin") >> 20 )) MB eboot.bin)"
