// Run beside test-button-frames.cjs against a served Morph website.
const assert = require('node:assert/strict');
const {chromium, webkit} = require('playwright');

// A held renderer lets tests finish new, failed, and superseded jobs in any order.
// Only this boundary is controlled; decoding, drawing, auditioning and saving are real.
const renderer = `
export {decodeFile,makeBuffer,wavBlob} from './morph-client.js?original';
export function renderPair(a,b,{amount}){
  return new Promise((resolve,reject)=>{
    const jobs=window.jobs??=[];
    const scale=(clip,gain)=>({...clip,channels:clip.channels.map(ch=>ch.map(v=>v*gain))});
    jobs.push({finish:()=>resolve({ab:scale(a,amount),ba:scale(b,amount)}),fail:()=>reject(Error('Render failed'))});
  });
}`;
function recording(name,frequency) {
  const hz=48000,frames=hz*2,b=Buffer.alloc(44+frames*2);
  b.write('RIFF');b.writeUInt32LE(b.length-8,4);b.write('WAVEfmt ',8);
  b.writeUInt32LE(16,16);b.writeUInt16LE(1,20);b.writeUInt16LE(1,22);
  b.writeUInt32LE(hz,24);b.writeUInt32LE(hz*2,28);b.writeUInt16LE(2,32);
  b.writeUInt16LE(16,34);b.write('data',36);b.writeUInt32LE(frames*2,40);
  for(let i=0;i<frames;i++) b.writeInt16LE(Math.round(18000*(.15+.85*i/frames)*Math.sin(2*Math.PI*frequency*i/hz)),44+2*i);
  return {name,mimeType:'audio/wav',buffer:b};
}
async function run(browser,url,touch,reduced) {
  const page=await browser.newPage({viewport:touch?{width:390,height:844}:{width:1360,height:940},
    isMobile:touch,hasTouch:touch,reducedMotion:reduced?'reduce':'no-preference',serviceWorkers:'block'});
  try {
    await page.route('**/*',r=>{
      const u=new URL(r.request().url());
      if(u.origin!==new URL(url).origin) return r.abort();
      if(u.pathname.endsWith('/dsp/morph-client.js')&&!u.search) return r.fulfill({contentType:'text/javascript',body:renderer});
      return r.continue();
    });
    await page.addInitScript(()=>{
      window.revokedURLs=[];const revoke=URL.revokeObjectURL.bind(URL);
      URL.revokeObjectURL=url=>{window.revokedURLs.push(url);revoke(url);};
    });
    await page.goto(url);
    const unit=page.locator('.morph-unit'),msg=unit.getByRole('status');
    const action=id=>unit.locator('[data-action="'+id+'"]'),amount=unit.getByRole('slider',{name:'Morph',exact:true});
    const load=(id,file)=>unit.locator('[data-file="'+id+'"]').setInputFiles(file);
    const finish=i=>page.evaluate(i=>window.jobs[i].finish(),i);
    const job=i=>page.waitForFunction(i=>window.jobs?.length>i,i);
    const ready=()=>page.waitForFunction(()=>document.querySelector('.morph-unit').dataset.state==='ready');
    const data=()=>unit.locator('.mi-results .mi-tube canvas:first-child').evaluateAll(cs=>cs.map(c=>c.toDataURL()));
    const blank=()=>unit.locator('.mi-results .mi-tube canvas:first-child').evaluateAll(cs=>cs.every(c=>!c.getContext('2d').getImageData(0,0,c.width,c.height).data.some(x=>x)));
    const checkLocked=async()=>{
      for(const id of ['ab','ba']){
        assert.ok(await action('play-'+id).isDisabled());assert.ok(await action('save-'+id).isDisabled());
        assert.equal(await unit.locator('[data-strip="'+id+'"] .mi-tube').evaluate(el=>el.draggable),false);
      }
    };
    const fA=recording('source-a.wav',263),fB=recording('source-b.wav',451);
    await load('a',fA);await action('clear-a').waitFor();
    await page.waitForFunction(()=>document.querySelector('[data-strip=a]').classList.contains('mi-loaded'));
    assert.equal(await msg.innerText(),'A loaded. Add source B.');
    await load('b',fB);await job(0);assert.ok(await blank());await finish(0);await ready();
    const previous=await data();assert.ok(!(await blank()));
    // A user could already have requested a drag URL; it must stop working on invalidation.
    const oldURL=await unit.locator('[data-strip=ab] .mi-tube').evaluate(tube=>{
      const transfer=new DataTransfer();
      tube.dispatchEvent(new DragEvent('dragstart',{dataTransfer:transfer,cancelable:true}));
      return transfer.getData('DownloadURL').split('.wav:')[1];
    });
    assert.ok(oldURL?.startsWith('blob:'));
    assert.equal(await page.evaluate(url=>window.revokedURLs.includes(url),oldURL),false);
    await action('play-ab').click();await page.waitForFunction(()=>document.querySelector('[data-action=play-ab]').ariaLabel.startsWith('Stop'));
    await amount.focus();await amount.press('ArrowUp');
    assert.equal(await amount.getAttribute('aria-valuenow'),'51');
    assert.deepEqual(await data(),previous,'same two CRT contours during debounce');
    assert.equal(await msg.innerText(),'Updating…');assert.match(await action('play-ab').getAttribute('aria-label'),/^Play /);
    await checkLocked();
    assert.equal(await page.evaluate(url=>window.revokedURLs.includes(url),oldURL),true);
    assert.ok(await unit.locator('[data-strip=ab] .mi-tube').evaluate(tube=>
      !tube.dispatchEvent(new DragEvent('dragstart',{dataTransfer:new DataTransfer(),cancelable:true}))));
    await job(1);assert.deepEqual(await data(),previous);assert.equal(await msg.innerText(),'Updating…');
    const opacity=await unit.locator('.mi-results canvas:first-child').first().evaluate(c=>+getComputedStyle(c).opacity);
    assert.ok(opacity>0&&opacity<.65,'old waveform is subdued');
    await amount.press('End');await amount.press('ArrowLeft');await job(2);
    await finish(2);await ready();
    if(reduced) assert.equal(await unit.locator('.mi-afterglow:not([hidden])').count(),0);
    const current=await data();assert.notDeepEqual(current,previous);
    await finish(1);await page.evaluate(()=>new Promise(r=>requestAnimationFrame(r)));assert.deepEqual(await data(),current,'old completion cannot replace newer output');
    assert.match(await action('play-ab').getAttribute('aria-label'),/^Play /,'must not restart playback');
    const loop=action('loop');await loop[touch?'tap':'click']();await job(3);assert.equal(await loop.getAttribute('aria-pressed'),'true');
    const hover=await loop.evaluate(b=>({can:matchMedia('(hover:hover) and (pointer:fine)').matches,filter:getComputedStyle(b.firstElementChild).filter}));
    assert.equal(hover.can,!touch);assert.equal(hover.filter,touch?'none':'brightness(1.055)');
    await load('b',recording('replacement.wav',721));await job(4);
    assert.ok(await blank(),'replacement must not retain an unrelated waveform');await checkLocked();
    await finish(3);assert.ok(await blank());await finish(4);await ready();
    await amount.press('Home');await job(5);await page.evaluate(()=>window.jobs[5].fail());
    await page.waitForFunction(()=>document.querySelector('.morph-unit').dataset.state==='error');
    assert.ok(await blank(),'failed recompute cannot leave the visual snapshot');await checkLocked();
    await action('clear-a').click();assert.equal(await msg.innerText(),'B loaded. Add source A.');
    assert.ok(await blank());await checkLocked();
  } finally { await page.close(); }
}
(async()=>{
  const url=process.argv[2];if(!url)throw Error('Pass the URL of the served Morph website.');
  for(const [engine,touch,reduced] of [[chromium,false,false],[webkit,true,false],[chromium,true,true],[webkit,false,true]]){
    const browser=await engine.launch();try{await run(browser,url,touch,reduced);console.log(engine.name(),{touch,reduced},'passed');}finally{await browser.close();}
  }
})().catch(err=>{console.error(err);process.exitCode=1;});
