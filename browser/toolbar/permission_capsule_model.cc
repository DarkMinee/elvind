// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/permission_capsule_model.h"

#include <algorithm>
#include <array>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/bluetooth/bluetooth_chooser_context_factory.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/hid/hid_chooser_context.h"
#include "chrome/browser/hid/hid_chooser_context_factory.h"
#include "chrome/browser/media/webrtc/media_capture_devices_dispatcher.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/serial/serial_chooser_context.h"
#include "chrome/browser/serial/serial_chooser_context_factory.h"
#include "chrome/browser/ui/views/page_info/page_info_view_factory.h"
#include "chrome/browser/usb/usb_chooser_context.h"
#include "chrome/browser/usb/usb_chooser_context_factory.h"
#include "chrome/grit/generated_resources.h"
#include "components/strings/grit/components_strings.h"
#include "components/content_settings/browser/page_specific_content_settings.h"
#include "components/page_info/page_info.h"
#include "components/page_info/page_info_ui.h"
#include "components/permissions/contexts/bluetooth_chooser_context.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/page.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_capability_type.h"
#include "content/public/browser/web_contents_user_data.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/ui_base_features.h"
#include "url/origin.h"

namespace elvind::toolbar {

namespace {

using Type = ContentSettingsType;

// When a permission stops being used, its icon goes back to its place after
// this pause, so that a site that switches the microphone on and off does not
// make the icons jump.
constexpr base::TimeDelta kSettle = base::Seconds(1);
// A refusal this close to the person's answer is that answer, not a new try.
constexpr base::TimeDelta kOwnAnswer = base::Seconds(1);

// By importance (ADR 10). DEFAULT is the sharing of the screen.
constexpr auto kOrder = std::to_array<Type>({
    Type::MEDIASTREAM_CAMERA,
    Type::MEDIASTREAM_MIC,
    Type::DEFAULT,
    Type::GEOLOCATION,
    Type::NOTIFICATIONS,
    Type::CLIPBOARD_READ_WRITE,
    Type::USB_GUARD,
    Type::BLUETOOTH_GUARD,
    Type::SERIAL_GUARD,
    Type::HID_GUARD,
    Type::MIDI_SYSEX,
    Type::POPUPS,
    Type::AUTOMATIC_DOWNLOADS,
    Type::SOUND,
    Type::SENSORS,
    Type::STORAGE_ACCESS,
    Type::PROTOCOL_HANDLERS,
});

// What the capsule remembers of a tab, until its page changes.
class Memory : public content::WebContentsObserver,
               public content::WebContentsUserData<Memory> {
 public:
  ~Memory() override = default;

  // Denied, and the page tried to use it.
  base::flat_set<Type> tried;
  // The capsule already said that it is blocked.
  base::flat_set<Type> notified;
  // The last time the person answered about it, on this page.
  base::flat_map<Type, base::TimeTicks> answered;
  base::flat_map<Type, ContentSetting> settings;
  base::flat_set<Type> asking;
  // When the permission was last seen in use.
  base::flat_map<Type, base::TimeTicks> used;

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override {
    tried.clear();
    notified.clear();
    answered.clear();
    settings.clear();
    asking.clear();
    used.clear();
  }

 private:
  friend class content::WebContentsUserData<Memory>;
  explicit Memory(content::WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<Memory>(*contents) {}
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Memory);

bool IsDevice(Type type) {
  return type == Type::USB_GUARD || type == Type::BLUETOOTH_GUARD ||
         type == Type::SERIAL_GUARD || type == Type::HID_GUARD;
}

// Permissions that tell by themselves when a page uses them. The others are
// only known through Chromium's icons.
bool IsAsked(Type type) {
  return type == Type::MEDIASTREAM_CAMERA || type == Type::MEDIASTREAM_MIC ||
         type == Type::GEOLOCATION || type == Type::NOTIFICATIONS ||
         type == Type::CLIPBOARD_READ_WRITE || type == Type::MIDI_SYSEX;
}

// What the capsule says when the page tries `type` and it is blocked, or 0 for
// what is blocked without telling.
int NoticeId(Type type) {
  switch (type) {
    case Type::MEDIASTREAM_CAMERA:
      return IDS_ELVIND_PERMISSION_CAMERA_BLOCKED;
    case Type::MEDIASTREAM_MIC:
      return IDS_ELVIND_PERMISSION_MICROPHONE_BLOCKED;
    case Type::GEOLOCATION:
      return IDS_ELVIND_PERMISSION_LOCATION_BLOCKED;
    case Type::NOTIFICATIONS:
      return IDS_ELVIND_PERMISSION_NOTIFICATIONS_BLOCKED;
    case Type::CLIPBOARD_READ_WRITE:
      return IDS_ELVIND_PERMISSION_CLIPBOARD_BLOCKED;
    case Type::MIDI_SYSEX:
      return IDS_ELVIND_PERMISSION_MIDI_BLOCKED;
    case Type::POPUPS:
      return IDS_ELVIND_PERMISSION_POPUPS_BLOCKED;
    case Type::AUTOMATIC_DOWNLOADS:
      return IDS_ELVIND_PERMISSION_DOWNLOADS_BLOCKED;
    default:
      return 0;
  }
}

// Whether the site was given a device (a USB printer...).
bool HasDevice(Type type, Profile* profile, const url::Origin& origin) {
  permissions::ObjectPermissionContextBase* context = nullptr;
  switch (type) {
    case Type::USB_GUARD:
      context = UsbChooserContextFactory::GetForProfile(profile);
      break;
    case Type::BLUETOOTH_GUARD:
      context = BluetoothChooserContextFactory::GetForProfile(profile);
      break;
    case Type::SERIAL_GUARD:
      context = SerialChooserContextFactory::GetForProfile(profile);
      break;
    case Type::HID_GUARD:
      context = HidChooserContextFactory::GetForProfile(profile);
      break;
    default:
      break;
  }
  return context && !context->GetGrantedObjects(origin).empty();
}

const gfx::VectorIcon* IconFor(Type type, bool blocked) {
  if (type == Type::DEFAULT) {
    return features::IsRoundedIconsEnabled()
               ? &vector_icons::kScreenShareIcon
               : &vector_icons::kScreenShareOldIcon;
  }
  if (type == Type::PROTOCOL_HANDLERS) {
    return blocked ? &vector_icons::kProtocolHandlerOffChromeRefreshOldIcon
                   : &vector_icons::kProtocolHandlerChromeRefreshOldIcon;
  }
  PageInfo::PermissionInfo info;
  info.type = type;
  info.default_setting = CONTENT_SETTING_ASK;
  info.setting = blocked          ? CONTENT_SETTING_BLOCK
                 : IsDevice(type) ? CONTENT_SETTING_ASK
                                  : CONTENT_SETTING_ALLOW;
  return PageInfoViewFactory::GetPermissionIcon(info)
      .GetVectorIcon()
      .vector_icon();
}

std::u16string NameFor(Type type) {
  if (type == Type::DEFAULT) {
    return l10n_util::GetStringUTF16(IDS_ELVIND_PERMISSION_SCREEN);
  }
  if (type == Type::PROTOCOL_HANDLERS) {
    return l10n_util::GetStringUTF16(IDS_SITE_SETTINGS_TYPE_HANDLERS);
  }
  return PageInfoUI::PermissionTypeToUIString(type);
}

}  // namespace

PermissionCapsuleModel::Entry::Entry() = default;
PermissionCapsuleModel::Entry::Entry(const Entry&) = default;
PermissionCapsuleModel::Entry& PermissionCapsuleModel::Entry::operator=(
    const Entry&) = default;
PermissionCapsuleModel::Entry::~Entry() = default;

PermissionCapsuleModel::PermissionCapsuleModel(base::RepeatingClosure changed)
    : changed_(std::move(changed)),
      capture_(MediaCaptureDevicesDispatcher::GetInstance()
                   ->GetMediaStreamCaptureIndicator()) {
  capture_->AddObserver(this);
  system_observation_ = system_permission_settings::Observe(base::BindRepeating(
      [](base::WeakPtr<PermissionCapsuleModel> self, Type type, bool blocked) {
        if (self) {
          self->Changed();
        }
      },
      weak_factory_.GetWeakPtr()));
}

PermissionCapsuleModel::~PermissionCapsuleModel() {
  capture_->RemoveObserver(this);
}

void PermissionCapsuleModel::Watch(content::WebContents* contents) {
  if (contents == web_contents()) {
    return;
  }
  Observe(contents);
  settings_observation_.Reset();
  if (contents) {
    settings_observation_.Observe(HostContentSettingsMapFactory::GetForProfile(
        contents->GetBrowserContext()));
  }
}

bool PermissionCapsuleModel::IsInUse(Type type) const {
  content::WebContents* const contents = web_contents();
  using Capability = content::WebContentsCapabilityType;
  switch (type) {
    case Type::MEDIASTREAM_CAMERA:
    case Type::MEDIASTREAM_MIC: {
      auto* page = content_settings::PageSpecificContentSettings::GetForFrame(
          contents->GetPrimaryMainFrame());
      return page && page->IsInUse(type);
    }
    case Type::DEFAULT:
      return capture_->IsCapturingTab(contents) ||
             capture_->IsCapturingWindow(contents) ||
             capture_->IsCapturingDisplay(contents);
    case Type::GEOLOCATION:
      return contents->IsCapabilityActive(Capability::kGeolocation);
    case Type::USB_GUARD:
      return contents->IsCapabilityActive(Capability::kUSB);
    case Type::BLUETOOTH_GUARD:
      return contents->IsCapabilityActive(Capability::kBluetoothConnected) ||
             contents->IsCapabilityActive(Capability::kBluetoothScanning);
    case Type::SERIAL_GUARD:
      return contents->IsCapabilityActive(Capability::kSerial);
    case Type::HID_GUARD:
      return contents->IsCapabilityActive(Capability::kHID);
    default:
      return false;
  }
}

std::vector<PermissionCapsuleModel::Entry> PermissionCapsuleModel::Compute(
    content::WebContents* contents,
    const base::flat_map<Type, bool>& indicated,
    const base::flat_set<Type>& asking) {
  Watch(contents);
  std::vector<Entry> entries;
  if (!contents) {
    return entries;
  }
  Memory::CreateForWebContents(contents);
  Memory& memory = *Memory::FromWebContents(contents);
  auto* page = content_settings::PageSpecificContentSettings::GetForFrame(
      contents->GetPrimaryMainFrame());
  Profile* const profile =
      Profile::FromBrowserContext(contents->GetBrowserContext());
  HostContentSettingsMap* const map =
      HostContentSettingsMapFactory::GetForProfile(profile);
  const GURL& url = contents->GetLastCommittedURL();
  const bool is_site = url.SchemeIsHTTPOrHTTPS();
  const url::Origin origin = url::Origin::Create(url);
  const base::TimeTicks now = base::TimeTicks::Now();

  for (const Type type : memory.asking) {
    if (!asking.contains(type)) {
      memory.answered[type] = now;
    }
  }
  memory.asking = asking;

  base::TimeDelta settle = base::TimeDelta::Max();
  for (const Type type : kOrder) {
    Entry entry;
    entry.type = type;

    // In use, or it was a moment ago.
    const bool in_use = IsInUse(type);
    if (in_use) {
      memory.used[type] = now;
      entry.in_use = true;
    } else if (auto it = memory.used.find(type); it != memory.used.end()) {
      const base::TimeDelta since = now - it->second;
      if (since < kSettle) {
        entry.in_use = true;
        settle = std::min(settle, kSettle - since);
      } else {
        memory.used.erase(it);
      }
    }

    bool visible = entry.in_use;
    if (type != Type::DEFAULT) {
      // The person's choice for this site, now or in a past visit.
      ContentSetting setting = CONTENT_SETTING_ASK;
      if (is_site) {
        content_settings::SettingInfo info;
        setting = map->GetContentSetting(url, url, type, &info);
        visible |= !info.primary_pattern.MatchesAllHosts() &&
                   (setting == CONTENT_SETTING_ALLOW ||
                    setting == CONTENT_SETTING_BLOCK);
        if (auto it = memory.settings.find(type);
            it != memory.settings.end() && it->second != setting &&
            setting == CONTENT_SETTING_BLOCK) {
          memory.answered[type] = now;
        }
        memory.settings[type] = setting;
        if (IsDevice(type)) {
          visible |= HasDevice(type, profile, origin);
        }
      }

      // What the page did.
      bool trying = false;
      if (IsAsked(type)) {
        // Refused without the person's choice (an old dismissal, an insecure
        // page...): nothing to show.
        entry.blocked = setting == CONTENT_SETTING_BLOCK;
        visible |= page && (entry.blocked ? page->IsContentBlocked(type)
                                          : page->IsContentAllowed(type));
        if (page) {
          const base::TimeTicks refusal = page->ElvindLastRefusal(type);
          const auto answer = memory.answered.find(type);
          trying = !refusal.is_null() &&
                   (answer == memory.answered.end() ||
                    refusal > answer->second + kOwnAnswer);
        }
      } else {
        entry.blocked = setting == CONTENT_SETTING_BLOCK;
        if (auto it = indicated.find(type); it != indicated.end()) {
          visible = true;
          entry.blocked = it->second;
          trying = it->second;
        } else if (type == Type::POPUPS && !visible) {
          entry.blocked = false;
        }
      }
      entry.blocked = entry.blocked && !entry.in_use;
      entry.system_off =
          setting == CONTENT_SETTING_ALLOW && !entry.in_use &&
          (type == Type::GEOLOCATION || type == Type::MEDIASTREAM_CAMERA ||
           type == Type::MEDIASTREAM_MIC) &&
          system_permission_settings::IsDenied(type);
      if (!entry.blocked) {
        memory.tried.erase(type);
      } else if (trying) {
        memory.tried.insert(type);
      }
      visible |= memory.tried.contains(type);
    }

    if (!visible || asking.contains(type)) {
      continue;
    }
    const bool tried = memory.tried.contains(type);
    entry.rank = entry.in_use ? 0 : tried ? 1 : !entry.blocked ? 2 : 3;
    entry.name = NameFor(type);
    entry.icon = IconFor(type, entry.blocked);
    const int notice = tried ? NoticeId(type) : 0;
    if (notice && memory.notified.insert(type).second) {
      entry.notice = l10n_util::GetStringUTF16(notice);
    }
    entries.push_back(std::move(entry));
  }
  std::ranges::stable_sort(entries, {}, &Entry::rank);

  if (settle.is_max()) {
    settle_timer_.Stop();
  } else {
    settle_timer_.Start(FROM_HERE, settle + base::Milliseconds(10), this,
                        &PermissionCapsuleModel::RunChanged);
  }
  return entries;
}

void PermissionCapsuleModel::OnCapabilityTypesChanged(
    content::WebContentsCapabilityType capability_type,
    bool used) {
  Changed();
}

void PermissionCapsuleModel::WebContentsDestroyed() {
  Watch(nullptr);
}

void PermissionCapsuleModel::OnContentSettingChanged(
    const ContentSettingsPattern& primary_pattern,
    const ContentSettingsPattern& secondary_pattern,
    ContentSettingsTypeSet types) {
  if (web_contents() &&
      primary_pattern.Matches(web_contents()->GetLastCommittedURL()) &&
      std::ranges::any_of(
          kOrder, [&types](Type type) { return types.Contains(type); })) {
    Changed();
  }
}

void PermissionCapsuleModel::OnIsCapturingTabChanged(
    content::WebContents* contents,
    bool capturing) {
  if (contents == web_contents()) {
    Changed();
  }
}

void PermissionCapsuleModel::OnIsCapturingWindowChanged(
    content::WebContents* contents,
    bool capturing) {
  if (contents == web_contents()) {
    Changed();
  }
}

void PermissionCapsuleModel::OnIsCapturingDisplayChanged(
    content::WebContents* contents,
    bool capturing) {
  if (contents == web_contents()) {
    Changed();
  }
}

void PermissionCapsuleModel::Changed() {
  if (pending_) {
    return;
  }
  pending_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PermissionCapsuleModel::RunChanged,
                                weak_factory_.GetWeakPtr()));
}

void PermissionCapsuleModel::RunChanged() {
  pending_ = false;
  changed_.Run();
}

}  // namespace elvind::toolbar
