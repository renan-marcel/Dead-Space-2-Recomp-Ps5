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
- The pinned ReXGlue SDK needs the PS5 compatibility patch in `sdk/rexglue_ps5.patch`: platform selection, libc++ float parsing and chrono fallbacks, and PS5 Vulkan library-name placeholders. Apply it after `sdk/rexglue_ds2.patch` when preparing the SDK; the existing Windows `tools/build.py` does not apply this PS5-only patch.
- The SDK wrapper now successfully links the minimal PS5 probe. With the compatibility patch staged in the local ReXGlue install, Clang also compiled all 159 guest translation units and the app host objects. The app link is still blocked because that imported ReXGlue package was built for Linux and contributes Linux-only libraries (`-lm` and `-lpthread`). ReXGlue needs a Prospero build configuration and platform-specific sources, including its Vulkan loader bridge, memory/threading services, and fault handling. These compile checks do not create a runnable title.
- Integrate Vulkan device and display initialization and check that the Xenos backend can submit and present a frame. Use ReXGlue's existing settings overlay as the basis for controller navigation once presentation and input work.
- Validate boot with a local TU2 copy, then controller input, audio, shader cache behavior, and memory use on hardware.
