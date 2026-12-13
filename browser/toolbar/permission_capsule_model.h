// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the permission capsule shows, and in which order (ADR 10, section 4):
//   1. what is in use, always visible;
//   2. what is denied and the page is trying to use;
//   3. what is granted, by importance;
//   4. what is denied and not being tried.
// The request being answered has its own chip, in front of the capsule.

#ifndef ELVIND_TOOLBAR_PERMISSION_CAPSULE_MODEL_H_
#define ELVIND_TOOLBAR_PERMISSION_CAPSULE_MODEL_H_

#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"
#include "chrome/browser/permissions/system/system_permission_settings.h"
#include "components/content_settings/core/browser/content_settings_observer.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "content/public/browser/web_contents_observer.h"

namespace gfx {
struct VectorIcon;
}

namespace elvind::toolbar {

class PermissionCapsuleModel : public content::WebContentsObserver,
                               public content_settings::Observer,
                               public MediaStreamCaptureIndicator::Observer {
 public:
  struct Entry {
    Entry();
    Entry(const Entry&);
    Entry& operator=(const Entry&);
    ~Entry();

    // The permission; DEFAULT is the sharing of the screen.
    ContentSettingsType type = ContentSettingsType::DEFAULT;
    raw_ptr<const gfx::VectorIcon> icon = nullptr;
    std::u16string name;
    bool blocked = false;
    bool in_use = false;
    // Allowed, but Windows does not let the browser use it.
    bool system_off = false;
    int rank = 0;
    // Not empty once per page: "Camera blocked", to be shown now.
    std::u16string notice;
  };

  // `changed` runs, a little later, when the entries may be different.
  explicit PermissionCapsuleModel(base::RepeatingClosure changed);
  PermissionCapsuleModel(const PermissionCapsuleModel&) = delete;
  PermissionCapsuleModel& operator=(const PermissionCapsuleModel&) = delete;
  ~PermissionCapsuleModel() override;

  // The entries of `contents`, in the order of the capsule. `indicated`: the
  // permissions that Chromium's own icons tell about, and whether they are
  // blocked. `asking`: those of the request on screen, left out.
  std::vector<Entry> Compute(
      content::WebContents* contents,
      const base::flat_map<ContentSettingsType, bool>& indicated,
      const base::flat_set<ContentSettingsType>& asking);

  // content::WebContentsObserver:
  void OnCapabilityTypesChanged(
      content::WebContentsCapabilityType capability_type,
      bool used) override;
  void WebContentsDestroyed() override;

  // content_settings::Observer:
  void OnContentSettingChanged(const ContentSettingsPattern& primary_pattern,
                               const ContentSettingsPattern& secondary_pattern,
                               ContentSettingsTypeSet types) override;

  // MediaStreamCaptureIndicator::Observer:
  void OnIsCapturingTabChanged(content::WebContents* contents,
                               bool capturing) override;
  void OnIsCapturingWindowChanged(content::WebContents* contents,
                                  bool capturing) override;
  void OnIsCapturingDisplayChanged(content::WebContents* contents,
                                   bool capturing) override;

 private:
  void Watch(content::WebContents* contents);
  bool IsInUse(ContentSettingsType type) const;
  void Changed();
  void RunChanged();

  base::RepeatingClosure changed_;
  bool pending_ = false;
  // Runs `changed_` when an icon that is no longer in use must move back.
  base::OneShotTimer settle_timer_;
  base::ScopedObservation<HostContentSettingsMap, content_settings::Observer>
      settings_observation_{this};
  scoped_refptr<MediaStreamCaptureIndicator> capture_;
  std::unique_ptr<system_permission_settings::ScopedObservation>
      system_observation_;
  base::WeakPtrFactory<PermissionCapsuleModel> weak_factory_{this};
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_PERMISSION_CAPSULE_MODEL_H_
