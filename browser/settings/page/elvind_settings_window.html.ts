// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {ElvindSettingsWindowElement} from './elvind_settings_window.js';

export function getHtml(this: ElvindSettingsWindowElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div id="window" role="group" aria-label="$i18n{elvindSetWindow}"
    style="${this.getStyle_()}">
  <span id="nav" aria-hidden="true">
    ${this.showsHome_() ? html`
      <cr-icon icon="elvind-settings:home"></cr-icon>
    ` : ''}
    <cr-icon icon="elvind-settings:back"></cr-icon>
    <cr-icon icon="elvind-settings:reload"></cr-icon>
  </span>
  <button id="address" data-goes="address-bar-width"
      title="$i18n{elvindSetAddressBar}" @click="${this.onPartClick_}">
    $i18n{elvindSetWindowAddress}
  </button>
  <div id="tabs">
    ${this.tabs_.map((tab, i) => html`
      <button class="tab" data-goes="tabs" title="$i18n{elvindSetTabs}"
          ?active="${i === 0}" tabindex="${i === 0 ? 0 : -1}"
          @click="${this.onPartClick_}">
        ${this.showsIcon_() ? html`
          <b style="background: ${tab.color}" aria-hidden="true">${tab.letter}</b>
        ` : ''}
        ${!this.iconsOnly ? html`<span>${tab.title}</span>` : ''}
        ${this.showsClose_(i) ? html`
          <cr-icon class="close" icon="elvind-settings:close"></cr-icon>
        ` : ''}
      </button>
    `)}
  </div>
  <div id="icons">
    ${this.showsTabSearch_() ? html`
      <span class="small"><cr-icon icon="elvind-settings:search"></cr-icon></span>
    ` : ''}
    ${this.showsPanel_() ? html`
      <span class="small"><cr-icon icon="elvind-settings:panel"></cr-icon></span>
    ` : ''}
    ${this.showsShield_() ? html`
      <button id="shield" data-goes="adblock" title="$i18n{elvindSetButtonShield}"
          aria-label="$i18n{elvindSetButtonShield}" @click="${this.onPartClick_}">
        <cr-icon icon="elvind-settings:shield"></cr-icon>
      </button>
    ` : ''}
    <button data-goes="rounding-icons" title="$i18n{elvindSetIcons}"
        aria-label="$i18n{elvindSetIcons}" @click="${this.onPartClick_}">
      <cr-icon icon="elvind-settings:more"></cr-icon>
    </button>
  </div>
  <button id="bookmarks" data-goes="bookmarks-bar" ?away="${!this.showsBookmarks_()}"
      ?inert="${!this.showsBookmarks_()}" title="$i18n{elvindSetBookmarksBar}"
      aria-label="$i18n{elvindSetBookmarksBar}" @click="${this.onPartClick_}">
    <span>$i18n{elvindSetWindowBookmark1}</span>
    <span>$i18n{elvindSetWindowBookmark2}</span>
    <span>$i18n{elvindSetWindowBookmark3}</span>
  </button>
  <button id="page" class="${this.getPageClass_()}" data-goes="background"
      title="$i18n{elvindSetGroupNewTab}" aria-label="$i18n{elvindSetBackground}"
      @click="${this.onPartClick_}">
    <strong>Elvind</strong>
    <span class="field"></span>
    ${this.showsShortcuts_() ? html`
      <span class="sites"><i></i><i></i><i></i><i></i></span>
    ` : ''}
  </button>
</div>
<!--_html_template_end_-->`;
  // clang-format on
}
