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
import type {ContentSettingsTypes} from '../site_settings/constants.js';
import {ContentSetting} from '../site_settings/constants.js';
import {DefaultSettingSource, SiteSettingsBrowserProxyImpl} from '../site_settings/site_settings_browser_proxy.js';

import type {Row, SettingsState, Value} from './elvind_settings_model.js';
import {getSections, WidthMode} from './elvind_settings_model.js';

type PrefObject = chrome.settingsPrivate.PrefObject;

const SYNTHETIC = 'synthetic.settings.';

/** The answer to a permission, from a menu or from a switch. */
function toSetting(value: unknown): ContentSetting {
  return typeof value !== 'boolean' ? value as ContentSetting :
      value                         ? ContentSetting.ALLOW :
                                      ContentSetting.BLOCK;
}

/** Fires 'change' after anything it knows has changed. */
export class ElvindSettingsStore extends EventTarget implements SettingsState {
  private prefs_: Map<string, PrefObject> = new Map();
  private facts_: Map<string, unknown> = new Map();
  /** The answers the browser has, by permission. */
  private saved_: Map<string, ContentSetting> = new Map();
  /** The rows of the permissions, by pref. */
  private permissions_: Map<string, Row> = new Map();
  private dark_: MediaQueryList = matchMedia('(prefers-color-scheme: dark)');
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
      if (row.category && row.pref?.startsWith(SYNTHETIC)) {
        this.permissions_.set(row.pref, row);
        this.readPermission_(row);
      }
    }
    this.dark_.addEventListener('change', () => this.changed_());
    this.moveIconsOnly_();
    this.changed_();
    addWebUiListener(
        'contentSettingCategoryChanged', (category: ContentSettingsTypes) => {
          for (const row of this.permissions_.values()) {
            if (row.category === category) {
              this.readPermission_(row);
            }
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

  /**
   * The value of the row is not the one it starts from. `value` is for the
   * rows that are more than one pref: their default is under their id.
   */
  isChanged(row: Row, value?: Value): boolean {
    if (row.personal || !this.exists(row) || !this.applies(row)) {
      return false;
    }
    if (value === undefined && row.pref) {
      const pref = this.pref(row.pref);
      const initial = this.defaultOf(row.pref);
      return !!pref && initial !== undefined && !pref.controlledBy &&
          !pref.enforcement && pref.value !== initial;
    }
    const initial = this.defaultOf(row.id);
    return value !== undefined && initial !== undefined &&
        Math.abs(Number(value) - Number(initial)) > 0.001;
  }

  /** The new tab page is drawn as at night. */
  isNight(): boolean {
    const variant = this.get('elvind.ntp.variant');
    return variant === 1 || (variant === 0 && this.dark_.matches);
  }

  /** A row can show: its pref is in this browser and its conditions hold. */
  exists(row: Row): boolean {
    return (!row.pref || this.prefs_.has(row.pref)) &&
        (!row.exists || row.exists(this));
  }

  applies(row: Row): boolean {
    return !row.applies || row.applies(this);
  }

  /**
   * "Show the icon" without "show the title" is now the width "only icons":
   * the same tabs, said with one choice.
   */
  private moveIconsOnly_() {
    const shown = this.pref('elvind.tabs.show_title');
    if (shown?.value === false && !shown.enforcement) {
      this.set('elvind.tabs.width_mode', WidthMode.ICONS);
      this.set('elvind.tabs.show_icon', true);
      this.set('elvind.tabs.show_title', true);
    }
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
      const permission = this.permissions_.get(key);
      if (permission) {
        this.savePermission_(permission.category!, toSetting(changed.value));
      }
      this.changed_();
    });
  }

  /** The browser's answer to a permission, put in its synthetic pref. */
  private async readPermission_(row: Row) {
    const category = row.category!;
    const answer = await SiteSettingsBrowserProxyImpl.getInstance()
                       .getDefaultValueForContentType(category);
    const pref: PrefObject = {
      key: row.pref!,
      type: chrome.settingsPrivate.PrefType.STRING,
      value: answer.setting,
    };
    if (row.options!.every(option => typeof option.value === 'boolean')) {
      // Chromium keeps this one as a switch.
      pref.type = chrome.settingsPrivate.PrefType.BOOLEAN;
      pref.value = answer.setting !== ContentSetting.BLOCK;
    }
    // Before the pref: what comes from the browser is not sent back to it.
    this.saved_.set(category, toSetting(pref.value));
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
    case DefaultSettingSource.DEFAULT:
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
