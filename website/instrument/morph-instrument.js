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
      (input?'<strong class="mi-id">'+key+'</strong><span class="mi-file-name"></span>':'<strong>'+arrow[id]+'</strong>')+
      '</div><div class="mi-detail" id="mi-detail-'+id+'"></div><'+(input?'button type="button"':'div')+
      ' class="mi-tube" '+(input?'data-action="browse-'+id+'" aria-label="Choose or replace source '+key+'" aria-describedby="mi-detail-'+id+'"':'role="img" aria-label="'+name[id]+' waveform"')+
      '><canvas aria-hidden="true"></canvas>'+(input?'':'<canvas class="mi-afterglow" hidden aria-hidden="true"></canvas>')+'<canvas class="mi-cursor" hidden aria-hidden="true"></canvas><span class="mi-pilot" aria-hidden="true"></span><span class="mi-glass" aria-hidden="true"></span><span class="mi-prompt" aria-hidden="true"></span></'+(input?'button':'div')+
      '><div class="mi-tray">'+cap('play-'+id,input?'play-source':'play-result','Play '+name[id])+
      (input?cap('load-'+id,'load','Load '+name[id])+cap('clear-'+id,'clear','Clear '+name[id]):'<span class="mi-drag-hint" hidden>Drag waveform</span>'+cap('save-'+id,'save-wav','Save '+name[id]+' as WAV'))+
      '</div>'+(input?'<input type="file" data-file="'+id+'" accept="audio/*,.wav,.wave,.aif,.aiff,.flac,.mp3,.ogg,.m4a" hidden>':'')+'</section>';
  }
  function dial(id,label,min,max,value,tip) {
    return '<div class="mi-knob-group mi-'+id+'"><div role="slider" tabindex="0" aria-label="'+label+'" aria-valuemin="'+min+'" aria-valuemax="'+max+'" aria-valuenow="'+value+'" aria-orientation="vertical" title="'+tip+'" class="mi-dial" data-dial="'+id+'"></div><div class="mi-readout"><span>'+label+'</span><b data-readout="'+id+'"></b></div></div>';
  }
  host.innerHTML='<div class="morph-unit" data-state="empty" role="region" aria-label="Morph audio instrument">'+
    '<div class="mi-front"><header class="mi-top"><img class="mi-badge" src="'+new URL('./assets/badge.webp',import.meta.url)+'" alt="QenTerra MORPH"></header>'+
    '<div class="mi-row mi-sources">'+strip('a')+strip('b')+'</div><div class="mi-rail"><div class="mi-guide" role="group" aria-label="Guide timing"><span>Guide</span><div>'+cap('stretch','stretch','Stretch guide to source length')+cap('loop','loop','Loop guide at original speed')+'</div></div>'+
    dial('amount','Morph',0,100,50,'Morph amount. Drag up or down. Arrow keys adjust; double-click to reset.')+
    dial('gain','Output',-72,6,0,'Preview volume only. Drag up or down. Double-click to reset.')+
    '</div><div class="mi-row mi-results">'+strip('ab')+strip('ba')+'</div><footer class="mi-status"><i aria-hidden="true"></i><span role="status" aria-live="polite"></span></footer></div></div>';
  const one=s=>host.querySelector(s), action=k=>one('[data-action="'+k+'"]');
  const unit=one('.morph-unit'), live=one('[role="status"]');
  const slots=Object.fromEntries(channels.map(id=>{
    const el=one('[data-strip="'+id+'"]'),q=s=>el.querySelector(s);
    return [id,{el,file:q('input'),title:q('.mi-file-name'),detail:q('.mi-detail'),tube:q('.mi-tube'),prompt:q('.mi-prompt'),canvas:q('canvas'),cursor:q('.mi-cursor'),dragHint:q('.mi-drag-hint'),clip:null,loading:null,failure:null,peaks:null,painted:null,afterglow:q('.mi-afterglow'),fade:null}];
  }));
  const values={amount:50,gain:0}, cfg={amount:[0,100,50],gain:[-72,6,0]};
  let timing='stretch', timer=0, job=null, phase='empty', statusMessage='', audio=null, gainNode=null, playing=null, generation=0, playIntent=0, raf=0;
  const safeMsg=e=>e instanceof Error?e.message:'Could not read the file.';
  const duration=c=>c.duration<60?c.duration.toFixed(c.duration<10?2:1)+' s':Math.floor(c.duration/60)+':'+String(Math.floor(c.duration)%60).padStart(2,'0');
  const rateText=r=>(r/1000).toFixed(r%1000?1:0)+' kHz';
  const channelText=n=>n===1?'Mono':'Stereo';
  function sourceDetail(c){
    const m=c.sourceInfo||{},fields=[duration(c)];
    if(m.sourceRate)fields.push(rateText(m.sourceRate));
    if(m.sourceChannels)fields.push(channelText(m.sourceChannels));
    if(m.format)fields.push(m.format);
    if(!m.sourceRate&&m.decodedRate)fields.push('Decoded '+rateText(m.decodedRate));
    if(!m.sourceChannels&&m.decodedChannels)fields.push(channelText(m.decodedChannels));
    return fields.join('  ·  ');
  }
  const motion=window.matchMedia('(prefers-reduced-motion: reduce)');
  const fx={ab:'A shaped by B',ba:'B shaped by A'};
  function state(next,msg) {
    phase=unit.dataset.state=next;statusMessage=msg;
    refresh();
  }
  function refresh() {
    for(const id of channels) {
      const s=slots[id],c=s.clip,inp=source(id),isPlaying=playing?.id===id;
      s.el.classList.toggle('mi-loaded',!!c);s.el.classList.toggle('mi-loading',!!s.loading);
      const play=action('play-'+id),sk=(isPlaying?'stop':'play')+(inp?'-source':'-result');
      play.dataset.skin=sk;play.disabled=!c;play.setAttribute('aria-label',(isPlaying?'Stop ':'Play ')+name[id]);play.title=play.getAttribute('aria-label');
      if(inp) {
        const load=action('load-'+id);
        load.dataset.skin=c?'replace':'load';load.setAttribute('aria-label',(c?'Replace ':'Load ')+name[id]);load.title=load.getAttribute('aria-label');
        action('clear-'+id).disabled=!c&&!s.loading&&!s.failure;
        s.el.classList.toggle('mi-input-error',!!s.failure);
        load.setAttribute('aria-describedby',s.detail.id);
        s.tube.setAttribute('aria-invalid',String(!!s.failure));
        s.title.textContent=s.loading?.name||c?.name||s.failure?.name||'No sample';s.title.title=s.title.textContent;
        s.detail.textContent=s.loading?'':c?sourceDetail(c):s.failure?s.failure.message:'';
        s.detail.title=s.detail.textContent;
        s.prompt.textContent=s.loading?'Reading file...':c?'':s.failure?s.failure.hint:'Drop a file or click to choose one';
      } else {
        const updating=!c&&!!s.peaks;
        s.el.classList.toggle('mi-updating',updating);
        s.tube.setAttribute('aria-label',name[id]+(updating?' previous waveform, updating':' waveform'));
        action('save-'+id).disabled=!c;s.tube.draggable=!!c;s.tube.title=c?'Drag the WAV to a compatible destination, or use Save WAV.':'';
        s.detail.textContent=c?duration(c)+'  ·  '+fx[id]:updating?'Previous result':phase==='error'?'No current result':fx[id];
        s.prompt.textContent=c||updating?'':phase==='rendering'?'Rendering...':phase==='queued'?'Queued':phase==='error'?'No current result':'No result yet';
        s.dragHint.hidden=!c;
      }
      draw(id);
    }
    for(const t of ['loop','stretch'])action(t).setAttribute('aria-pressed',String(t===timing));
    const message=playing&&phase!=='error'&&!(slots.ab.peaks&&!slots.ab.clip)?'Playing '+(source(playing.id)?name[playing.id]:arrow[playing.id]):statusMessage;
    if(live.textContent!==message)live.textContent=message;
  }
  // The release editor's waveFor() stores 320 true stereo min/max bins.
  // crt::signal() resamples these bins, without peak normalization, through
  // the same lens projection as the baked native CRT graticule.
  const bins=320;
  function envelope(clip){
    const [left,right]=clip.channels,frames=clip.frames,lo=new Float32Array(bins),hi=new Float32Array(bins);
    for(let i=0;i<bins;i++){
      const first=Math.floor(i*frames/bins),last=Math.min(frames,Math.max(first+1,Math.floor((i+1)*frames/bins)));
      let minimum=0,maximum=0;
      for(let j=first;j<last;j++){minimum=Math.min(minimum,left[j],right[j]);maximum=Math.max(maximum,left[j],right[j]);}
      lo[i]=minimum;hi[i]=maximum;
    }
    return {lo,hi};
  }
  // Only the small stereo envelope can outlive a render. Audio, export URLs and
  // playback always belong to the current pair, never to the retained picture.
  function setClip(id,clip,keepWaveform=false){
    const s=slots[id];s.clip=clip;
    if(clip||!keepWaveform)s.peaks=clip?envelope(clip):null;
  }
  function project(w,h,x,y){
    return [w*(.5+.447*x*(1-.021*y*y)),h*(.5+.354*y*(1-.086*x*x))];
  }
  function draw(id) {
    const s=slots[id],c=s.canvas,r=c.getBoundingClientRect();
    const dpr=Math.min(window.devicePixelRatio||1,2),w=Math.round(r.width*dpr),h=Math.round(r.height*dpr);
    if(!w||!h)return;
    if(s.painted===s.peaks&&c.width===w&&c.height===h)return;
    s.painted=s.peaks;c.width=w;c.height=h;
    const g=c.getContext('2d');if(!s.peaks||!g)return;
    const cols=Math.max(2,Math.min(740,Math.floor(r.width))),upper=[],lower=[];
    const {lo,hi}=s.peaks;
    for(let i=0;i<cols;i++){
      let low=0,high=0;
      if(cols>bins){
        const p=i*(bins-1)/(cols-1),a=Math.floor(p),b=Math.min(a+1,bins-1),f=p-a;
        low=lo[a]+f*(lo[b]-lo[a]);high=hi[a]+f*(hi[b]-hi[a]);
      }else{
        const a=Math.floor(i*bins/cols),b=Math.min(bins,Math.max(a+1,Math.floor((i+1)*bins/cols)));
        for(let j=a;j<b;j++){low=Math.min(low,lo[j]);high=Math.max(high,hi[j]);}
      }
      const u=2*i/(cols-1)-1;
      lower.push(project(w,h,u,-.94*Math.max(-1,Math.min(0,low))));
      upper.push(project(w,h,u,-.94*Math.max(0,Math.min(1,high))));
    }
    const input=source(id),trace=points=>{g.beginPath();points.forEach((p,i)=>g[i?'lineTo':'moveTo'](...p));};
    g.lineJoin='round';g.lineCap='round';
    g.strokeStyle=input?'rgba(159,223,170,.14)':'rgba(159,223,170,.175)';g.lineWidth=3.2*dpr;
    for(const points of [upper,lower]){trace(points);g.stroke();}
    trace(upper);for(let i=lower.length-1;i>=0;i--)g.lineTo(...lower[i]);g.closePath();
    g.fillStyle=input?'rgba(159,223,170,.29)':'rgba(159,223,170,.34)';g.fill();
    g.strokeStyle=input?'rgba(192,241,198,.96)':'rgba(206,255,208,.96)';g.lineWidth=.94*dpr;
    for(const points of [upper,lower]){trace(points);g.stroke();}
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
    document.dispatchEvent(new CustomEvent('morph:playback-start',{detail:{kind:'local'}}));
    const intent=playIntent;
    try{
      const C=window.AudioContext||window.webkitAudioContext;if(!C)throw new Error('Audio playback is not available in this browser.');
      if(!audio||audio.state==='closed'){audio=new C();gainNode=audio.createGain();gainNode.connect(audio.destination);}
      await audio.resume();if(intent!==playIntent||slots[id].clip!==c)return;
      const src=audio.createBufferSource();src.buffer=makeBuffer(audio,c);src.connect(gainNode);volume();
      const p=playing={id,src,start:audio.currentTime};src.onended=()=>{if(playing===p)stop();};src.start();refresh();
      const cursor=slots[id].cursor;cursor.hidden=motion.matches;
      const tick=()=>{
        if(playing!==p||motion.matches){cursor.hidden=true;return;}
        const r=cursor.getBoundingClientRect(),dpr=Math.min(devicePixelRatio||1,2);
        const width=Math.max(1,Math.round(r.width*dpr)),height=Math.max(1,Math.round(r.height*dpr));
        if(cursor.width!==width||cursor.height!==height){cursor.width=width;cursor.height=height;}
        const pen=cursor.getContext('2d');pen.clearRect(0,0,width,height);
        const u=Math.max(-1,Math.min(1,2*(audio.currentTime-p.start)/c.duration-1));
        pen.beginPath();
        for(let i=0;i<=16;i++){const xy=project(width,height,u,-.9+1.8*i/16);pen[i?'lineTo':'moveTo'](...xy);}
        pen.strokeStyle='rgba(215,246,213,.13)';pen.lineWidth=3.1*dpr;pen.stroke();
        pen.strokeStyle='#d7f6d5';pen.lineWidth=dpr;pen.stroke();
        raf=requestAnimationFrame(tick);
      };
      if(!motion.matches)tick();
    }catch(e){if(intent===playIntent)live.textContent=safeMsg(e);}
  }
  const exportURL={};
  function expireExports(){for(const k of Object.keys(exportURL)){URL.revokeObjectURL(exportURL[k]);delete exportURL[k];}}
  function getExport(id){if(!slots[id].clip)return null;if(!exportURL[id])exportURL[id]=URL.createObjectURL(wavBlob(slots[id].clip));return exportURL[id];}
  const outName=id=>'Morph-'+(id==='ab'?'A-to-B':'B-to-A')+'.wav';
  function clearAfterglow(s){
    if(s.fade){s.fade.onfinish=null;s.fade.cancel();s.fade=null;}
    s.afterglow.hidden=true;
  }
  function replaceResult(id,clip){
    const s=slots[id],layer=s.afterglow;
    if(s.painted&&!s.clip&&!motion.matches&&layer.animate){
      const ctx=layer.getContext('2d');
      if(ctx){
        layer.width=s.canvas.width;layer.height=s.canvas.height;ctx.drawImage(s.canvas,0,0);
        layer.hidden=false;
        s.fade=layer.animate([{opacity:.34},{opacity:0}],{duration:85,easing:'ease-out',fill:'forwards'});
        s.fade.onfinish=()=>clearAfterglow(s);
      }
    }
    setClip(id,clip);
  }
  function clearResults(keepWaveform=false){
    for(const id of ['ab','ba']){clearAfterglow(slots[id]);setClip(id,null,keepWaveform);}
  }
  function invalidate(keepWaveform=false){
    if(playing&&!source(playing.id))stop();
    clearTimeout(timer);job?.abort();job=null;generation++;expireExports();
    clearResults(keepWaveform);
  }
  function schedule(reason='sources'){
    invalidate(reason==='settings');
    if(slots.a.loading||slots.b.loading){state('reading',slots.a.loading&&slots.b.loading?'Reading both samples...':slots.a.loading?'Reading source A...':'Reading source B...');return;}
    const errors=['a','b'].filter(id=>slots[id].failure);
    if(errors.length){state('error',errors.length===1?'Source '+errors[0].toUpperCase()+': '+slots[errors[0]].failure.message:'Both sources could not be loaded. Check each screen and choose new files.');return;}
    if(!slots.a.clip||!slots.b.clip){
      state('empty',slots.a.clip?'A loaded. Add source B.':slots.b.clip?'B loaded. Add source A.':'Load a sample into A and another into B.');return;
    }
    const updating=!!slots.ab.peaks;
    state('queued',updating?'Updating…':'Waiting to render both directions...');
    const serial=generation;
    timer=setTimeout(async()=>{
      if(serial!==generation)return;
      const controller=job=new AbortController();state('rendering',updating?'Updating…':'Rendering both directions...');
      try{
        const out=await renderPair(slots.a.clip,slots.b.clip,{amount:values.amount/100,timing,signal:controller.signal});
        if(serial!==generation)return;replaceResult('ab',out.ab);replaceResult('ba',out.ba);
        state('ready','Ready');
      }catch(e){if(serial===generation&&e?.name!=='AbortError'){clearResults();state('error',safeMsg(e));}}
      finally{if(controller===job)job=null;}
    },150);
  }
  async function load(id,file){
    if(!file)return;
    const s=slots[id];s.loading?.controller.abort();if(playing?.id===id)stop();
    setClip(id,null);s.failure=null;const controller=new AbortController(),pending=s.loading={name:file.name,controller};schedule();
    try{const c=await decodeFile(file,{signal:controller.signal});if(s.loading!==pending)return;setClip(id,c);}
    catch(e){if(s.loading!==pending)return;if(e?.name!=='AbortError')s.failure={name:file.name,message:safeMsg(e),hint:e?.hint||'File not loaded · choose another file'};}
    finally{if(s.loading===pending){s.loading=null;schedule();}}
  }
  function clearSlot(id){const s=slots[id];if(playing?.id===id)stop();s.loading?.controller.abort();s.loading=null;s.file.value='';setClip(id,null);s.failure=null;schedule();}
  function setDial(id,v){
    const [min,max]=cfg[id];v=values[id]=Math.max(min,Math.min(max,Math.round(v*10)/10));
    const el=one('[data-dial="'+id+'"]'),pose=Math.round((v-min)/(max-min)*80);
    el.dataset.pose=String(pose);
    const label=id==='amount'?(Number.isInteger(v)?v:v.toFixed(1))+'%':v<=-72?'−∞ dB':(v>0?'+':'')+v.toFixed(1)+' dB';
    el.setAttribute('aria-valuenow',String(v));el.setAttribute('aria-valuetext',label);one('[data-readout="'+id+'"]').textContent=label;
  }
  for(const id of Object.keys(cfg)){
    const el=one('[data-dial="'+id+'"]'),[min,max,initial]=cfg[id];setDial(id,initial);let gesture=null;
    function change(next){const old=values[id];setDial(id,next);if(old!==values[id]){if(id==='gain')volume();else schedule('settings');}}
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
  for(const t of ['stretch','loop'])action(t).addEventListener('click',()=>{if(t!==timing){timing=t;schedule('settings');}});
  document.addEventListener('morph:playback-start',e=>{if(e.detail?.kind==='demo')stop();});
  document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='hidden')stop();});
  for(const event of ['dragover','drop'])window.addEventListener(event,e=>{
    if(Array.from(e.dataTransfer?.types||[]).includes('Files'))e.preventDefault();
  });
  window.addEventListener('pagehide',e=>{
    stop();invalidate();
    for(const id of ['a','b']){
      const s=slots[id];s.loading?.controller.abort();s.loading=null;s.file.value='';setClip(id,null);s.failure=null;
    }
    if(!e.persisted)resize.disconnect();
    const ctx=audio;audio=null;gainNode=null;if(ctx&&ctx.state!=='closed')ctx.close().catch(()=>{});
    state('empty','Load a sample into A and another into B.');
  });
  state('empty','Load a sample into A and another into B.');
}
