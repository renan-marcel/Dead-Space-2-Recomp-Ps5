#pragma once
#include <filesystem>
#include <rex/result.h>
#include <rex/setting.h>

namespace rex::kernel { class TitleRuntime; }

namespace ds2::disc_swap {
class Settings final : public rex::SettingOwner {
 public:
  Settings() : SettingOwner("ds2") {}

  REX_SETTING(std::filesystem::path, iso, "", "Boot disc image or extracted folder");
  REX_SETTING(std::filesystem::path, disc1_iso, "", "Disc 1 source for automatic disc swaps");
  REX_SETTING(std::filesystem::path, disc2_iso, "", "Disc 2 source for automatic disc swaps");
};

rex::Result<void> Prepare(rex::kernel::TitleRuntime& title, const std::filesystem::path& boot_disc,
                          const std::filesystem::path& disc1, const std::filesystem::path& disc2);
}  // namespace ds2::disc_swap
