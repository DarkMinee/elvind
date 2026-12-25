// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * 'elvind-settings-menu' is the menu of Elvind's settings (ADR 17): a column,
 * or a strip that scrolls sideways when the window is narrow.
 */
import '//resources/cr_elements/cr_icon/cr_icon.js';
import './elvind_settings_icons.html.js';

import {CrLitElement} from '//resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from '//resources/lit/v3_0/lit.rollup.js';

import {pageVisibility} from '../page_visibility.js';
import {routes} from '../route.js';
import type {Route} from '../router.js';
import {RouteObserverMixinLit, Router} from '../router.js';

import {getCss} from './elvind_settings_menu.css.js';
import {getHtml} from './elvind_settings_menu.html.js';
import type {Section} from './elvind_settings_model.js';
import {getSections, placeFor, text} from './elvind_settings_model.js';

const ElvindSettingsMenuElementBase = RouteObserverMixinLit(CrLitElement);

export class ElvindSettingsMenuElement extends ElvindSettingsMenuElementBase {
  static get is() {
    return 'elvind-settings-menu';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      narrow: {type: Boolean, reflect: true},
      sections_: {type: Array},
      current_: {type: String},
    };
  }

  accessor narrow: boolean = false;
  protected accessor sections_: Section[] = getSections();
  protected accessor current_: string = '';

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    // The menu on top of a narrow window shows only a part of itself.
    if (this.narrow) {
      this.shadowRoot.querySelector('[aria-current=page]')
          ?.scrollIntoView({block: 'nearest', inline: 'center'});
    }
  }

  override currentRouteChanged(route: Route) {
    this.current_ = this.sectionOf_(route);
  }

  focusFirstItem() {
    this.shadowRoot.querySelector<HTMLElement>('a')?.focus();
  }

  private sectionOf_(route: Route): string {
    if (Router.getInstance().getQueryParameters().get('search')) {
      return '';
    }
    const own = this.sections_.find(s => s.elsewhere && s.route()?.contains(route));
    return own ? own.id : placeFor(route)?.section.id || '';
  }

  protected getText_(section: Section): string {
    return text(section.text);
  }

  protected getPath_(section: Section): string {
    return section.route()!.path;
  }

  /** Before "About": the extensions, which are not in the settings. */
  protected showsExtensions_(section: Section): boolean {
    return section.route() === routes.ABOUT &&
        pageVisibility?.extensions !== false;
  }

  protected onLinkClick_(e: MouseEvent) {
    // With a modifier it opens in a new tab, as any link.
    if (e.ctrlKey || e.shiftKey || e.metaKey) {
      return;
    }
    e.preventDefault();
    const id = (e.currentTarget as HTMLElement).dataset['section'];
    Router.getInstance().navigateTo(
        this.sections_.find(s => s.id === id)!.route()!,
        /* dynamicParams */ undefined, /* removeSearch */ true);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'elvind-settings-menu': ElvindSettingsMenuElement;
  }
}

customElements.define(ElvindSettingsMenuElement.is, ElvindSettingsMenuElement);
