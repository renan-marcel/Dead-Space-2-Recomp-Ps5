// DS2 TU2 disc aliases. The executable and update stay mounted at game:.
#include "ds2_disc_swap.h"

#include <array>
#include <cstddef>
#include <mutex>

#include <rex/filesystem/file_system.h>
#include <rex/kernel/object/event_object.h>
#include <rex/kernel/object/object_table.h>
#include <rex/kernel/thread_state.h>
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/types/status.h>
#include <rex/kernel/types/xex.h>

#include "ds2_rex_diagnostic_pch.h"

namespace ds2::disc_swap {
namespace {
using namespace rex;
using namespace rex::filesystem;
using namespace rex::kernel;

constexpr std::array<std::string_view, 2> kDevices{
    "\\Device\\Ds2Disc1", "\\Device\\Ds2Disc2"};
constexpr std::string_view kInspect = "\\Device\\Ds2Inspect";
constexpr u32 kTitleId = 0x454108DF;

std::mutex disc_mutex;
std::array<bool, 2> mounted{};
unsigned current_disc = 0;

template <typename T>
Result<T> Read(IFile& file, u64 offset) {
  T value{};
  const u64 size = file.GetInfo().size;
  if (offset > size || sizeof(T) > size - offset) {
    return Err<T>(ErrorCategory::kFormat, "Truncated disc XEX header");
  }
  auto count = file.Read({reinterpret_cast<u8*>(&value), sizeof(T)}, offset);
  if (!count || *count != sizeof(T)) {
    return Err<T>(ErrorCategory::kIO, "Cannot read disc XEX header");
  }
  return value;
}

Result<unsigned> Identify(IFileSystem& fs) {
  REX_TRY(auto opened, fs.Open(std::string(kInspect) + "\\default.xex", {.require_file = true}));
  auto& file = *opened.file;
  REX_TRY(auto header, Read<XEXHeader>(file, 0));
  constexpr size_t kHeaderOffset = offsetof(XEXHeader, headers);
  if (header.magic != 0x58455832 ||
      header.header_count > (file.GetInfo().size - kHeaderOffset) / sizeof(XEXOptHeader)) {
    return Err<unsigned>(ErrorCategory::kFormat, "Invalid disc XEX header");
  }
  for (u32 i = 0; i < header.header_count; ++i) {
    REX_TRY(auto opt, Read<XEXOptHeader>(file, kHeaderOffset + i * sizeof(XEXOptHeader)));
    if (opt.key != kXEXHeaderExecutionInfo) continue;
    REX_TRY(auto info, Read<XEXOptExecutionInfo>(file, opt.offset));
    if (info.title_id != kTitleId || info.disc_count != 2 ||
        info.disc_number < 1 || info.disc_number > 2) {
      return Err<unsigned>(ErrorCategory::kValidation, "Source is not a Dead Space 2 disc");
    }
    const unsigned disc = info.disc_number;
    const auto marker = std::string(kInspect) + "\\disc" + std::to_string(disc) + "_info.txt";
    if (!fs.Stat(marker)) {
      return Err<unsigned>(ErrorCategory::kValidation, "DS2 disc identity marker is missing");
    }
    REXLOG_INFO("DS2_DISC_ID disc={} title={:08X} media={:08X}", disc, kTitleId, u32(info.media_id));
    return disc;
  }
  return Err<unsigned>(ErrorCategory::kFormat, "Disc XEX execution info missing");
}

Result<unsigned> MountDisc(IFileSystem& fs, const std::filesystem::path& path,
                           unsigned expected = 0) {
  std::error_code ec;
  const auto type = std::filesystem::is_directory(path, ec) ? ProviderType::kHostDirectory
                                                           : ProviderType::kDiscImage;
  REX_TRY_VOID(fs.Mount({std::string(kInspect), type, path}));
  auto disc = Identify(fs);
  REX_TRY_VOID(fs.Unmount(kInspect));
  if (!disc) return std::unexpected(disc.error());
  if (expected != 0 && *disc != expected) {
    return Err<unsigned>(ErrorCategory::kValidation, "Configured disc number does not match XEX");
  }
  if (!mounted[*disc - 1]) {
    REX_TRY_VOID(fs.Mount({std::string(kDevices[*disc - 1]), type, path}));
    mounted[*disc - 1] = true;
  }
  return *disc;
}

bool Select(IFileSystem& fs, unsigned number) {
  if (number < 1 || number > mounted.size() || !mounted[number - 1]) return false;
  const auto target = kDevices[number - 1];
  const std::pair<std::string_view, std::string_view> links[] = {
      {"d:", target}, {"\\Device\\Cdrom0", target}};
  fs.ReplaceLinks(links);
  current_disc = number;
  REXLOG_INFO("DS2_DISC_SELECT disc={} device={} tu2_preserved=true", number, target);
  return true;
}
}  // namespace

Result<void> Prepare(TitleRuntime& title, const std::filesystem::path& boot_disc,
                     const std::filesystem::path& disc1, const std::filesystem::path& disc2) {
  std::lock_guard lock(disc_mutex);
  mounted = {};
  current_disc = 0;
  auto& fs = title.GetFileSystem();
  if (!fs.Stat("game:\\default.xexp")) {
    return Err(ErrorCategory::kConfig, "TU2 requires default.xexp next to default.xex");
  }
  if (boot_disc.empty()) return Ok();
  REX_TRY(auto boot, MountDisc(fs, boot_disc));
  if (!disc1.empty()) REX_TRY_VOID(MountDisc(fs, disc1, 1));
  if (!disc2.empty()) REX_TRY_VOID(MountDisc(fs, disc2, 2));
  if (!Select(fs, boot)) {
    return Err(ErrorCategory::kRuntime, "Cannot select the boot disc");
  }
  return Ok();
}
}  // namespace ds2::disc_swap

REX_EXTERN(Ds2XamSwapDisc) {
  using namespace ds2::disc_swap;
  using namespace rex::kernel;
  const auto requested = ctx.r3.u32;
  const auto event_address = ctx.r4.u32;
  ctx.r3.u64 = X_STATUS_UNSUCCESSFUL;
  std::lock_guard lock(disc_mutex);
  REXLOG_INFO("DS2_DISC_REQUEST requested={} current={} event={:08X} lr={:08X}",
              requested, current_disc, event_address, ctx.lr);
  auto& title = GetCurrent();
  auto event = event_address ? title.GetObjectTable().Resolve<EventObject>(event_address)
                             : Pinned<EventObject>{};
  if (!event || !Select(title.GetFileSystem(), requested)) {
    REXLOG_ERROR("DS2_DISC_FAILED requested={} reason=missing disc or completion event", requested);
    return;
  }
  event->Set();
  ctx.r3.u64 = X_STATUS_SUCCESS;
  REXLOG_INFO("DS2_DISC_COMPLETE disc={} event={:08X}", current_disc, event_address);
}

// Small observation hooks retain the original guest bodies and log their results.
REX_EXTERN(__imp__EARS__Modules__MultiDiscManager__DetermineDisc);
REX_EXTERN(EARS__Modules__MultiDiscManager__DetermineDisc) {
  __imp__EARS__Modules__MultiDiscManager__DetermineDisc(ctx, base);
  REXLOG_INFO("DS2_DISC_DETECTED disc={}", ctx.r3.u32);
}
REX_EXTERN(__imp__EARS__MainLoop__LevelManager__StartLevel);
REX_EXTERN(__imp__EARS__Modules__MultiDiscManager__OnExitStateWaitingForDisc);
REX_EXTERN(EARS__Modules__MultiDiscManager__OnExitStateWaitingForDisc) {
  const auto manager = ctx.r3.u32;
  __imp__EARS__Modules__MultiDiscManager__OnExitStateWaitingForDisc(ctx, base);
  REXLOG_INFO("DS2_GUEST_SWAP_COMPLETE disc={} event_handle={} popup={}",
              REX_LOAD_U32(manager + 20), REX_LOAD_U32(manager + 40), REX_LOAD_U32(manager + 132));
}
REX_EXTERN(EARS__MainLoop__LevelManager__StartLevel) {
  const auto manager = ctx.r3.u32;
  // Inline EARS String: pointer at +48, BE16 length at +52, as read by
  // MultiDiscManager::GetDiscNumberForChapter (src_tu2/.../multidisc.cpp).
  const auto chars = REX_LOAD_U32(manager + 48);
  const auto length = REX_LOAD_U16(manager + 52);
  const std::string chapter = chars ? std::string(reinterpret_cast<char*>(base + chars), length) : "";
  // LevelManager ctor's required map String is +40; chapter +48 is optional.
  const auto map_chars = REX_LOAD_U32(manager + 40);
  const auto map_length = REX_LOAD_U16(manager + 44);
  const std::string map = map_chars ? std::string(reinterpret_cast<char*>(base + map_chars), map_length) : "";
  __imp__EARS__MainLoop__LevelManager__StartLevel(ctx, base);
  // src_tu2/DeadSpace/src/main/levelmanager.cpp StartLevel stores state 16 at +24.
  REXLOG_INFO("DS2_LEVEL_STARTED state={} map=\"{}\" chapter=\"{}\"", REX_LOAD_U32(manager + 24), map, chapter);
}
