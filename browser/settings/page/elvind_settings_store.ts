// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * What Elvind's settings know at this moment: the prefs the rows read, the
 * default answers of the site permissions, and the facts that are not prefs
 * (is there a battery, is Elvind the default browser...).
 */
import {deepEqual} from '/shared/settings/prefs/equality_comparators.js';
import {PrefService} from '/shared/settings/prefs2/pref_service.js';
import {addWebUiListener} from 'chrome://resources/js/cr.js';

import {loadTimeData} from '../i18n_setup.js';
import type {ContentSetting, ContentSettingsTypes} from '../site_settings/constants.js';
import {DefaultSettingSource, SiteSettingsBrowserProxyImpl} from '../site_settings/site_settings_browser_proxy.js';

import type {Row, SettingsState, Value} from './elvind_settings_model.js';
import {getSections} from './elvind_settings_model.js';

type PrefObject = chrome.settingsPrivate.PrefObject;

const PERMISSION = 'synthetic.settings.category_default.';

/** Fires 'change' after anything it knows has changed. */
export class ElvindSettingsStore extends EventTarget implements SettingsState {
  private prefs_: Map<string, PrefObject> = new Map();
  private facts_: Map<string, unknown> = new Map();
  /** The answers the browser has, by permission. */
  private saved_: Map<string, ContentSetting> = new Map();
  private scheduled_: boolean = false;
  private started_: boolean = false;

  /** Reads everything the rows need, once. */
  async start() {
    if (this.started_) {
      return;
    }
    this.started_ = true;
    await PrefService.getInstance().whenInitialized();
    for (const row of allRows()) {
      for (const key of [row.pref, ...(row.reads || [])]) {
        if (key) {
          this.watch_(key);
        }
      }
      if (row.category && row.pref?.startsWith(PERMISSION)) {
        this.readPermission_(row.category);
      }
    }
    addWebUiListener(
        'contentSettingCategoryChanged', (category: ContentSettingsTypes) => {
          if (this.saved_.has(category)) {
            this.readPermission_(category);
          }
        });
  }

  get(prefKey: string): unknown {
    return this.prefs_.get(prefKey)?.value;
  }

  pref(prefKey: string): PrefObject|undefined {
    return this.prefs_.get(prefKey);
  }

  set(prefKey: string, value: unknown) {
    PrefService.getInstance().setPrefValue(prefKey, value);
  }

  fact(name: string): unknown {
    return this.facts_.get(name);
  }

  setFact(name: string, value: unknown) {
    if (deepEqual(this.facts_.get(name), value)) {
      return;
    }
    this.facts_.set(name, value);
    this.changed_();
  }

  /** The value a row starts from, undefined when it has none. */
  defaultOf(key: string): unknown {
    return loadTimeData.getValue<Record<string, unknown>>(
        'elvindPrefDefaults')[key];
  }

  /** A row can show: its pref is in this browser and its conditions hold. */
  exists(row: Row): boolean {
    return (!row.pref || this.prefs_.has(row.pref)) &&
        (!row.exists || row.exists(this));
  }

  applies(row: Row): boolean {
    return !row.applies || row.applies(this);
  }

  private watch_(key: string) {
    if (this.prefs_.has(key)) {
      return;
    }
    const service = PrefService.getInstance();
    let pref: PrefObject;
    try {
      pref = service.getPref<Value>(key);
    } catch {
      // Not in this browser, or not open to the settings: the row stays out.
      console.warn(`Elvind settings: no pref ${key}`);
      return;
    }
    this.prefs_.set(key, pref);
    service.addObserver<Value>(key, changed => {
      this.prefs_.set(key, changed);
      if (key.startsWith(PERMISSION)) {
        this.savePermission_(
            key.slice(PERMISSION.length) as ContentSettingsTypes,
            changed.value as ContentSetting);
      }
      this.changed_();
    });
  }

  /** The browser's answer to a permission, put in its synthetic pref. */
  private async readPermission_(category: ContentSettingsTypes) {
    const answer = await SiteSettingsBrowserProxyImpl.getInstance()
                       .getDefaultValueForContentType(category);
    this.saved_.set(category, answer.setting);
    const pref: PrefObject = {
      key: PERMISSION + category,
      type: chrome.settingsPrivate.PrefType.STRING,
      value: answer.setting,
    };
    const by = controlledBy(answer.source);
    if (by) {
      pref.enforcement = chrome.settingsPrivate.Enforcement.ENFORCED;
      pref.controlledBy = by;
    }
    PrefService.getInstance().setSyntheticPref(pref);
  }

  /** Sends a new answer to the browser, unless it came from there. */
  private savePermission_(
      category: ContentSettingsTypes, value: ContentSetting) {
    const known = this.saved_.get(category);
    if (known === undefined || known === value) {
      return;
    }
    this.saved_.set(category, value);
    SiteSettingsBrowserProxyImpl.getInstance().setDefaultValueForContentType(
        category, value);
  }

  /** One event for all the changes of the same moment. */
  private changed_() {
    if (this.scheduled_) {
      return;
    }
    this.scheduled_ = true;
    queueMicrotask(() => {
      this.scheduled_ = false;
      this.dispatchEvent(new Event('change'));
    });
  }

  static getInstance(): ElvindSettingsStore {
    return instance || (instance = new ElvindSettingsStore());
  }
}

let instance: ElvindSettingsStore|null = null;

/**
 * Who decides a permission in place of the user, if anyone: the same rule as
 * settings-category-default-radio-group.
 */
function controlledBy(source?: DefaultSettingSource):
    chrome.settingsPrivate.ControlledBy|null {
  switch (source) {
    case undefined:
    case DefaultSettingSource.PREFERENCE:
      return null;
    case DefaultSettingSource.POLICY:
      return chrome.settingsPrivate.ControlledBy.DEVICE_POLICY;
    case DefaultSettingSource.SUPERVISED_USER:
      return chrome.settingsPrivate.ControlledBy.PARENT;
    case DefaultSettingSource.EXTENSION:
      return chrome.settingsPrivate.ControlledBy.EXTENSION;
    default:
      return chrome.settingsPrivate.ControlledBy.USER_POLICY;
  }
}

export function allRows(): Row[] {
  return getSections().flatMap(
      s => s.groups.flatMap(g => [...g.rows, ...(g.more || [])]));
}
