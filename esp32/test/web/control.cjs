// Exercise the shared page through both of its transport adapters, using real pointer capture.
const { chromium } = require('playwright');
const { test } = require('node:test');
const assert = require('node:assert/strict');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

test('only fresh, foreground controls produce ticketed samples on either link', async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN });
  try {
    for (const native of [false, true]) {
      const page = await browser.newPage({ viewport: { width: 844, height: 390 } });
      await page.clock.install({time: new Date("2026-01-01T00:00:00Z")});
      await page.clock.pauseAt(new Date("2026-01-01T00:00:05Z"));
      await page.addInitScript(native => {
        window.sent = [];
        if (native) window.webkit = { messageHandlers: { ballpit: { postMessage(m) {
          if (m.type === 'send') window.sent.push(m.text);
        } } } };
        else window.WebSocket = class {
          constructor() { window.socket = this; this.readyState = 1; setTimeout(() => this.onopen(), 0); }
          send(msg) { window.sent.push(msg); }
        };
      }, native);
      await page.goto(pathToFileURL(path.resolve(__dirname, '../../web/index.html')).href);
      await page.clock.runFor(20);
      if (native) await page.evaluate(() => window.ballpit.link(true, 'ble'));
      const status = (key, me = 1, extra = {}) => page.evaluate(({key, me, native, extra}) => {
        const s = {key, me, drv: 1, fw: 0, arm: 1, max: 40, spd: 0, str: 0, fx: 0, fb: 0, l: 0, r: 0, bat: 4050, t: 310, ...extra};
        if (native) window.ballpit.status(s);
        else window.socket.onmessage({data: JSON.stringify(s)});
      }, {key, me, native, extra});
      const messages = () => page.evaluate(() => window.sent.slice());
      const key = 'f123456789abcdef';
      await status(undefined); // legacy board cannot authorise movement
      await page.clock.runFor(60);
      assert.deepEqual(await messages(), []);
      await status(key);
      await page.clock.runFor(105);
      assert.match((await messages()).at(-1), /^r f123456789abcdef \d+ 0 0$/);
      const turn = await page.locator('#tl').boundingBox();
      await page.mouse.move(turn.x + turn.width / 2, turn.y + turn.height / 2);
      await page.mouse.down();
      await page.clock.runFor(55);
      assert.match((await messages()).at(-1), /^d f123456789abcdef \d+ 0 -100$/);
      await page.mouse.up();
      assert.match((await messages()).at(-1), /^r f123456789abcdef \d+ 0 0$/);
      await status(key);
      await page.mouse.down();
      await page.locator('#stop').dispatchEvent('pointerdown'); // second finger while still holding Turn
      assert.equal((await messages()).at(-1), 'stop');
      await status('1123456789abcdef');
      await page.clock.runFor(55);
      assert.match((await messages()).at(-1), /^d 1123456789abcdef \d+ 0 0$/);
      await page.mouse.up();
      assert.match((await messages()).at(-1), /^r 1123456789abcdef \d+ 0 0$/);
      await page.clock.runFor(300);
      const stale = await messages();
      await page.clock.runFor(100);
      assert.deepEqual(await messages(), stale);
      assert.equal(await page.locator('#kmh').textContent(), '—');
      await status(key);
      await page.evaluate(() => window.dispatchEvent(new Event('blur')));
      assert.equal((await messages()).at(-1), 'stop');
      const stopped = await messages();
      await status(key);
      await page.clock.runFor(110);
      assert.deepEqual(await messages(), stopped);
      await page.evaluate(() => window.dispatchEvent(new Event('focus')));
      await status('', 0);
      await page.locator('#stop').click(); // a watcher needs no ticket to stop
      assert.equal((await messages()).length, stopped.length + 1);
      assert.equal((await messages()).at(-1), 'stop');
      if (process.env.BALLPIT_SCREENSHOT) await page.screenshot({path: process.env.BALLPIT_SCREENSHOT});
      const freewheelLabels = () => page.locator('#fw, #fwCover h2').allTextContents();
      await status('', 1, {fw: 1, note: 'Freewheel on'}); // older senders cannot confirm release
      assert.deepEqual(await freewheelLabels(), ['Freewheel requested', 'Freewheel requested']);
      assert.notEqual(await page.locator('#toast').textContent(), 'Freewheel on');
      await status('', 1, {fw: 2});
      assert.deepEqual(await freewheelLabels(), ['Freewheel on', 'Freewheel on']);
      await page.clock.runFor(250); // a lost status stream must also expire on the phone
      assert.deepEqual(await freewheelLabels(), ['Freewheel requested', 'Freewheel requested']);
      await status('', 1, {fw: 2, fb: 251});
      assert.deepEqual(await freewheelLabels(), ['Freewheel requested', 'Freewheel requested']);
      await page.close();
    }
  } finally { await browser.close(); }
});
