import {decodeFile, renderPair, wavBlob, makeBuffer} from './dsp/morph-client.js';

const one = (selector, root = document) => root.querySelector(selector);
const all = (selector, root = document) => [...root.querySelectorAll(selector)];
const clips = {a:null, b:null, ab:null, ba:null};
const decoders = {a:null, b:null};
const displayNames = {a:'source A', b:'source B', ab:'A to B', ba:'B to A'};
const amount = one('#amount');
const renderButton = one('#render');
const progress = one('#progress');
let activeRender = null;
let player = null;
let context = null;
let playEpoch = 0;
const downloadURLs = new Set();

for (const button of all('[data-view]')) {
  button.addEventListener('click', () => {
    const view = button.dataset.view;
    for (const other of all('[data-view]')) other.setAttribute('aria-pressed', String(other === button));
    for (const image of all('.view')) {
      const current = image.id === view + '-view';
      image.classList.toggle('active', current);
      image.setAttribute('aria-hidden', String(!current));
    }
    one('#view-label').textContent = view === 'front' ? 'Front' : 'Detail';
  });
}

function status(text, state = 'idle') {
  one('#status').textContent = text;
  one('.status-line').dataset.state = state;
}
function readyText() {
  if (decoders.a || decoders.b) return 'Reading your audio…';
  if (!clips.a && !clips.b) return 'Choose both files to render.';
  if (!clips.a || !clips.b) return 'Choose source ' + (clips.a ? 'B' : 'A') + ' to continue.';
  if (ratioTooWide()) return 'These files differ by more than 4:1 in length. Select Loop or choose a closer pair.';
  return 'Ready to render both directions.';
}
function timing() { return one('input[name="timing"]:checked').value; }
function ratioTooWide() {
  return Number(amount.value) > 0 && clips.a && clips.b && timing() === 'stretch' && Math.max(clips.a.frames, clips.b.frames) > 4 * Math.min(clips.a.frames, clips.b.frames);
}
function reflectButtons() {
  for (const button of all('[data-play]')) button.disabled = !clips[button.dataset.play];
  for (const button of all('[data-save]')) button.disabled = !clips[button.dataset.save];
  renderButton.disabled = !activeRender && (!clips.a || !clips.b || Boolean(decoders.a || decoders.b) || Boolean(ratioTooWide()));
  one('span', renderButton).textContent = activeRender ? 'Cancel render' : 'Render pair';
}
function wave(key) {
  const canvas = one('[data-wave="' + key + '"]');
  const g = canvas.getContext('2d');
  if (!g) return;
  const w = canvas.width, h = canvas.height, mid = h / 2;
  g.clearRect(0,0,w,h);
  const clip = clips[key];
  if (!clip) return;
  const [left,right] = clip.channels;
  const n = left.length;
  const stride = 3;
  const buckets = Math.ceil(w/stride);
  const extrema = new Float32Array(buckets*2);
  let peak = 0;
  for (let col = 0; col < buckets; col++) {
    const start = Math.floor(col*n/buckets);
    const end = Math.min(n,Math.max(start+1,Math.floor((col+1)*n/buckets)));
    let low=0, high=0;
    for (let j=start;j<end;j++) {
      low=Math.min(low,left[j],right[j]);
      high=Math.max(high,left[j],right[j]);
    }
    extrema[col*2]=low; extrema[col*2+1]=high; peak=Math.max(peak,-low,high);
  }
  g.fillStyle = key.length === 1 ? '#cbea89' : '#cbe984';
  const scale = peak > 1e-10 ? mid * .91 / peak : 0;
  for (let col=0;col<buckets;col++) {
    const y=mid-extrema[col*2+1]*scale;
    g.fillRect(col*stride,y,2,Math.max(1,(extrema[col*2+1]-extrema[col*2])*scale));
  }
}
function setPlaying(key = null) {
  for (const button of all('[data-play]')) {
    const k=button.dataset.play, active=k===key;
    button.classList.toggle('is-playing',active);
    const label=(active?'Stop ':'Play ')+displayNames[k];
    button.setAttribute('aria-label',label);
    const visible = one('span',button);
    if (visible) visible.textContent=label;
    one('use',button).setAttribute('href',active?'#i-stop':'#i-play');
  }
}
function stop() {
  ++playEpoch;
  if (player) {
    player.node.onended=null;
    try{player.node.stop();}catch{}
    player.node.disconnect();
    player=null;
  }
  setPlaying();
}
function invalidate() {
  const previous = activeRender;
  activeRender = null;
  previous?.abort();
  stop();
  clips.ab=null; clips.ba=null;
  for (const key of ['ab','ba']) wave(key);
  for (const output of all('[data-output]')) output.classList.remove('ready');
  progress.value=0; progress.hidden=true;
  reflectButtons();
  status(readyText(),ratioTooWide()?'error':'idle');
}
function sourceDisplay(key,clip,loading=false) {
  const slot = one('[data-slot="'+key+'"]');
  one('.file-surface',slot).classList.toggle('has-clip',Boolean(clip));
  const filename=one('[data-file]',slot), info=one('[data-file-info]',slot);
  filename.textContent=clip?clip.name:loading?'Reading…':'Choose audio';
  filename.title=clip?clip.name:'';
  info.textContent=clip?clip.duration.toFixed(2)+' s · replace file':loading?'Reading locally':'or drop a file here';
  one('.file-action use',slot).setAttribute('href',clip?'#i-audio':'#i-add');
  wave(key);
}
async function load(key,file) {
  if (!file) return;
  decoders[key]?.abort();
  const controller = new AbortController();
  decoders[key]=controller;
  clips[key]=null;
  invalidate();
  sourceDisplay(key,null,true);
  try {
    const clip = await decodeFile(file,{signal:controller.signal});
    if (decoders[key]!==controller) return;
    clips[key]=clip;
    decoders[key]=null;
    sourceDisplay(key,clip);
    status(readyText(),ratioTooWide()?'error':'idle');
  } catch(error) {
    if (decoders[key]!==controller || error.name==='AbortError') return;
    decoders[key]=null;
    sourceDisplay(key,null);
    status('Source '+key.toUpperCase()+': '+(error.message || 'This file could not be read.'),'error');
  } finally {reflectButtons();}
}
for(const key of ['a','b']) {
  const input=one('#file-'+key), surface=input.closest('.file-surface');
  input.addEventListener('change',()=>{const file=input.files[0];input.value='';void load(key,file);});
  let dragDepth=0;
  surface.addEventListener('dragenter',e=>{e.preventDefault();dragDepth++;surface.classList.add('is-over');});
  surface.addEventListener('dragover',e=>{e.preventDefault();e.dataTransfer.dropEffect='copy';});
  surface.addEventListener('dragleave',()=>{if(--dragDepth<=0){dragDepth=0;surface.classList.remove('is-over');}});
  surface.addEventListener('drop',e=>{
    e.preventDefault();dragDepth=0;surface.classList.remove('is-over');
    if(e.dataTransfer.files.length>1){status('Choose one file for each source.','error');return;}
    void load(key,e.dataTransfer.files[0]);
  });
}
for(const event of ['dragover','drop']) window.addEventListener(event,e=>{
  if(e.dataTransfer?.types.includes('Files')) e.preventDefault();
});
amount.addEventListener('input',()=>{
  one('#amount-value').value=amount.value+'%';
  amount.setAttribute('aria-valuetext',amount.value+' percent');
  invalidate();
});
for(const t of all('input[name=timing]')) t.addEventListener('change',invalidate);
renderButton.addEventListener('click',async()=>{
  if(activeRender){invalidate();status('Render cancelled. Your source files are still loaded.');return;}
  if(!clips.a || !clips.b || ratioTooWide()) return;
  invalidate();
  const controller = new AbortController();
  activeRender=controller;
  reflectButtons();
  progress.value=0;progress.hidden=false;
  status('Rendering both directions…','busy');
  try {
    const result = await renderPair(clips.a,clips.b,{
      amount:Number(amount.value)/100,timing:timing(),signal:controller.signal,
      onProgress:f=>{if(activeRender===controller) progress.value=f;}
    });
    if(activeRender!==controller || controller.signal.aborted) return;
    clips.ab=result.ab; clips.ba=result.ba;
    for(const key of ['ab','ba']) {wave(key);one('[data-output="'+key+'"]').classList.add('ready');}
    status('Both directions are ready. Play either one or save its WAV.','ready');
  } catch(error) {
    if(activeRender!==controller || error.name==='AbortError')return;
    status(error.message || 'Rendering failed. Try another pair.','error');
  } finally {
    if(activeRender===controller) {activeRender=null;progress.hidden=true;reflectButtons();}
  }
});
for(const button of all('[data-play]')) button.addEventListener('click',async()=>{
  const key=button.dataset.play, clip=clips[key], wasPlaying=player?.key===key;
  stop();
  if(!clip||wasPlaying)return;
  const epoch=playEpoch;
  try {
    const AudioCtx=window.AudioContext||window.webkitAudioContext;
    if(!AudioCtx)throw new Error('This browser does not support audio playback.');
    context ||= new AudioCtx();
    if(context.state!=='running')await context.resume();
    if(epoch!==playEpoch || clips[key]!==clip)return;
    const node=context.createBufferSource();
    node.buffer=makeBuffer(context,clip);
    node.connect(context.destination);
    node.onended=()=>{if(player?.node===node){node.disconnect();player=null;setPlaying();}};
    player={node,key};setPlaying(key);node.start();
  } catch(error){stop();status(error.message||'Audio playback could not start.','error');}
});
for(const button of all('[data-save]')) button.addEventListener('click',()=>{
  const key=button.dataset.save, clip=clips[key];if(!clip)return;
  try{
    const blob=wavBlob(clip), url=URL.createObjectURL(blob);
    downloadURLs.add(url);
    const a=document.createElement('a');a.href=url;
    a.download='morph-'+(key==='ab'?'a-to-b':'b-to-a')+'.wav';
    document.body.append(a);a.click();a.remove();
    window.setTimeout(()=>{URL.revokeObjectURL(url);downloadURLs.delete(url);},30_000);
  }catch(error){status(error.message||'The WAV could not be saved.','error');}
});
window.addEventListener('pagehide',()=>{
  for(const key of ['a','b']) {
    decoders[key]?.abort(); decoders[key]=null; clips[key]=null; sourceDisplay(key,null);
  }
  invalidate();
  for(const url of downloadURLs) URL.revokeObjectURL(url);
  downloadURLs.clear();
  if(context){void context.close().catch(()=>{});context=null;}
});
document.addEventListener('visibilitychange',()=>{if(document.hidden)stop();});
