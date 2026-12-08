// Builds the Elvind icon files from the master drawing below.
//
//   node branding/build-icons.mjs <path to chrome.exe or another Chromium browser>
//
// Writes, under branding/icon/:
//   elvind-icon.svg          master icon (sizes 48 px and up)
//   elvind-icon-small.svg    same icon with thicker lines, for 32 px and below
//   png/elvind-<size>.png    16, 24, 32, 48, 64, 128, 256, 512, 1024 px
//   elvind.ico               Windows icon with 16, 24, 32, 48, 64 and 256 px
//
// The PNGs are drawn by the browser in headless mode, so no image library is needed.

import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const browser = process.argv[2];
if (!browser) {
  console.error('Usage: node branding/build-icons.mjs <path to chrome.exe>');
  process.exit(1);
}

// Colours (see docs/adr/0004-logo.md).
const NIGHT = '#0E1726';   // tile
const WIND = '#B4D8FF';    // outer gusts
const HELIUM = '#B49BFF';  // middle line: the violet end of helium's glow

// Raffica E1: three gusts forming an E. Drawn on a 160 x 160 tile.
function svg(stroke) {
  const line = (d, colour) =>
    `<path d="${d}" stroke="${colour}" stroke-width="${stroke}" stroke-linecap="round" stroke-linejoin="round"/>`;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="160" height="160" viewBox="0 0 160 160" fill="none">
  <title>Elvind</title>
  <rect width="160" height="160" rx="36" fill="${NIGHT}"/>
  <g transform="translate(16 20)">
    ${line('M26 36 H82 c11 0 15 -13 6 -19 c-6 -4 -13 0 -12 6', WIND)}
    ${line('M26 60 H68', HELIUM)}
    ${line('M26 84 H92 c11 0 15 13 6 19 c-6 4 -13 0 -12 -6', WIND)}
  </g>
</svg>
`;
}

const here = dirname(fileURLToPath(import.meta.url));
const out = join(here, 'icon');
mkdirSync(join(out, 'png'), { recursive: true });

const master = svg(9);
const small = svg(12);
writeFileSync(join(out, 'elvind-icon.svg'), master);
writeFileSync(join(out, 'elvind-icon-small.svg'), small);

const sizes = [16, 24, 32, 48, 64, 128, 256, 512, 1024];
const jobs = sizes.map((size) => ({ size, svg: size <= 32 ? small : master }));

// A page that draws every size on a canvas and prints the PNGs as data URLs.
const page = `<!doctype html><meta charset="utf-8"><body><script>
const jobs = ${JSON.stringify(jobs)};
(async () => {
  const lines = [];
  for (const job of jobs) {
    const img = new Image();
    img.src = 'data:image/svg+xml;base64,' + btoa(job.svg);
    await img.decode();
    const c = document.createElement('canvas');
    c.width = c.height = job.size;
    const ctx = c.getContext('2d');
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(img, 0, 0, job.size, job.size);
    lines.push(job.size + ' ' + c.toDataURL('image/png'));
  }
  const pre = document.createElement('pre');
  pre.id = 'out';
  pre.textContent = lines.join('\\n');
  document.body.appendChild(pre);
})();
</script>`;

const work = mkdtempSync(join(tmpdir(), 'elvind-icons-'));
try {
  const pagePath = join(work, 'render.html');
  writeFileSync(pagePath, page);
  const dom = execFileSync(browser, [
    '--headless',
    '--disable-gpu',
    `--user-data-dir=${join(work, 'profile')}`,
    '--virtual-time-budget=10000',
    '--dump-dom',
    pathToFileURL(pagePath).href,
  ], { encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });

  const pngs = new Map();
  for (const m of dom.matchAll(/(\d+) data:image\/png;base64,([A-Za-z0-9+/=]+)/g)) {
    pngs.set(Number(m[1]), Buffer.from(m[2], 'base64'));
  }
  for (const size of sizes) {
    if (!pngs.has(size)) throw new Error(`The browser did not render the ${size} px icon.`);
    writeFileSync(join(out, 'png', `elvind-${size}.png`), pngs.get(size));
  }

  // ICO file: a header, one directory entry per size, then the PNG data.
  const icoSizes = [16, 24, 32, 48, 64, 256];
  const header = Buffer.alloc(6 + 16 * icoSizes.length);
  header.writeUInt16LE(0, 0);  // reserved
  header.writeUInt16LE(1, 2);  // type: icon
  header.writeUInt16LE(icoSizes.length, 4);
  let offset = header.length;
  icoSizes.forEach((size, i) => {
    const data = pngs.get(size);
    const e = 6 + 16 * i;
    header.writeUInt8(size === 256 ? 0 : size, e);      // width (0 means 256)
    header.writeUInt8(size === 256 ? 0 : size, e + 1);  // height
    header.writeUInt8(0, e + 2);                        // palette
    header.writeUInt8(0, e + 3);                        // reserved
    header.writeUInt16LE(1, e + 4);                     // colour planes
    header.writeUInt16LE(32, e + 6);                    // bits per pixel
    header.writeUInt32LE(data.length, e + 8);
    header.writeUInt32LE(offset, e + 12);
    offset += data.length;
  });
  writeFileSync(join(out, 'elvind.ico'),
    Buffer.concat([header, ...icoSizes.map((s) => pngs.get(s))]));

  console.log(`Wrote ${sizes.length} PNGs, 2 SVGs and elvind.ico to ${out}`);
} finally {
  rmSync(work, { recursive: true, force: true });
}
