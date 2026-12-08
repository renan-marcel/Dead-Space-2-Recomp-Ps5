# PS5 port foundation

Dead Space 2 uses the checked-in PowerPC TU2 recompilation in `src_tu2/`. The host in `src/app/` starts the game with ReXGlue's Xenos GPU backend. Keep the Xenos shader translator and its Vulkan output as the graphics baseline for the port. The Switch 2 reference uses a different guest ISA and shader translator.

## Compile the PS5 SDK probe

Use CMake 3.25 or newer, an installed PS5_PayloadSDK with `ps5platform` and libc++ headers, and the Vulkan-Headers checkout used by ReXGlue. Use a POSIX host such as WSL if the SDK installation contains POSIX symlinks. The toolchain selects the SDK's `bin/prospero-clang++` wrapper, which also adds `prospero-lld` and the target libraries. Its compiler settings follow the PS5_Vulkan wrapper at [`05d9c17`](https://github.com/renan-marcel/PS5_Vulkan/blob/05d9c173979cfb5711dca0ce236da4b6476fed9b/tooling/prospero-clang18). The reference SDK revision is [`27d76d74`](https://github.com/renan-marcel/PS5_PayloadSDK/tree/27d76d74f3c83b65092b4d2ed3b2374a95af5c3b).

```sh
cmake -S ps5 -B build/ps5-probe \
  --toolchain "$PWD/ps5/toolchain.cmake" \
  -DDS2_PS5_SDK_ROOT=/path/to/ps5-payload-sdk \
  -DDS2_PS5_VULKAN_INCLUDE=/path/to/Vulkan-Headers/include
cmake --build build/ps5-probe --target ds2_ps5_link_probe
```

The probe compiles the SDK's direct-memory declaration and Vulkan display types, then links a minimal target ELF that references the kernel import. It does not create a SELF package or run the game.

## Build the Prospero ReXGlue SDK

Use the `prospero-platform` branch of the PS5 ReXGlue fork ([`renan-marcel/rexglue-sdk-ps5`](https://github.com/renan-marcel/rexglue-sdk-ps5), defining `REX_PLATFORM_PROSPERO` and `REX_PLATFORM_PS5`) with `ps5/toolchain.cmake`. This builds static archives for `rexruntime` (bundling `rexcore`, `rexfilesystem`, `rexui`, `rexinput`, `rexaudio`, and `imgui`) and `rexgpu-xenos` (statically registered for `LoadGpuPlugin("xenos")` without `dlopen`), targeting `VK_KHR_display` (`vk_icdGetInstanceProcAddr`), on-demand 64 KiB direct-memory multi-view guest mappings (`ps5platform/shm.h`), System V x86-64 fibers, `ps5platform/context.h` fault handling, `scePad`, and `sceAudioOut`:

```sh
cmake -S /path/to/rexglue-sdk-ps5 -B build/rexglue-ps5 -G Ninja \
  --toolchain "$PWD/ps5/toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DDS2_PS5_SDK_ROOT=/path/to/ps5-payload-sdk \
  -DREXGLUE_USE_VULKAN=ON \
  -DREXGLUE_USE_D3D12=OFF \
  -DREXGLUE_ENABLE_TRACY=OFF \
  -DREXGLUE_BUILD_TESTS=OFF \
  -DCMAKE_INSTALL_PREFIX=/path/to/ps5-rexglue-install
cmake --build build/rexglue-ps5
cmake --install build/rexglue-ps5
```

## Build the PS5 title

Configure the game with `ps5/toolchain.cmake` against the installed Prospero ReXGlue archives. `ps5/title.cmake` gives the `ds2_rex_diagnostic` link step to `ps5/tools/link-launcher.sh`, which takes the objects, archives and `--whole-archive` groups in CMake's order and passes them to `ps5/tools/link.sh`. That script follows the link recipe of PS5 Longshot Plus:

- PS5_Vulkan's CRT and AGC stubs, then `tools/radv-link.sh` (`radv_link_recipe`), which links RADV `--whole-archive`. Do not link a second zlib; the launcher drops one.
- A local version map for libc names, a pass that binds weak undefined symbols to 0, and a refusal of imports that no module a title loads exports. `ps5/platform/ps5_libc.cpp` defines the libc functions the console does not export (`isatty`, `fork`, `pathconf`, `getcwd` → `/app0`).
- `ps5-native-tool link` and `self --sign`, then `dist/<titleId>/` with `eboot.bin`, `sce_sys/param.json` and `sce_module/libc.prx`.

The build environment needs `PS5_PAYLOAD_SDK` and `PS5_VULKAN` (a PS5_Vulkan checkout with `build/host/ps5-native-tool` and `.deps/native/radv-release/lib/libvulkan_radeon.ps5.a`). `RADV_ARCHIVE` overrides the archive. `PS5_CLANG` names a host clang with Linux x86-64 builtins.

```sh
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk PS5_VULKAN=/path/to/PS5_Vulkan
cmake -S . -B build/ps5 -G Ninja --toolchain "$PWD/ps5/toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DDS2_PS5_SDK_ROOT="$PS5_PAYLOAD_SDK" \
  -DCMAKE_PREFIX_PATH=/path/to/ps5-rexglue-install
cmake --build build/ps5
```

The title folder goes to `build/ps5/dist/PPSA99205/` (`DS2_PS5_DIST`). `ps5/sce_sys/param.json` uses the base-console `attribute3` (`0x140040`). To change keys locally without committing them, put a git-ignored `ps5/local/param_overrides.json`, for example the Pro value `"attribute3": 139722816`.

In game, touchpad + Options opens the settings menu; see [PS5-SETTINGS.md](PS5-SETTINGS.md). Its pure logic has host unit tests: `bash tools/run_cpp_tests.sh` (g++ 13+, no SDK needed).

## Build the Linux host baseline

Build the pinned, patched ReXGlue SDK from `sdk/REXGLUE_BASE.txt` with Clang, Vulkan enabled, and `-DCMAKE_CXX_FLAGS=-march=x86-64-v2` on x86-64. The SDK's Linux UI requires X11/XCB and Wayland development headers (`libx11-xcb-dev` and `libwayland-dev` on Debian). Configure the game against that Linux installation.

```sh
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
  -DCMAKE_PREFIX_PATH=/path/to/linux-rexglue-install
cmake --build build/linux
```

## Runtime work

- Keep the Windows startup diagnostics behind the platform guard in `src/app/ds2_startup_provenance.h`. Other hosts retain settings and source-fingerprint logging. Binary hashes currently come from Windows BCrypt.
- Prospero support (`REX_PLATFORM_PROSPERO` / `REX_PLATFORM_PS5`) is now implemented and cross-compiled in the separate `rexglue-sdk-ps5` fork (`librexruntime.a` + `librexgpu-xenos.a`, without Linux-only `-lm`/`-lpthread` exports or desktop `SDL3`). `sdk/rexglue_ps5.patch` tracks the matching patch against the DS2 SDK tree, commit `e62e789` ("Apply Dead Space 2 ReXGlue baseline patch"). Generate it with `git diff --abbrev=7 e62e789 prospero-platform`. It is currently cut at `ab0df09`, the tip of `feature/custom-textures-prospero` (the experimental custom textures backport, fork PR #4): once that branch merges unchanged, `prospero-platform` gives the same patch. Applying it to `e62e789` gives the tree of the commit it was cut from. Fork PR #1 merged `prospero-platform` into `ds2-base`, so `ds2-base` no longer names that baseline and the patch must be cut from the commit. On Prospero, runtime `REX_EXPORT`s are weak, so the game's `__imp__XamSwapDisc` replaces the runtime stub just as the executable's does over the DLL on Windows.
- `ds2_rex_diagnostic` (`src/app/` + `src_tu2/`) links against the installed Prospero ReXGlue archives, `libps5platform.a`, and `PS5_Vulkan`'s `libvulkan_radeon.ps5.a` into `eboot.bin` (see "Build the PS5 title").
- Validate boot with a local TU2 copy, then check Xenos frame presentation, settings overlay navigation, controller input, audio, shader cache behavior, and direct-memory budget on hardware.
