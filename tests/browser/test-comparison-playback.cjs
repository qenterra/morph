// Run with Playwright available to Node and a served Morph website URL.
// Deterministically drive media events and clock values without contacting a stream.
const {chromium, webkit} = require('playwright');
const assert = require('node:assert/strict');

async function check(browser, url, touch) {
  const page = await browser.newPage({viewport:{width:1080,height:850}, hasTouch:touch,
    reducedMotion:touch ? 'reduce' : 'no-preference', userAgent:'Test iPhone WebKit'});
  const external = [];
  await page.route('**/*', route => {
    if (new URL(route.request().url()).origin === new URL(url).origin) return route.continue();
    external.push(route.request().url()); return route.abort();
  });
  await page.addInitScript(() => {
    const media = HTMLMediaElement.prototype;
    Object.defineProperties(media,{
      src:{get(){return '';},set(){}}, readyState:{get(){return this._ready ?? 4;}},
      duration:{get(){return 30;}}, paused:{get(){return this._paused ?? true;}},
      ended:{get(){return this._ended ?? false;}}, seeking:{get(){return this._seeking ?? false;}},
      currentTime:{get(){this._reads=(this._reads||0)+1;return this._time ?? 0;},set(v){this._time=v;}}
    });
    media.canPlayType=()=>'probably'; media.load=()=>{};
    media.play=function(){this._paused=false;return Promise.resolve();};
    media.pause=function(){this._paused=true;};
  });
  try {
    await page.goto(url);
    const buttons = page.locator('.comparison-clip'), cards=page.locator('.comparison-card');
    await buttons.first().waitFor(); await page.evaluate(()=>document.fonts.ready);
    const bounds = () => buttons.evaluateAll(els=>els.map(e=>{
      const r=e.getBoundingClientRect();return [r.y+scrollY,r.width,r.height];
    }));
    const first = buttons.nth(1), sk = cards.nth(1).locator('input');
    const click = b => b.evaluate(el=>el.click());
    const event = (type,properties={}) => page.evaluate(([name,props])=>{
      const a=document.querySelector('#morph-comparisons audio');
      Object.assign(a,props);a.dispatchEvent(new Event(name));
    },[type,properties]);
    const reset = () => page.evaluate(()=>document.dispatchEvent(new CustomEvent('morph:playback-start',{detail:{kind:'local'}})));
    const same = async (before,label) => assert.deepEqual(await bounds(),before,label);
    // Compare every button, including siblings, and the second row's position.
    for(const width of [1080,1024,320,375,390,700,701,850,851,1079,1180,1280,1440]){
      await page.setViewportSize({width,height:850});
      const before=await bounds();
      for(let index=0;index<6;index++){
        const b=buttons.nth(index);
        await click(b); await same(before,width+' loading '+index);
        await event('playing'); await same(before,width+' playing '+index);
        const fits=await b.evaluate(el=>{
          const rect=k=>el.querySelector(k).getBoundingClientRect();
          const l=rect('.comparison-label'),t=rect('.comparison-time'),c=rect('.comparison-content');
          return t.left>=c.left-1 && t.right<=c.right+1 && (t.left>=l.right-1 || t.top>=l.bottom-1);
        });
        assert.ok(fits,'visible label and clock at '+width);
        await event('waiting',{_ready:2}); await same(before,width+' buffering '+index);
        await click(b); await same(before,width+' paused '+index);
        await event('ended',{_ended:true,currentTime:30}); await same(before,width+' ended '+index);
        await reset();
      }
    }
    await click(first); await event('playing');
    const writes=await page.evaluate(async ()=>{
      const cards=[...document.querySelectorAll('.comparison-card')], out=cards.map(()=>0);
      const observers=cards.map((e,i)=>{
        const o=new MutationObserver(rs=>out[i]+=rs.length);
        o.observe(e,{attributes:true,childList:true,subtree:true});return o;
      });
      const a=document.querySelector('#morph-comparisons audio');
      a.currentTime=12.4;a.dispatchEvent(new Event('timeupdate'));
      await Promise.resolve();observers.forEach(o=>o.disconnect());return out;
    });
    assert.equal(writes.filter((_,i)=>i!==1).reduce((a,b)=>a+b),0,'no playback ticks on idle cards');
    assert.equal(await sk.inputValue(),'12.4');
    // No timeupdate: visible clock must sample the real media time on the next frames.
    await page.evaluate(()=>{ document.querySelector('#morph-comparisons audio').currentTime=13.75; });
    await page.waitForFunction(()=>Number(document.querySelector('.comparison-seek:not([hidden])').value)===13.75,null,{timeout:1500});
    await sk.focus(); await sk.press('ArrowRight'); assert.equal(await sk.inputValue(),'14.75');
    await event('seeking',{_seeking:true,currentTime:20}); assert.equal(await sk.inputValue(),'20');
    await event('seeked',{_seeking:false,currentTime:22}); assert.equal(await sk.inputValue(),'22');
    const noFrames=()=>page.evaluate(async()=>{
      const a=document.querySelector('#morph-comparisons audio'), before=a._reads;
      for(let i=0;i<4;i++) await new Promise(requestAnimationFrame);
      return a._reads===before;
    });
    await event('stalled',{_ready:4}); assert.equal(await first.getAttribute('data-state'),'playing');
    await event('waiting',{_ready:2}); assert.ok(await noFrames(),'no clock loop while buffering');
    await event('playing',{_ready:4});
    await event('pause',{_paused:true,currentTime:24});
    assert.equal(await first.getAttribute('data-state'),'paused'); assert.equal(await sk.inputValue(),'24');
    assert.ok(await noFrames(),'no clock loop while paused');
    await click(first); await event('playing'); await click(buttons.nth(2)); await event('playing');
    assert.equal(await first.getAttribute('data-state'),'idle');
    assert.equal(await cards.nth(2).locator('input').inputValue(),'0');
    await event('ended',{_ended:true,currentTime:30});
    assert.equal(await buttons.nth(2).getAttribute('data-state'),'ended');
    assert.ok(await noFrames(),'no clock loop after ending');
    await click(first); await event('error');
    assert.match(await page.locator('.comparison-error').innerText(),/could not play/i);
    assert.equal(await page.locator('#morph-comparisons audio').count(),0);
    await click(first); await event('playing');
    await page.evaluate(()=>{Object.defineProperty(document,'hidden',{configurable:true,value:true});
      document.dispatchEvent(new Event('visibilitychange'));});
    assert.equal(await page.locator('#morph-comparisons audio').count(),0);
    assert.deepEqual(external,[],'no external media traffic');
    console.log(browser.browserType().name(),touch?'touch/reduced':'desktop', '13 widths × 6 sources, stable; writes', writes);
  } finally {await page.close();}
}
(async()=>{
  for(const type of [chromium,webkit]){
    const browser=await type.launch();try{
      for(const touch of [false,true]) await check(browser,process.argv[2],touch);
    }finally{await browser.close();}
  }
})().catch(err=>{console.error(err);process.exitCode=1;});
