// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import {html, repeat} from '//resources/lit/v3_0/lit.rollup.js';

import type {ElvindSettingsPageElement} from './elvind_settings_page.js';

export function getHtml(this: ElvindSettingsPageElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.ready_ && this.query_ === '' ? html`
  <h2 class="title">${this.getTitle_()}</h2>
  ${this.hasWindow_() ? html`
    <elvind-settings-window @elvind-part-click="${this.onElvindPartClick_}">
    </elvind-settings-window>
  ` : ''}
  ${repeat(this.section_.groups, group => group.id, group => html`
    <section data-group="${group.id}">
      ${group.text ? html`<h3>${this.getText_(group.text)}</h3>` : ''}
      <div class="card">
        <div class="${group.twoColumns ? 'columns' : ''}">
          ${repeat(this.getRows_(group.rows), row => row.id, row => html`
            <elvind-settings-row data-row="${row.id}" .row="${row}"
                .handler="${this.getHandler_(row)}"
                ?wide="${this.isWide_(group, row)}"
                ?first="${this.isFirst_(group.rows, row)}"
                ?beside-first="${this.isBesideFirst_(group, row)}"
                @elvind-restart="${this.onElvindRestart_}">
            </elvind-settings-row>
          `)}
        </div>
        ${group.more ? html`
          <button class="more" data-more="${group.id}"
              aria-expanded="${this.isOpen_(group)}"
              aria-controls="more-${group.id}" @click="${this.onMoreClick_}">
            <cr-icon icon="elvind-settings:down"></cr-icon>
            <span>${this.getMoreText_(group)}</span>
            <em>${this.getChangedText_(group)}</em>
          </button>
          <div id="more-${group.id}" class="fold" ?inert="${!this.isOpen_(group)}"
              ?open="${this.isOpen_(group)}">
            <div class="${group.twoColumns ? 'columns' : ''}">
              ${repeat(this.getMore_(group), row => row.id, row => html`
                <elvind-settings-row data-row="${row.id}" .row="${row}"
                    .handler="${this.getHandler_(row)}"
                    ?wide="${this.isWide_(group, row)}"
                    @elvind-restart="${this.onElvindRestart_}">
                </elvind-settings-row>
              `)}
            </div>
          </div>
        ` : ''}
      </div>
    </section>
  `)}
` : ''}

${this.ready_ && this.query_ !== '' ? html`
  ${repeat(this.found_, found => found.title, found => html`
    <section>
      <h3>
        <button class="found" data-section="${found.section.id}"
            @click="${this.onFoundTitleClick_}">${found.title}</button>
      </h3>
      <div class="card">
        ${repeat(found.rows, row => row.id, row => html`
          <elvind-settings-row .row="${row}" .query="${this.query_}"
              .handler="${this.getHandler_(row)}"
              ?first="${row === found.rows[0]}"
              @elvind-restart="${this.onElvindRestart_}">
          </elvind-settings-row>
        `)}
      </div>
    </section>
  `)}
  ${this.found_.length === 0 ? html`
    <h2 class="title">$i18n{elvindSetNothingFound}</h2>
    <p>$i18n{elvindSetNothingFoundHelp}</p>
  ` : ''}
` : ''}

${this.isDialog_('clear-data') ? html`
  <settings-clear-browsing-data-dialog @close="${this.onClearDataClose_}"
      @browsing-data-deleted="${this.onBrowsingDataDeleted_}">
  </settings-clear-browsing-data-dialog>
` : ''}
${this.isDialog_('import') ? html`
  <settings-import-data-dialog @close="${this.onImportClose_}">
  </settings-import-data-dialog>
` : ''}
${this.isDialog_('reset') ? html`
  <settings-reset-profile-dialog @close="${this.onResetClose_}">
  </settings-reset-profile-dialog>
` : ''}
${this.isDialog_('sign-out') ? html`
  <settings-signout-dialog @close="${this.onSignOutClose_}">
  </settings-signout-dialog>
` : ''}
${this.isDialog_('engines') ? html`
  <settings-search-engine-more-engines-dialog @close="${this.onEnginesClose_}">
  </settings-search-engine-more-engines-dialog>
` : ''}
${this.isDialog_('site-data') ? html`
  <cr-dialog id="siteData" show-on-attach @close="${this.onSiteDataClose_}">
    <div slot="title">$i18n{siteDataPageBlockConfirmDialogTitle}</div>
    <div slot="body">$i18n{siteDataPageBlockConfirmDialogDescription}</div>
    <div slot="button-container">
      <cr-button class="cancel-button" @click="${this.onSiteDataCancelClick_}">
        $i18n{siteDataPageBlockConfirmDialogCancelButton}
      </cr-button>
      <cr-button class="action-button" @click="${this.onSiteDataConfirmClick_}">
        $i18n{siteDataPageBlockConfirmDialogConfirmButton}
      </cr-button>
    </div>
  </cr-dialog>
` : ''}
${this.shouldShowRelaunchDialog ? html`
  <relaunch-confirmation-dialog .restartType="${this.getRestartType_()}"
      @close="${this.onRelaunchDialogClose}">
  </relaunch-confirmation-dialog>
` : ''}
<cr-toast id="toast" duration="5000"><div>${this.toastText_}</div></cr-toast>
<!--_html_template_end_-->`;
  // clang-format on
}
