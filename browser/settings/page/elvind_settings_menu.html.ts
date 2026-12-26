// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {ElvindSettingsMenuElement} from './elvind_settings_menu.js';

export function getHtml(this: ElvindSettingsMenuElement) {
  return html`<!--_html_template_start_-->
<nav aria-label="$i18n{settings}">
  ${this.sections_.map(section => html`
    ${this.showsExtensions_(section) ? html`
      <hr>
      <a href="chrome://extensions" target="_blank"
          title="$i18n{extensionsLinkTooltip}">
        <cr-icon icon="elvind-settings:extensions"></cr-icon>
        <span>$i18n{extensionsPageTitle}</span>
      </a>
    ` : ''}
    <a href="${this.getPath_(section)}" data-section="${section.id}"
        aria-current="${section.id === this.current_ ? 'page' : 'false'}"
        @click="${this.onLinkClick_}">
      <cr-icon icon="elvind-settings:${section.icon}"></cr-icon>
      <span>${this.getText_(section)}</span>
    </a>
  `)}
</nav>
<!--_html_template_end_-->`;
}
