// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * 'elvind-settings-window' is a small Elvind that shows the look being chosen,
 * as it changes. A click on a part fires 'elvind-part-click' with the row that
 * decides how that part looks.
 */
import '//resources/cr_elements/cr_icon/cr_icon.js';
import './elvind_settings_icons.html.js';

import {CrLitElement} from '//resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from '//resources/lit/v3_0/lit.rollup.js';

import {ROUNDINGS, text, WidthMode} from './elvind_settings_model.js';
import {ElvindSettingsStore} from './elvind_settings_store.js';
import {getCss} from './elvind_settings_window.css.js';
import {getHtml} from './elvind_settings_window.html.js';

interface Tab {
  letter: string;
  color: string;
  title: string;
}

/** How long the address bar stays as wide as in use. */
const IN_USE_MS = 1600;

export class ElvindSettingsWindowElement extends CrLitElement {
  static get is() {
    return 'elvind-settings-window';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      layout: {type: String, reflect: true},
      align: {type: String, reflect: true},
      side: {type: String, reflect: true},
      iconsOnly: {type: Boolean, reflect: true},
      fit: {type: Boolean, reflect: true},
      inUse: {type: Boolean, reflect: true},
      tabs_: {type: Array},
    };
  }

  accessor layout: string = 'one-row';
  accessor align: string = 'left';
  accessor side: string = 'left';
  accessor iconsOnly: boolean = false;
  /** Tabs as wide as their title. */
  accessor fit: boolean = false;
  /** The address bar is as wide as while it is used. */
  accessor inUse: boolean = false;

  protected accessor tabs_: Tab[] =
      [
        ['#d9483b', 'WindowTabMail'],
        ['#2f6fde', 'WindowTabDocuments'],
        ['#8a6d1c', 'WindowTabNews'],
        ['#22875a', 'WindowTabMusic'],
      ].map(([color, name]) => {
        const title = text(name);
        return {color, title, letter: title.charAt(0).toUpperCase()};
      });

  private store_: ElvindSettingsStore = ElvindSettingsStore.getInstance();
  private focusedWidth_: unknown = undefined;
  private inUseTimer_: number = 0;
  private onChange_: () => void = () => this.requestUpdate();

  override connectedCallback() {
    super.connectedCallback();
    this.store_.addEventListener('change', this.onChange_);
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.store_.removeEventListener('change', this.onChange_);
    clearTimeout(this.inUseTimer_);
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    const vertical = this.is_('vertical_tabs.enabled');
    this.layout = vertical                    ? 'vertical' :
        this.number_('elvind.toolbar.layout') ? 'two-rows' :
                                                'one-row';
    this.align = ['left', 'center', 'right'][this.number_(
        'elvind.toolbar.address_bar_alignment')] || 'left';
    this.side = this.number_('elvind.tabs.vertical_side') ? 'right' : 'left';

    const width = this.number_('elvind.tabs.width_mode');
    // The column shows the titles when it fits them or has a fixed width.
    this.iconsOnly = vertical ?
        this.number_('elvind.tabs.vertical_mode') >= 2 :
        width === WidthMode.ICONS;
    this.fit = !vertical && width === WidthMode.TITLE;

    const focused = this.number_('elvind.toolbar.address_bar_focused_width');
    if (this.focusedWidth_ !== undefined && this.focusedWidth_ !== focused) {
      this.inUse = true;
      clearTimeout(this.inUseTimer_);
      this.inUseTimer_ = setTimeout(() => this.inUse = false, IN_USE_MS);
    }
    this.focusedWidth_ = focused;
  }

  protected getStyle_(): string {
    const tabWidth =
        this.number_('elvind.tabs.width_mode') === WidthMode.CUSTOM ?
        this.number_('elvind.tabs.custom_width') :
        156;
    const values: Record<string, number> = {
      'address': this.number_('elvind.toolbar.address_bar_width'),
      'address-in-use': this.number_('elvind.toolbar.address_bar_focused_width'),
      'tab': tabWidth,
      'round-tab': this.number_(ROUNDINGS[0]),
      'round-address': this.number_(ROUNDINGS[1]),
      'round-icon': this.number_(ROUNDINGS[2]),
      'round-bookmark': this.number_(ROUNDINGS[3]),
    };
    return Object.entries(values).map(([k, v]) => `--${k}: ${v}`).join('; ');
  }

  protected isVertical_(): boolean {
    return this.layout === 'vertical';
  }

  /** Icons are always there in the column. */
  protected showsIcon_(): boolean {
    return this.isVertical_() || this.iconsOnly ||
        this.is_('elvind.tabs.show_icon');
  }

  protected showsClose_(index: number): boolean {
    return !this.isVertical_() && !this.iconsOnly &&
        (index === 0 || this.number_('elvind.tabs.close_button') === 0);
  }

  protected showsHome_(): boolean {
    return this.is_('browser.show_home_button');
  }

  protected showsTabSearch_(): boolean {
    return this.is_('tab_search.pinned_to_tabstrip');
  }

  protected showsPanel_(): boolean {
    return this.is_('elvind.toolbar.side_panel_button');
  }

  protected showsShield_(): boolean {
    return this.is_('elvind.adblock.show_shield');
  }

  protected showsShortcuts_(): boolean {
    return this.is_('elvind.ntp.show_shortcuts');
  }

  protected showsBookmarks_(): boolean {
    return this.number_('bookmark_bar.visibility_state') === 0;
  }

  protected getPageClass_(): string {
    return `${this.number_('elvind.ntp.background') ? 'seta' : 'aurora'} ${
        this.store_.isNight() ? 'night' : 'day'}`;
  }

  protected onPartClick_(e: Event) {
    let row = (e.currentTarget as HTMLElement).dataset['goes'];
    if (row === 'tabs') {
      row = this.isVertical_() ? 'column' : 'tab-content';
    }
    this.fire('elvind-part-click', row);
  }

  private is_(pref: string): boolean {
    return this.store_.get(pref) === true;
  }

  private number_(pref: string): number {
    return Number(this.store_.get(pref) ?? 0);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'elvind-settings-window': ElvindSettingsWindowElement;
  }
}

customElements.define(
    ElvindSettingsWindowElement.is, ElvindSettingsWindowElement);
