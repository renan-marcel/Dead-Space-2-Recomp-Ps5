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

Use the `prospero-platform` branch of the PS5 ReXGlue fork (`rexglue-sdk-ps5`, defining `REX_PLATFORM_PROSPERO` and `REX_PLATFORM_PS5`) with `ps5/toolchain.cmake`. This builds static archives for `rexruntime` (bundling `rexcore`, `rexfilesystem`, `rexui`, `rexinput`, `rexaudio`, and `imgui`) and `rexgpu-xenos` (statically registered for `LoadGpuPlugin("xenos")` without `dlopen`), targeting `VK_KHR_display` (`vk_icdGetInstanceProcAddr`), on-demand 64 KiB direct-memory multi-view guest mappings (`ps5platform/shm.h`), System V x86-64 fibers, `ps5platform/context.h` fault handling, `scePad`, and `sceAudioOut`:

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
- Prospero support (`REX_PLATFORM_PROSPERO` / `REX_PLATFORM_PS5`) is now implemented and cross-compiled in the separate `rexglue-sdk-ps5` fork (`librexruntime.a` + `librexgpu-xenos.a`, without Linux-only `-lm`/`-lpthread` exports or desktop `SDL3`). `sdk/rexglue_ps5.patch` tracks the matching patch against the `ds2-base` SDK tree.
- Next milestone: link `ds2_rex_diagnostic` (`src/app/` + `src_tu2/`) against the installed Prospero ReXGlue archives, `libps5platform.a`, and `PS5_Vulkan`'s `libvulkan_radeon.ps5.a` (`tools/radv-link.sh`) to package `eboot.bin`.
- Validate boot with a local TU2 copy, then check Xenos frame presentation, settings overlay navigation, controller input, audio, shader cache behavior, and direct-memory budget on hardware.
