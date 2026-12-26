// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Takes the pictures of the backgrounds of the new tab page (ADR 14) that the
// settings show (ADR 17), from the same styles and drawing as the page, and
// writes them in elvind_settings_colors.css. Run it when a background changes:
//   node scripts/make-background-pictures.js      (needs Playwright)

const {readFileSync, writeFileSync} = require('fs');
const {join} = require('path');
const {chromium} = require('playwright');

const ROOT = join(__dirname, '..');
const COLORS = join(ROOT, 'browser/settings/page/elvind_settings_colors.css');
const WIDTH = 1480;
const HEIGHT = 600;
// A moment in which the curtains, and the ribbons, are well apart.
const CURTAIN_TIMES = [5200, 3600, 6200, 8000];
const SETA_TIME = 4000;

/** The new side of a patch. */
function patched(name) {
  return readFileSync(join(ROOT, 'patches/elvind', name), 'utf8')
      .split(/\r?\n/)
      .filter(line => /^[+ ]/.test(line) && !line.startsWith('+++'))
      .map(line => line.slice(1))
      .join('\n');
}

function between(text, from, to) {
  const start = text.indexOf(from);
  const end = to ? text.indexOf(to, start) : text.length;
  if (start < 0 || end < 0) {
    throw new Error(`Not found: ${start < 0 ? from : to}`);
  }
  return text.slice(start, end);
}

const auroraCss = between(
    patched('ntp-page-html.patch'), '/* Aurora: curtains',
    '/* Seta: ribbons');

// The drawing without its types.
const setaScript = between(patched('ntp-page-seta.patch'), 'const TAU')
                       .replace('(t: number, day: boolean): number[]', '(t, day)')
                       .replace('to[i]!', 'to[i]')
                       .replace(/context: Canvas[\s\S]*?mouseY: number/,
                                'context, width, height, day, time, mouseX, mouseY')
                       .replace('export ', '');

async function picture(browser, kind, day) {
  const page =
      await browser.newPage({viewport: {width: WIDTH, height: HEIGHT}});
  await page.setContent(`<html ${day ? 'day' : ''}><style>
      body { height: 100vh; margin: 0; overflow: hidden; }
      canvas { display: block; }
      ${auroraCss}</style>${kind === 'aurora' ? `
      <div id="aurora" class="aurora">
        <div class="curtains"><i></i><i></i><i></i><i></i></div>
        <div id="grain"></div>
      </div>` : `<canvas width="${WIDTH}" height="${HEIGHT}"></canvas>`}`);
  if (kind === 'aurora') {
    await page.evaluate(times => {
      document.getAnimations().forEach((animation, i) => {
        animation.pause();
        animation.currentTime = times[i];
      });
    }, CURTAIN_TIMES);
  } else {
    await page.evaluate(`${setaScript}
        drawSeta(document.querySelector('canvas').getContext('2d'), ${WIDTH},
                 ${HEIGHT}, ${day}, ${SETA_TIME}, -999, -999);`);
  }
  const png = (await page.screenshot()).toString('base64');
  // Aurora is blurred: it needs fewer pixels than the threads of Seta.
  const [width, quality] = kind === 'aurora' ? [740, .8] : [1110, .65];
  const url = await page.evaluate(async ([png, width, height, quality]) => {
    const image = new Image();
    image.src = `data:image/png;base64,${png}`;
    await image.decode();
    const canvas = document.createElement('canvas');
    canvas.width = width;
    canvas.height = height;
    const context = canvas.getContext('2d');
    context.imageSmoothingQuality = 'high';
    context.drawImage(image, 0, 0, width, height);
    return canvas.toDataURL('image/webp', quality);
  }, [png, width, Math.round(width * HEIGHT / WIDTH), quality]);
  await page.close();
  return url;
}

(async () => {
  let css = readFileSync(COLORS, 'utf8');
  const browser = await chromium.launch();
  for (const kind of ['aurora', 'seta']) {
    for (const light of ['day', 'night']) {
      const url = await picture(browser, kind, light === 'day');
      const line = new RegExp(`(--elvind-${kind}-${light}: )url\\([^)]*\\);`);
      if (!line.test(css)) {
        throw new Error(`Not in the colors: ${kind} ${light}`);
      }
      css = css.replace(line, `$1url('${url}');`);
      console.log(`${kind} ${light}: ${Math.round(url.length / 1024)} KB`);
    }
  }
  await browser.close();
  writeFileSync(COLORS, css);
})();
