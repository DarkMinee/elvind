// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import {RowType} from './elvind_settings_model.js';
import type {ElvindSettingsRowElement} from './elvind_settings_row.js';

export function getHtml(this: ElvindSettingsRowElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div id="fold"><div id="body">
${this.isType_(RowType.TOGGLE) ? html`
  <settings-toggle-button id="control" pref-key="${this.getPrefKey_()}"
      .numericUncheckedValues="${this.getUncheckedValues_()}"
      .numericCheckedValue="${this.getCheckedValue_()}"
      label="${this.getLabel_()}" sub-label="${this.getSubLabel_()}">
    ${this.needsRestart_() ? html`
      <cr-button slot="more-actions" @click="${this.onRestartClick_}">
        $i18n{elvindSetRestart}
      </cr-button>
    ` : ''}
  </settings-toggle-button>
` : ''}

${this.isType_(RowType.LINK) ? html`
  <button id="control" class="row link" role="link" aria-describedby="note"
      @click="${this.onRowClick_}">
    <div class="label">
      <span id="label">${this.getLabelParts_().map(part => html`
        <span class="${part.found ? 'found' : ''}">${part.text}</span>`)}
      </span>
      ${this.getSubLabel_() ? html`<small>${this.getSubLabel_()}</small>` : ''}
    </div>
    <span id="note" class="note">${this.getNote_()}</span>
    <cr-icon icon="elvind-settings:${this.row!.external ? 'external' : 'arrow'}">
    </cr-icon>
  </button>
` : ''}

${this.hasFrame_() ? html`
  <div class="row ${this.isTall_() ? 'tall' : ''}">
    <div class="label">
      <span id="label">${this.getLabelParts_().map(part => html`
        <span class="${part.found ? 'found' : ''}">${part.text}</span>`)}
      </span>
      ${this.getSubLabel_() ? html`<small>${this.getSubLabel_()}</small>` : ''}
      ${this.getNote_() ? html`
        <small role="status">${this.getNote_()}</small>
      ` : ''}
    </div>
    ${this.showsReset_() ? html`
      ${this.resetsPref_() ? html`
        <elvind-reset-button pref-key="${this.getPrefKey_()}">
        </elvind-reset-button>
      ` : html`
        <elvind-reset-button default-key="${this.getId_()}"
            .value="${this.getResetValue_()}"
            @elvind-reset="${this.onElvindReset_}">
        </elvind-reset-button>
      `}
    ` : ''}
    ${this.needsRestart_() ? html`
      <cr-button @click="${this.onRestartClick_}">
        $i18n{elvindSetRestart}
      </cr-button>
    ` : ''}

    ${this.isType_(RowType.SELECT) ? html`
      <div class="control">
        ${this.handler.value ? html`
          <settings-dropdown-menu id="control" label="${this.getLabel_()}"
              .menuOptions="${this.getMenuOptions_()}"
              .value="${this.getMenuValue_()}"
              @settings-control-change="${this.onSettingsControlChange_}">
          </settings-dropdown-menu>
        ` : html`
          <settings-dropdown-menu id="control" label="${this.getLabel_()}"
              pref-key="${this.getPrefKey_()}"
              .menuOptions="${this.getMenuOptions_()}"
              ?no-set-pref="${!!this.handler.set}"
              @settings-control-change="${this.onSettingsControlChange_}">
          </settings-dropdown-menu>
        `}
      </div>
    ` : ''}

    ${this.isType_(RowType.SEGMENTS) ? html`
      <div class="control">
        ${this.pref_?.enforcement ? html`
          <cr-policy-pref-indicator .pref="${this.pref_}">
          </cr-policy-pref-indicator>
        ` : ''}
        <div class="segments" role="radiogroup" aria-labelledby="label"
            style="--count: ${this.options_.length}; --chosen: ${this.stop_}"
            ?none="${this.chosen_ < 0}" @keydown="${this.onChoiceKeydown_}">
          ${this.options_.map((option, i) => html`
            <button role="radio" data-index="${i}"
                ?disabled="${this.isEnforced_()}"
                aria-checked="${i === this.chosen_}"
                tabindex="${i === this.stop_ ? 0 : -1}"
                @click="${this.onChoiceClick_}">
              ${this.getOptionLabel_(option)}
            </button>
          `)}
        </div>
      </div>
    ` : ''}

    ${this.isType_(RowType.SLIDER) ? html`
      <div class="control slider">
        ${this.row!.pref ? html`
          <settings-slider id="control" pref-key="${this.getPrefKey_()}"
              .ticks="${this.ticks_}" label-aria="${this.getLabel_()}">
          </settings-slider>
        ` : html`
          <cr-slider id="control" snaps .min="${this.row!.min!}"
              .max="${this.row!.max!}" .value="${this.getSliderValue_()}"
              aria-label="${this.getLabel_()}"
              aria-valuetext="${this.getSliderText_()}"
              @cr-slider-value-changed="${this.onCrSliderValueChanged_}">
          </cr-slider>
        `}
        <output aria-hidden="true">${this.getSliderText_()}</output>
      </div>
    ` : ''}

    ${this.isType_(RowType.BUTTON) && this.hasButton_() ? html`
      <cr-button id="control" aria-describedby="label"
          @click="${this.onRowClick_}">
        ${this.getButtonText_()}
      </cr-button>
    ` : ''}

    ${this.isType_(RowType.CHIPS) ? html`
      <div class="chips" role="group" aria-labelledby="label">
        ${this.getChips_().map(chip => html`
          <button data-pref="${chip.pref}" aria-pressed="${chip.on}"
              ?disabled="${chip.enforced}" @click="${this.onChipClick_}">
            <cr-icon icon="elvind-settings:${chip.icon}"></cr-icon>
            ${chip.label}
          </button>
        `)}
      </div>
    ` : ''}

    ${this.isType_(RowType.PICTURES) ? html`
      <div class="pictures" role="radiogroup" aria-labelledby="label"
          @keydown="${this.onChoiceKeydown_}">
        ${this.options_.map((option, i) => html`
          <button role="radio" data-index="${i}"
              aria-checked="${i === this.chosen_}"
              tabindex="${i === this.stop_ ? 0 : -1}"
              @click="${this.onChoiceClick_}">
            <i class="${this.getId_()}-${i} ${this.getLight_()}"
                aria-hidden="true">
              <b></b><b></b><b></b><b></b><b></b>
            </i>
            ${this.getOptionLabel_(option)}
          </button>
        `)}
      </div>
    ` : ''}

    ${this.isId_('home-address') ? html`
      <home-url-input id="control" can-tab></home-url-input>
    ` : ''}

    ${this.isId_('adblock-sites') ? html`
      <div class="chips">
        ${this.getAllowedSites_().map(site => html`
          <button data-site="${site}" title="$i18n{elvindSetProtectAgain}"
              aria-label="${site}: ${this.getText_('ProtectAgain')}"
              @click="${this.onProtectSiteClick_}">
            ${site}<cr-icon icon="elvind-settings:close"></cr-icon>
          </button>
        `)}
        ${this.getAllowedSites_().length === 0 ? html`
          <small>$i18n{elvindSetProtectedSitesNone}</small>
        ` : ''}
      </div>
    ` : ''}

    ${this.isId_('adblock-lists') ? html`
      <div class="fields">
        <cr-textarea id="lists" label="$i18n{elvindSetFilterListsLabel}"
            .value="${this.lists_ ?? this.getSavedLists_()}" spellcheck="false"
            @value-changed="${this.onListsValueChanged_}">
        </cr-textarea>
        <cr-textarea id="rules" label="$i18n{elvindSetFilterRulesLabel}"
            .value="${this.rules_ ?? this.getSavedRules_()}" spellcheck="false"
            @value-changed="${this.onRulesValueChanged_}">
        </cr-textarea>
        <cr-button class="action-button" @click="${this.onSaveListsClick_}"
            ?disabled="${!this.areListsChanged_()}">
          $i18n{elvindSetSave}
        </cr-button>
      </div>
    ` : ''}

    ${this.hasDetail_() ? html`
      <cr-icon-button class="subpage-arrow"
          title="$i18n{elvindSetSitesWithRules}"
          aria-label="${this.getLabel_()}: ${this.getText_('SitesWithRules')}"
          @click="${this.onDetailClick_}">
      </cr-icon-button>
    ` : ''}
  </div>
` : ''}

${this.isId_('startup-pages') ? html`
  <settings-startup-urls-page></settings-startup-urls-page>
` : ''}
${this.isId_('secure-dns') ? html`
  <settings-secure-dns></settings-secure-dns>
` : ''}
${this.isId_('do-not-track') ? html`
  <settings-do-not-track-toggle></settings-do-not-track-toggle>
` : ''}
${this.isId_('sync') ? html`
  <settings-elvind-sync-panel></settings-elvind-sync-panel>
` : ''}
${this.isId_('autofill-settings') ? html`
  <collapsible-autofill-settings-card></collapsible-autofill-settings-card>
` : ''}
${this.isId_('always-active') ? html`
  <tab-discard-exception-list></tab-discard-exception-list>
` : ''}
${this.isId_('live-caption') ? html`
  <settings-live-caption></settings-live-caption>
` : ''}
${this.isId_('ax-annotations') ? html`
  <settings-ax-annotations-section></settings-ax-annotations-section>
` : ''}
</div></div>
<!--_html_template_end_-->`;
  // clang-format on
}
