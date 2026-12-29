// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/settings/settings_page_data.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/settings/site_settings_helper.h"
#include "chrome/grit/generated_resources.h"
#include "components/content_settings/core/browser/content_settings_info.h"
#include "components/content_settings/core/browser/content_settings_registry.h"
#include "components/content_settings/core/browser/content_settings_utils.h"
#include "components/content_settings/core/browser/website_settings_info.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/base/webui/web_ui_util.h"

namespace elvind::settings {

namespace {

// The prefs of the rows, by name: some exist only on one system, and those
// that this browser does not have are skipped. Personal choices (theme,
// background, search engine...) are not here: they have no initial value to go
// back to.
constexpr const char* kPrefs[] = {
    "background_mode.enabled",
    "bookmark_bar.show_on_all_tabs",
    "bookmark_bar.show_tab_groups",
    "bookmark_bar.visibility_state",
    "auto_pin_new_tab_groups",
    "browser.ctrl_tab_mru",
    "browser.enable_spellchecking",
    "browser.hovercard.image_previews_enabled",
    "browser.hovercard.memory_usage_enabled",
    "browser.split_view_drag_and_drop_enabled",
    "cpu_performance_tier_override",
    "download.prompt_for_download",
    "download_bubble.partial_view_enabled",
    "elvind.adblock.aggressive",
    "elvind.adblock.enabled",
    "elvind.adblock.hide_cookie_notices",
    "elvind.adblock.show_count",
    "elvind.ntp.show_shortcuts",
    "elvind.startup.start_with_windows",
    "elvind.tabs.keep_window_open",
    "everything_menu.pinned_to_tabstrip",
    "glass_frame.enabled",
    "hardware_acceleration_mode.enabled",
    "homepage_is_newtabpage",
    "isolation_state.enabled",
    "launch_on_login.foreground.enabled",
    "net.network_prediction_options",
    "performance_tuning.battery_saver_mode.state",
    "performance_tuning.discard_ring_treatment.enabled",
    "performance_tuning.intervention_notification.enabled",
    "safety_hub.unused_site_permissions_revocation.enabled",
    "search.suggest_enabled",
    "session.restore_on_startup",
    "settings.a11y.apply_page_colors_only_on_increased_contrast",
    "settings.a11y.caretbrowsing.enabled",
    "settings.a11y.enable_ax_tree_fixing",
    "settings.a11y.focus_highlight",
    "settings.a11y.overscroll_history_navigation",
    "settings.a11y.requested_page_colors",
    "settings.toast.alert_level",
    "side_panel.is_right_aligned",
    "tab_scroll_buttons.pinned_to_tabstrip",
    "universal_optout.enabled",
    "webkit.webprefs.encrypted_media_enabled",
};

// Null when neither the profile nor the browser has the pref.
const base::Value* GetDefault(Profile* profile, std::string_view pref) {
  for (PrefService* prefs :
       {profile->GetPrefs(), g_browser_process->local_state()}) {
    if (prefs && prefs->FindPreference(pref)) {
      return prefs->GetDefaultPrefValue(pref);
    }
  }
  return nullptr;
}

int GetDefaultInt(Profile* profile, std::string_view pref) {
  const base::Value* value = GetDefault(profile, pref);
  return value && value->is_int() ? value->GetInt() : 0;
}

}  // namespace

void AddPageStrings(content::WebUIDataSource* source) {
  static constexpr webui::LocalizedString kStrings[] = {
#include "elvind/settings/settings_page_strings.inc"
  };
  source->AddLocalizedStrings(kStrings);
}

base::DictValue AddPageDefaults(Profile* profile, base::DictValue defaults) {
  for (const char* pref : kPrefs) {
    if (const base::Value* value = GetDefault(profile, pref)) {
      defaults.Set(pref, value->Clone());
    }
  }

  // The permissions, under the names the page gives them.
  for (const content_settings::ContentSettingsInfo* info :
       *content_settings::ContentSettingsRegistry::GetInstance()) {
    const ContentSettingsType type = info->website_settings_info()->type();
    if (site_settings::HasRegisteredGroupName(type)) {
      defaults.Set(
          base::StrCat({"synthetic.settings.category_default.",
                        site_settings::ContentSettingsTypeToGroupName(type)}),
          content_settings::ContentSettingToString(
              info->GetInitialDefaultSetting()));
    }
  }

  // Rows that are more than one pref, by their id. The memory saver is -1 when
  // it is off, otherwise its level.
  defaults.Set("rounding-all", 6);
  defaults.Set("tab-content", 0);
  defaults.Set("zoom", 1);
  defaults.Set(
      "memory-saver",
      GetDefaultInt(profile, "performance_tuning.high_efficiency_mode.state") ==
              0
          ? -1
          : GetDefaultInt(
                profile,
                "performance_tuning.high_efficiency_mode.aggressiveness"));
  // CookieControlsMode: anything but 1 lets third parties in.
  defaults.Set("generated.third_party_cookie_blocking_setting",
               GetDefaultInt(profile, "profile.cookie_controls_mode") == 1 ? 0
                                                                           : 1);
  defaults.Set("generated.cookie_default_content_setting", "allow");
  defaults.Set("synthetic.settings.site_settings.anti_abuse", true);
  defaults.Set("generated.javascript_optimizer", 1);
  return defaults;
}

}  // namespace elvind::settings
