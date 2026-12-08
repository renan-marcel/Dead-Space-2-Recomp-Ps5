// Dead Space 2 PC recomp - mod loader (manifests, hook activation, loose-file overlay).
// Header-only; included once, by app/src/main_mods.cpp (DS2_MODS=ON builds only).
//
//   <mods dir>/<name>.toml   manifest: [mod] name, version, enabled, load_order, hooks,
//                            sources (build time), files (loose-file root), [settings]
//   <mods dir>/<files root>  host files laid over the disc: <root>/a/b.txt answers game:\a\b.txt
//
// Load order: ascending load_order, then name. BEFORE handlers run in load order, AFTER
// handlers in load order. Two enabled mods that REPLACE the same function, or that provide
// the same file, are a conflict: it is reported (log + summary) and the later mod in load
// order wins. Nothing is silently merged.
#pragma once

#include "ds2_modapi.h"

#include <rex/filesystem/file_system.h>
#include <rex/logging/log_category.h>
#include <rex/setting.h>
#include <rex/string/text.h>

#include <toml++/toml.hpp>

#include <cctype>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace ds2::mod {

class Settings final : public rex::SettingOwner {
 public:
  Settings() : SettingOwner("ds2") {}

  REX_SETTING(bool, mods, true, "Load mod manifests", rex::kInitOnly);
  REX_SETTING(std::filesystem::path, mods_dir, "{app.root}/mods", "Mod manifest folder", rex::kInitOnly);
  REX_SETTING(bool, mods_trace_opens, false, "Log registered loose-file overrides", rex::kInitOnly);
};

struct Manifest {
  std::string name, version, description, files;
  bool enabled = true;
  int load_order = 0;
  std::vector<std::string> hooks;
  std::filesystem::path path;
  toml::table settings;
};

namespace detail {
inline std::vector<std::string>& conflicts() {
  static std::vector<std::string> c;
  return c;
}
inline void StoreSettings(const std::string& mod, const toml::table& t) {
  auto& dst = settings_store()[mod];
  dst.clear();
  for (auto& [k, v] : t) {
    Setting st;
    if (auto d = v.value<double>()) { st.has_num = true; st.num = *d; }
    if (auto b = v.value<bool>()) { st.has_bool = true; st.b = *b; }
    if (auto x = v.value<std::string>()) { st.has_str = true; st.str = *x; }
    dst[std::string(k.str())] = st;
  }
}
}  // namespace detail

inline std::vector<Manifest> LoadManifests(const std::filesystem::path& dir) {
  std::vector<Manifest> out;
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return out;
  std::vector<std::filesystem::path> files;
  for (const auto& e : std::filesystem::directory_iterator(dir, ec))
    if (e.path().extension() == ".toml" && e.is_regular_file(ec)) files.push_back(e.path());
  std::sort(files.begin(), files.end());
  std::set<std::string> names;
  for (const auto& p : files) {
    toml::table t;
    try {
      t = toml::parse_file(p.string());
    } catch (const toml::parse_error& err) {
      REXLOG_ERROR("ds2-mods: {}: parse error: {}", p.string(), err.description());
      detail::conflicts().push_back("manifest parse error: " + p.string());
      continue;
    }
    Manifest m;
    m.path = p;
    auto mod = t["mod"];
    m.name = mod["name"].value_or(std::string{});
    m.version = mod["version"].value_or(std::string{"0"});
    m.description = mod["description"].value_or(std::string{});
    m.enabled = mod["enabled"].value_or(true);
    m.load_order = int(mod["load_order"].value_or(int64_t{0}));
    m.files = mod["files"].value_or(std::string{});
    if (auto* hooks = mod["hooks"].as_array())
      for (auto& h : *hooks)
        if (auto s = h.value<std::string>()) m.hooks.push_back(*s);
    if (auto* st = t["settings"].as_table()) m.settings = *st;
    if (m.name.empty()) {
      REXLOG_ERROR("ds2-mods: {}: [mod] name missing; skipped", p.string());
      detail::conflicts().push_back("manifest without name: " + p.string());
      continue;
    }
    if (!names.insert(m.name).second) {
      REXLOG_ERROR("ds2-mods: {}: duplicate mod name '{}'; skipped", p.string(), m.name);
      detail::conflicts().push_back("duplicate mod name " + m.name + ": " + p.string());
      continue;
    }
    out.push_back(std::move(m));
  }
  std::stable_sort(out.begin(), out.end(), [](const Manifest& a, const Manifest& b) {
    return a.load_order != b.load_order ? a.load_order < b.load_order : a.name < b.name;
  });
  return out;
}

// Turns the statically registered handlers of enabled mods on. Called once, before the guest
// runs. Handlers of mods with no manifest or enabled=false stay off.
inline void Finalize(const std::vector<Manifest>& mods) {
  std::map<std::string, int> order;
  for (size_t i = 0; i < mods.size(); ++i)
    if (mods[i].enabled) order[mods[i].name] = int(i);
  auto& r = detail::registry();
  std::lock_guard lk(r.mu);
  size_t active_slots = 0, active_handlers = 0;
  for (auto& [addr, s] : r.slots) {
    s.before.clear();
    s.after.clear();
    s.replace = {};
    for (auto h : s.registered) {
      auto it = order.find(h.mod);
      if (it == order.end()) continue;
      h.order = it->second;
      if (h.kind == Kind::kBefore) s.before.push_back(h);
      if (h.kind == Kind::kAfter) s.after.push_back(h);
      if (h.kind == Kind::kReplace) {
        if (s.replace.fn && s.replace.order <= h.order) {
          auto msg = std::string("REPLACE conflict on ") + s.name + ": " + s.replace.mod + " and " +
                     h.mod + "; " + h.mod + " (later in load order) wins";
          REXLOG_ERROR("ds2-mods: {}", msg);
          detail::conflicts().push_back(msg);
          s.replace = h;
        } else if (s.replace.fn) {
          auto msg = std::string("REPLACE conflict on ") + s.name + ": " + h.mod + " and " +
                     s.replace.mod + "; " + s.replace.mod + " (later in load order) wins";
          REXLOG_ERROR("ds2-mods: {}", msg);
          detail::conflicts().push_back(msg);
        } else {
          s.replace = h;
        }
      }
    }
    auto by = [](const detail::Handler& a, const detail::Handler& b) { return a.order < b.order; };
    std::stable_sort(s.before.begin(), s.before.end(), by);
    std::stable_sort(s.after.begin(), s.after.end(), by);
    size_t n = s.before.size() + s.after.size() + (s.replace.fn ? 1 : 0);
    if (n && !s.original) {
      // A handler whose address has no dispatcher would never run: refuse loudly.
      auto msg = std::string("hook on ") + s.name + " has no dispatcher (not in a manifest's hooks)";
      REXLOG_ERROR("ds2-mods: {}", msg);
      detail::conflicts().push_back(msg);
      continue;
    }
    s.active.store(n != 0, std::memory_order_release);
    if (n) {
      ++active_slots;
      active_handlers += n;
      REXLOG_INFO("ds2-mods: hook {:08X} {} : {} before, {} after, replace={}", addr, s.name,
                  s.before.size(), s.after.size(), s.replace.fn ? s.replace.mod : "-");
    }
  }
  r.finalized = true;
  REXLOG_INFO("ds2-mods: {} hooked functions, {} active handlers", active_slots, active_handlers);
}

struct LoadResult {
  std::vector<Manifest> mods;
  size_t enabled = 0;
};

// Reads the manifests and turns hooks on. The overlay is mounted later (MountOverlay), once
// the VFS exists.
inline LoadResult LoadMods(const Settings& settings) {
  LoadResult r;
  detail::conflicts().clear();
  detail::settings_store().clear();
  if (!settings.mods.Get()) {
    REXLOG_INFO("ds2-mods: disabled (--ds2_mods=false)");
    Finalize({});
    return r;
  }
  const auto dir = settings.mods_dir.Get();
  r.mods = LoadManifests(dir);
  for (auto& m : r.mods) {
    detail::StoreSettings(m.name, m.settings);
    if (m.enabled) ++r.enabled;
    REXLOG_INFO("ds2-mods: manifest {} {} v{} load_order={} {} hooks={} files={}", m.path.filename().string(),
                m.name, m.version, m.load_order, m.enabled ? "enabled" : "disabled", m.hooks.size(),
                m.files.empty() ? "-" : m.files);
  }
  // Each manifest hook name must be one the binary carries a dispatcher for.
  {
    std::set<std::string> carried;
    for (auto& e : gen::kHookTable) carried.insert(e.name);
    for (auto& m : r.mods)
      for (auto& h : m.hooks)
        if (!carried.count(h)) {
          auto msg = "mod " + m.name + " lists hook '" + h + "' that this build has no dispatcher for (rebuild with the manifest in mods/)";
          REXLOG_ERROR("ds2-mods: {}", msg);
          detail::conflicts().push_back(msg);
        }
  }
  Finalize(r.mods);
  REXLOG_INFO("ds2-mods: {} manifests in {}, {} enabled", r.mods.size(), dir.string(), r.enabled);
  return r;
}

// Install file overrides before the guest starts. Later manifests win per path.
inline rex::Result<void> MountOverlay(rex::filesystem::IFileSystem& fs, const LoadResult& lr,
                                      const Settings& settings) {
  using namespace rex::filesystem;
  std::map<std::string, std::pair<std::string, std::string>> overrides;
  const auto game = fs.FindLink("game:");
  const bool mirror_disc = game && game == fs.FindLink("d:");
  unsigned mount_index = 0;
  for (const auto& mod : lr.mods) {
    if (!mod.enabled || mod.files.empty()) continue;
    const auto root = settings.mods_dir.Get() / mod.files;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
      auto msg = "mod " + mod.name + ": files root " + root.string() + " is not a folder";
      REXLOG_ERROR("ds2-mods: {}", msg);
      detail::conflicts().push_back(std::move(msg));
      continue;
    }
    const auto mount = "\\Device\\Ds2Overlay" + std::to_string(mount_index++);
    REX_TRY_VOID(fs.Mount({mount, ProviderType::kHostDirectory, root}));
    for (std::filesystem::recursive_directory_iterator it(root, ec), end;
         !ec && it != end; it.increment(ec)) {
      if (!it->is_regular_file(ec)) continue;
      auto path = rex::string::PathToUTF8(it->path().lexically_relative(root));
      std::replace(path.begin(), path.end(), '/', '\\');
      auto key = path;
      std::transform(key.begin(), key.end(), key.begin(),
                     [](unsigned char c) { return char(std::tolower(c)); });
      if (const auto existing = overrides.find(key); existing != overrides.end()) {
        detail::conflicts().push_back("file " + path + ": " + existing->second.second +
                                      " overridden by " + mod.name);
      }
      overrides[std::move(key)] = {mount + "\\" + path, mod.name};
      if (settings.mods_trace_opens.Get()) {
        REXLOG_INFO("ds2-mods: registered game:\\{} from {}", path, mod.name);
      }
    }
    if (ec) {
      return rex::Err(rex::ErrorCategory::kIO, "Cannot enumerate mod files: " + ec.message());
    }
  }
  std::vector<std::pair<std::string, std::string>> links;
  for (const auto& [path, target] : overrides) {
    links.emplace_back("game:\\" + path, target.first);
    if (mirror_disc) links.emplace_back("d:\\" + path, target.first);
  }
  std::vector<std::pair<std::string_view, std::string_view>> views(links.begin(), links.end());
  fs.ReplaceLinks(views);
  return rex::Ok();
}

inline void ReportConflicts() {
  auto& c = detail::conflicts();
  REXLOG_INFO("ds2-mods: {} conflicts/errors", c.size());
  for (auto& s : c) REXLOG_INFO("ds2-mods:   {}", s);
}

}  // namespace ds2::mod
