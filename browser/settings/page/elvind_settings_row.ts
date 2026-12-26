// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * 'elvind-settings-row' draws one row of Elvind's settings from the model: the
 * name, the way back to the initial value, the control. On a page a row that
 * does nothing now folds away; in the search it stays, faded, with the reason.
 */
import '//resources/cr_elements/cr_button/cr_button.js';
import '//resources/cr_elements/cr_icon/cr_icon.js';
import '//resources/cr_elements/cr_icon_button/cr_icon_button.js';
import '//resources/cr_elements/cr_slider/cr_slider.js';
import '//resources/cr_elements/cr_textarea/cr_textarea.js';
import '/shared/settings/controls/cr_policy_pref_indicator.js';
import '/shared/settings/controls/extension_controlled_indicator.js';
import '../a11y_page/ax_annotations_section.js';
import '../appearance_page/home_url_input.js';
import '../autofill_page/collapsible_autofill_settings_card.js';
import '../controls/elvind_reset_button.js';
import '../controls/settings_dropdown_menu.js';
import '../controls/settings_slider.js';
import '../controls/settings_toggle_button.js';
import '../on_startup_page/startup_urls_page.js';
import '../people_page/elvind_sync_panel.js';
import '../performance_page/tab_discard/exception_list.js';
import '../privacy_page/do_not_track_toggle.js';
import '../privacy_page/security/secure_dns.js';
import './elvind_settings_icons.html.js';

import type {CrSliderElement} from '//resources/cr_elements/cr_slider/cr_slider.js';
import {assert} from '//resources/js/assert.js';
import {CrLitElement, nothing} from '//resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from '//resources/lit/v3_0/lit.rollup.js';

import type {DropdownMenuOptionList, SettingsDropdownMenuElement} from '../controls/settings_dropdown_menu.js';
import {Router} from '../router.js';

import type {Handler} from './elvind_settings_handlers.js';
import {mixedRoundings} from './elvind_settings_handlers.js';
import type {Option, Row, Value} from './elvind_settings_model.js';
import {plain, RowType, text} from './elvind_settings_model.js';
import {getCss} from './elvind_settings_row.css.js';
import {getHtml} from './elvind_settings_row.html.js';
import {ElvindSettingsStore} from './elvind_settings_store.js';

const PREF_ALLOWED_SITES = 'elvind.adblock.allowed_sites';
const PREF_LISTS = 'elvind.adblock.custom_lists';
const PREF_RULES = 'elvind.adblock.custom_rules';

/** One button of a row of buttons that are on or off. */
interface Chip {
  pref: string;
  label: string;
  icon: string;
  on: boolean;
  enforced: boolean;
}

export class ElvindSettingsRowElement extends CrLitElement {
  static get is() {
    return 'elvind-settings-row';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return this.row ? getHtml.bind(this)() : nothing;
  }

  static override get properties() {
    return {
      row: {type: Object},
      handler: {type: Object},
      query: {type: String},
      folded: {type: Boolean, reflect: true},
      faded: {type: Boolean, reflect: true},
      pref_: {type: Object},
      options_: {type: Array},
      chosen_: {type: Number},
      stop_: {type: Number},
      ticks_: {type: Array},
      lists_: {type: String},
      rules_: {type: String},
    };
  }

  accessor row: Row|undefined = undefined;
  accessor handler: Handler = {};
  /** What the user is searching; empty on a page. */
  accessor query: string = '';
  accessor folded: boolean = false;
  accessor faded: boolean = false;
  protected accessor pref_: chrome.settingsPrivate.PrefObject|undefined =
      undefined;
  protected accessor options_: Option[] = [];
  /** Which option is the value; -1 for none. */
  protected accessor chosen_: number = -1;
  /** The option the keyboard stops on. */
  protected accessor stop_: number = 0;
  protected accessor ticks_: number[] = [];
  /** Lists and rules being written; undefined while they are the saved ones. */
  protected accessor lists_: string|undefined = undefined;
  protected accessor rules_: string|undefined = undefined;

  private store_: ElvindSettingsStore = ElvindSettingsStore.getInstance();
  private onStoreChange_: () => void = () => this.requestUpdate();

  override connectedCallback() {
    super.connectedCallback();
    this.store_.addEventListener('change', this.onStoreChange_);
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.store_.removeEventListener('change', this.onStoreChange_);
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (!this.row) {
      return;
    }
    const applies = this.store_.applies(this.row);
    this.folded = !applies && this.query === '';
    this.faded = !applies && this.query !== '';
    this.inert = !applies;

    this.pref_ = this.row.pref ? this.store_.pref(this.row.pref) : undefined;
    this.options_ = this.handler.options?.() || this.row.options || [];
    const value = this.getValue_();
    this.chosen_ = this.options_.findIndex(o => o.value === value);
    this.stop_ = Math.max(this.chosen_, 0);
    if (changedProperties.has('row') && this.row.type === RowType.SLIDER) {
      const {min = 0, max = 0, step = 1} = this.row;
      const count = Math.floor((max - min) / step) + 1;
      this.ticks_ = Array.from({length: count}, (_, i) => min + i * step);
    }
  }

  /** The light that says "this one" after a jump. */
  flash() {
    const body = this.shadowRoot.querySelector<HTMLElement>('#body');
    assert(body);
    body.classList.remove('flash');
    // Starts the animation again if it was still running.
    void body.offsetWidth;
    body.classList.add('flash');
  }

  focusControl(options?: FocusOptions) {
    let control = this.shadowRoot.querySelector<HTMLElement>(
        '#control, [role=radio][tabindex="0"], button, cr-button');
    // Chromium's controls do not pass the options to what they contain.
    let inner = control;
    while (inner) {
      control = inner;
      inner = control.shadowRoot?.querySelector<HTMLElement>(
                  'cr-toggle, cr-slider, cr-input, select, input') ??
          null;
    }
    control?.focus(options);
  }

  // Values.

  protected getValue_(): Value|undefined {
    if (this.handler.value) {
      return this.handler.value();
    }
    return this.row?.pref ? this.store_.get(this.row.pref) as Value : undefined;
  }

  protected setValue_(value: Value) {
    if (this.handler.set) {
      this.handler.set(value);
    } else {
      assert(this.row?.pref);
      this.store_.set(this.row.pref, value);
    }
    // A choice that was not taken goes back to the old one.
    this.requestUpdate();
  }

  protected getOptionLabel_(option: Option): string {
    return option.label ?? text(option.text!);
  }

  protected isEnforced_(): boolean {
    return this.pref_?.enforcement ===
        chrome.settingsPrivate.Enforcement.ENFORCED;
  }

  // What the template asks.

  protected isType_(type: RowType): boolean {
    return this.row?.type === type;
  }

  protected isId_(id: string): boolean {
    return this.row?.id === id;
  }

  /** Drawn here, and not one of the elements that bring their own row. */
  protected hasFrame_(): boolean {
    return [
      RowType.BUTTON,
      RowType.CHIPS,
      RowType.PICTURES,
      RowType.SEGMENTS,
      RowType.SELECT,
      RowType.SLIDER,
    ].includes(this.row!.type) || this.isId_('home-address') || this.isTall_();
  }

  /** The control goes under the name. */
  protected isTall_(): boolean {
    return [RowType.CHIPS, RowType.PICTURES].includes(this.row!.type) ||
        this.isId_('adblock-sites') || this.isId_('adblock-lists');
  }

  protected getId_(): string {
    return this.row!.id;
  }

  protected getPrefKey_(): string {
    assert(this.row?.pref, this.row?.id);
    return this.row.pref;
  }

  protected getText_(name: string): string {
    return text(name);
  }

  /** The pictures of the backgrounds follow the new tab page. */
  protected getLight_(): string {
    return this.store_.isNight() ? 'night' : 'day';
  }

  protected getNote_(): string {
    return this.handler.note?.() || '';
  }

  protected needsRestart_(): boolean {
    return this.handler.needsRestart?.() || false;
  }

  protected hasDetail_(): boolean {
    return !!this.row!.detail?.();
  }

  protected hasButton_(): boolean {
    return !this.handler.noButton?.();
  }

  protected getButtonText_(): string {
    return this.row!.button ? text(this.row!.button) : '';
  }

  protected getUncheckedValues_(): number[] {
    return [this.row!.numbers ? this.row!.numbers[0] : 0];
  }

  protected getCheckedValue_(): number {
    return this.row!.numbers ? this.row!.numbers[1] : 1;
  }

  protected getMenuValue_(): string {
    return `${this.getValue_()}`;
  }

  protected getSliderValue_(): number {
    return Number(this.getValue_() ?? 0);
  }

  protected getChips_(): Chip[] {
    return this.options_.flatMap(option => {
      const key = `${option.value}`;
      const pref = this.store_.pref(key);
      return pref === undefined ? [] : [{
        pref: key,
        label: this.getOptionLabel_(option),
        icon: option.icon || '',
        on: pref.value === true,
        enforced: pref.enforcement ===
            chrome.settingsPrivate.Enforcement.ENFORCED,
      }];
    });
  }

  // Texts.

  protected getLabel_(): string {
    return text(this.row!.text);
  }

  protected getSubLabel_(): string {
    if (this.faded && this.row!.why) {
      return text(this.row!.why);
    }
    return this.row!.sub ? text(this.row!.sub) : '';
  }

  /** The name cut where the searched words are. */
  protected getLabelParts_(): Array<{text: string, found: boolean}> {
    const label = this.getLabel_();
    const query = plain(this.query.trim());
    // One letter at a time, as an accent changes the length of plain().
    const letters = Array.from(label);
    const at = query === '' ? -1 : letters.map(l => plain(l)).join('')
        .indexOf(query);
    if (at < 0 || letters.some(l => plain(l).length !== 1)) {
      return [{text: label, found: false}];
    }
    const end = at + query.length;
    return [
      {text: letters.slice(0, at).join(''), found: false},
      {text: letters.slice(at, end).join(''), found: true},
      {text: letters.slice(end).join(''), found: false},
    ].filter(part => part.text !== '');
  }

  // Controls.

  protected showsReset_(): boolean {
    return !this.row!.personal &&
        [RowType.SELECT, RowType.SEGMENTS, RowType.SLIDER].includes(
            this.row!.type);
  }

  /** The reset button can follow the pref by itself. */
  protected resetsPref_(): boolean {
    return !!this.row!.pref && !this.handler.value && !this.handler.set;
  }

  /** For the values that are not one pref: the default is under the row's id. */
  protected getResetValue_(): number|undefined {
    if (this.row!.id === 'rounding-all' && mixedRoundings(this.store_)) {
      // No corner is -1: always another value than the initial one.
      return -1;
    }
    const value = this.getValue_();
    return value === undefined ? undefined : Number(value);
  }

  protected onElvindReset_(e: CustomEvent<Value>) {
    this.setValue_(e.detail);
  }

  protected getMenuOptions_(): DropdownMenuOptionList {
    return this.options_.map(o => ({
                               value: typeof o.value === 'boolean' ?
                                   `${o.value}` :
                                   o.value,
                               name: this.getOptionLabel_(o),
                               hidden: o.hidden,
                             }));
  }

  protected onSettingsControlChange_(e: Event) {
    if (!this.handler.set) {
      // The menu has written the pref by itself.
      return;
    }
    const selected =
        (e.target as SettingsDropdownMenuElement).getSelectedValue();
    const option = this.options_.find(o => `${o.value}` === selected);
    assert(option);
    this.setValue_(option.value);
  }

  protected onChoiceClick_(e: Event) {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    this.setValue_(this.options_[index].value);
  }

  /** The arrows move the choice, as in any group of radio buttons. */
  protected onChoiceKeydown_(e: KeyboardEvent) {
    const rtl = getComputedStyle(this).direction === 'rtl';
    const steps: Record<string, number> = {
      ArrowDown: 1,
      ArrowLeft: rtl ? 1 : -1,
      ArrowRight: rtl ? -1 : 1,
      ArrowUp: -1,
    };
    const step = steps[e.key];
    if (step === undefined || this.isEnforced_()) {
      return;
    }
    e.preventDefault();
    const count = this.options_.length;
    const now = this.options_.findIndex(o => o.value === this.getValue_());
    const next = (Math.max(now, 0) + step + count) % count;
    this.setValue_(this.options_[next].value);
    this.updateComplete.then(
        () => this.shadowRoot
                  .querySelector<HTMLElement>(`[data-index="${next}"]`)
                  ?.focus());
  }

  protected getSliderText_(): string {
    if (this.row!.id === 'rounding-all' && mixedRoundings(this.store_)) {
      return text('Mixed');
    }
    return `${this.getValue_() ?? ''} px`;
  }

  protected onCrSliderValueChanged_(e: Event) {
    const slider = e.target as CrSliderElement;
    // Only what the user does, not the value given by this element.
    if (slider.dragging || slider.updatingFromKey) {
      this.setValue_(slider.value);
    }
  }

  protected onRowClick_() {
    if (this.handler.click) {
      this.handler.click();
      return;
    }
    const route = this.row!.route?.();
    assert(route);
    Router.getInstance().navigateTo(route);
  }

  protected onDetailClick_() {
    const route = this.row!.detail?.();
    assert(route);
    Router.getInstance().navigateTo(route);
  }

  protected onChipClick_(e: Event) {
    const key = (e.currentTarget as HTMLElement).dataset['pref'];
    assert(key);
    this.store_.set(key, !this.store_.get(key));
  }

  protected onRestartClick_(e: Event) {
    e.stopPropagation();
    this.fire('elvind-restart');
  }

  // The ad blocker: sites without protection, lists and rules.

  protected getAllowedSites_(): string[] {
    return (this.store_.get(PREF_ALLOWED_SITES) as string[]) || [];
  }

  protected onProtectSiteClick_(e: Event) {
    const site = (e.currentTarget as HTMLElement).dataset['site'];
    this.store_.set(
        PREF_ALLOWED_SITES, this.getAllowedSites_().filter(s => s !== site));
  }

  protected getSavedLists_(): string {
    return (this.store_.get(PREF_LISTS) as string) || '';
  }

  protected getSavedRules_(): string {
    return (this.store_.get(PREF_RULES) as string) || '';
  }

  protected onListsValueChanged_(e: CustomEvent<{value: string}>) {
    if (e.detail.value !== this.getSavedLists_() || this.lists_ !== undefined) {
      this.lists_ = e.detail.value;
    }
  }

  protected onRulesValueChanged_(e: CustomEvent<{value: string}>) {
    if (e.detail.value !== this.getSavedRules_() || this.rules_ !== undefined) {
      this.rules_ = e.detail.value;
    }
  }

  protected areListsChanged_(): boolean {
    return (this.lists_ ?? this.getSavedLists_()) !== this.getSavedLists_() ||
        (this.rules_ ?? this.getSavedRules_()) !== this.getSavedRules_();
  }

  protected onSaveListsClick_() {
    this.store_.set(PREF_LISTS, this.lists_ ?? this.getSavedLists_());
    this.store_.set(PREF_RULES, this.rules_ ?? this.getSavedRules_());
    this.lists_ = undefined;
    this.rules_ = undefined;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'elvind-settings-row': ElvindSettingsRowElement;
  }
}

customElements.define(ElvindSettingsRowElement.is, ElvindSettingsRowElement);
