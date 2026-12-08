// DS2 TU2 application with hook manifests and loose-file overrides.
#include "ds2_app.h"
#include "ds2_mod_loader.h"

class Ds2ModApp : public Ds2App {
 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    REX_TRY_VOID(Ds2App::OnConfigure(settings));
    settings.AddAlias("ds2_mods", "ds2.mods");
    settings.AddAlias("ds2_mods_dir", "ds2.mods_dir");
    settings.AddAlias("ds2_mods_trace_opens", "ds2.mods_trace_opens");
    return settings.Register(mods_settings_);
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    REX_TRY_VOID(Ds2App::OnTitleLaunch(title));
    auto mods = ds2::mod::LoadMods(mods_settings_);
    REX_TRY_VOID(ds2::mod::MountOverlay(title.GetFileSystem(), mods, mods_settings_));
    ds2::mod::ReportConflicts();
    return rex::Ok();
  }

 private:
  ds2::mod::Settings mods_settings_;
};

REX_TITLE_APP(Ds2ModApp)
