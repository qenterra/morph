// QenTerra MORPH · MIT. Web controls on the original release's Blender hardware.
import {decodeFile, renderPair, wavBlob, makeBuffer} from '../dsp/morph-client.js';

const root = document.querySelector('#morph-instrument');
if (root) mount(root);

function mount(host) {
  const channels = ['a','b','ab','ba'];
  const name = {a:'source A',b:'source B',ab:'A to B',ba:'B to A'};
  const arrow = {ab:'A → B',ba:'B → A'};
  const source = id => id.length === 1;
  const cap = (action,skin,label) => '<button type="button" class="mi-cap" data-action="'+action+'" data-skin="'+skin+'" aria-label="'+label+'" title="'+label+'"><span class="mi-cap-face" aria-hidden="true"></span></button>';
  function strip(id) {
    const input=source(id),key=id.toUpperCase();
    return '<section class="mi-strip" data-strip="'+id+'" aria-label="'+name[id]+'"><div class="mi-heading">'+
      (input?'<strong class="mi-id">'+key+'</strong><span class="mi-file-name">No sample</span>':'<strong>'+arrow[id]+'</strong>')+
      '</div><div class="mi-detail"></div><'+(input?'button type="button"':'div')+
      ' class="mi-tube" '+(input?'data-action="browse-'+id+'" aria-label="Choose or replace source '+key+'"':'role="img" aria-label="'+name[id]+' waveform"')+
      '><canvas aria-hidden="true"></canvas><span class="mi-glass" aria-hidden="true"></span><span class="mi-prompt" aria-hidden="true"></span><canvas class="mi-cursor" hidden aria-hidden="true"></canvas></'+(input?'button':'div')+
      '><div class="mi-tray">'+cap('play-'+id,input?'play-source':'play-result','Play '+name[id])+
      (input?cap('load-'+id,'load','Load '+name[id])+cap('clear-'+id,'clear','Clear '+name[id]):cap('save-'+id,'save-wav','Save '+name[id]+' as WAV'))+
      '</div>'+(input?'<input type="file" data-file="'+id+'" accept="audio/*,.wav,.wave,.aif,.aiff,.flac,.mp3,.ogg,.m4a" hidden>':'')+'</section>';
  }
  function dial(id,label,min,max,value,tip) {
    return '<div class="mi-knob-group mi-'+id+'"><div role="slider" tabindex="0" aria-label="'+label+'" aria-valuemin="'+min+'" aria-valuemax="'+max+'" aria-valuenow="'+value+'" aria-orientation="vertical" title="'+tip+'" class="mi-dial" data-dial="'+id+'"></div><div class="mi-readout"><span>'+label+'</span><b data-readout="'+id+'"></b></div></div>';
  }
  host.innerHTML='<div class="morph-unit" data-state="empty" role="region" aria-label="Morph audio instrument">'+
    '<div class="mi-front"><header class="mi-top"><img class="mi-badge" src="'+new URL('./assets/badge.webp',import.meta.url)+'" alt="QenTerra MORPH">'+cap('about','about','About Morph')+'</header>'+
    '<div class="mi-row mi-sources">'+strip('a')+strip('b')+'</div><div class="mi-rail"><div class="mi-guide" role="group" aria-label="Guide timing"><span>Guide</span><div>'+cap('stretch','stretch','Stretch guide to source length')+cap('loop','loop','Loop guide at original speed')+'</div></div>'+
    dial('amount','Morph',0,100,50,'Morph amount. Drag up or down. Arrow keys adjust; double-click to reset.')+
    dial('gain','Output',-72,6,0,'Preview volume only. Drag up or down. Double-click to reset.')+
    '</div><div class="mi-row mi-results">'+strip('ab')+strip('ba')+'</div><footer class="mi-status"><i aria-hidden="true"></i><span role="status" aria-live="polite"></span></footer></div>'+
    '<dialog class="mi-about"><div class="mi-about-content"><img src="'+new URL('./assets/badge.webp',import.meta.url)+'" alt="QenTerra MORPH"><div class="mi-about-title">About Morph</div><p>Load two sounds. Morph uses one as the source and the other as its guide, then swaps their roles for the second output.</p><p><strong>Stretch</strong> fits the guide to the source. <strong>Loop</strong> repeats it at its original speed. The Output knob changes only what you hear, not the WAV you save.</p><div class="mi-about-foot"><span>QenTerra · 1.0.0</span>'+cap('close','close','Close About')+'</div></div></dialog></div>';
  const one=s=>host.querySelector(s), action=k=>one('[data-action="'+k+'"]');
  const unit=one('.morph-unit'), dialog=one('dialog'), live=one('[role="status"]');
  dialog.setAttribute('aria-label','About Morph');
  const slots=Object.fromEntries(channels.map(id=>{
    const el=one('[data-strip="'+id+'"]'),q=s=>el.querySelector(s);
    return [id,{el,file:q('input'),title:q('.mi-file-name'),detail:q('.mi-detail'),tube:q('.mi-tube'),prompt:q('.mi-prompt'),canvas:q('canvas'),cursor:q('.mi-cursor'), clip:null,loading:null,peaks:null,peaksFor:null}];
  }));
  const values={amount:50,gain:0}, cfg={amount:[0,100,50],gain:[-72,6,0]};
  let timing='stretch', timer=0, job=null, phase='empty', failure='', audio=null, gainNode=null, playing=null, generation=0, playIntent=0, raf=0;
  const safeMsg=e=>e instanceof Error?e.message:'Could not read the file.';
  const duration=c=>c.duration.toFixed(c.duration<10?2:1)+' s';
  const fx={ab:'A shaped by B',ba:'B shaped by A'};
  function state(next,msg) {
    phase=unit.dataset.state=next;
    if(live.textContent!==msg) live.textContent=msg;
    refresh();
  }
  function refresh() {
    for(const id of channels) {
      const s=slots[id],c=s.clip,inp=source(id),isPlaying=playing?.id===id;
      s.el.classList.toggle('mi-loaded',!!c);
      const play=action('play-'+id),sk=(isPlaying?'stop':'play')+(inp?'-source':'-result');
      play.dataset.skin=sk;play.disabled=!c;play.setAttribute('aria-label',(isPlaying?'Stop ':'Play ')+name[id]);play.title=play.getAttribute('aria-label');
      if(inp) {
        const load=action('load-'+id);
        load.dataset.skin=c?'replace':'load';load.setAttribute('aria-label',(c?'Replace ':'Load ')+name[id]);load.title=load.getAttribute('aria-label');
        action('clear-'+id).disabled=!c&&!s.loading;
        s.title.textContent=s.loading?.name||c?.name||'No sample';s.title.title=s.title.textContent;
        s.detail.textContent=s.loading?'Reading file…':c?duration(c)+' · 48 kHz':'Load a sample';
        s.prompt.textContent=s.loading?'Reading…':c?'':'Drop a file or click to choose';
      } else {
        action('save-'+id).disabled=!c;s.tube.draggable=!!c;s.tube.title=c?'Drag the WAV to a compatible destination, or use Save WAV.':'';
        const busy=phase==='queued'||phase==='rendering';
        s.detail.textContent=c?duration(c)+' · '+fx[id]:busy?fx[id]:'Waiting for both sources';
        if(phase==='error') s.detail.textContent='No current result';
        s.prompt.textContent=c?'':busy?'Rendering…':phase==='error'?'No current result':'No result yet';
      }
      draw(id);
    }
    for(const t of ['loop','stretch'])action(t).setAttribute('aria-pressed',String(t===timing));
  }
  // Draw only measured envelopes from the decoded recordings. Empty tubes stay empty.
  function draw(id) {
    const s=slots[id],c=s.canvas,r=c.getBoundingClientRect();
    const dpr=Math.min(window.devicePixelRatio||1,2),w=Math.round(r.width*dpr),h=Math.round(r.height*dpr);
    if(!w||!h)return;
    const cols=Math.max(1,Math.min(w,1200));
    if(c.width===w&&c.height===h&&s.peaksFor===s.clip)return;
    c.width=w;c.height=h;s.peaksFor=s.clip;
    const ctx=c.getContext('2d');if(!s.clip||!ctx)return;
    const [left,right]=s.clip.channels,frames=s.clip.frames;
    const stride=frames/cols,lo=new Float32Array(cols),hi=new Float32Array(cols);
    let peak=.0001;
    for(let i=0;i<cols;i++){
      let bottom=1,top=-1;const first=Math.min(frames-1,Math.floor(i*stride)),last=Math.min(frames,Math.max(first+1,Math.floor((i+1)*stride)));
      for(let j=first;j<last;j++){bottom=Math.min(bottom,left[j],right[j]);top=Math.max(top,left[j],right[j]);}
      lo[i]=Math.min(0,bottom);hi[i]=Math.max(0,top);peak=Math.max(peak,-lo[i],hi[i]);
    }
    const scale=.41*h/Math.max(.18,peak),mid=h*.502;
    ctx.beginPath();
    for(let i=0;i<cols;i++){const t=i/(cols-1||1),x=t*w,curve=1-.065*(2*t-1)**2;ctx[i?'lineTo':'moveTo'](x,mid-hi[i]*scale*curve);}
    for(let i=cols-1;i>=0;i--){const t=i/(cols-1||1);ctx.lineTo(t*w,mid-lo[i]*scale*(1-.065*(2*t-1)**2));}
    ctx.closePath();ctx.shadowBlur=3*dpr;ctx.shadowColor='#88c88a';ctx.fillStyle=source(id)?'#a8d19b':'#b7dca3';ctx.fill();ctx.shadowBlur=0;ctx.lineWidth=.85*dpr;ctx.strokeStyle='#c1deb0';ctx.stroke();
  }
  const resize=new ResizeObserver(()=>channels.forEach(draw));
  for (const id of channels)resize.observe(slots[id].tube);
  function stop(){
    ++playIntent;cancelAnimationFrame(raf);
    if(!playing)return;const p=playing;playing=null;p.src.onended=null;
    try{p.src.stop();}catch{}p.src.disconnect();slots[p.id].cursor.hidden=true;refresh();
  }
  function volume(){if(gainNode)gainNode.gain.setTargetAtTime(values.gain<=-72?0:10**(values.gain/20),audio.currentTime,.015);}
  async function audition(id) {
    const c=slots[id].clip, same=playing?.id===id;stop();if(!c||same)return;
    const intent=playIntent;
    try{
      const C=window.AudioContext||window.webkitAudioContext;if(!C)throw new Error('Audio playback is not available in this browser.');
      if(!audio||audio.state==='closed'){audio=new C();gainNode=audio.createGain();gainNode.connect(audio.destination);}
      await audio.resume();if(intent!==playIntent||slots[id].clip!==c)return;
      const src=audio.createBufferSource();src.buffer=makeBuffer(audio,c);src.connect(gainNode);volume();
      const p=playing={id,src,start:audio.currentTime};src.onended=()=>{if(playing===p)stop();};src.start();refresh();
      const cursor=slots[id].cursor;cursor.hidden=false;
      const width=Math.max(1,Math.round(cursor.getBoundingClientRect().width*(devicePixelRatio||1))),height=Math.max(1,Math.round(cursor.getBoundingClientRect().height*(devicePixelRatio||1)));
      cursor.width=width;cursor.height=height;const pen=cursor.getContext('2d');
      const tick=()=>{if(playing!==p)return;pen.clearRect(0,0,width,height);pen.fillStyle='#d3edc5';pen.fillRect(Math.min(width-1,width*(audio.currentTime-p.start)/c.duration),0,Math.max(1,devicePixelRatio||1),height);raf=requestAnimationFrame(tick);};tick();
    }catch(e){if(intent===playIntent)live.textContent=safeMsg(e);}
  }
  const exportURL={};
  function expireExports(){for(const k of Object.keys(exportURL)){URL.revokeObjectURL(exportURL[k]);delete exportURL[k];}}
  function getExport(id){if(!slots[id].clip)return null;if(!exportURL[id])exportURL[id]=URL.createObjectURL(wavBlob(slots[id].clip));return exportURL[id];}
  const outName=id=>'Morph-'+(id==='ab'?'A-to-B':'B-to-A')+'.wav';
  function invalidate(){
    if(playing&&!source(playing.id))stop();
    clearTimeout(timer);job?.abort();job=null;generation++;expireExports();
    slots.ab.clip=null;slots.ba.clip=null;
  }
  function schedule(){
    invalidate();
    if(slots.a.loading||slots.b.loading){state('reading','Reading local audio…');return;}
    if(failure){state('error',failure);return;}
    if(!slots.a.clip||!slots.b.clip){state('empty',!slots.a.clip&&!slots.b.clip?'Load a sample into A and another into B.':'Load source '+(!slots.a.clip?'A':'B')+' to hear both directions.');return;}
    state('queued','Preparing both directions…');
    const serial=generation;
    timer=setTimeout(async()=>{
      if(serial!==generation)return;
      const controller=job=new AbortController();state('rendering','Rendering both directions…');
      try{
        const out=await renderPair(slots.a.clip,slots.b.clip,{amount:values.amount/100,timing,signal:controller.signal});
        if(serial!==generation)return;slots.ab.clip=out.ab;slots.ba.clip=out.ba;
        state('ready','Both results are ready. Play a direction or save its WAV.');
      }catch(e){if(serial===generation&&e?.name!=='AbortError')state('error',safeMsg(e));}
      finally{if(controller===job)job=null;}
    },150);
  }
  async function load(id,file){
    if(!file)return;
    const s=slots[id];s.loading?.controller.abort();if(playing?.id===id)stop();
    s.clip=null;failure='';const controller=new AbortController(),pending=s.loading={name:file.name,controller};schedule();
    try{const c=await decodeFile(file,{signal:controller.signal});if(s.loading!==pending)return;s.clip=c;}
    catch(e){if(s.loading!==pending)return;if(e?.name!=='AbortError')failure=safeMsg(e);}
    finally{if(s.loading===pending){s.loading=null;schedule();}}
  }
  function clearSlot(id){const s=slots[id];if(playing?.id===id)stop();s.loading?.controller.abort();s.loading=null;s.file.value='';s.clip=null;failure='';schedule();}
  function setDial(id,v){
    const [min,max]=cfg[id];v=values[id]=Math.max(min,Math.min(max,Math.round(v*10)/10));
    const el=one('[data-dial="'+id+'"]'),pose=Math.round((v-min)/(max-min)*80);
    el.dataset.pose=String(pose);
    const label=id==='amount'?(Number.isInteger(v)?v:v.toFixed(1))+'%':v<=-72?'−∞ dB':(v>0?'+':'')+v.toFixed(1)+' dB';
    el.setAttribute('aria-valuenow',String(v));el.setAttribute('aria-valuetext',label);one('[data-readout="'+id+'"]').textContent=label;
  }
  for(const id of Object.keys(cfg)){
    const el=one('[data-dial="'+id+'"]'),[min,max,initial]=cfg[id];setDial(id,initial);let gesture=null;
    function change(next){const old=values[id];setDial(id,next);if(old!==values[id]){if(id==='gain')volume();else schedule();}}
    el.addEventListener('keydown',e=>{const step=e.shiftKey?.1:1;
      const next={ArrowUp:values[id]+step,ArrowRight:values[id]+step,ArrowDown:values[id]-step,ArrowLeft:values[id]-step,Home:min,End:max,PageUp:values[id]+10,PageDown:values[id]-10};
      if(e.key in next){e.preventDefault();change(next[e.key]);}
    });
    el.addEventListener('pointerdown',e=>{if(e.button!==0)return;el.focus({preventScroll:true});gesture={id:e.pointerId,y:e.clientY,v:values[id]};el.setPointerCapture(e.pointerId);});
    el.addEventListener('pointermove',e=>{if(!gesture||gesture.id!==e.pointerId)return;change(gesture.v+(gesture.y-e.clientY)*(max-min)/(e.shiftKey?1550:160));});
    el.addEventListener('lostpointercapture',()=>{gesture=null;});
    el.addEventListener('dblclick',()=>change(initial));
  }
  for(const id of ['a','b']){
    const s=slots[id];s.file.addEventListener('change',()=>{const f=s.file.files[0];s.file.value='';load(id,f);});
    const choose=()=>s.file.click();
    action('browse-'+id).addEventListener('click',choose);action('load-'+id).addEventListener('click',choose);
    action('clear-'+id).addEventListener('click',()=>clearSlot(id));
    s.el.addEventListener('dragover',e=>{if(!Array.from(e.dataTransfer?.types||[]).includes('Files'))return;e.preventDefault();e.dataTransfer.dropEffect='copy';s.el.classList.add('mi-drop');});
    s.el.addEventListener('dragleave',e=>{if(!s.el.contains(e.relatedTarget))s.el.classList.remove('mi-drop');});
    s.el.addEventListener('drop',e=>{e.preventDefault();s.el.classList.remove('mi-drop');if(e.dataTransfer.files.length===1)load(id,e.dataTransfer.files[0]);else live.textContent='Drop one file into each source.';});
  }
  for(const id of ['ab','ba']){
    action('save-'+id).addEventListener('click',()=>{const url=getExport(id);if(!url)return;const a=document.createElement('a');a.href=url;a.download=outName(id);document.body.appendChild(a);a.click();a.remove();});
    slots[id].tube.addEventListener('dragstart',e=>{const url=getExport(id);if(!url){e.preventDefault();return;}e.dataTransfer.effectAllowed='copy';e.dataTransfer.setData('DownloadURL','audio/wav:'+outName(id)+':'+url);});
  }
  for(const id of channels)action('play-'+id).addEventListener('click',()=>audition(id));
  for(const t of ['stretch','loop'])action(t).addEventListener('click',()=>{if(t!==timing){timing=t;schedule();}});
  action('about').addEventListener('click',()=>{dialog.showModal();action('close').focus({preventScroll:true});});
  action('close').addEventListener('click',()=>dialog.close());
  dialog.addEventListener('close',()=>action('about').focus({preventScroll:true}));
  document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='hidden')stop();});
  for(const event of ['dragover','drop'])window.addEventListener(event,e=>{
    if(Array.from(e.dataTransfer?.types||[]).includes('Files'))e.preventDefault();
  });
  window.addEventListener('pagehide',e=>{
    stop();invalidate();
    for(const id of ['a','b']){
      const s=slots[id];s.loading?.controller.abort();s.loading=null;s.file.value='';s.clip=null;
    }
    failure='';if(!e.persisted)resize.disconnect();
    const ctx=audio;audio=null;gainNode=null;if(ctx&&ctx.state!=='closed')ctx.close().catch(()=>{});
    state('empty','Load a sample into A and another into B.');
  });
  state('empty','Load a sample into A and another into B.');
}
