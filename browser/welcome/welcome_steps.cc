// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "elvind/welcome/welcome_steps.h"

#include <algorithm>
#include <utility>


#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"  // nogncheck
#include "chrome/browser/importer/external_process_importer_host.h"  // nogncheck
#include "chrome/browser/importer/importer_list.h"  // nogncheck
#include "chrome/browser/importer/profile_writer.h"  // nogncheck
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/shell_integration.h"  // nogncheck
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "components/autofill/core/browser/webdata/autocomplete/autocomplete_entry.h"  // nogncheck
#include "components/password_manager/core/browser/password_form.h"  // nogncheck
#include "components/password_manager/core/common/password_manager_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "components/user_data_importer/common/importer_data_types.h"  // nogncheck
#include "components/user_data_importer/common/imported_bookmark_entry.h"  // nogncheck
#include "components/user_data_importer/common/importer_type.h"  // nogncheck
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"  // nogncheck
#include "elvind/containers/container_actions.h"  // nogncheck
#include "elvind/containers/container_store.h"
#include "elvind/ntp/ntp_prefs.h"  // nogncheck
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "chrome/browser/extensions/webstore_install_with_prompt.h"  // nogncheck
#include "extensions/browser/webstore_install_result.h"  // nogncheck
#endif

namespace elvind::welcome {

namespace {

// Writes what the importer found, as usual, and tells the first run when
// something really arrived: an item that ends without any data (a profile
// that could not be read, an empty one) is not an import.
class CountingProfileWriter : public ProfileWriter {
 public:
  CountingProfileWriter(Profile* profile, base::RepeatingClosure on_write)
      : ProfileWriter(profile), on_write_(std::move(on_write)) {}

  void AddPasswordForm(const password_manager::PasswordForm& form) override {
    ProfileWriter::AddPasswordForm(form);
    on_write_.Run();
  }

  void AddHistoryPage(const history::URLRows& page,
                      history::VisitSource visit_source) override {
    ProfileWriter::AddHistoryPage(page, visit_source);
    if (!page.empty()) {
      on_write_.Run();
    }
  }

  void AddBookmarks(
      const std::vector<user_data_importer::ImportedBookmarkEntry>& bookmarks,
      const std::u16string& top_level_folder_name) override {
    ProfileWriter::AddBookmarks(bookmarks, top_level_folder_name);
    if (!bookmarks.empty()) {
      on_write_.Run();
    }
  }

  void AddAutocompleteFormDataEntries(
      const std::vector<autofill::AutocompleteEntry>& autocomplete_entries)
      override {
    ProfileWriter::AddAutocompleteFormDataEntries(autocomplete_entries);
    if (!autocomplete_entries.empty()) {
      on_write_.Run();
    }
  }

 private:
  ~CountingProfileWriter() override = default;

  base::RepeatingClosure on_write_;
};

#if BUILDFLAG(ENABLE_EXTENSIONS)
// The password managers the first run offers, by Chrome Web Store id:
// Bitwarden, Proton Pass, 1Password, Dashlane, KeePassXC-Browser.
constexpr const char* kPasswordManagers[] = {
    "nngceckbapebfimnlniiiahkandclblb",
    "ghmbeldphafepmbegfdlkpapadhbakde",
    "aeblfdkhhhdcdjpifhhbdiojplfjncoa",
    "fdjamakpfbbddfjaooikfcpapjohcfmg",
    "oboonakemofpalcgghocfoadofidjkkk",
};

// The usual confirmation, but no bubble after: the next one may follow.
class QuietWebstoreInstall : public extensions::WebstoreInstallWithPrompt {
 public:
  QuietWebstoreInstall(const std::string& id,
                       Profile* profile,
                       gfx::NativeWindow parent,
                       Callback callback)
      : WebstoreInstallWithPrompt(id, profile, parent, std::move(callback)) {
    set_show_post_install_ui(false);
  }

 private:
  ~QuietWebstoreInstall() override = default;
};

void InstallNext(base::WeakPtr<Profile> profile,
                 gfx::NativeWindow parent,
                 std::vector<std::string> ids,
                 size_t next,
                 bool stop_saving,
                 bool installed) {
  if (!profile) {
    return;
  }
  if (next == ids.size()) {
    if (stop_saving && installed) {
      profile->GetPrefs()->SetBoolean(
          password_manager::prefs::kCredentialsEnableService, false);
    }
    return;
  }
  const std::string id = ids[next];
  base::MakeRefCounted<QuietWebstoreInstall>(
      id, profile.get(), parent,
      base::BindOnce(
          [](base::WeakPtr<Profile> profile, gfx::NativeWindow parent,
             std::vector<std::string> ids, size_t next, bool stop_saving,
             bool installed, bool success, const std::string& /*error*/,
             extensions::webstore_install::Result /*result*/) {
            InstallNext(profile, parent, std::move(ids), next + 1,
                        stop_saving, installed || success);
          },
          profile, parent, std::move(ids), next, stop_saving, installed))
      ->BeginInstall();
}
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

}  // namespace

WelcomeSteps::WelcomeSteps(Profile* profile) : profile_(profile) {}

WelcomeSteps::~WelcomeSteps() {
  // An import still running finishes without telling anyone.
  if (importer_host_) {
    importer_host_->set_observer(nullptr);
  }
}

std::vector<Engine> WelcomeSteps::GetEngines() const {
  std::vector<Engine> engines;
  TemplateURLService* service =
      TemplateURLServiceFactory::GetForProfile(profile_);
  if (!service) {
    return engines;
  }
  const TemplateURL* current = service->GetDefaultSearchProvider();
  for (TemplateURL* engine : service->GetTemplateURLs()) {
    // The engines that come with the browser for this country, and the one
    // in use if the user added it.
    const bool is_default = engine == current;
    if (!is_default && engine->prepopulate_id() <= 0) {
      continue;
    }
    if (engine->starter_pack_id() !=
        template_url_starter_pack_data::StarterPackId::kNone) {
      continue;
    }
    Engine e;
    e.id = engine->id().GetUnsafeValue();
    e.name = base::UTF16ToUTF8(engine->short_name());
    e.is_default = is_default;
    if (is_default) {
      engines.insert(engines.begin(), std::move(e));
    } else {
      engines.push_back(std::move(e));
    }
  }
  return engines;
}

int WelcomeSteps::GetColorScheme() const {
  return static_cast<int>(ThemeServiceFactory::GetForProfile(profile_)
                              ->GetBrowserColorScheme());
}

bool WelcomeSteps::IsAggressiveBlocking() const {
  PrefService* local_state = g_browser_process->local_state();
  return local_state &&
         local_state->FindPreference(elvind::adblock::kAggressivePref) &&
         local_state->GetBoolean(elvind::adblock::kAggressivePref);
}

void WelcomeSteps::GetBrowsers(
    base::OnceCallback<void(std::vector<Browser>)> callback) {
  importer_list_ = std::make_unique<ImporterList>();
  importer_list_->DetectSourceProfiles(
      g_browser_process->GetApplicationLocale(),
      /*include_interactive_profiles=*/false,
      base::BindOnce(&WelcomeSteps::OnBrowsersDetected,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
}

void WelcomeSteps::OnBrowsersDetected(
    base::OnceCallback<void(std::vector<Browser>)> callback) {
  std::vector<Browser> browsers;
  for (size_t i = 0; i < importer_list_->count(); ++i) {
    const user_data_importer::SourceProfile& source =
        importer_list_->GetSourceProfileAt(i);
    if (source.importer_type == user_data_importer::TYPE_BOOKMARKS_FILE) {
      continue;
    }
#if BUILDFLAG(IS_WIN)
    // Chromium lists Internet Explorer whether it is there or not; nobody
    // starts a new browser to bring over its favorites.
    if (source.importer_type == user_data_importer::TYPE_IE) {
      continue;
    }
#endif
    const uint16_t services = source.services_supported;
    Browser b;
    b.index = static_cast<int>(i);
    b.name = base::UTF16ToUTF8(source.importer_name);
    b.profile = base::UTF16ToUTF8(source.profile);
    b.favorites = (services & user_data_importer::FAVORITES) != 0;
    b.passwords = (services & user_data_importer::PASSWORDS) != 0;
    b.history = (services & user_data_importer::HISTORY) != 0;
    b.autofill = (services & user_data_importer::AUTOFILL_FORM_DATA) != 0;
    browsers.push_back(std::move(b));
  }
  std::move(callback).Run(std::move(browsers));
}

void WelcomeSteps::Import(int index,
                          bool favorites,
                          bool passwords,
                          bool history,
                          bool autofill,
                          base::OnceCallback<void(bool)> callback) {
  if (!importer_list_ || index < 0 ||
      static_cast<size_t>(index) >= importer_list_->count() || importer_host_) {
    std::move(callback).Run(false);
    return;
  }
  const user_data_importer::SourceProfile& source =
      importer_list_->GetSourceProfileAt(index);
  uint16_t items = user_data_importer::NONE;
  if (favorites) {
    items |= user_data_importer::FAVORITES;
  }
  if (passwords) {
    items |= user_data_importer::PASSWORDS;
  }
  if (history) {
    items |= user_data_importer::HISTORY;
  }
  if (autofill) {
    items |= user_data_importer::AUTOFILL_FORM_DATA;
  }
  items &= source.services_supported;
  if (!items) {
    std::move(callback).Run(false);
    return;
  }
  imported_something_ = false;
  import_callback_ = std::move(callback);
  importer_host_ = new ExternalProcessImporterHost();
  importer_host_->set_observer(this);
  importer_host_->StartImportSettings(
      source, profile_, items,
      new CountingProfileWriter(
          profile_, base::BindRepeating(&WelcomeSteps::OnSomethingImported,
                                        weak_factory_.GetWeakPtr())));
}

void WelcomeSteps::ImportStarted() {}

void WelcomeSteps::ImportItemStarted(user_data_importer::ImportItem item) {}

void WelcomeSteps::ImportItemEnded(user_data_importer::ImportItem item) {}

void WelcomeSteps::OnSomethingImported() {
  imported_something_ = true;
}

void WelcomeSteps::ImportEnded() {
  if (importer_host_) {
    importer_host_->set_observer(nullptr);
  }
  importer_host_ = nullptr;
  if (import_callback_) {
    std::move(import_callback_).Run(imported_something_);
  }
}

void WelcomeSteps::SetColorScheme(int scheme) {
  if (scheme < 0 || scheme > 2) {
    return;
  }
  ThemeServiceFactory::GetForProfile(profile_)->SetBrowserColorScheme(
      static_cast<ThemeService::BrowserColorScheme>(scheme));
}

void WelcomeSteps::SetNewTabLook(int background, int variant) {
  PrefService* prefs = profile_->GetPrefs();
  if (background == 0 || background == 1) {
    prefs->SetInteger(elvind::ntp::kBackgroundPref, background);
  }
  if (variant >= 0 && variant <= 2) {
    prefs->SetInteger(elvind::ntp::kVariantPref, variant);
  }
}

void WelcomeSteps::SetSearchEngine(int64_t id) {
  TemplateURLService* service =
      TemplateURLServiceFactory::GetForProfile(profile_);
  if (!service) {
    return;
  }
  for (TemplateURL* engine : service->GetTemplateURLs()) {
    if (engine->id().GetUnsafeValue() == id) {
      if (service->CanMakeDefault(engine)) {
        service->SetUserSelectedDefaultSearchProvider(engine);
      }
      return;
    }
  }
}

void WelcomeSteps::SetAggressiveBlocking(bool aggressive) {
  if (PrefService* local_state = g_browser_process->local_state()) {
    local_state->SetBoolean(elvind::adblock::kAggressivePref, aggressive);
  }
}

void WelcomeSteps::SetAsDefaultBrowser() {
  base::MakeRefCounted<shell_integration::DefaultBrowserWorker>()
      ->StartSetAsDefault(base::DoNothing());
}

bool WelcomeSteps::CanTurnOnContainers() const {
  const elvind::containers::ContainerStore* const store =
      elvind::containers::ContainerStore::From(profile_);
  return store && !store->enabled();
}

void WelcomeSteps::TurnOnContainers() {
  elvind::containers::TurnOn(profile_);
}

void WelcomeSteps::InstallPasswordManagers(
    content::WebContents* web_contents,
    const std::vector<std::string>& ids,
    bool stop_saving) {
#if BUILDFLAG(ENABLE_EXTENSIONS)
  std::vector<std::string> offered;
  for (const char* id : kPasswordManagers) {
    if (std::ranges::contains(ids, id) && !std::ranges::contains(offered, id)) {
      offered.emplace_back(id);
    }
  }
  if (offered.empty()) {
    return;
  }
  InstallNext(profile_->GetWeakPtr(),
              web_contents ? web_contents->GetTopLevelNativeWindow()
                           : gfx::NativeWindow(),
              std::move(offered), 0, stop_saving, false);
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
}

void WelcomeSteps::Finish() {
  profile_->GetPrefs()->SetBoolean(elvind::ntp::kWelcomeDonePref, true);
}

}  // namespace elvind::welcome
