// Runs the same benchmarks on several browsers built on Chromium and writes
// the results as JSON and as a Markdown table.
//
//   node scripts/bench.mjs --browser Elvind=D:\...\chrome.exe
//                          --browser Brave="C:\...\brave.exe"
//                          [--tests startup,memory,speedometer,jetstream,motionmark]
//                          [--runs 3] [--out docs/benchmarks/results]
//                          [--headless] [--suites D:\path\to\suites]
//
// --suites serves Speedometer, JetStream and MotionMark from a local folder
// (clones of github.com/WebKit/Speedometer release/3.1, WebKit/JetStream
// JetStream3.0 and WebKit/MotionMark release/MotionMark1.3.2, in folders
// Speedometer3.1, JetStream3.0 and MotionMark1.3.2) instead of browserbench.org:
// a single failed download from the network stops Speedometer with an alert.
//
// --headless runs the browsers without a window, with frames paced at 60 Hz
// by the browser itself: use it when the screen may be locked or off, which
// stops the frames of a normal window and ruins Speedometer. MotionMark
// measures drawing on screen, so it needs a normal window.
//
// Every browser gets its own new profile in the temp folder, so nothing of
// the user's profiles is read or changed. The browser is driven through the
// DevTools protocol on 127.0.0.1 only. Needs Node 22 or later (WebSocket).

import {spawn, execFileSync} from 'node:child_process';
import {createServer} from 'node:http';
import {mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync} from 'node:fs';
import {dirname, extname, normalize} from 'node:path';
import {tmpdir, cpus, totalmem} from 'node:os';
import {join} from 'node:path';

const PORT = 9444;
const START_PORT = 8899;
const args = process.argv.slice(2);
const browsers = [];
let tests = ['startup', 'memory', 'speedometer', 'jetstream', 'motionmark'];
let runs = 3;
let out = 'docs/benchmarks/results';
let headless = false;
let suites = null;
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--browser') {
    const [name, ...rest] = args[++i].split('=');
    browsers.push({name, exe: rest.join('=')});
  } else if (args[i] === '--tests') {
    tests = args[++i].split(',');
  } else if (args[i] === '--runs') {
    runs = Number(args[++i]);
  } else if (args[i] === '--suites') {
    suites = args[++i];
  } else if (args[i] === '--headless') {
    headless = true;
  } else if (args[i] === '--out') {
    out = args[++i];
  }
}
if (!browsers.length) {
  console.error('Give at least one --browser Name=path\\to\\exe');
  process.exit(1);
}

mkdirSync(dirname(out), {recursive: true});

const SUITE_PORT = 8898;
const MIME = {
  '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript',
  '.css': 'text/css', '.json': 'application/json', '.wasm': 'application/wasm',
  '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg', '.gif': 'image/gif', '.webp': 'image/webp',
  '.woff': 'font/woff', '.woff2': 'font/woff2', '.txt': 'text/plain',
  '.mp4': 'video/mp4', '.webm': 'video/webm', '.ico': 'image/x-icon',
};
function serveSuites(root) {
  const server = createServer((req, res) => {
    let path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
    let file = normalize(join(root, path));
    if (!file.startsWith(normalize(root))) {
      res.writeHead(403).end();
      return;
    }
    try {
      if (statSync(file).isDirectory()) {
        file = join(file, 'index.html');
      }
      const body = readFileSync(file);
      res.writeHead(200, {
        'content-type': MIME[extname(file).toLowerCase()] ||
            'application/octet-stream',
        'cache-control': 'no-store',
      });
      res.end(body);
    } catch {
      res.writeHead(404).end();
    }
  });
  server.listen(SUITE_PORT, '127.0.0.1');
  return server;
}
const suiteUrl = (remote, local) =>
    suites ? `http://127.0.0.1:${SUITE_PORT}/${local}` : remote;

const sleep = ms => new Promise(r => setTimeout(r, ms));
const median = a => {
  const s = [...a].sort((x, y) => x - y);
  return s.length % 2 ? s[(s.length - 1) / 2] :
                        (s[s.length / 2 - 1] + s[s.length / 2]) / 2;
};
const log = (...m) => console.log(new Date().toISOString().slice(11, 19), ...m);

// The same switches for every browser: a fixed window on screen, no first-run
// pages, and no throttling when the window is covered (it would distort the
// frame rate of MotionMark).
function browserArgs(profile, url) {
  return [
    `--user-data-dir=${profile}`, '--no-first-run',
    '--no-default-browser-check', `--remote-debugging-port=${PORT}`,
    '--remote-debugging-address=127.0.0.1', '--window-position=40,40',
    '--window-size=1280,900',
    '--disable-features=CalculateNativeWinOcclusion',
    '--disable-backgrounding-occluded-windows',
    '--disable-renderer-backgrounding', ...(headless ? ['--headless=new'] : []),
    url,
  ];
}

async function json(path) {
  const r = await fetch(`http://127.0.0.1:${PORT}${path}`);
  return r.json();
}

async function waitForDevTools(timeoutMs = 30000) {
  const end = Date.now() + timeoutMs;
  while (Date.now() < end) {
    try {
      return await json('/json/version');
    } catch {
      await sleep(200);
    }
  }
  throw new Error('DevTools did not start');
}

class Cdp {
  static async connect(url) {
    const c = new Cdp();
    c.ws = new WebSocket(url);
    c.next = 1;
    c.pending = new Map();
    c.ws.onmessage = e => {
      const m = JSON.parse(e.data);
      if (m.method && c.onEvent) {
        c.onEvent(m);
      }
      if (m.id && c.pending.has(m.id)) {
        const {resolve, reject} = c.pending.get(m.id);
        c.pending.delete(m.id);
        m.error ? reject(new Error(m.error.message)) : resolve(m.result);
      }
    };
    await new Promise((res, rej) => {
      c.ws.onopen = res;
      c.ws.onerror = rej;
    });
    return c;
  }
  send(method, params = {}) {
    const id = this.next++;
    this.ws.send(JSON.stringify({id, method, params}));
    return new Promise((resolve, reject) =>
                           this.pending.set(id, {resolve, reject}));
  }
  async eval(expression, timeoutMs = 20000) {
    const r = await Promise.race([
      this.send(
          'Runtime.evaluate',
          {expression, awaitPromise: true, returnByValue: true}),
      sleep(timeoutMs).then(() => {
        throw new Error('page not responding');
      }),
    ]);
    return r.result.value;
  }
  close() {
    this.ws.close();
  }
}

async function launch(b, profile, url = 'about:blank') {
  const t0 = performance.now();
  const proc = spawn(b.exe, browserArgs(profile, url), {stdio: 'ignore'});
  const version = await waitForDevTools();
  return {proc, version, t0};
}

async function closeBrowser(state) {
  try {
    const v = await json('/json/version');
    const c = await Cdp.connect(v.webSocketDebuggerUrl);
    c.send('Browser.close').catch(() => {});
    await sleep(500);
    c.close();
  } catch {
  }
  // Wait until DevTools is gone, so the next launch starts cleanly.
  for (let i = 0; i < 60; i++) {
    try {
      await json('/json/version');
      await sleep(500);
    } catch {
      break;
    }
  }
  await sleep(2000);
}

async function firstPage() {
  const list = await json('/json/list');
  const page = list.find(t => t.type === 'page');
  return Cdp.connect(page.webSocketDebuggerUrl);
}

async function poll(c, expression, timeoutMs, everyMs = 2000) {
  const end = Date.now() + timeoutMs;
  while (Date.now() < end) {
    let v;
    try {
      v = await c.eval(expression);
    } catch {
    }
    if (c.dialog) {
      throw new Error(`the page showed: ${c.dialog}`);
    }
    if (v) {
      return v;
    }
    await sleep(everyMs);
  }
  throw new Error(`timed out waiting for ${expression.slice(0, 60)}`);
}

// --- Tests -------------------------------------------------------------------

// Time from starting the program to the moment the window asks for its first
// page (a local page served here). The first launch of the profile is not
// counted: it creates the profile.
async function testStartup(b, profile) {
  let hit = null;
  const server = createServer((req, res) => {
    if (req.url.startsWith('/start') && hit === null) {
      hit = performance.now();
    }
    res.writeHead(200, {'content-type': 'text/html'});
    res.end('<!doctype html><title>start</title>');
  });
  await new Promise(r => server.listen(START_PORT, '127.0.0.1', r));
  const times = [];
  try {
    // Starting is quick: always five measured launches.
    for (let i = 0; i <= 5; i++) {
      hit = null;
      const s = await launch(b, profile, `http://127.0.0.1:${START_PORT}/start`);
      const end = Date.now() + 30000;
      while (hit === null && Date.now() < end) {
        await sleep(20);
      }
      if (i > 0 && hit !== null) {
        times.push(Math.round(hit - s.t0));
      }
      await closeBrowser(s);
    }
  } finally {
    server.close();
  }
  return {unit: 'ms', lower_is_better: true, runs: times, value: median(times)};
}

const MEMORY_SITES = [
  'https://en.wikipedia.org/wiki/Web_browser',
  'https://github.com/chromium/chromium',
  'https://www.youtube.com/',
  'https://www.repubblica.it/',
  'https://www.amazon.it/',
];

// Private memory of the browser and all its child processes, with the same
// five sites open in five tabs, 30 seconds after the last one was opened.
function privateBytesOfTree(rootPid) {
  const ps = `$all = Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId;
$ids = @(${rootPid}); $changed = $true
while ($changed) { $changed = $false; foreach ($p in $all) { if ($ids -contains $p.ParentProcessId -and -not ($ids -contains $p.ProcessId)) { $ids += $p.ProcessId; $changed = $true } } }
$sum = 0; foreach ($id in $ids) { $p = Get-Process -Id $id -ErrorAction SilentlyContinue; if ($p) { $sum += $p.PrivateMemorySize64 } }
"$sum $($ids.Count)"`;
  const [sum, count] = execFileSync('powershell', ['-NoProfile', '-Command', ps])
                           .toString().trim().split(' ').map(Number);
  return {bytes: sum, processes: count};
}

async function testMemory(b, profile) {
  const values = [];
  let processes = 0;
  for (let i = 0; i < runs; i++) {
    const s = await launch(b, profile);
    const v = await json('/json/version');
    const c = await Cdp.connect(v.webSocketDebuggerUrl);
    for (const url of MEMORY_SITES) {
      await c.send('Target.createTarget', {url});
      await sleep(4000);
    }
    await sleep(30000);
    c.close();
    const m = privateBytesOfTree(s.proc.pid);
    values.push(Math.round(m.bytes / 1048576));
    processes = m.processes;
    await closeBrowser(s);
  }
  return {
    unit: 'MB', lower_is_better: true, runs: values, value: median(values),
    processes,
  };
}

async function runPageBenchmark(b, profile, url, start, result, timeoutMs) {
  const scores = [];
  for (let i = 0; i < runs; i++) {
    const s = await launch(b, profile, url);
    await sleep(3000);
    const c = await firstPage();
    // A benchmark that fails shows an alert, which would freeze the page:
    // close it and count the run as failed.
    c.onEvent = m => {
      if (m.method === 'Page.javascriptDialogOpening') {
        c.dialog = m.params.message;
        c.send('Page.handleJavaScriptDialog', {accept: true}).catch(() => {});
      }
    };
    await Promise.race([c.send('Page.enable'), sleep(20000).then(() => {
      throw new Error('page not responding');
    })]);
    await poll(c, 'document.readyState === "complete"', 60000, 500);
    await sleep(2000);
    await c.eval(start, 180000);
    const value = await poll(c, result, timeoutMs, 5000);
    scores.push(Number(value));
    log(`  ${b.name} run ${i + 1}: ${value}`);
    c.close();
    await closeBrowser(s);
  }
  return {lower_is_better: false, runs: scores, value: median(scores)};
}

const testSpeedometer = (b, profile) => runPageBenchmark(
    b, profile, suiteUrl('https://browserbench.org/Speedometer3.1/', 'Speedometer3.1/'),
    `(async () => { for (let i = 0; i < 60 && location.hash !== "#running"; i++) {
        document.querySelector(".start-tests-button")?.click();
        await new Promise(r => setTimeout(r, 1000)); }
      return location.hash; })()`,
    `(() => { const e = document.querySelector("#result-number");
      return e && e.offsetParent && parseFloat(e.textContent) || 0; })()`,
    15 * 60000);

const testJetStream = (b, profile) => runPageBenchmark(
    b, profile, suiteUrl('https://browserbench.org/JetStream3.0/', 'JetStream3.0/'),
    `(async () => { while (!document.querySelector("#status a")) {
        await new Promise(r => setTimeout(r, 500)); }
      document.querySelector("#status a").click(); return true; })()`,
    `(() => { const e = document.querySelector("#result-summary .score");
      return globalThis.JetStream && JetStream.isDone && e &&
        parseFloat(e.textContent) || 0; })()`,
    25 * 60000);

const testMotionMark = (b, profile) => runPageBenchmark(
    b, profile,
    suiteUrl('https://browserbench.org/MotionMark1.3.2/',
             'MotionMark1.3.2/MotionMark/'),
    'benchmarkController.startBenchmark(); true',
    // 1.3.2 no longer exposes the runner's results: read the score that the
    // results page shows.
    `(() => { const e = document.querySelector("#results .score-container .score");
      return document.body.classList.contains("showing-results") && e &&
        parseFloat(e.textContent) || 0; })()`,
    25 * 60000);

const TESTS = {
  startup: ['Startup', testStartup],
  memory: ['Memory, 5 sites', testMemory],
  speedometer: ['Speedometer 3.1', testSpeedometer],
  jetstream: ['JetStream 3.0', testJetStream],
  motionmark: ['MotionMark 1.3.2', testMotionMark],
};

// --- Main --------------------------------------------------------------------

const results = {
  date: new Date().toISOString(),
  machine: {cpu: cpus()[0].model.trim(), threads: cpus().length,
            memory_gb: Math.round(totalmem() / 2 ** 30)},
  runs, headless, browsers: {},
};
const suiteServer = suites ? serveSuites(suites) : null;
// Tests in the outer loop, browsers in the inner one: if the run is stopped
// halfway, the tests already done are complete for every browser.
for (const b of browsers) {
  b.profile = mkdtempSync(join(tmpdir(), 'elvind-bench-'));
  const s = await launch(b, b.profile);
  b.version = s.version.Browser;
  await sleep(5000);  // first start: let the profile settle.
  await closeBrowser(s);
  log(`${b.name}: ${b.version}`);
  results.browsers[b.name] = {version: b.version, tests: {}};
}
for (const t of tests) {
  for (const b of browsers) {
    log(`${b.name}: ${TESTS[t][0]}`);
    try {
      results.browsers[b.name].tests[t] = await TESTS[t][1](b, b.profile);
      log(`${b.name}: ${TESTS[t][0]} = ${results.browsers[b.name].tests[t].value}`);
    } catch (e) {
      log(`${b.name}: ${TESTS[t][0]} failed: ${e.message}`);
      results.browsers[b.name].tests[t] = {error: e.message};
      await closeBrowser();
    }
    writeFileSync(`${out}.json`, JSON.stringify(results, null, 2));
  }
}
for (const b of browsers) {
  try {
    rmSync(b.profile, {recursive: true, force: true});
  } catch {
  }
}

suiteServer?.close();
results.suites = suites ? 'local copies' : 'browserbench.org';
const names = Object.keys(results.browsers);
let md = `| Test | ${names.join(' | ')} |\n|---|${names.map(() => '---:').join('|')}|\n`;
for (const t of tests) {
  const cells = names.map(n => {
    const r = results.browsers[n].tests[t];
    if (!r || r.error) {
      return 'failed';
    }
    const unit = r.unit ? ` ${r.unit}` : '';
    return `${r.value}${unit} (${r.runs.join(', ')})`;
  });
  md += `| ${TESTS[t][0]}${results.browsers[names[0]].tests[t]?.lower_is_better ? ' (lower is better)' : ''} | ${cells.join(' | ')} |\n`;
}
md += `\nVersions: ${names.map(n => `${n} ${results.browsers[n].version}`).join(', ')}.\n`;
writeFileSync(`${out}.md`, md);
console.log(md);
