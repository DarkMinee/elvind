# Where every setting went

Rows of the settings on 2026-12-25 and their new place. "(if)" means the row
shows only under the same condition as before. "→" is a link to the detail
page of Chromium, unchanged.

| Before | Now |
|---|---|
| Profilo: name and picture → | Dati e dispositivi > Profilo |
| Profilo: sync panel (`settings-elvind-sync-panel`) | Dati e dispositivi > Sincronizzazione |
| Profilo: import data (dialog) | Dati e dispositivi > Profilo |
| Compilazione automatica: passwords, payments, contacts, identity documents, travel, shopping (if), passkeys (Windows) → | Dati e dispositivi > Dati salvati |
| Privacy: delete browsing data (dialog) | Privacy > Dati di navigazione |
| Privacy: third-party cookies: choice | Privacy > Scudo |
| Privacy: cookies page: sites with an exception → | Privacy > Scudo > Siti, liste e regole |
| Privacy: do not track, universal opt-out (if) | Privacy > Sicurezza > Altre opzioni |
| Privacy: ad blocker switch, level, count | Privacy > Scudo |
| New: hide cookie notices | Privacy > Scudo |
| Privacy: show the shield | Schede e barre > Pulsanti nella barra |
| Privacy: sites without blocking, filter lists, own rules | Privacy > Scudo > Siti, liste e regole |
| Privacy: safety check → | Privacy > Sicurezza > Altre opzioni |
| Sicurezza: secure connections (off, balanced, strict) | Privacy > Sicurezza |
| Sicurezza: secure DNS | Privacy > Sicurezza |
| Sicurezza: JavaScript optimizer, security keys (if) →, certificates → | Privacy > Sicurezza > Altre opzioni |
| Impostazioni sito: camera, microphone, location, notifications, popups, automatic downloads | Privacy > Permessi dei siti |
| Impostazioni sito: every other content type of `getCategoryItemMap()` (if) | Privacy > Permessi dei siti > Tutti gli altri permessi, by name |
| Impostazioni sito: all sites →, recent activity → | Privacy > Permessi dei siti |
| Impostazioni sito: remove permissions of unused sites | Privacy > Permessi dei siti > Tutti gli altri permessi |
| Prestazioni: memory saver switch and level | Sistema > Prestazioni, one menu |
| Prestazioni: energy saver switch and level | Sistema > Prestazioni, one menu |
| Prestazioni: preload pages | Sistema > Prestazioni |
| Prestazioni: always active sites, performance alerts, inactive tab ring, CPU tier override (if) | Sistema > Prestazioni > Altre opzioni |
| Aspetto: colours, other themes → and back to the default theme | Aspetto > Tema |
| Aspetto: glass effect (if) | Aspetto > Tema |
| Aspetto: new tab background, version, shortcuts | Aspetto > Nuova scheda |
| Aspetto: first run again | Sistema > Ricomincia |
| Aspetto: four corner sliders | Aspetto > Arrotondamento, one slider and "Regola uno per uno" |
| Aspetto: font size, page zoom, fonts → | Aspetto > Testo dei siti |
| Aspetto: tab position, top bar | Schede e barre > Disposizione, one choice of three |
| Aspetto: column, side, address bar alignment | Schede e barre > Disposizione |
| Aspetto: icons only, show icon, show title | Schede e barre > Schede > Mostra |
| Aspetto: tab width, custom width, close button, keep the window open | Schede e barre > Schede |
| Aspetto: detach distance, hover card image (if) and memory, split view, Ctrl+Tab order (if), scroll buttons (if), "everything" menu (if) | Schede e barre > Schede > Altre opzioni |
| Aspetto: address bar width, width in use | Schede e barre > Barra degli indirizzi |
| Aspetto: bookmarks bar | Schede e barre > Preferiti e pulsanti |
| Aspetto: home button and its page, tab search, side panel button | Schede e barre > Pulsanti nella barra |
| Aspetto: saved groups, pin new groups, side panel side, customize toolbar → and its reset | Schede e barre > Preferiti e pulsanti > Altre opzioni |
| Motore di ricerca: engine, suggestions, site search → | Generale > Ricerca |
| Browser predefinito | Generale > Avvio |
| All'avvio: what opens, list of pages, foreground launch (if) | Generale > Avvio |
| Sistema: start with Windows | Generale > Avvio |
| Contenitori: the whole page | Contenitori |
| Contenitori: sites that always open in one container | Contenitori; the search finds them, and the names of the containers |
| Lingue: language of Elvind (and restart), preferred languages, spell check, dictionaries → | Generale > Lingua |
| Download: folder, ask where, show when done, types opened by themselves (if) | Generale > Download |
| Accessibilità: captions →, page colours, focus highlight, caret browsing | Sistema > Accessibilità |
| Accessibilità: page colours only with high contrast (if), back and forward by swiping, brief messages, more features →, AX tree fixing (if), AX annotations (if) | Sistema > Accessibilità > Altre opzioni |
| Sistema: graphics acceleration (and restart) | Sistema > Prestazioni |
| Sistema: background apps, process isolation (if), proxy → | Sistema > Prestazioni > Altre opzioni |
| Reimposta: reset settings (dialog) | Sistema > Ricomincia |
| Estensioni | Menu |
| Informazioni: version, updates, automatic updates, help, managed browser (if) | Info su Elvind |

Rows that this map did not have at first, found while writing the pages:

| Row | Place |
|---|---|
| Live Caption (if) | Sistema > Accessibilità |
| Autofill settings, one card of Chromium | Dati e dispositivi > Dati salvati |
| Page of the home button: new tab or an address | Schede e barre > Preferiti e pulsanti, two rows |
| Recent permissions →, unused permissions | Privacy > Permessi dei siti > Tutti gli altri permessi |
| Automatic full screen, insecure content | Same place, only as links: Chromium has no choice for all sites |
| Loopback network, hand tracking (if), Bluetooth scanning (if) | Same place |
| Data on the device: third choice, until Elvind closes | Same place |
| JavaScript optimizer: third choice, little known sites | Privacy > Sicurezza > Altre opzioni |

Documents, travel and shopping are three rows, as in Chromium, not one.

Kept hidden, as today: everything `settings-no-google-leftovers.patch` hides.
Only on macOS or ChromeOS, not in these pages yet: warn before quitting, Tab
key to links, window decorations (Linux).
