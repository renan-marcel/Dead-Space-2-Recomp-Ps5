#Requires -Version 7.2
<#
.SYNOPSIS
Compila o alvo Prospero de Dead Space 2 Recomp no WSL e prepara a pasta do titulo.

.DESCRIPTION
Use Ubuntu 24.04 x64 ja instalado no WSL 2. O script instala os
pacotes APT ausentes com sudo e prepara PS5_PayloadSDK, PS5_Vulkan,
RADV Release e ReXGlue Prospero em um cache no Linux.
Aceita caminhos Windows (C:\...) ou caminhos absolutos do WSL (/home/...).
Use -SkipApt se os pacotes do Linux ja estiverem instalados.
Use -LogPath para gravar a saida do build em um arquivo.
Em vez de -TitleUpdate, -UpdateDir aceita a pasta com os pacotes do
Title Update 2 e escolhe o pacote pelo Media ID do Disco 1.
-DlcDir extrai os pacotes de DLC para a pasta ds2-data da entrega,
que vai para /data/ds2 no console. Discos NTSC e PAL sao aceitos.
Os parametros -PayloadSdk, -Ps5Vulkan, -RadvArchive, -RexGlueSource
e -RexGluePrefix permitem usar dependencias locais.
As dependencias ficam num cache global, ~/.cache/ps5-deps no Linux
(PS5_DEPS_HOME ou -DepsCache mudam o local). O RADV so e compilado de
novo quando a revisao do Mesa ou do PS5_PayloadSDK muda.
Cada etapa comeca com "==> " e mostra a hora e o tempo total; as
compilacoes mostram o progresso do Ninja.
Por padrao o build fica no cache Linux e a entrega em build/ps5-package
dentro do repositorio. Cada entrega bem-sucedida tem sua propria pasta.

.EXAMPLE
./Build-DeadSpace2-PS5.ps1 -RepoRoot 'C:\Dev\Dead-Space-2-Recomp-Ps5' -Distro Ubuntu-24.04 -Disc1 'D:\DS2\Disc 1.iso' -TitleUpdate 'D:\DS2\TU2\disc001\default.xexp' -Disc2 'D:\DS2\Disc 2.iso' -Jobs 8

.EXAMPLE
./Build-DeadSpace2-PS5.ps1 -Distro Ubuntu-24.04 -BuildOnly

.EXAMPLE
./Build-DeadSpace2-PS5.ps1 -Distro Ubuntu-24.04 -Disc1 'D:\DS2\Disc 1' -Disc2 'D:\DS2\Disc 2' -UpdateDir 'D:\DS2\Updates' -DlcDir 'D:\DS2\DLC'
#>
[CmdletBinding(DefaultParameterSetName = 'Package')]
param(
    [string] $RepoRoot = (Get-Location).Path,
    [string] $PayloadSdk,
    [string] $Ps5Vulkan,
    [string] $RexGlueSource,
    [string] $RexGluePrefix,
    [Parameter(Mandatory, ParameterSetName = 'Package')] [string] $Disc1,
    [Parameter(ParameterSetName = 'Package')] [string] $TitleUpdate,
    [Parameter(ParameterSetName = 'Package')] [string] $UpdateDir,
    [Parameter(ParameterSetName = 'Package')] [string] $Disc2,
    [Parameter(Mandatory, ParameterSetName = 'BuildOnly')] [switch] $BuildOnly,
    [string] $DlcDir,
    # Pasta do projeto ReXGlue gerado para o titulo (ex.: a saida do codegen de um XEX). Vazio usa src_tu2.
    [string] $GeneratedDir,
    [string] $OutputRoot,
    [string] $RadvArchive,
    [string] $HostClang,
    [string] $Distro,
    [string] $LogPath,
    [string] $DepsCache,
    [switch] $SkipApt,
    [ValidateRange(1, 1024)] [int] $Jobs = 4
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($RexGlueSource -and $RexGluePrefix) {
    throw 'Use -RexGlueSource para compilar o ReXGlue ou -RexGluePrefix para usar uma instalacao existente.'
}
if (-not $BuildOnly -and [bool]$TitleUpdate -eq [bool]$UpdateDir) {
    throw 'Informe -TitleUpdate (arquivo default.xexp) ou -UpdateDir (pasta com os pacotes do Title Update 2).'
}

$config = @{
    repo = $RepoRoot
    sdk = $PayloadSdk
    vulkan = $Ps5Vulkan
    rex_source = $RexGlueSource
    rex_prefix = $RexGluePrefix
    disc1 = $Disc1
    update = $TitleUpdate
    disc2 = $Disc2
    build_only = $BuildOnly.IsPresent
    output = $OutputRoot
    radv = $RadvArchive
    clang = $HostClang
    jobs = $Jobs
    skip_apt = $SkipApt.IsPresent
    log = $LogPath
    update_dir = $UpdateDir
    dlc = $DlcDir
    gen_dir = $GeneratedDir
    deps_cache = $DepsCache
} | ConvertTo-Json -Compress
$configArg = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($config))

$buildScript = @'
set -Eeuo pipefail
shopt -s inherit_errexit
export LC_ALL=C.UTF-8
umask 022
# O PS5_PayloadSDK usa clang-18 e lld-18. O RADV (meson) precisa do llvm-config do mesmo major:
# sem isso o meson pega o LLVM 20 do sistema e falha nos modulos do LLVM.
if [[ -x /usr/lib/llvm-18/bin/llvm-config ]]; then
    export PATH="/usr/lib/llvm-18/bin:$PATH"
    # O meson le LLVM_CONFIG antes de procurar llvm-config no PATH.
    export LLVM_CONFIG=/usr/lib/llvm-18/bin/llvm-config
fi

fail() { printf 'Erro: %s\n' "$*" >&2; exit 1; }
need_file() { [[ -s "$1" && -f "$1" ]] || fail "Arquivo ausente ou vazio: $1"; }
need_exe() { [[ -f "$1" && -x "$1" ]] || fail "Executavel Linux ausente ou sem permissao: $1"; }
build_start=$SECONDS
step_start=
elapsed() { printf '%dm%02ds' $(($1 / 60)) $(($1 % 60)); }
# Cada etapa comeca com "==> " (o PS5 Builder mostra essa linha no status) e informa
# a hora e o tempo total; ao comecar a proxima, informa quanto a anterior levou.
step() {
    if [[ -n $step_start ]]; then
        printf '    etapa concluida em %s\n' "$(elapsed $((SECONDS - step_start)))"
    fi
    step_start=$SECONDS
    printf '\n==> [%s | total %s] %s\n' "$(date +%H:%M:%S)" "$(elapsed $((SECONDS - build_start)))" "$1"
}
# Ninja mostra o progresso de cada comando: feitos/total, porcentagem e segundos.
export NINJA_STATUS='[%f/%t %p | %es] '
trap 'printf "Falha na linha %s do fluxo WSL. Veja a mensagem anterior.\n" "$LINENO" >&2' ERR

[[ $(uname -m) == x86_64 ]] || fail 'Use uma distribuicao WSL 2 x86-64.'
for cmd in python3 sha256sum flock realpath mktemp; do
    command -v "$cmd" >/dev/null || fail "Instale $cmd na distribuicao Linux."
done

# JSON mantem os caminhos como dados, inclusive aspas, espacos e caracteres Unicode.
settings=$(python3 -c '
import base64, json, sys
cfg = json.loads(base64.b64decode(sys.argv[1]))
for key in ("repo", "sdk", "vulkan", "rex_source", "rex_prefix", "disc1", "update",
            "disc2", "output", "radv", "clang", "jobs", "build_only", "skip_apt", "log",
            "update_dir", "dlc", "deps_cache", "gen_dir"):
    value = cfg.get(key, False if key == "skip_apt" else None)
    raw = "" if value is None else str(value)
    if any(ord(char) < 32 for char in raw):
        sys.exit(f"Caractere de controle no parametro {key}")
    print(raw)
' "$1")
mapfile -t args <<< "$settings"
# $(...) removes trailing newlines, so an empty last value (the cache folder) disappears.
while (( ${#args[@]} < 19 )); do args+=(""); done
to_linux() {
    local path=$1
    if [[ "$path" =~ ^[a-zA-Z]:[\\/] ]]; then
        path=$(wslpath -a -u "$path") || fail "Caminho Windows inacessivel: $1"
    fi
    [[ $path == /* ]] || fail "Use um caminho absoluto Windows ou WSL: $path"
    realpath -m -- "$path"
}

pending=
work=
log_pid=
cleanup() {
    if [[ -n "$work" ]]; then rm -rf -- "$work"; fi
    if [[ -n "$pending" ]]; then rm -rf -- "$pending"; fi
    if [[ -n "$log_pid" ]]; then
        exec 1>&3 2>&4 3>&- 4>&-
        wait "$log_pid" || true
    fi
}
trap cleanup EXIT
if [[ -n ${args[14]:-} ]]; then
    log=$(to_linux "${args[14]}")
    mkdir -p -- "$(dirname -- "$log")"
    touch -- "$log"
    # Keep the terminal attached for sudo and mirror the build output to disk.
    exec 3>&1 4>&2
    exec > >(tee -a -- "$log" >&3) 2>&1
    log_pid=$!
fi

repo=$(to_linux "${args[0]}")
need_file "$repo/ps5/toolchain.cmake"
sdk_revision=27d76d74f3c83b65092b4d2ed3b2374a95af5c3b
vulkan_revision=3929c4528604cedb6775af4ef2d7ee37239e28ac
rex_revision=d6a3c635e48ede1b188c4d5084a1b1254a1bea3a
# Cache global de dependencias PS5, compartilhado entre builds e projetos. Cada entrada
# fica numa pasta com a revisao no nome, entao revisoes diferentes convivem.
deps="${PS5_DEPS_HOME:-${XDG_CACHE_HOME:-$HOME/.cache}/ps5-deps}"
if [[ -n ${args[17]} ]]; then deps=$(to_linux "${args[17]}"); fi
[[ "$deps" != *[[:space:]]* ]] ||
    fail 'Use um cache de dependencias sem espacos no caminho. O SDK instalado nele vai para as flags do CMake.'
sdk="$deps/ps5-payload-sdk-${sdk_revision:0:12}"
if [[ -n ${args[1]} ]]; then sdk=$(to_linux "${args[1]}"); fi
[[ "$sdk" != *[[:space:]]* ]] ||
    fail 'Instale o PS5_PayloadSDK em um caminho Linux sem espacos. A toolchain CMake usa esse caminho nas flags.'
vulkan="$deps/PS5_Vulkan-${vulkan_revision:0:12}"
if [[ -n ${args[2]} ]]; then vulkan=$(to_linux "${args[2]}"); fi
rex_source=
rex_prefix=
if [[ -n ${args[3]} ]]; then
    rex_source=$(to_linux "${args[3]}")
elif [[ -n ${args[4]} ]]; then
    rex_prefix=$(to_linux "${args[4]}")
else
    rex_source="$deps/rexglue-sdk-ps5-${rex_revision:0:12}"
fi
output="$repo/build/ps5-package"
if [[ -n ${args[8]} ]]; then output=$(to_linux "${args[8]}"); fi
radv=
radv_store=
mesa_revision=
# O RADV fica no cache em radv/<Mesa>-sdk<SDK>-release: so e compilado de novo quando a
# revisao do Mesa (fixada pelo PS5_Vulkan) ou a do PS5_PayloadSDK muda.
resolve_radv() {
    if [[ -n ${args[9]} ]]; then radv=$(to_linux "${args[9]}"); return 0; fi
    local script="$vulkan/tools/build-radv.sh" sdk_rev
    [[ -f "$script" && -r "$sdk/.ps5-sdk-revision" ]] || return 0
    mesa_revision=$(sed -nE 's/^mesa_revision=\$\{PS5_MESA_REVISION:-([0-9a-f]{40})\}$/\1/p' "$script")
    [[ $mesa_revision =~ ^[0-9a-f]{40}$ ]] ||
        fail 'O checkout PS5_Vulkan nao declara a revisao do Mesa no formato esperado. Use -RadvArchive com um build existente.'
    sdk_rev=$(<"$sdk/.ps5-sdk-revision")
    radv_store="$deps/radv/${mesa_revision:0:12}-sdk${sdk_rev:0:12}-release"
    radv="$radv_store/lib/libvulkan_radeon.ps5.a"
}
resolve_radv
jobs=${args[11]}
build_only=${args[12]}
skip_apt=${args[13]}

install_host_packages() {
    [[ $skip_apt != True ]] || return 0
    local packages=(build-essential ca-certificates cmake git ninja-build pkg-config python3
        clang-18 lld-18 llvm-18 llvm-18-dev libclang-rt-18-dev wget unzip rsync
        python3-venv python3-mako python3-packaging python3-yaml python3-ply
        bison flex zlib1g-dev libelf-dev libdrm-dev libexpat1-dev
        libclang-18-dev libclang-cpp18-dev libclc-18 libclc-18-dev
        libllvmspirvlib-18-dev spirv-tools spirv-headers glslang-tools)
    local missing=() package
    local ID= VERSION_ID=
    source /etc/os-release
    [[ $ID == ubuntu && $VERSION_ID == 24.04 ]] ||
        fail 'A preparacao via APT usa Ubuntu 24.04. Em outra distribuicao, prepare as ferramentas equivalentes e use -SkipApt.'
    for package in "${packages[@]}"; do
        if [[ $(dpkg-query -W -f='${db:Status-Status}' "$package" 2>/dev/null) != installed ]]; then
            missing+=("$package")
        fi
    done
    if (( ${#missing[@]} )); then
        local admin=()
        if (( EUID != 0 )); then
            command -v sudo >/dev/null || fail 'Instale sudo ou execute como root no WSL.'
            admin=(sudo)
        fi
        step 'Instalando os pacotes ausentes no Ubuntu'
        "${admin[@]}" apt-get update
        "${admin[@]}" apt-get install --yes --no-install-recommends "${missing[@]}"
    fi
}

checkout_pinned() {
    local target=$1 origin=$2 revision=$3 staging
    if [[ -e "$target" ]]; then
        [[ -d "$target/.git" && $(git -C "$target" rev-parse HEAD) == "$revision" ]] ||
            fail "Checkout gerenciado fora da revisao $revision: $target"
        return 0
    fi
    staging=$(mktemp -d "$deps/.checkout.XXXXXX")
    if ! (git -C "$staging" init --quiet &&
        git -C "$staging" remote add origin "$origin" &&
        git -C "$staging" fetch --progress --depth=1 origin "$revision" &&
        git -C "$staging" checkout --quiet --detach FETCH_HEAD &&
        mv -T -- "$staging" "$target"); then
        rm -rf -- "$staging"
        fail "Falha ao obter $origin na revisao $revision."
    fi
}

prepare_sdk() (
    local source_dir="$deps/PS5_PayloadSDK-${sdk_revision:0:12}"
    checkout_pinned "$source_dir" https://github.com/renan-marcel/PS5_PayloadSDK.git "$sdk_revision"
    local exported
    exported=$(mktemp -d "$deps/.sdk-source.XXXXXX")
    trap 'rm -rf -- "$exported"' EXIT
    git -C "$source_dir" archive "$sdk_revision" | tar -x -C "$exported"
    LLVM_CONFIG="$llvm_config" bash "$exported/platform/tools/setup-sdk.sh" "$sdk" "$sdk_revision" "$deps"
)

prepare_native_tool() {
    local native="$vulkan/tooling/native" clangxx="$llvm_bin/clang++" archive temp
    archive=$("$clangxx" -print-file-name=libz.a)
    need_file "$archive"
    mkdir -p -- "$vulkan/build/host"
    temp=$(mktemp "$native_tool.XXXXXX")
    if ! "$clangxx" -std=c++20 -O2 -Wall -Wextra -Werror \
        "$native/native_app_builder.cpp" "$native/self_container.cpp" \
        "$native/elf_object.cpp" "$native/sce_module_writer.cpp" "$archive" -o "$temp"; then
        rm -f -- "$temp"
        fail 'Falha ao compilar ps5-native-tool.'
    fi
    chmod +x -- "$temp"
    mv -fT -- "$temp" "$native_tool"
}

prepare_radv() (
    local radv_script="$vulkan/tools/build-radv.sh" radv_sdk="$vulkan/.deps/native/ps5-payload-sdk"
    local mesa meson_env ninja_runner built staging
    command -v glslangValidator >/dev/null || fail 'Instale o pacote glslang-tools para compilar o RADV.'
    need_file "$radv_script"
    need_file "$sdk/.ps5-sdk-revision"
    [[ -n "$radv_store" ]] || fail 'Revisao do Mesa ou do PS5_PayloadSDK desconhecida para o RADV.'
    printf '    Mesa %s, PS5_PayloadSDK %s\n    destino: %s\n' "${mesa_revision:0:12}" \
        "$(head -c 12 "$sdk/.ps5-sdk-revision")" "$radv_store"
    mesa="$deps/PS5_Mesa-${mesa_revision:0:12}"
    checkout_pinned "$mesa" https://github.com/renan-marcel/PS5_Mesa.git "$mesa_revision"

    mkdir -p -- "$(dirname -- "$radv_sdk")"
    if [[ -L "$radv_sdk" ]]; then
        # Link criado por este script: aponta para o SDK deste build.
        ln -sfn -- "$sdk" "$radv_sdk"
    elif [[ -e "$radv_sdk" ]]; then
        [[ $(realpath -e -- "$radv_sdk") == "$(realpath -e -- "$sdk")" ]] ||
            fail "O PS5_Vulkan ja usa outro SDK em $radv_sdk. Indique esse SDK com -PayloadSdk ou use o checkout gerenciado."
    else
        ln -s -- "$sdk" "$radv_sdk"
    fi

    meson_env="$deps/meson-1.7.2"
    if [[ ! -x "$meson_env/bin/meson" ]]; then
        python3 -m venv --system-site-packages "$meson_env"
        "$meson_env/bin/python" -m pip install --disable-pip-version-check 'meson==1.7.2'
    fi
    ninja_runner="$deps/ninja-radv"
    # O build-radv.sh manda a saida do Ninja para um log. O runner copia tudo para
    # esse log e mostra o progresso no terminal (fd 5) a cada 2%.
    cat > "$ninja_runner" <<'RUN_NINJA'
#!/usr/bin/env bash
set -o pipefail
NINJA_STATUS='[%f/%t] ' ninja -j "$DS2_BUILD_JOBS" "$@" | awk '
    { print; fflush() }
    /^\[[0-9]+\/[0-9]+\]/ {
        split(substr($1, 2), n, "/"); done = n[1] + 0; total = n[2] + 0
        pct = total ? int(done * 100 / total) : 0
        if (pct != last && (pct % 2 == 0 || done == total)) {
            last = pct
            printf "    RADV [%d/%d %d%%]\n", done, total, pct > "/dev/stderr"
        }
    }' 2>&5
RUN_NINJA
    chmod +x -- "$ninja_runner"
    built="$vulkan/.deps/native/radv-release"
    # O upstream usa PROVENANCE.txt para reaproveitar o build. Sem o arquivo, ele recompila.
    [[ -s "$built/lib/libvulkan_radeon.ps5.a" ]] || rm -f -- "$built/PROVENANCE.txt"
    printf '    log do Ninja: %s\n' "$vulkan/.deps/work/radv-build-ps5-release.log"
    PATH="$meson_env/bin:$llvm_bin:$PATH" CC="$llvm_bin/clang" CXX="$llvm_bin/clang++" \
        DS2_BUILD_JOBS="$jobs" NINJA="$ninja_runner" MESON="$meson_env/bin/meson" \
        PS5_MESA_FORK="$mesa" PS5_MESA_REVISION="$mesa_revision" bash "$radv_script" release 5>&1
    need_file "$built/lib/libvulkan_radeon.ps5.a"
    mkdir -p -- "$deps/radv"
    staging=$(mktemp -d "$deps/radv/.staging.XXXXXX")
    cp -a -- "$built/." "$staging/"
    # Sob o bootstrap.lock: uma entrada sem o arquivo e restante de um build interrompido.
    rm -rf -- "$radv_store"
    mv -T -- "$staging" "$radv_store"
    need_file "$radv"
)

native_tool="$vulkan/build/host/ps5-native-tool"
runtime="$vulkan/runtime/libc.prx"
mkdir -p -- "$deps"
printf 'Cache de dependencias: %s\n' "$deps"
exec 8>"$deps/bootstrap.lock"
flock --exclusive 8
if [[ -z ${args[1]} && ! -s "$sdk/target/lib/libps5platform.a" ||
      -z ${args[2]} && ! -d "$vulkan/.git" ||
      -z ${args[3]} && -z ${args[4]} && ! -d "$rex_source/.git" ||
      ! -x "$native_tool" || ! -s "$runtime" || ( -z ${args[9]} && ! -s "$radv" ) ]]; then
    install_host_packages
fi
for cmd in cmake ninja; do
    command -v "$cmd" >/dev/null || fail "Instale $cmd na distribuicao Linux."
done
if [[ ( -z ${args[1]} && ! -s "$sdk/target/lib/libps5platform.a" ) ||
      ! -x "$native_tool" || ! -s "$runtime" || ( -z ${args[9]} && ! -s "$radv" ) ]]; then
    llvm_config=$(command -v llvm-config-18) || fail 'O bootstrap exige llvm-config-18.'
    llvm_bin=$("$llvm_config" --bindir)
fi
if [[ -z ${args[1]} ]]; then
    if [[ ! -s "$sdk/target/lib/libps5platform.a" ]]; then
        step 'Instalando PS5_PayloadSDK e ps5platform'
        rm -f -- "$sdk/.ps5-sdk-revision"
        prepare_sdk
    fi
    [[ -r "$sdk/.ps5-sdk-revision" && $(<"$sdk/.ps5-sdk-revision") == "$sdk_revision" ]] ||
        fail "PS5_PayloadSDK gerenciado fora da revisao esperada: $sdk"
fi
if [[ -z ${args[2]} ]]; then
    step 'Preparando o checkout PS5_Vulkan'
    checkout_pinned "$vulkan" https://github.com/renan-marcel/PS5_Vulkan.git "$vulkan_revision"
fi
if [[ ! -x "$native_tool" ]]; then
    step 'Compilando ps5-native-tool'
    prepare_native_tool
fi
if [[ ! -s "$runtime" ]]; then
    step 'Gerando o runtime libc.prx do PS5_Vulkan'
    need_file "$vulkan/tools/rebuild-libc.sh"
    PATH="$llvm_bin:$PATH" CXX="$llvm_bin/clang++" BUILD_JOBS="$jobs" \
        TAR_OPTIONS="${TAR_OPTIONS:+$TAR_OPTIONS }--no-same-owner" \
        bash "$vulkan/tools/rebuild-libc.sh"
    need_file "$runtime"
fi
resolve_radv
if [[ -z ${args[9]} && ! -s "$radv" ]]; then
    step 'Compilando RADV Release para PS5 (so quando o Mesa ou o SDK mudam)'
    prepare_radv
elif [[ -z ${args[9]} ]]; then
    printf 'RADV reaproveitado do cache: %s\n' "$radv_store"
fi
if [[ -z ${args[3]} && -z ${args[4]} ]]; then
    step 'Preparando o checkout ReXGlue Prospero'
    checkout_pinned "$rex_source" https://github.com/renan-marcel/rexglue-sdk-ps5.git "$rex_revision"
    git -C "$rex_source" submodule update --progress --init --recursive --jobs "$jobs"
fi
flock --unlock 8
exec 8>&-

step 'Validando toolchain e dependencias'
cmake_version=$(cmake --version)
[[ "$cmake_version" =~ ^cmake\ version\ ([0-9]+)\.([0-9]+) ]] || fail 'Versao de CMake desconhecida.'
(( BASH_REMATCH[1] > 3 || (BASH_REMATCH[1] == 3 && BASH_REMATCH[2] >= 25) )) ||
    fail 'O projeto exige CMake 3.25 ou superior.'
toolchain=$repo/ps5/toolchain.cmake
sce_sys=$repo/ps5/sce_sys
for file in "$repo/CMakeLists.txt" "$toolchain" "$sce_sys/param.json" "$repo/ps5/tools/link.sh" \
    "$repo/src_tu2/sources.cmake" "$sdk/target/include/ps5platform/kernel.h" \
    "$sdk/target/include/c++/v1/type_traits" "$sdk/target/lib/libps5platform.a" \
    "$sdk/target/lib/libc++abi.a" "$sdk/target/lib/libunwind.a" "$radv" \
    "$vulkan/tools/radv-link.sh" "$vulkan/tooling/prospero-clang18" \
    "$vulkan/runtime/libc.prx" "$vulkan/runtime/libc.prx.sha256"; do
    need_file "$file"
done
for file in "$sdk/bin/prospero-clang" "$sdk/bin/prospero-clang++" "$sdk/bin/prospero-lld" \
    "$sdk/bin/llvm-nm" "$vulkan/build/host/ps5-native-tool"; do
    need_exe "$file"
done
if [[ -z ${args[10]} ]]; then
    clang=$(command -v clang-18 || command -v clang || true)
elif [[ ${args[10]} == /* || ${args[10]} =~ ^[a-zA-Z]:[\\/] ]]; then
    clang=$(to_linux "${args[10]}")
else
    clang=$(command -v "${args[10]}" || true)
fi
[[ -n "$clang" ]] || fail 'Instale Clang com compiler-rt ou informe -HostClang.'
need_exe "$clang"
resource_dir=$("$clang" --print-resource-dir)
need_file "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
(cd "$vulkan/runtime" && sha256sum --check --strict --quiet libc.prx.sha256)

if [[ -n "$rex_source" ]]; then
    need_file "$rex_source/CMakeLists.txt"
    need_file "$rex_source/thirdparty/vulkan-headers/include/vulkan/vulkan.h"
else
    [[ -d "$rex_prefix" ]] || fail "Prefixo ReXGlue inexistente: $rex_prefix"
fi
title_id=$(python3 - "$sce_sys/param.json" <<'PYTHON'
import json, re, sys
with open(sys.argv[1], encoding="utf-8") as file:
    title = json.load(file)["titleId"]
if not re.fullmatch(r"[A-Za-z0-9_-]+", title):
    sys.exit("titleId invalido em ps5/sce_sys/param.json")
print(title)
PYTHON
)

export PS5_PAYLOAD_SDK="$sdk" PS5_VULKAN="$vulkan" RADV_ARCHIVE="$radv" PS5_CLANG="$clang"
cache_key=$(printf '%s\0' "$repo" "$sdk" "$vulkan" "$rex_source" "$rex_prefix" "$clang" | sha256sum)
cache="${XDG_CACHE_HOME:-$HOME/.cache}/ds2-ps5/${cache_key:0:16}"
mkdir -p -- "$cache" "$output"
exec 9>"$cache/build.lock"
flock --exclusive 9

pending=$(mktemp -d "$output/.partial.XXXXXX")
work=$(mktemp -d "$cache/media.XXXXXX")
# Discos aceitos (NTSC, PAL e USA/Asia Rev 1) e o default.xexp do TU2 que corresponde a cada Disco 1.
declare -A disc1_update=(
    [928597ddb80240b8aefeef0a70a9476ee85d6de733035b326dd155c2094a3408]=8d386d37e8f71937b9d9c4b34bdbf85240101479c8aaece1002d94e7cdc01ec2
    [9bf5d8c65b4500c8b775b4605ae4a0e4f9c3c06a4cd1ed554827b133c21d76ac]=e58d61332bb58121158959ba7835ad236c998db6218fa34656fbb7ce74fd8efd
    [23049efc7e4aa4d8af6b26135f9235a5b8ff68a45c1b5b6dbd303a425293e529]=04db009193c0bab3772c636307965678f5b936d7762b35f88d1afe0a77a3186f
)
disc2_hashes='78d834922b39a68de45b0da319b9d90d28d62d7db1d12e0c8446dbf302c18a6e c84cccccbe768c71c6326d4cd762ee37b3eb78ba2f2de46ca343682619ab1c94 56c5e7e7037af227b704e634d46f2a60b9b04bf2e896dc2a6dcf83fb0ae88e85'
check_hash() {
    local actual hash
    actual=$(sha256sum < "$1")
    for hash in $2; do
        [[ ${actual%% *} != "$hash" ]] || return 0
    done
    fail "SHA-256 divergente em $1 (${actual%% *}; esperado: $2)."
}
read_disc() {
    local path=$1 number=$2 hash=$3
    local extracted="$work/disc$number.xex"
    if [[ -d "$path" ]]; then
        [[ "$output/" != "$path/"* ]] || fail 'Use -OutputRoot fora da pasta do disco extraido.'
        need_file "$path/default.xex"
        [[ -f "$path/disc${number}_info.txt" ]] || fail "Marcador do Disco $number ausente em $path"
        [[ -z $(find "$path" ! -type f ! -type d -print -quit) ]] ||
            fail "Use uma pasta extraida com arquivos e diretorios normais: $path"
        cp -- "$path/default.xex" "$extracted"
    else
        need_file "$path"
        python3 "$repo/tools/extract_xex.py" "$path" "$extracted"
    fi
    check_hash "$extracted" "$hash"
}

if [[ $build_only == False ]]; then
    step 'Validando a midia local e o TU2'
    disc1=$(to_linux "${args[5]}")
    disc2=
    read_disc "$disc1" 1 "${!disc1_update[*]}"
    disc1_hash=$(sha256sum < "$work/disc1.xex")
    disc1_hash=${disc1_hash%% *}
    if [[ -n ${args[15]} ]]; then
        # Cada pacote do TU2 traz no cabecalho o Media ID do disco que ele atualiza.
        update_dir=$(to_linux "${args[15]}")
        media=$(python3 "$repo/tools/find_stfs.py" media "$work/disc1.xex")
        mapfile -d '' tu_packages < <(python3 "$repo/tools/find_stfs.py" packages "$update_dir" \
            --type B0000 --media "$media")
        (( ${#tu_packages[@]} == 1 )) ||
            fail "Esperado um pacote do Title Update para o Media ID $media em $update_dir; encontrados ${#tu_packages[@]}."
        printf 'Title Update do Disco 1 (Media ID %s): %s\n' "$media" "${tu_packages[0]}"
        python3 "$repo/tools/extract_dlc.py" "${tu_packages[0]}" --user-root "$work/tu" >/dev/null
        update=$(find "$work/tu" -path '*/disc001/default.xexp' -type f -print -quit)
        [[ -n "$update" ]] || fail "O pacote ${tu_packages[0]} nao contem disc001/default.xexp."
    else
        update=$(to_linux "${args[6]}")
    fi
    need_file "$update"
    cp -- "$update" "$work/default.xexp"
    check_hash "$work/default.xexp" "${disc1_update[$disc1_hash]}"
    if [[ -n ${args[7]} ]]; then
        disc2=$(to_linux "${args[7]}")
        read_disc "$disc2" 2 "$disc2_hashes"
    fi
fi
dlc_packages=()
# The last setting is empty when -DlcDir is omitted, and the command substitution above drops it,
# so the array can end at index 15.
if [[ -n ${args[16]:-} ]]; then
    step 'Procurando os pacotes de DLC'
    dlc_dir=$(to_linux "${args[16]}")
    mapfile -d '' dlc_packages < <(python3 "$repo/tools/find_stfs.py" packages "$dlc_dir" --type 2)
    (( ${#dlc_packages[@]} )) || fail "Nenhum pacote de DLC do Dead Space 2 em $dlc_dir."
    printf 'DLC: %s\n' "${dlc_packages[@]}"
fi

common=(-G Ninja --toolchain "$toolchain" -DCMAKE_BUILD_TYPE=Release "-DDS2_PS5_SDK_ROOT=$sdk")
if [[ -n "$rex_source" ]]; then
    step 'Compilando e instalando ReXGlue para Prospero'
    rex_prefix=$cache/rexglue-install
    cmake -S "$rex_source" -B "$cache/rexglue-build" "${common[@]}" \
        -DREXGLUE_USE_VULKAN=ON -DREXGLUE_USE_D3D12=OFF -DREXGLUE_ENABLE_TRACY=OFF \
        -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_BUILD_TOOLS=OFF -DREXGLUE_PRESENT_FSR_SHADERS=ON \
        "-DCMAKE_INSTALL_PREFIX=$rex_prefix"
    cmake --build "$cache/rexglue-build" --parallel "$jobs"
    # O instalador do ReXGlue grava o registro CMake no HOME. O titulo
    # encontra o SDK pelo prefixo explicito, sem precisar do registro do usuario.
    mkdir -p -- "$cache/rexglue-home"
    HOME="$cache/rexglue-home" cmake --install "$cache/rexglue-build"
fi
for lib in librexkernel.a librexppc.a librexgpu-xenos-vulkan.a; do
    [[ -n $(find "$rex_prefix" -name "$lib" -type f -print -quit) ]] ||
        fail "O prefixo ReXGlue precisa conter $lib: $rex_prefix"
done

step 'Compilando e gerando o titulo PS5'
# O dist temporario muda o comando de link do Ninja. Isso recria os arquivos
# do titulo a cada entrega e permite reaproveitar os objetos ja compilados.
gen_args=()
if [[ -n ${args[18]:-} ]]; then gen_args=("-DDS2_GEN_DIR=$(to_linux "${args[18]}")"); fi
cmake -S "$repo" -B "$cache/app-build" "${common[@]}" "-DCMAKE_PREFIX_PATH=$rex_prefix" \
    -DDS2_TARGET=tu2 -DDS2_MODS=OFF -DDS2_CRASHDUMP=OFF "-DDS2_PS5_DIST=$pending" "${gen_args[@]}"
cmake --build "$cache/app-build" --target ds2_rex_diagnostic --parallel "$jobs"

app="$pending/$title_id"
need_file "$app/eboot.bin"
need_file "$app/sce_sys/param.json"
need_file "$app/sce_module/libc.prx"
python3 - "$app/sce_sys/param.json" "$title_id" <<'PYTHON'
import json, sys
with open(sys.argv[1], encoding="utf-8") as file:
    if json.load(file)["titleId"] != sys.argv[2]:
        sys.exit("titleId final diverge da pasta. Confira ps5/local/param_overrides.json.")
PYTHON

# Pasta comum da ROM e do DLC: fica fora das entregas, que so levam os binarios. Cada slot de
# disco guarda o hash do XEX num marcador; se o disco nao mudou, nada e copiado de novo.
shared="$repo/build/ps5-shared"
share_slot() {
    # $1 origem (pasta extraida ou ISO), $2 nome do slot (disc1|disc2), $3 sha256 do XEX
    local source=$1 name=$2 key=$3 slot marker
    if [[ -d "$source" ]]; then slot="$shared/rom/$name"; else slot="$shared/rom/$name.iso"; fi
    marker="$slot.key"
    if [[ -e "$slot" && -f "$marker" && $(<"$marker") == "$key" ]]; then
        return 0
    fi
    rm -rf -- "$slot" "$marker"
    if [[ -d "$source" ]]; then
        cp -R --reflink=auto -- "$source" "$slot.partial"
        mv -T -- "$slot.partial" "$slot"
    else
        cp --reflink=auto -- "$source" "$slot.partial"
        mv -- "$slot.partial" "$slot"
    fi
    printf '%s' "$key" > "$marker"
}
# Nome do disco no console (/app0/...): pasta ou ISO, conforme a origem.
remote_disc_name() {
    if [[ -d "$1" ]]; then printf '%s' "$2"; else printf '%s.iso' "$2"; fi
}
if [[ $build_only == False ]]; then
    step 'Atualizando a pasta compartilhada da ROM'
    mkdir -p -- "$shared/rom"
    share_slot "$disc1" disc1 "$disc1_hash"
    if [[ -n "$disc2" ]]; then
        share_slot "$disc2" disc2 "$(sha256sum < "$work/disc2.xex")"
    fi
    mkdir -p -- "$shared/rom/game"
    cp -- "$work/disc1.xex" "$shared/rom/game/default.xex"
    cp -- "$work/default.xexp" "$shared/rom/game/default.xexp"
    # A entrega leva so o ds2.toml; os discos e o game/ sao enviados de rom/ junto com ela.
    printf 'ds2_iso = "/app0/%s"\n' "$(remote_disc_name "$disc1" disc1)" > "$app/ds2.toml"
    if [[ -n "$disc2" ]]; then
        printf 'ds2_disc2_iso = "/app0/%s"\n' "$(remote_disc_name "$disc2" disc2)" >> "$app/ds2.toml"
    fi
fi
if (( ${#dlc_packages[@]} )); then
    # O runtime monta o DLC a partir da pasta do usuario (/data/ds2), nao de /app0.
    step 'Extraindo o DLC para a pasta compartilhada'
    mkdir -p -- "$shared/data"
    for package in "${dlc_packages[@]}"; do
        dlc_name=$(basename -- "$package")
        if [[ -f "$shared/data/.done-$dlc_name" ]]; then
            continue
        fi
        python3 "$repo/tools/extract_dlc.py" "$package" --user-root "$shared/data/ds2-data"
        touch -- "$shared/data/.done-$dlc_name"
    done
fi

delivery="$output/$(date -u +%Y%m%dT%H%M%SZ)-${pending##*.}"
mv -T -- "$pending" "$delivery"
pending=
printf '    etapa concluida em %s\n\nBuild concluido em %s.\n' "$(elapsed $((SECONDS - step_start)))" \
    "$(elapsed $((SECONDS - build_start)))"
if [[ -d "$shared/data/ds2-data" ]]; then
    printf '\nDLC (pasta compartilhada): %s\n' "$shared/data/ds2-data"
    if command -v wslpath >/dev/null && windows_path=$(wslpath -w "$shared/data/ds2-data"); then
        printf 'DLC no Windows: %s\n' "$windows_path"
    fi
fi
if [[ -d "$shared/rom" ]]; then
    printf 'ROM (pasta compartilhada): %s\n' "$shared/rom"
fi
if [[ $build_only == True ]]; then
    printf '\nPasta do titulo para teste de build: %s/%s\n' "$delivery" "$title_id"
else
    printf '\nPasta do titulo para transferencia: %s/%s\n' "$delivery" "$title_id"
fi
if command -v wslpath >/dev/null; then
    if windows_path=$(wslpath -w "$delivery/$title_id"); then
        printf 'No Windows: %s\n' "$windows_path"
    fi
fi
'@

$processInfo = [Diagnostics.ProcessStartInfo]::new()
$processInfo.UseShellExecute = $false
if ($IsWindows) {
    $processInfo.FileName = (Get-Command wsl.exe -CommandType Application -TotalCount 1).Source
    if ($Distro) {
        $processInfo.ArgumentList.Add('--distribution')
        $processInfo.ArgumentList.Add($Distro)
    }
    $processInfo.ArgumentList.Add('--exec')
} elseif ($IsLinux) {
    $processInfo.FileName = (Get-Command bash -CommandType Application -TotalCount 1).Source
    if ($Distro) { throw '-Distro so se aplica ao WSL iniciado pelo Windows.' }
} else {
    throw 'Execute no Windows com WSL 2 ou dentro da distribuicao Linux.'
}

$body = [Text.Encoding]::UTF8.GetBytes(($buildScript -replace '\r\n', "`n") + "`n")
$tempScript = [IO.Path]::GetTempFileName()
try {
    [IO.File]::WriteAllBytes($tempScript, $body)
    $scriptPath = $tempScript
    if ($IsWindows) {
        $wslArgs = @($processInfo.ArgumentList)
        foreach ($arg in @('wslpath', '-a', '-u', $tempScript)) {
            $processInfo.ArgumentList.Add($arg)
        }
        $processInfo.RedirectStandardOutput = $true
        $processInfo.StandardOutputEncoding = [Text.Encoding]::UTF8
        $resolve = [Diagnostics.Process]::Start($processInfo)
        try {
            $scriptPath = $resolve.StandardOutput.ReadToEnd().TrimEnd("`r", "`n")
            $resolve.WaitForExit()
            if ($resolve.ExitCode -ne 0 -or -not $scriptPath.StartsWith('/')) {
                throw 'Falha ao abrir a distribuicao WSL ou resolver o arquivo temporario. Confira o nome em wsl --list --verbose.'
            }
        } finally {
            $resolve.Dispose()
        }
        $processInfo.ArgumentList.Clear()
        foreach ($arg in ($wslArgs + 'bash')) {
            $processInfo.ArgumentList.Add($arg)
        }
        $processInfo.RedirectStandardOutput = $false
        $processInfo.StandardOutputEncoding = $null
    }
    $processInfo.ArgumentList.Add($scriptPath)
    $processInfo.ArgumentList.Add($configArg)
    # O stdin fica ligado ao terminal para o sudo solicitar a senha do WSL.
    $process = [Diagnostics.Process]::Start($processInfo)
    try {
        $process.WaitForExit()
        if ($process.ExitCode -ne 0) {
            throw "O fluxo Linux encerrou com codigo $($process.ExitCode)."
        }
    } finally {
        $process.Dispose()
    }
} finally {
    [IO.File]::Delete($tempScript)
}
