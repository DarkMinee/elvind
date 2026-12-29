// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

/**
 * @fileoverview
 * The rows of Elvind's settings (ADR 17), section by section. The page, the
 * search and the way old addresses find their row all read this list; a new
 * setting is one more row here.
 *
 * Texts are names of strings: `text('Foo')` is the string `elvindSetFoo`.
 */
import {loadTimeData} from '../i18n_setup.js';
import {routes} from '../route.js';
import type {Route} from '../router.js';
import {ContentSetting, ContentSettingsTypes} from '../site_settings/constants.js';

export type Value = boolean|number|string;

/** What a row can ask while it decides if it applies. */
export interface SettingsState {
  /** The value of a pref; undefined until it is known. */
  get(prefKey: string): unknown;
  /** Facts that are not prefs: "hasBattery", "canMakeDefault"... */
  fact(name: string): unknown;
}

export interface Option {
  value: Value;
  /** Name of an Elvind string. */
  text?: string;
  /** A text that is already translated. */
  label?: string;
  icon?: string;
  hidden?: boolean;
}

export enum RowType {
  BUTTON = 'button',
  CHIPS = 'chips',
  CUSTOM = 'custom',
  LINK = 'link',
  PICTURES = 'pictures',
  SEGMENTS = 'segments',
  SELECT = 'select',
  SLIDER = 'slider',
  TOGGLE = 'toggle',
}

export interface Row {
  /** Unique; the address of the row. */
  id: string;
  type: RowType;
  text: string;
  sub?: string;
  /** The pref the control writes. Without it the page handles the value. */
  pref?: string;
  /** Prefs read besides `pref`. */
  reads?: string[];
  options?: Option[];
  min?: number;
  max?: number;
  step?: number;
  /** Numbers a toggle stands for: [off, on]. */
  numbers?: [number, number];
  /** Name of the string of the button. */
  button?: string;
  /** A small arrow to a detail page, next to the control. */
  detail?: () => Route | undefined;
  /** Where a link goes, when it is a page of settings. */
  route?: () => Route | undefined;
  /** The link leaves the settings. */
  external?: boolean;
  /** A personal choice: no way back to a "default". */
  personal?: boolean;
  /** The row exists in this browser: build, flags, device. */
  exists?: (state: SettingsState) => boolean;
  /** The row does something now. Otherwise it folds away. */
  applies?: (state: SettingsState) => boolean;
  /** Why it does not apply, shown by the search. */
  why?: string;
  /** More words for the search: name of a string. */
  words?: string;
  /** Old names of the row or of its page, already in Chromium. */
  old?: string[];
  /** Names the user gave, for the search: a fact that is a list of them. */
  names?: string;
  /** The permission this row is about. */
  category?: ContentSettingsTypes;
  /** Over the whole width where rows are in two columns. */
  wide?: boolean;
}

export interface Group {
  id: string;
  text?: string;
  rows: Row[];
  /** Rows under "More options". */
  more?: Row[];
  /** Name of the string to use in place of "More options". */
  moreText?: string;
  twoColumns?: boolean;
}

export interface Section {
  id: string;
  text: string;
  icon: string;
  route: () => Route | undefined;
  groups: Group[];
  /** A page of its own; here only the row that finds it in the search. */
  elsewhere?: boolean;
}

/** An Elvind string of the settings. */
export function text(name: string): string {
  return loadTimeData.getString(`elvindSet${name}`);
}

const flag = (name: string) => () => loadTimeData.getBoolean(name);

const PREF_VERTICAL = 'vertical_tabs.enabled';
const PREF_WIDTH_MODE = 'elvind.tabs.width_mode';
const PREF_STARTUP = 'session.restore_on_startup';
const PREF_PAGE_COLORS = 'settings.a11y.requested_page_colors';

/** The four roundings the first slider sets together. */
export const ROUNDINGS = [
  'elvind.tabs.corner_radius',
  'elvind.toolbar.address_bar_corner_radius',
  'elvind.toolbar.icon_corner_radius',
  'elvind.bookmarks.corner_radius',
];

/** Values of elvind::tabs::WidthMode. */
export enum WidthMode {
  STANDARD = 0,
  TITLE = 1,
  ICONS = 2,
  CUSTOM = 3,
}

const vertical = (s: SettingsState) => s.get(PREF_VERTICAL) === true;
const horizontal = (s: SettingsState) => !vertical(s);
const withTitle = (s: SettingsState) =>
    horizontal(s) && s.get(PREF_WIDTH_MODE) !== WidthMode.ICONS;
const blocking = (s: SettingsState) => s.get('elvind.adblock.enabled') === true;

const toggle = (id: string, name: string, pref: string,
                more: Partial<Row> = {}): Row =>
    ({id, type: RowType.TOGGLE, text: name, pref, ...more});

const link = (id: string, name: string, route: () => Route | undefined,
              more: Partial<Row> = {}): Row =>
    ({id, type: RowType.LINK, text: name, route, ...more});

const external = (id: string, name: string, more: Partial<Row> = {}): Row =>
    ({id, type: RowType.LINK, text: name, external: true, ...more});

/** Options with the values 0, 1, 2... */
const numbered = (...names: string[]): Option[] =>
    names.map((name, value) => ({value, text: name}));

const rounding = (id: string, name: string, pref: string, max: number): Row =>
    ({id, type: RowType.SLIDER, text: name, pref, min: 0, max,
      words: 'WordsRounding'});

const ASK: Option[] = [
  {value: ContentSetting.ASK, text: 'Asks'},
  {value: ContentSetting.BLOCK, text: 'Blocked'},
];
const ALLOW: Option[] = [
  {value: ContentSetting.ALLOW, text: 'Allowed'},
  {value: ContentSetting.BLOCK, text: 'Blocked'},
];

const permission = (
    category: ContentSettingsTypes, name: string, route: () => Route | undefined,
    options: Option[], more: Partial<Row> = {}): Row => ({
  id: `permission-${category}`,
  type: RowType.SELECT,
  text: name,
  category,
  pref: `synthetic.settings.category_default.${category}`,
  options,
  detail: route,
  words: 'WordsPermission',
  old: ['siteSettings'],
  ...more,
});

function general(): Group[] {
  return [
    {
      id: 'startup',
      text: 'GroupStartup',
      rows: [
        {
          id: 'default-browser',
          type: RowType.BUTTON,
          text: 'DefaultBrowser',
          button: 'DefaultBrowserButton',
          old: ['defaultBrowser'],
          exists: s => s.fact('defaultBrowser') !== undefined,
        },
        {
          id: 'on-startup',
          type: RowType.SELECT,
          text: 'OnStartup',
          pref: PREF_STARTUP,
          options: [
            {value: 1, text: 'OnStartupContinue'},
            {value: 5, text: 'OnStartupNewTab'},
            {value: 4, text: 'OnStartupPages'},
            {value: 6, text: 'OnStartupContinueAndPages'},
          ],
          words: 'WordsStartup',
          old: ['onStartup'],
        },
        {
          id: 'startup-pages',
          type: RowType.CUSTOM,
          text: 'StartupPages',
          reads: [PREF_STARTUP],
          applies: s => s.get(PREF_STARTUP) === 4 || s.get(PREF_STARTUP) === 6,
          why: 'StartupPagesWhy',
          old: ['onStartup'],
        },
        // <if expr="is_win">
        toggle('foreground-launch', 'ForegroundLaunch',
               'launch_on_login.foreground.enabled', {
                 sub: 'ForegroundLaunchSub',
                 exists: flag('isForegroundLaunchFeatureEnabled'),
                 old: ['onStartup'],
               }),
        toggle('start-with-windows', 'StartWithWindows',
               'elvind.startup.start_with_windows', {
                 sub: 'StartWithWindowsSub',
                 words: 'WordsStartup',
                 old: ['onStartup', 'systemPageTitle'],
               }),
        // </if>
      ],
    },
    {
      id: 'search',
      text: 'GroupSearch',
      rows: [
        {
          id: 'search-engine',
          type: RowType.SELECT,
          text: 'SearchEngine',
          personal: true,
          reads: ['default_search_provider_data.template_url_data'],
          words: 'WordsAddressBar',
          old: ['searchPageTitle'],
        },
        toggle('search-suggestions', 'SearchSuggestions',
               'search.suggest_enabled', {sub: 'SearchSuggestionsSub'}),
        link('site-search', 'SiteSearch', () => routes.SEARCH_ENGINES,
             {old: ['searchEnginesManageSiteSearch']}),
      ],
    },
    {
      id: 'downloads',
      text: 'GroupDownloads',
      rows: [
        {
          id: 'download-folder',
          type: RowType.BUTTON,
          text: 'DownloadFolder',
          button: 'Change',
          reads: ['download.default_directory'],
          old: ['downloadsPageTitle', 'downloadLocation'],
        },
        toggle('download-ask', 'DownloadAsk', 'download.prompt_for_download',
               {old: ['downloadsPageTitle']}),
        toggle('download-notify', 'DownloadNotify',
               'download_bubble.partial_view_enabled', {
                 exists: flag('downloadBubblePartialViewControlledByPref'),
                 old: ['downloadsPageTitle'],
               }),
        {
          id: 'download-auto-open',
          type: RowType.BUTTON,
          text: 'DownloadAutoOpen',
          button: 'Clear',
          exists: s => s.fact('autoOpenDownloads') === true,
          old: ['openFileTypesAutomatically'],
        },
      ],
    },
    {
      id: 'languages',
      text: 'GroupLanguage',
      rows: [
        // <if expr="is_win">
        {
          id: 'ui-language',
          type: RowType.SELECT,
          text: 'UiLanguage',
          personal: true,
          old: ['languagesPageTitle'],
        },
        // </if>
        link('site-languages', 'SiteLanguages', () => routes.ELVIND_LANGUAGES,
             {old: ['languagesPageTitle', 'preferredLanguagesHeader']}),
        toggle('spell-check', 'SpellCheck', 'browser.enable_spellchecking',
               {words: 'WordsSpellCheck', old: ['languagesPageTitle']}),
        link('spell-check-languages', 'SpellCheckLanguages',
             () => routes.ELVIND_LANGUAGES, {
               reads: ['browser.enable_spellchecking'],
               applies: s => s.get('browser.enable_spellchecking') === true,
               why: 'SpellCheckLanguagesWhy',
               words: 'WordsSpellCheck',
             }),
      ],
    },
  ];
}

function appearance(): Group[] {
  return [
    {
      id: 'theme',
      text: 'GroupTheme',
      rows: [
        {
          id: 'color-scheme',
          type: RowType.SEGMENTS,
          text: 'Colors',
          options: numbered('ColorsAuto', 'ColorsLight', 'ColorsDark'),
          personal: true,
          words: 'WordsColors',
        },
        external('themes', 'OtherThemes', {
          reads: ['extensions.theme.id', 'autogenerated.theme.policy.color'],
          old: ['themes'],
        }),
        // <if expr="is_macosx">
        toggle('glass', 'Glass', 'glass_frame.enabled',
               {exists: flag('showGlassEffectEnabled')}),
        // </if>
      ],
    },
    {
      id: 'new-tab',
      text: 'GroupNewTab',
      rows: [
        {
          id: 'background',
          type: RowType.PICTURES,
          text: 'Background',
          pref: 'elvind.ntp.background',
          options: numbered('BackgroundAurora', 'BackgroundSeta'),
          personal: true,
        },
        {
          id: 'background-version',
          type: RowType.SEGMENTS,
          text: 'BackgroundVersion',
          pref: 'elvind.ntp.variant',
          options: numbered('FollowsTheme', 'Night', 'Day'),
          personal: true,
        },
        toggle('shortcuts', 'Shortcuts', 'elvind.ntp.show_shortcuts'),
      ],
    },
    {
      id: 'rounding',
      text: 'GroupRounding',
      moreText: 'OneByOne',
      rows: [{
        id: 'rounding-all',
        type: RowType.SLIDER,
        text: 'AllCorners',
        reads: ROUNDINGS,
        min: 0,
        max: 12,
        words: 'WordsRounding',
      }],
      more: [
        rounding('rounding-tabs', 'Tabs', ROUNDINGS[0], 12),
        rounding('rounding-address-bar', 'AddressBar', ROUNDINGS[1], 14),
        rounding('rounding-icons', 'Icons', ROUNDINGS[2], 14),
        rounding('rounding-bookmarks', 'Bookmarks', ROUNDINGS[3], 12),
      ],
    },
    {
      id: 'site-text',
      text: 'GroupSiteText',
      rows: [
        {id: 'zoom', type: RowType.SELECT, text: 'Zoom', old: ['pageZoom']},
        {
          id: 'font-size',
          type: RowType.SELECT,
          text: 'FontSize',
          pref: 'webkit.webprefs.default_font_size',
          options: [
            {value: 9, text: 'VerySmall'},
            {value: 12, text: 'Small'},
            {value: 16, text: 'Medium'},
            {value: 20, text: 'Large'},
            {value: 24, text: 'VeryLarge'},
          ],
          old: ['fontSize'],
        },
        link('fonts', 'Fonts', () => routes.FONTS, {old: ['customizeFonts']}),
      ],
    },
  ];
}

function tabs(): Group[] {
  return [
    {
      id: 'layout',
      text: 'GroupLayout',
      rows: [
        {
          id: 'layout',
          type: RowType.PICTURES,
          text: 'Layout',
          reads: [PREF_VERTICAL, 'elvind.toolbar.layout'],
          options: numbered('LayoutOneRow', 'LayoutTwoRows', 'LayoutVertical'),
          personal: true,
          words: 'WordsLayout',
          old: ['tabStripPosition', 'elvindTopBar'],
        },
        {
          id: 'column',
          type: RowType.SELECT,
          text: 'Column',
          pref: 'elvind.tabs.vertical_mode',
          options: [
            {value: 2, text: 'ColumnIconsOpen'},
            {value: 3, text: 'ColumnIcons'},
            {value: 0, text: 'ColumnFit'},
            {value: 1, text: 'ColumnFixed'},
          ],
          applies: vertical,
          why: 'VerticalWhy',
          words: 'WordsColumn',
          old: ['elvindVerticalMode'],
        },
        {
          id: 'column-side',
          type: RowType.SEGMENTS,
          text: 'ColumnSide',
          pref: 'elvind.tabs.vertical_side',
          options: numbered('Left', 'Right'),
          applies: vertical,
          why: 'VerticalWhy',
        },
        {
          id: 'address-bar-position',
          type: RowType.SEGMENTS,
          text: 'SearchBarPosition',
          pref: 'elvind.toolbar.address_bar_alignment',
          options: numbered('Left', 'Center', 'Right'),
          applies: s => vertical(s) || s.get('elvind.toolbar.layout') === 1,
          why: 'SearchBarPositionWhy',
          old: ['elvindAddressBarAlignment'],
        },
      ],
    },
    {
      id: 'tabs',
      text: 'Tabs',
      rows: [
        {
          id: 'tab-content',
          type: RowType.SEGMENTS,
          text: 'TabShow',
          reads: [
            PREF_WIDTH_MODE,
            'elvind.tabs.show_icon',
            'elvind.tabs.show_title',
          ],
          options: numbered('TabIconAndTitle', 'TabTitle', 'TabIcon'),
          applies: horizontal,
          why: 'HorizontalWhy',
          old: ['elvindTabWidthIcons', 'elvindTabShowIcon', 'elvindTabShowTitle'],
        },
        {
          id: 'tab-width',
          type: RowType.SELECT,
          text: 'Width',
          pref: PREF_WIDTH_MODE,
          options: [
            {value: WidthMode.STANDARD, text: 'WidthStandard'},
            {value: WidthMode.TITLE, text: 'WidthTitle'},
            {value: WidthMode.CUSTOM, text: 'WidthCustom'},
          ],
          applies: withTitle,
          why: 'WithTitleWhy',
          old: ['elvindTabWidth'],
        },
        {
          id: 'tab-custom-width',
          type: RowType.SLIDER,
          text: 'CustomWidth',
          pref: 'elvind.tabs.custom_width',
          min: 60,
          max: 400,
          step: 10,
          applies: s => horizontal(s) &&
              s.get(PREF_WIDTH_MODE) === WidthMode.CUSTOM,
          why: 'CustomWidthWhy',
          old: ['elvindTabCustomWidth'],
        },
        {
          id: 'tab-close',
          type: RowType.SEGMENTS,
          text: 'CloseButton',
          pref: 'elvind.tabs.close_button',
          options: [
            {value: 1, text: 'OnHover'},
            {value: 0, text: 'Always'},
          ],
          applies: withTitle,
          why: 'WithTitleWhy',
          old: ['elvindTabCloseButton'],
        },
        toggle('keep-window', 'KeepWindow', 'elvind.tabs.keep_window_open'),
      ],
      more: [
        {
          id: 'detach-distance',
          type: RowType.SEGMENTS,
          text: 'DetachDistance',
          pref: 'elvind.tabs.detach_distance',
          options: numbered('DetachShort', 'DetachMedium', 'DetachLong'),
        },
        toggle('hover-image', 'HoverImage',
               'browser.hovercard.image_previews_enabled', {
                 exists: flag('showHoverCardImagesOption'),
                 old: ['hoverCardTitle'],
               }),
        toggle('hover-memory', 'HoverMemory',
               'browser.hovercard.memory_usage_enabled',
               {old: ['hoverCardTitle']}),
        toggle('split-view', 'SplitView',
               'browser.split_view_drag_and_drop_enabled',
               {words: 'WordsSplitView'}),
        toggle('ctrl-tab', 'CtrlTab', 'browser.ctrl_tab_mru',
               {exists: flag('showCtrlTabMru')}),
        toggle('tab-scroll', 'TabScroll',
               'tab_scroll_buttons.pinned_to_tabstrip',
               {exists: flag('tabStripUnificationEnabled')}),
        toggle('everything-menu', 'EverythingMenu',
               'everything_menu.pinned_to_tabstrip', {
                 exists: () => !flag('showOrganizerPanelEnabled')() &&
                     flag('showEverythingMenuEnabled')(),
               }),
      ],
    },
    {
      id: 'address-bar',
      text: 'AddressBar',
      rows: [
        {
          id: 'address-bar-width',
          type: RowType.SLIDER,
          text: 'Width',
          pref: 'elvind.toolbar.address_bar_width',
          min: 200,
          max: 1200,
          step: 20,
          old: ['elvindAddressBarWidth'],
        },
        {
          id: 'address-bar-focused-width',
          type: RowType.SLIDER,
          text: 'WidthInUse',
          pref: 'elvind.toolbar.address_bar_focused_width',
          min: 200,
          max: 1200,
          step: 20,
          old: ['elvindAddressBarFocusedWidth'],
        },
      ],
    },
    {
      id: 'buttons',
      text: 'GroupButtons',
      rows: [
        bookmarksBar(),
        {
          id: 'toolbar-buttons',
          type: RowType.CHIPS,
          text: 'ToolbarButtons',
          options: [
            {value: 'browser.show_home_button', text: 'ButtonHome', icon: 'home'},
            {
              value: 'tab_search.pinned_to_tabstrip',
              text: 'ButtonTabSearch',
              icon: 'search',
            },
            {
              value: 'elvind.toolbar.side_panel_button',
              text: 'ButtonSidePanel',
              icon: 'panel',
            },
            {
              value: 'elvind.adblock.show_shield',
              text: 'ButtonShield',
              icon: 'shield',
            },
          ],
          reads: [
            'browser.show_home_button',
            'tab_search.pinned_to_tabstrip',
            'elvind.toolbar.side_panel_button',
            'elvind.adblock.show_shield',
          ],
          old: ['showHomeButton'],
        },
        {
          id: 'home-page',
          type: RowType.SELECT,
          text: 'HomeOpens',
          pref: 'homepage_is_newtabpage',
          options: [
            {value: true, text: 'HomeNewTab'},
            {value: false, text: 'HomeCustom'},
          ],
          reads: ['browser.show_home_button'],
          applies: s => s.get('browser.show_home_button') === true,
          why: 'HomeWhy',
        },
        {
          id: 'home-address',
          type: RowType.CUSTOM,
          text: 'HomeAddress',
          reads: ['homepage', 'homepage_is_newtabpage'],
          applies: s => s.get('browser.show_home_button') === true &&
              s.get('homepage_is_newtabpage') === false,
          why: 'HomeAddressWhy',
          old: ['customWebAddress'],
        },
      ],
      more: [
        toggle('saved-groups', 'SavedGroups', 'bookmark_bar.show_tab_groups'),
        toggle('pin-groups', 'PinGroups', 'auto_pin_new_tab_groups', {
          reads: ['bookmark_bar.show_tab_groups'],
          applies: s => s.get('bookmark_bar.show_tab_groups') === true,
          why: 'PinGroupsWhy',
        }),
        {
          id: 'side-panel-side',
          type: RowType.SEGMENTS,
          text: 'SidePanelSide',
          pref: 'side_panel.is_right_aligned',
          options: [
            {value: false, text: 'Left'},
            {value: true, text: 'Right'},
          ],
        },
        external('customize-toolbar', 'CustomizeToolbar',
                 {words: 'WordsToolbar', reads: ['toolbar.pinned_actions']}),
        {
          id: 'reset-toolbar',
          type: RowType.BUTTON,
          text: 'ResetToolbar',
          button: 'Restore',
          exists: s => s.fact('toolbarChanged') === true,
        },
      ],
    },
  ];
}

/** BookmarkBarVisibilityState, or a plain switch without that feature. */
function bookmarksBar(): Row {
  if (!loadTimeData.getBoolean('ntpSimplificationBookmarksBarEnabled')) {
    return toggle('bookmarks-bar', 'BookmarksBar',
                  'bookmark_bar.show_on_all_tabs');
  }
  return {
    id: 'bookmarks-bar',
    type: RowType.SELECT,
    text: 'BookmarksBar',
    pref: 'bookmark_bar.visibility_state',
    options: [
      {value: 0, text: 'BookmarksAlways'},
      {value: 3, text: 'BookmarksOnHover'},
      {value: 1, text: 'BookmarksNewTab'},
      {value: 2, text: 'BookmarksHidden'},
    ],
  };
}

function privacy(): Group[] {
  const p = ContentSettingsTypes;
  const others: Row[] = [
    permission(p.SOUND, 'PermSound', () => routes.SITE_SETTINGS_SOUND, ALLOW),
    permission(p.IMAGES, 'PermImages', () => routes.SITE_SETTINGS_IMAGES, ALLOW),
    permission(
        p.JAVASCRIPT, 'PermJavascript', () => routes.SITE_SETTINGS_JAVASCRIPT,
        ALLOW),
    permission(
        p.SITE_DATA, 'PermSiteData', () => routes.SITE_SETTINGS_SITE_DATA,
        [
          {value: ContentSetting.ALLOW, text: 'Allowed'},
          {value: ContentSetting.SESSION_ONLY, text: 'UntilClosed'},
          {value: ContentSetting.BLOCK, text: 'Blocked'},
        ],
        {pref: 'generated.cookie_default_content_setting'}),
    permission(
        p.CLIPBOARD, 'PermClipboard', () => routes.SITE_SETTINGS_CLIPBOARD, ASK),
    permission(
        p.FILE_SYSTEM_WRITE, 'PermFiles',
        () => routes.SITE_SETTINGS_FILE_SYSTEM_WRITE, ASK),
    permission(
        p.LOCAL_NETWORK, 'PermLocalNetwork',
        () => routes.SITE_SETTINGS_LOCAL_NETWORK, ASK,
        {exists: flag('enableLocalNetworkAccessSetting')}),
    permission(
        p.LOOPBACK_NETWORK, 'PermLoopback',
        () => routes.SITE_SETTINGS_LOOPBACK_NETWORK, ASK,
        {exists: flag('enableLocalNetworkAccessSetting')}),
    permission(p.USB_DEVICES, 'PermUsb', () => routes.SITE_SETTINGS_USB_DEVICES,
               ASK),
    permission(
        p.BLUETOOTH_DEVICES, 'PermBluetooth',
        () => routes.SITE_SETTINGS_BLUETOOTH_DEVICES, ASK,
        {exists: flag('enableWebBluetoothNewPermissionsBackend')}),
    permission(
        p.BLUETOOTH_SCANNING, 'PermBluetoothScan',
        () => routes.SITE_SETTINGS_BLUETOOTH_SCANNING, ASK,
        {exists: flag('enableExperimentalWebPlatformFeatures')}),
    permission(p.SERIAL_PORTS, 'PermSerial',
               () => routes.SITE_SETTINGS_SERIAL_PORTS, ASK),
    permission(p.HID_DEVICES, 'PermHid', () => routes.SITE_SETTINGS_HID_DEVICES,
               ASK),
    permission(p.MIDI_DEVICES, 'PermMidi',
               () => routes.SITE_SETTINGS_MIDI_DEVICES, ASK),
    permission(p.SENSORS, 'PermSensors', () => routes.SITE_SETTINGS_SENSORS, [
      {value: ContentSetting.ALLOW, text: 'Allowed'},
      {value: ContentSetting.ASK, text: 'Asks'},
      {value: ContentSetting.BLOCK, text: 'Blocked'},
    ]),
    permission(p.VR, 'PermVr', () => routes.SITE_SETTINGS_VR, ASK),
    permission(p.AR, 'PermAr', () => routes.SITE_SETTINGS_AR, ASK),
    permission(
        p.HAND_TRACKING, 'PermHands', () => routes.SITE_SETTINGS_HAND_TRACKING,
        ASK, {exists: flag('enableHandTrackingContentSetting')}),
    permission(p.IDLE_DETECTION, 'PermIdle',
               () => routes.SITE_SETTINGS_IDLE_DETECTION, ASK),
    permission(p.WINDOW_MANAGEMENT, 'PermWindows',
               () => routes.SITE_SETTINGS_WINDOW_MANAGEMENT, ASK),
    permission(p.LOCAL_FONTS, 'PermFonts',
               () => routes.SITE_SETTINGS_LOCAL_FONTS, ASK),
    permission(
        p.AUTO_PICTURE_IN_PICTURE, 'PermPictureInPicture',
        () => routes.SITE_SETTINGS_AUTO_PICTURE_IN_PICTURE, ASK),
    permission(
        p.FEDERATED_IDENTITY_API, 'PermFederated',
        () => routes.SITE_SETTINGS_FEDERATED_IDENTITY_API, ALLOW,
        {exists: flag('enableFederatedIdentityApiContentSetting')}),
    permission(
        p.PAYMENT_HANDLER, 'PermPayment',
        () => routes.SITE_SETTINGS_PAYMENT_HANDLER, ALLOW,
        {exists: flag('enablePaymentHandlerContentSetting')}),
    permission(p.BACKGROUND_SYNC, 'PermBackgroundSync',
               () => routes.SITE_SETTINGS_BACKGROUND_SYNC, ALLOW),
    permission(
        p.PROTECTED_CONTENT, 'PermProtected',
        () => routes.SITE_SETTINGS_PROTECTED_CONTENT,
        [{value: true, text: 'Allowed'}, {value: false, text: 'Blocked'}],
        {pref: 'webkit.webprefs.encrypted_media_enabled'}),
    permission(
        p.WEB_APP_INSTALLATION, 'PermWebApps',
        () => routes.SITE_SETTINGS_WEB_APP_INSTALLATION, ASK,
        {exists: flag('enableWebAppInstallation')}),
    permission(
        p.PROTOCOL_HANDLERS, 'PermHandlers',
        () => routes.SITE_SETTINGS_HANDLERS,
        [{value: true, text: 'Asks'}, {value: false, text: 'Blocked'}],
        {pref: undefined, exists: () => !loadTimeData.getBoolean('isGuest')}),
    permission(
        p.KEYBOARD_LOCK, 'PermKeyboard',
        () => routes.SITE_SETTINGS_KEYBOARD_LOCK, ASK,
        {exists: flag('enableKeyboardLockPrompt')}),
    permission(
        p.CAPTURED_SURFACE_CONTROL, 'PermSharedTabs',
        () => routes.SITE_SETTINGS_CAPTURED_SURFACE_CONTROL, ASK,
        {exists: flag('enableCapturedSurfaceControl')}),
    permission(p.STORAGE_ACCESS, 'PermStorage',
               () => routes.SITE_SETTINGS_STORAGE_ACCESS, ASK),
    permission(
        p.ANTI_ABUSE, 'PermVerify', () => routes.SITE_SETTINGS_AUTO_VERIFY,
        [{value: true, text: 'Allowed'}, {value: false, text: 'Blocked'}],
        {pref: 'synthetic.settings.site_settings.anti_abuse'}),
    permission(
        p.ADS, 'PermAds', () => routes.SITE_SETTINGS_ADS, ALLOW,
        {exists: flag('enableSafeBrowsingSubresourceFilter')}),
    // Chromium has no choice for every site here, only a list of sites.
    link('permission-automatic-fullscreen', 'PermFullscreen',
         () => routes.SITE_SETTINGS_AUTOMATIC_FULLSCREEN,
         {words: 'WordsPermission'}),
    link('permission-mixed-script', 'PermInsecure',
         () => routes.SITE_SETTINGS_MIXEDSCRIPT, {words: 'WordsPermission'}),
  ];
  // By name, in the language of the browser.
  others.sort((a, b) => text(a.text).localeCompare(text(b.text)));

  return [
    {
      id: 'shield',
      text: 'GroupShield',
      moreText: 'SitesListsRules',
      rows: [
        toggle('adblock', 'Adblock', 'elvind.adblock.enabled',
               {words: 'WordsAdblock', old: ['elvindAdblockTitle']}),
        {
          id: 'adblock-level',
          type: RowType.SEGMENTS,
          text: 'Level',
          pref: 'elvind.adblock.aggressive',
          options: [
            {value: false, text: 'LevelStandard'},
            {value: true, text: 'LevelAggressive'},
          ],
          applies: blocking,
          why: 'BlockingWhy',
          words: 'WordsAdblock',
        },
        toggle('adblock-cookie-notices', 'HideCookieNotices',
               'elvind.adblock.hide_cookie_notices', {
                 sub: 'HideCookieNoticesSub',
                 reads: ['elvind.adblock.aggressive'],
                 applies: s =>
                     blocking(s) && s.get('elvind.adblock.aggressive') !== true,
                 why: 'HideCookieNoticesWhy',
                 words: 'WordsAdblock',
               }),
        toggle('adblock-count', 'AdblockCount', 'elvind.adblock.show_count', {
          reads: ['elvind.adblock.show_shield'],
          applies: s =>
              blocking(s) && s.get('elvind.adblock.show_shield') === true,
          why: 'AdblockCountWhy',
          words: 'WordsAdblock',
        }),
        {
          id: 'third-party-cookies',
          type: RowType.SEGMENTS,
          text: 'ThirdPartyCookies',
          pref: 'generated.third_party_cookie_blocking_setting',
          // ThirdPartyCookieBlockingSetting.
          options: [
            {value: 0, text: 'BlockedPlural'},
            {value: 1, text: 'AllowedPlural'},
          ],
          detail: () => routes.COOKIES,
          words: 'WordsCookies',
          old: ['thirdPartyCookiesLinkRowLabel'],
        },
      ],
      more: [
        {
          id: 'adblock-sites',
          type: RowType.CUSTOM,
          text: 'ProtectedSites',
          reads: ['elvind.adblock.allowed_sites'],
          words: 'WordsExceptions',
          old: ['elvindAdblockAllowedSites'],
        },
        {
          id: 'adblock-lists',
          type: RowType.CUSTOM,
          text: 'FilterLists',
          reads: ['elvind.adblock.custom_lists', 'elvind.adblock.custom_rules'],
          words: 'WordsAdblock',
          old: ['elvindAdblockCustomLists', 'elvindAdblockCustomRules'],
        },
      ],
    },
    {
      id: 'browsing-data',
      text: 'GroupBrowsingData',
      rows: [{
        id: 'clear-data',
        type: RowType.BUTTON,
        text: 'ClearData',
        button: 'ChooseWhat',
        words: 'WordsClearData',
        old: ['clearBrowsingData'],
      }],
    },
    {
      id: 'permissions',
      text: 'GroupPermissions',
      moreText: 'OtherPermissions',
      twoColumns: true,
      rows: [
        permission(p.CAMERA, 'PermCamera', () => routes.SITE_SETTINGS_CAMERA,
                   ASK),
        permission(p.MIC, 'PermMic', () => routes.SITE_SETTINGS_MICROPHONE, ASK),
        permission(p.GEOLOCATION, 'PermLocation',
                   () => routes.SITE_SETTINGS_LOCATION, ASK),
        permission(p.NOTIFICATIONS, 'PermNotifications',
                   () => routes.SITE_SETTINGS_NOTIFICATIONS, ASK),
        permission(p.POPUPS, 'PermPopups', () => routes.SITE_SETTINGS_POPUPS,
                   ALLOW),
        permission(p.AUTOMATIC_DOWNLOADS, 'PermDownloads',
                   () => routes.SITE_SETTINGS_AUTOMATIC_DOWNLOADS, ASK),
        link('all-sites', 'AllSites', () => routes.SITE_SETTINGS_ALL,
             {wide: true, old: ['siteSettings', 'siteSettingsAllSites']}),
      ],
      more: [
        ...others,
        link('zoom-levels', 'ZoomLevels',
             () => routes.SITE_SETTINGS_ZOOM_LEVELS),
        link('pdf-documents', 'PdfDocuments',
             () => routes.SITE_SETTINGS_PDF_DOCUMENTS),
        link('recent-permissions', 'RecentPermissions',
             () => routes.ELVIND_RECENT_PERMISSIONS, {wide: true}),
        toggle('unused-permissions', 'UnusedPermissions',
               'safety_hub.unused_site_permissions_revocation.enabled',
               {wide: true, old: ['safetyHub']}),
      ],
    },
    {
      id: 'security',
      text: 'GroupSecurity',
      rows: [
        {
          id: 'secure-connections',
          type: RowType.SEGMENTS,
          text: 'SecureConnections',
          pref: 'generated.https_first_mode_enabled',
          // HttpsFirstModeSetting. Without the balanced mode, on or off.
          options: loadTimeData.getBoolean('enableHttpsFirstModeNewSettings') ?
              [
                {value: 0, text: 'Never'},
                {value: 3, text: 'PublicSites'},
                {value: 2, text: 'AllSitesShort'},
              ] :
              [{value: 0, text: 'Never'}, {value: 2, text: 'AllSitesShort'}],
          old: ['securityPageTitle', 'httpsOnlyModeTitle'],
        },
        {
          id: 'secure-dns',
          type: RowType.CUSTOM,
          text: 'SecureDns',
          exists: flag('showSecureDnsSetting'),
          old: ['securityPageTitle', 'secureDns'],
        },
      ],
      more: [
        {
          id: 'do-not-track',
          type: RowType.CUSTOM,
          text: 'DoNotTrack',
          words: 'WordsDoNotTrack',
        },
        toggle('universal-opt-out', 'UniversalOptOut',
               'universal_optout.enabled',
               {exists: flag('showUniversalOptOutSettings')}),
        {
          id: 'javascript-optimizer',
          type: RowType.SELECT,
          text: 'JavascriptOptimizer',
          pref: 'generated.javascript_optimizer',
          // JavascriptOptimizerSetting.
          options: [
            {value: 1, text: 'Allowed'},
            {value: 2, text: 'BlockedUnfamiliar'},
            {value: 0, text: 'Blocked'},
          ],
          detail: () => routes.SITE_SETTINGS_JAVASCRIPT_OPTIMIZER,
          old: ['securityPageTitle'],
        },
        link('privacy-guide', 'PrivacyGuide', () => routes.PRIVACY_GUIDE,
             {exists: flag('showPrivacyGuide')}),
        link('safety-check', 'SafetyCheck', () => routes.SAFETY_HUB,
             {old: ['safetyHub']}),
        link('security-keys', 'SecurityKeys', () => routes.SECURITY_KEYS,
             {exists: flag('enableSecurityKeysSubpage')}),
        external('certificates', 'Certificates', {old: ['manageCertificates']}),
      ],
    },
  ];
}

function data(): Group[] {
  return [
    {
      id: 'profile',
      text: 'GroupProfile',
      rows: [
        link('profile-name', 'ProfileName', () => routes.MANAGE_PROFILE,
             {old: ['peoplePageTitle']}),
        {
          id: 'import',
          type: RowType.BUTTON,
          text: 'Import',
          button: 'ImportButton',
          old: ['importTitle'],
        },
      ],
    },
    {
      id: 'sync',
      text: 'GroupSync',
      rows: [{
        id: 'sync',
        type: RowType.CUSTOM,
        text: 'Sync',
        words: 'WordsSync',
      }],
    },
    {
      id: 'saved-data',
      text: 'GroupSavedData',
      rows: [
        external('passwords', 'Passwords',
                 {old: ['autofillPageTitle', 'localPasswordManager']}),
        link('payments', 'Payments', () => routes.PAYMENTS,
             {words: 'WordsPayments', old: ['autofillPageTitle']}),
        link('passkeys', 'Passkeys', () => routes.PASSKEYS,
             {words: 'WordsPasskeys'}),
        link('contacts', 'Contacts', () => routes.CONTACT_INFO,
             {old: ['autofillPageTitle', 'contactInfoTitle']}),
        link('documents', 'Documents', () => routes.IDENTITY_DOCS,
             {old: ['autofillPageTitle', 'identityDocsCardTitle']}),
        link('travel', 'Travel', () => routes.TRAVEL,
             {old: ['autofillPageTitle', 'travelCardTitle']}),
        link('shopping', 'Shopping', () => routes.SHOPPING,
             {exists: flag('shoppingIntegrationEnabled')}),
        {
          id: 'autofill-settings',
          type: RowType.CUSTOM,
          text: 'AutofillSettings',
          old: ['yourSavedInfoAutofillSettingsLabel'],
        },
      ],
    },
  ];
}

function system(): Group[] {
  return [
    {
      id: 'performance',
      text: 'GroupPerformance',
      rows: [
        {
          id: 'memory-saver',
          type: RowType.SELECT,
          text: 'MemorySaver',
          sub: 'MemorySaverSub',
          reads: [
            'performance_tuning.high_efficiency_mode.state',
            'performance_tuning.high_efficiency_mode.aggressiveness',
          ],
          // Off, then MemorySaverModeAggressiveness.
          options: [
            {value: -1, text: 'Off'},
            {value: 0, text: 'MemoryModerate'},
            {value: 1, text: 'MemoryBalanced'},
            {value: 2, text: 'MemoryMaximum'},
          ],
          words: 'WordsMemory',
          old: ['performancePageTitle', 'memorySaverModeLabel'],
        },
        {
          id: 'energy-saver',
          type: RowType.SELECT,
          text: 'EnergySaver',
          pref: 'performance_tuning.battery_saver_mode.state',
          options: numbered('Never', 'EnergyLow', 'EnergyOnBattery'),
          exists: s => s.fact('hasBattery') === true,
          old: ['performancePageTitle', 'batterySaverModeLabel'],
        },
        toggle('preload', 'Preload', 'net.network_prediction_options', {
          // NetworkPredictionOptions.
          numbers: [2, 0],
          old: ['performancePageTitle', 'preloadingPageTitle'],
        }),
        toggle('graphics', 'Graphics', 'hardware_acceleration_mode.enabled',
               {words: 'WordsGraphics', old: ['hardwareAccelerationLabel']}),
      ],
      more: [
        {
          id: 'always-active',
          type: RowType.CUSTOM,
          text: 'AlwaysActive',
          old: ['performancePageTitle'],
        },
        toggle('performance-alerts', 'PerformanceAlerts',
               'performance_tuning.intervention_notification.enabled'),
        toggle('inactive-ring', 'InactiveRing',
               'performance_tuning.discard_ring_treatment.enabled'),
        {
          id: 'cpu-tier',
          type: RowType.SELECT,
          text: 'CpuTier',
          pref: 'cpu_performance_tier_override',
          exists: flag('cpuPerformanceEnabled'),
        },
        toggle('background-apps', 'BackgroundApps', 'background_mode.enabled', {
          reads: ['elvind.startup.start_with_windows'],
          applies: s => s.get('elvind.startup.start_with_windows') !== true,
          why: 'BackgroundAppsWhy',
          old: ['systemPageTitle', 'backgroundAppsLabel'],
        }),
        // <if expr="is_win">
        toggle('isolation', 'Isolation', 'isolation_state.enabled', {
          sub: 'IsolationSub',
          exists: flag('showProcessIsolationSetting'),
        }),
        // </if>
        external('proxy', 'Proxy', {
          reads: ['proxy'],
          words: 'WordsNetwork',
          old: ['systemPageTitle', 'proxySettingsLabel'],
        }),
      ],
    },
    {
      id: 'accessibility',
      text: 'GroupAccessibility',
      rows: [
        {
          id: 'live-caption',
          type: RowType.CUSTOM,
          text: 'LiveCaption',
          exists: flag('enableLiveCaption'),
          old: ['a11yPageTitle'],
        },
        external('captions', 'Captions',
                 {old: ['a11yPageTitle', 'captionsPreferencesTitle']}),
        {
          id: 'page-colors',
          type: RowType.SELECT,
          text: 'PageColors',
          pref: PREF_PAGE_COLORS,
          exists: flag('pageColorsSettingsEnabled'),
          words: 'WordsContrast',
          old: ['a11yPageTitle', 'pageColorsTitle'],
        },
        toggle('page-colors-contrast', 'PageColorsContrast',
               'settings.a11y.apply_page_colors_only_on_increased_contrast', {
                 exists: flag('pageColorsSettingsEnabled'),
                 reads: [PREF_PAGE_COLORS],
                 // Only a theme of colours, not "off" or "as the site".
                 applies: s => s.fact('pageColorsTheme') === true,
                 why: 'PageColorsContrastWhy',
               }),
        toggle('focus-highlight', 'FocusHighlight',
               'settings.a11y.focus_highlight', {old: ['focusHighlightLabel']}),
        toggle('caret-browsing', 'CaretBrowsing',
               'settings.a11y.caretbrowsing.enabled',
               {sub: 'CaretBrowsingSub', old: ['caretBrowsingTitle']}),
      ],
      more: [
        // <if expr="is_win or is_linux">
        toggle('overscroll', 'Overscroll',
               'settings.a11y.overscroll_history_navigation',
               {words: 'WordsTouchpad', old: ['a11yPageTitle']}),
        // </if>
        {
          id: 'toasts',
          type: RowType.SELECT,
          text: 'Toasts',
          pref: 'settings.toast.alert_level',
          options: numbered('ToastsAll', 'ToastsImportant'),
          old: ['a11yPageTitle', 'toastAlertLevelTitle'],
        },
        toggle('ax-tree-fixing', 'AxTreeFixing',
               'settings.a11y.enable_ax_tree_fixing',
               {exists: flag('axTreeFixingEnabled')}),
        {
          id: 'ax-annotations',
          type: RowType.CUSTOM,
          text: 'AxAnnotations',
          exists: s => loadTimeData.getBoolean('mainNodeAnnotationsEnabled') &&
              s.fact('screenReader') === true,
        },
        external('more-accessibility', 'MoreAccessibility',
                 {old: ['a11yPageTitle']}),
      ],
    },
    {
      id: 'restart',
      text: 'GroupRestart',
      rows: [
        {
          id: 'welcome',
          type: RowType.BUTTON,
          text: 'Welcome',
          button: 'WelcomeButton',
          words: 'WordsWelcome',
        },
        {
          id: 'reset',
          type: RowType.BUTTON,
          text: 'Reset',
          sub: 'ResetSub',
          button: 'Restore',
          old: ['resetPageTitle'],
        },
      ],
    },
  ];
}

const elsewhere =
    (id: string, name: string, route: () => Route | undefined,
     names?: string): Section => ({
      id,
      text: name,
      icon: id,
      route,
      elsewhere: true,
      groups: [{id, rows: [link(id, name, route, {words: `Words${name}`, names})]}],
    });

let sections: Section[]|null = null;

/** Every section, in the order of the menu. */
export function getSections(): Section[] {
  if (sections) {
    return sections;
  }
  sections = [
    {
      id: 'general',
      text: 'General',
      icon: 'general',
      route: () => routes.ELVIND_GENERAL,
      groups: general(),
    },
    {
      id: 'appearance',
      text: 'Appearance',
      icon: 'appearance',
      route: () => routes.APPEARANCE,
      groups: appearance(),
    },
    {
      id: 'tabs',
      text: 'TabsAndBars',
      icon: 'tabs',
      route: () => routes.ELVIND_TABS,
      groups: tabs(),
    },
    {
      id: 'privacy',
      text: 'PrivacyAndShield',
      icon: 'shield',
      route: () => routes.PRIVACY,
      groups: privacy(),
    },
    {
      id: 'data',
      text: 'DataAndDevices',
      icon: 'data',
      route: () => routes.PEOPLE,
      groups: data(),
    },
    elsewhere(
        'containers', 'Containers', () => routes.ELVIND_CONTAINERS,
        'containerNames'),
    {
      id: 'system',
      text: 'System',
      icon: 'system',
      route: () => routes.SYSTEM,
      groups: system(),
    },
    elsewhere('about', 'About', () => routes.ABOUT),
  ].filter(section => !!section.route());
  return sections;
}

/** The addresses that show a section, and what they are about in it. */
function mainRoutes(): Array<[Route | undefined, string, string?]> {
  return [
    [routes.BASIC, 'general'],
    [routes.ELVIND_GENERAL, 'general'],
    [routes.SEARCH, 'general', 'search'],
    [routes.DEFAULT_BROWSER, 'general', 'default-browser'],
    [routes.ON_STARTUP, 'general', 'startup'],
    [routes.DOWNLOADS, 'general', 'downloads'],
    [routes.LANGUAGES, 'general', 'languages'],
    [routes.APPEARANCE, 'appearance'],
    [routes.ELVIND_TABS, 'tabs'],
    [routes.SITE_SETTINGS, 'privacy', 'permissions'],
    [routes.SECURITY, 'privacy', 'security'],
    [routes.PRIVACY, 'privacy'],
    [routes.AUTOFILL, 'data', 'saved-data'],
    [routes.PEOPLE, 'data'],
    [routes.PERFORMANCE, 'system', 'performance'],
    [routes.ACCESSIBILITY, 'system', 'accessibility'],
    [routes.RESET, 'system', 'restart'],
    [routes.SYSTEM, 'system'],
  ];
}

/** The address is drawn by Elvind's page, not by a detail page of Chromium. */
export function isMainRoute(route: Route): boolean {
  return mainRoutes().some(([known]) => known === route) ||
      (route.isNavigableDialog && !!placeFor(route));
}

export interface Place {
  section: Section;
  /** A group or a row to show, when the address is about one. */
  target?: string;
}

/**
 * Where an address of settings is now: its section and, for the old pages,
 * the group or row that took their place. Null for Containers and About.
 */
export function placeFor(route: Route): Place|null {
  for (let r: Route|null = route; r; r = r.parent) {
    const found = mainRoutes().find(([known]) => known === r);
    const section = found && getSections().find(s => s.id === found[1]);
    if (section) {
      return {section, target: found[2]};
    }
  }
  return null;
}

/** Lower case and without accents, to compare words. */
export function plain(value: string): string {
  return value.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();
}

/** The words a row is found by. */
export function wordsOf(
    section: Section, group: Group, row: Row, state: SettingsState): string {
  return plain([
    text(row.text),
    row.words ? text(row.words) : '',
    ...(row.old || []).filter(k => loadTimeData.valueExists(k))
        .map(k => loadTimeData.getString(k)),
    group.text ? text(group.text) : '',
    text(section.text),
    ...(row.options || []).map(o => o.label || (o.text ? text(o.text) : '')),
    ...(row.names && state.fact(row.names) as string[] || []),
  ].join(' '));
}
