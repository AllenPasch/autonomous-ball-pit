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
      const assist = (extra = {}) => status('', 1, {
        assist: 1, session: 23, ticket: key, block: 0, reason: 'Ready', ...extra,
      });
      const snap = async name => {
        if (process.env.M5_SHOTS) await page.screenshot({path: path.join(process.env.M5_SHOTS, name+'.png')});
      };
      await assist({block:5, reason:'Obstacle'});
      assert.equal(await page.locator('#tl').isDisabled(), true);
      assert.equal(await page.locator('#tr').isDisabled(), false);
      assert.match(await page.locator('#hint').textContent(),/Forward/);
      await snap('obstacle');
      const b = await page.locator('#zone').boundingBox();
      const x=b.x+b.width/2, y=b.y+b.height/2;
      await page.mouse.move(x,y);
      await page.mouse.down();
      await page.mouse.move(x,y-75);
      await page.clock.runFor(60);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ 0 0$/);
      await assist();
      await page.mouse.move(x,y+80);
      await page.clock.runFor(60);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ 0 0$/);
      await page.mouse.up();
      await page.mouse.move(x,y);
      await assist({block:1});
      await page.mouse.down();
      await page.mouse.move(x+55,y+95);
      await page.clock.runFor(60);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ -\d+ 0$/);
      await page.mouse.move(x,y-90);
      await assist();
      await page.clock.runFor(55);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ 0 0$/);
      await page.mouse.up();
      await assist();
      await page.mouse.move(x,y);
      await page.mouse.down();
      await page.mouse.move(x+60,y-90);
      await page.clock.runFor(55);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ [1-9]\d* 0$/);
      await page.locator('#stop').dispatchEvent('pointerdown');
      assert.equal((await messages()).at(-1),'stop');
      await assist({stop:1,arm:0});
      assert.match(await page.locator('#assistMessage').textContent(),/Stop requested/);
      await assist({stop:2,arm:0});
      await page.clock.runFor(55);
      assert.match((await messages()).at(-1),/^d [a-f0-9]+ \d+ 0 0$/);
      assert.match(await page.locator('#assistMessage').textContent(),/Drive inhibited/);
      await snap('stopping');
      await page.mouse.up();
      assert.match((await messages()).at(-1),/^r [a-f0-9]+ \d+ 0 0$/);
      await page.clock.runFor(270);
      assert.match(await page.locator('#assistMessage').textContent(),/unknown/);
      assert.doesNotMatch(await page.locator('#hint').textContent(),/Ready/);
      await snap('unknown');
      await assist({fw:1,arm:0,released:1});
      await page.clock.runFor(105);
      const n = Number((await messages()).at(-1).split(' ')[1]);
      assert.match((await messages()).at(-1),/^confirm \d+$/);
      await assist({fw:1,arm:0,released:1,confirm:n+1});
      assert.deepEqual(await freewheelLabels(),['Freewheel requested','Freewheel requested']);
      await assist({fw:1,arm:0,released:1,confirm:n});
      assert.deepEqual(await freewheelLabels(),['Freewheel on','Freewheel on']);
      await snap('freewheel');
      await page.clock.runFor(260);
      assert.deepEqual(await freewheelLabels(),['Freewheel requested','Freewheel requested']);
      await page.goto(pathToFileURL(path.resolve(__dirname,'fixtures/legacy-index.html')).href);
      await page.clock.runFor(25);
      if (native) await page.evaluate(() => window.ballpit.link(true,'ble'));
      await assist();
      await page.clock.runFor(300);
      assert.deepEqual(await messages(),[]);
      await assist({fw:1, released:1});
      assert.deepEqual(await freewheelLabels(),['Freewheel requested','Freewheel requested']);
      await page.locator('#stop').click();
      assert.deepEqual(await messages(),['stop']);
      await page.close();
    }
  } finally { await browser.close(); }
});

test('assisted browser requests permission before sending any file data', async () => {
  const browser = await chromium.launch({executablePath:process.env.CHROME_BIN});
  try {
    const page = await browser.newPage({viewport:{width:390,height:700}});
    const source = require('node:fs').readFileSync(path.resolve(__dirname,'../../web/update.html'),'utf8');
    const requests = [];
    let approved = false;
    await page.route('http://relay/**', route => {
      const r=route.request();
      if (r.method()==='GET') return route.fulfill({contentType:'text/html',body:source.replaceAll('@@PROFILE@@','assisted_usb')});
      requests.push(r);
      if (r.url().endsWith('/permission?method=browser'))
        return route.fulfill({status:approved?200:409,body:approved?'a'.repeat(32):'denied'});
      return route.fulfill({body:'OK, restarting'});
    });
    await page.goto('http://relay/update');
    await page.locator('#f').setInputFiles({name:'firmware.bin',mimeType:'application/octet-stream',buffer:Buffer.from('test firmware')});
    assert.equal(requests.length,0);
    await page.locator('#go').click();
    await page.getByText('Permission unavailable. No file sent.').waitFor();
    assert.equal(requests.length,1);
    assert.equal(requests[0].postData(),null);
    if (process.env.M5_SHOTS) await page.screenshot({path:path.join(process.env.M5_SHOTS,'update.png')});
    approved=true;
    await page.locator('#go').click();
    await page.getByText('OK, restarting').waitFor();
    assert.equal(requests.length,3);
    assert.equal(requests[1].postData(),null);
    assert.match(requests[2].postData(),/test firmware/);
    assert.equal(requests[2].headers()['x-grant'],'a'.repeat(32));
  } finally {await browser.close();}
});
