// Run with Playwright available to Node and a served Morph website URL.
const { chromium, webkit } = require('playwright');
const assert = require('node:assert/strict');

async function check(browser, url, mobile, reduced) {
  const page = await browser.newPage({
    viewport: mobile ? { width:390, height:844 } : { width:1360, height:940 },
    hasTouch: mobile, isMobile: mobile, reducedMotion: reduced ? 'reduce' : 'no-preference'
  });
  try {
    await page.route('**/*', route => new URL(route.request().url()).origin === new URL(url).origin
      ? route.continue() : route.abort());
    await page.goto(url);
    const loop = page.locator('#morph-instrument [data-action="loop"]');
    await loop.scrollIntoViewIfNeeded();
    const box = await loop.boundingBox();
    await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
    // Inspect the painted sprite position, not just the unmoving button rectangle.
    await loop.evaluate(button => {
      const face = button.firstElementChild, start = face.getBoundingClientRect();
      const state = window.frameProbe = {positions:[], offsets:[], running:true};
      const read = () => {
        if (!state.running) return;
        const rect = face.getBoundingClientRect();
        state.positions.push(parseFloat(getComputedStyle(face).backgroundPositionX));
        state.offsets.push(Math.abs(rect.left-start.left) + Math.abs(rect.width-start.width));
        requestAnimationFrame(read);
      };
      read();
    });
    for (let i=0; i<12; ++i) {
      await page.mouse.down();
      await page.waitForTimeout(19 + i%3*8);
      await page.mouse.up();
      await page.waitForTimeout(27 + i%4*4);
    }
    await page.mouse.down();
    await page.waitForTimeout(150);
    const held = await loop.evaluate(b => parseFloat(getComputedStyle(b.firstElementChild).backgroundPositionX));
    await page.mouse.up();
    if (mobile) { await loop.tap(); await loop.tap(); }
    await loop.focus(); await page.keyboard.press('Space'); await page.waitForTimeout(180);
    const {positions, offsets} = await page.evaluate(() => {
      window.frameProbe.running=false;
      return window.frameProbe;
    });
    assert.equal(held,100,'fully pressed frame');
    assert.equal(positions.at(-1),0,'fully released frame');
    assert.equal(Math.max(...offsets),0,'stationary face and hitbox');
    assert.ok(positions.every(x=>[0,25,50,75,100].includes(x)),
      'two neighboring frames visible: '+Array.from(new Set(positions.filter(x=>x%25))).slice(0,8));
    if (reduced) assert.ok(positions.every(x=>x===0 || x===100),'no animated travel with reduced motion');
    else assert.ok(positions.some(x=>x>0 && x<100),'intermediate press artwork remains');
    assert.equal(await loop.getAttribute('aria-pressed'),'true');
  } finally { await page.close(); }
}

(async()=>{
  const url=process.argv[2]; if (!url) throw Error('Pass the URL of the served Morph website.');
  for (const engine of [chromium,webkit]) {
    const browser=await engine.launch();
    try {
      for (const mobile of [false,true]) for (const reduced of [false,true]) {
        await check(browser,url,mobile,reduced);
        console.log(engine.name(),mobile?'mobile/touch':'desktop',reduced?'reduced motion':'full motion','passed');
      }
    } finally { await browser.close(); }
  }
})().catch(error=>{console.error(error);process.exitCode=1;});
