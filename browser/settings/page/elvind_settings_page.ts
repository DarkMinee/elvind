// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * 'elvind-settings-page' shows the main sections of Elvind's settings (ADR 17)
 * and the search over all of them. An old address opens the section where its
 * rows are now and goes to them.
 */
import '//resources/cr_elements/cr_button/cr_button.js';
import '//resources/cr_elements/cr_dialog/cr_dialog.js';
import '//resources/cr_elements/cr_icon/cr_icon.js';
import '//resources/cr_elements/cr_toast/cr_toast.js';
import '../relaunch_confirmation_dialog.js';
import '../reset_page/reset_profile_dialog.js';
import '../search_page/search_engine_more_engines_dialog.js';
import './elvind_settings_icons.html.js';
import './elvind_settings_row.js';
import './elvind_settings_window.js';

import type {CrDialogElement} from '//resources/cr_elements/cr_dialog/cr_dialog.js';
import type {CrToastElement} from '//resources/cr_elements/cr_toast/cr_toast.js';
import {prefersReducedMotion} from '//resources/cr_elements/elvind_motion.js';
import {assert} from '//resources/js/assert.js';
import {CrLitElement} from '//resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from '//resources/lit/v3_0/lit.rollup.js';

import {ensureLazyLoaded} from '../ensure_lazy_loaded.js';
import {loadTimeData} from '../i18n_setup.js';
import {RelaunchMixinLit, RestartType} from '../relaunch_mixin_lit.js';
import {routes} from '../route.js';
import type {Route} from '../router.js';
import {RouteObserverMixinLit, Router} from '../router.js';
import type {SettingsResetProfileDialogElement} from '../reset_page/reset_profile_dialog.js';
import type {SearchResult} from '../search_settings.js';
import type {SettingsPlugin} from '../settings_main/settings_plugin.js';

import type {Handler} from './elvind_settings_handlers.js';
import {createHandlers, loadFacts} from './elvind_settings_handlers.js';
import type {Group, Row, Section} from './elvind_settings_model.js';
import {getSections, isMainRoute, placeFor, plain, text, wordsOf} from './elvind_settings_model.js';
import {getCss} from './elvind_settings_page.css.js';
import {getHtml} from './elvind_settings_page.html.js';
import type {ElvindSettingsRowElement} from './elvind_settings_row.js';
import {ElvindSettingsStore} from './elvind_settings_store.js';

/** What the search found in one group. */
export interface Found {
  section: Section;
  title: string;
  rows: Row[];
}

const PREF_SITE_DATA = 'generated.cookie_default_content_setting';

const ElvindSettingsPageElementBase =
    RelaunchMixinLit(RouteObserverMixinLit(CrLitElement));

export class ElvindSettingsPageElement extends ElvindSettingsPageElementBase
    implements SettingsPlugin {
  static get is() {
    return 'elvind-settings-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      settled: {type: Boolean, reflect: true},
      ready_: {type: Boolean},
      section_: {type: Object},
      query_: {type: String},
      found_: {type: Array},
      dialog_: {type: String},
      opened_: {type: Object},
      drawn_: {type: Object},
      toastText_: {type: String},
    };
  }

  /** The first values are in: from here on, what changes may move. */
  accessor settled: boolean = false;
  protected accessor ready_: boolean = false;
  protected accessor section_: Section = getSections()[0];
  protected accessor query_: string = '';
  protected accessor found_: Found[] = [];
  /** The dialog that is open, by name. */
  protected accessor dialog_: string = '';
  /** Groups with "More options" open, and those already drawn once. */
  protected accessor opened_: Set<string> = new Set();
  protected accessor drawn_: Set<string> = new Set();
  protected accessor toastText_: string = '';

  /** The row to go to once its section is shown. */
  private target_: string|null = null;
  private store_: ElvindSettingsStore = ElvindSettingsStore.getInstance();
  private handlers_: Record<string, Handler> = createHandlers(this.store_, {
    confirmBlockSiteData: () => this.dialog_ = 'site-data',
    openMoreSearchEngines: () => this.dialog_ = 'engines',
  });
  private onStoreChange_: () => void = () => this.requestUpdate();

  override connectedCallback() {
    super.connectedCallback();
    this.store_.addEventListener('change', this.onStoreChange_);
    this.start_();
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.store_.removeEventListener('change', this.onStoreChange_);
  }

  private async start_() {
    await this.store_.start();
    loadFacts(this.store_);
    this.ready_ = true;
    setTimeout(() => this.settled = true, 500);
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    this.found_ = this.query_ === '' ? [] : this.search_();
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    const changedPrivateProperties =
        changedProperties as Map<PropertyKey, unknown>;
    if (changedPrivateProperties.has('dialog_') && this.dialog_ === 'reset') {
      // The only one that does not open by itself.
      this.shadowRoot
          .querySelector<SettingsResetProfileDialogElement>(
              'settings-reset-profile-dialog')!.show();
    }
    // The settings hide a page that finds nothing until the next search, but
    // what is found can also change by itself, such as with the containers.
    const before = changedPrivateProperties.get('found_') as Found[]|undefined;
    if (this.query_ !== '' && !changedPrivateProperties.has('query_') &&
        before && (before.length === 0) !== (this.found_.length === 0)) {
      this.fire('elvind-found-changed');
    }
  }

  override currentRouteChanged(route: Route, oldRoute?: Route) {
    if (!isMainRoute(route)) {
      this.dialog_ = '';
      return;
    }
    const place = placeFor(route);
    assert(place);
    this.section_ = place.section;
    this.dialog_ = this.dialogFor_(route);
    if (this.dialog_) {
      ensureLazyLoaded();
      return;
    }
    if (Router.getInstance().getQueryParameters().get('search')) {
      return;
    }

    if (Router.getInstance().getQueryParameters().get('elvind') === 'lists') {
      // "Filter lists" in the panel of the shield.
      this.goTo('adblock-lists');
      return;
    }
    if (this.target_) {
      const target = this.target_;
      this.target_ = null;
      this.goTo(target);
      return;
    }
    // Back from a detail page: to the row that opened it.
    const from = oldRoute && oldRoute !== route && !isMainRoute(oldRoute) ?
        this.rowOf_(oldRoute) :
        undefined;
    const target = from || place.target;
    if (target) {
      this.goTo(target, !!from);
    }
  }

  private dialogFor_(route: Route): string {
    switch (route) {
      case routes.CLEAR_BROWSER_DATA:
        return 'clear-data';
      case routes.IMPORT_DATA:
        return 'import';
      case routes.RESET_DIALOG:
      case routes.TRIGGERED_RESET_DIALOG:
        return 'reset';
      case routes.SIGN_OUT:
        return 'sign-out';
      default:
        return '';
    }
  }

  private rowOf_(route: Route): string|undefined {
    for (const group of this.section_.groups) {
      for (const row of [...group.rows, ...(group.more || [])]) {
        if (row.route?.() === route || row.detail?.() === route) {
          return row.id;
        }
      }
    }
    return undefined;
  }

  /**
   * Shows a row or a group, opening what hides it. `quiet`: only the focus,
   * without the light, as after a detail page.
   */
  async goTo(id: string, quiet: boolean = false) {
    const holder =
        getSections().find(s => s.groups.some(g => holds(g, id) || g.id === id));
    assert(holder, id);
    if (this.section_ !== holder) {
      this.target_ = id;
      Router.getInstance().navigateTo(holder.route()!);
      return;
    }
    await this.whenReady_();

    const hidden = holder.groups.find(g => g.more?.some(r => r.id === id));
    if (hidden && !this.opened_.has(hidden.id)) {
      await this.open_(hidden.id);
      // Only then the row is where it will stay.
      const fold = this.shadowRoot.querySelector(`#more-${hidden.id}`);
      await Promise.allSettled(
          fold ? fold.getAnimations().map(a => a.finished) : []);
    }
    await this.updateComplete;

    const target = this.shadowRoot.querySelector<HTMLElement>(
        `elvind-settings-row[data-row="${id}"], [data-group="${id}"]`);
    if (!target) {
      // A row that this browser does not have.
      return;
    }
    if (target.dataset['row']) {
      const row = target as ElvindSettingsRowElement;
      await row.updateComplete;
      // Before the scroll: the focus would stop it halfway.
      row.focusControl({preventScroll: true});
      if (!quiet) {
        row.flash();
      }
    }
    target.scrollIntoView({
      block: target.dataset['row'] ? 'center' : 'start',
      behavior: quiet || prefersReducedMotion() ? 'auto' : 'smooth',
    });
  }

  private async whenReady_() {
    while (!this.ready_) {
      await new Promise(resolve => requestAnimationFrame(resolve));
    }
    await this.updateComplete;
  }

  // What the template asks.

  protected getTitle_(): string {
    return text(this.section_.text);
  }

  protected getText_(name: string): string {
    return text(name);
  }

  protected hasWindow_(): boolean {
    return ['appearance', 'tabs'].includes(this.section_.id);
  }

  protected getHandler_(row: Row): Handler {
    return this.handlers_[row.id] || {};
  }

  protected getRows_(rows: Row[]): Row[] {
    return rows.filter(row => this.store_.exists(row));
  }

  /** The rows of "More options", from the first time they are asked. */
  protected getMore_(group: Group): Row[] {
    return this.drawn_.has(group.id) ? this.getRows_(group.more || []) : [];
  }

  protected isFirst_(rows: Row[], row: Row): boolean {
    return row ===
        rows.find(r => this.store_.exists(r) && this.store_.applies(r));
  }

  /** The row beside the first, where a wide window has two columns. */
  protected isBesideFirst_(group: Group, row: Row): boolean {
    const rows = this.getRows_(group.rows);
    return !!group.twoColumns && !row.wide && !rows[0]?.wide && row === rows[1];
  }

  protected isWide_(group: Group, row: Row): boolean {
    return !!group.twoColumns && !!row.wide;
  }

  protected isOpen_(group: Group): boolean {
    return this.opened_.has(group.id);
  }

  protected getMoreText_(group: Group): string {
    return text(group.moreText || 'MoreOptions');
  }

  /** "2 changed", while the rows that changed are not in sight. */
  protected getChangedText_(group: Group): string {
    if (this.isOpen_(group)) {
      return '';
    }
    const count =
        (group.more || [])
            .filter(
                row => this.store_.isChanged(
                    row, this.getHandler_(row).value?.()))
            .length;
    return count === 0 ? '' :
        count === 1    ? text('ChangedOne') :
                         loadTimeData.getStringF('elvindSetChangedMany', count);
  }

  protected onMoreClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['more'];
    assert(id);
    if (this.opened_.has(id)) {
      const opened = new Set(this.opened_);
      opened.delete(id);
      this.opened_ = opened;
    } else {
      this.open_(id);
    }
  }

  private async open_(id: string) {
    if (!this.drawn_.has(id)) {
      this.drawn_ = new Set([...this.drawn_, id]);
      await this.updateComplete;
      // The closed height first, so that the opening has where to start.
      void this.offsetHeight;
    }
    this.opened_ = new Set([...this.opened_, id]);
    await this.updateComplete;
  }

  // The window on top.

  protected onElvindPartClick_(e: CustomEvent<string>) {
    this.goTo(e.detail);
  }

  // Search.

  private search_(): Found[] {
    const words = plain(this.query_.trim()).split(/\s+/);
    return getSections().flatMap(
        section => section.groups.flatMap(group => {
          const rows =
              this.getRows_([...group.rows, ...(group.more || [])])
                  .filter(row => {
                    const known = wordsOf(section, group, row, this.store_);
                    return words.every(word => known.includes(word));
                  });
          const title = group.text && group.text !== section.text ?
              `${text(section.text)} › ${text(group.text)}` :
              text(section.text);
          return rows.length ? [{section, title, rows}] : [];
        }));
  }

  // SettingsPlugin implementation.
  async searchContents(query: string): Promise<SearchResult> {
    await this.whenReady_();
    const wasSearching = this.query_ !== '';
    this.query_ = query.trim();
    await this.updateComplete;
    return {
      canceled: false,
      matchCount: this.found_.reduce((sum, f) => sum + f.rows.length, 0),
      wasClearSearch: this.query_ === '' && (wasSearching || query === ''),
    };
  }

  protected onFoundTitleClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['section'];
    const route = getSections().find(s => s.id === id)?.route();
    assert(route);
    Router.getInstance().navigateTo(
        route, /* dynamicParams */ undefined, /* removeSearch */ true);
  }

  // Dialogs.

  protected isDialog_(name: string): boolean {
    return this.dialog_ === name;
  }

  protected onClearDataClose_() {
    Router.getInstance().navigateTo(routes.CLEAR_BROWSER_DATA.parent!);
    this.focusRow_('clear-data');
    if (this.toastText_) {
      this.shadowRoot.querySelector<CrToastElement>('#toast')!.show();
    }
  }

  protected onBrowsingDataDeleted_(
      e: CustomEvent<{deletionConfirmationText: string}>) {
    this.toastText_ = e.detail.deletionConfirmationText;
  }

  protected onImportClose_() {
    Router.getInstance().navigateToPreviousRoute();
    this.focusRow_('import');
  }

  protected onResetClose_() {
    Router.getInstance().navigateTo(routes.RESET_DIALOG.parent!);
    this.focusRow_('reset');
  }

  protected onSignOutClose_() {
    Router.getInstance().navigateToPreviousRoute();
  }

  protected onEnginesClose_() {
    this.dialog_ = '';
    this.focusRow_('search-engine');
  }

  protected onSiteDataCancelClick_() {
    this.shadowRoot.querySelector<CrDialogElement>('#siteData')!.cancel();
  }

  protected onSiteDataConfirmClick_() {
    this.store_.set(PREF_SITE_DATA, 'block');
    this.shadowRoot.querySelector<CrDialogElement>('#siteData')!.close();
  }

  protected onSiteDataClose_() {
    this.dialog_ = '';
    this.focusRow_('permission-site-data');
  }

  protected onElvindRestart_() {
    this.performRestart(RestartType.RESTART);
  }

  protected getRestartType_(): RestartType {
    return RestartType.RESTART;
  }

  private async focusRow_(id: string) {
    await this.updateComplete;
    this.shadowRoot
        .querySelector<ElvindSettingsRowElement>(
            `elvind-settings-row[data-row="${id}"]`)
        ?.focusControl();
  }
}

function holds(group: Group, id: string): boolean {
  return [...group.rows, ...(group.more || [])].some(row => row.id === id);
}

declare global {
  interface HTMLElementTagNameMap {
    'elvind-settings-page': ElvindSettingsPageElement;
  }
}

customElements.define(ElvindSettingsPageElement.is, ElvindSettingsPageElement);
