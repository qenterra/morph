let hlsLibrary = null;
const loadHls = () => hlsLibrary ||= import('./vendor/hls-light-1-7-5.mjs')
  .then(module => module.default)
  .catch(error => { hlsLibrary = null; throw error; });

// A comparison is an audio-only HLS stream of a published example.
// The only public identifiers accepted here are Mux playback IDs.
const streamURL = id => typeof id === 'string' && /^[A-Za-z0-9_-]{10,128}$/.test(id)
  ? 'https://stream.mux.com/' + id + '.m3u8' : null;
const clock = seconds => {
  const total = Math.max(0, Math.floor(Number.isFinite(seconds) ? seconds : 0));
  return Math.floor(total / 60) + ':' + String(total % 60).padStart(2, '0');
};
const el = (tag, cls, content) => {
  const node = document.createElement(tag);
  if (cls) node.className = cls;
  if (content) node.textContent = content;
  return node;
};
const icon = () => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('viewBox', '0 0 20 20');
  svg.setAttribute('aria-hidden', 'true');
  const shape = document.createElementNS('http://www.w3.org/2000/svg', 'path');
  svg.append(shape);
  return {svg, shape};
};
const shapes = {
  play: 'M7 4.5 15 10l-8 5.5V4.5Z',
  pause: 'M7 5v10M13 5v10',
  cancel: 'M6.5 6.5h7v7h-7z',
};
function waveform(peaks, index) {
  const ns = 'http://www.w3.org/2000/svg';
  const make = tag => document.createElementNS(ns,tag);
  const svg = make('svg');
  svg.setAttribute('class','comparison-wave');
  svg.setAttribute('viewBox','0 0 192 32');
  svg.setAttribute('preserveAspectRatio','none');
  svg.setAttribute('aria-hidden','true');
  // Plot the original, coarse level measurements without inventing detail.
  // Connecting the 96 bins preserves their shared gain reference and silence.
  const outline = [];
  for (let i=0;i<96;i++) {
    const x = i * 192/95, h = 14.4 * peaks[i]/31;
    outline.push((i?'L':'M')+x.toFixed(2)+' '+(16-h).toFixed(2));
  }
  for (let i=95;i>=0;i--) {
    const x = i * 192/95, h = 14.4 * peaks[i]/31;
    outline.push('L'+x.toFixed(2)+' '+(16+h).toFixed(2));
  }
  const path = outline.join('')+'Z';
  const defs = make('defs'), mask = make('clipPath'), rect = make('rect');
  const id = 'comparison-wave-progress-'+index;
  mask.setAttribute('id',id);
  rect.setAttribute('width','0');
  rect.setAttribute('height','32');
  mask.append(rect);defs.append(mask);
  const base = make('path'), played = make('path');
  base.setAttribute('d',path);
  base.setAttribute('class','comparison-wave-base');
  played.setAttribute('d',path);
  played.setAttribute('class','comparison-wave-played');
  played.setAttribute('clip-path','url(#'+id+')');
  const cursor = make('line');
  for(const [key,value] of Object.entries({x1:'0',x2:'0',y1:'1',y2:'31',visibility:'hidden',class:'comparison-wave-cursor'}))
    cursor.setAttribute(key,value);
  svg.append(defs,base,played,cursor);
  return {svg,rect,cursor};
}


export function mountComparisons(host, groups) {
  if (!(host instanceof HTMLElement) || !Array.isArray(groups) || groups.length !== 2) return;
  const clean = groups.map(group => ({
    title: String(group.title || '').trim(),
    description: String(group.description || '').trim(),
    samples: Array.isArray(group.samples) ? group.samples.map(sample => ({
      label: String(sample.label || '').trim(),
      url: streamURL(sample.playbackId),
      duration: Number.isFinite(sample.duration) && sample.duration > 0 ? sample.duration : null,
      peaks: Array.isArray(sample.peaks) && sample.peaks.length === 96 &&
        sample.peaks.every(value => Number.isInteger(value) && value >= 0 && value <= 31)
        ? sample.peaks : null,
    })) : [],
  }));
  if (clean.some(group => !group.title || group.samples.length !== 3 ||
    group.samples.some(sample => !sample.label || !sample.url || !sample.peaks))) return;
  if (new Set(clean.flatMap(group => group.samples.map(sample => sample.url))).size !== 6) return;

  host.replaceChildren();
  host.classList.add('product-comparisons','product-wrap');
  const heading = el('h2','', 'Listen to Morph');
  heading.id = 'morph-comparisons-title';
  host.setAttribute('aria-labelledby',heading.id);
  const top = el('div','comparisons-header');
  top.append(heading, el('p','', 'Play the sources, then the result.'));
  host.append(top);
  const rows = el('div','comparisons-rows');
  const clips = [];
  let session = null;
  let status = null;
  let error = null;

  function report(message = '', failed = false) {
    status.textContent = message;
    error.textContent = failed ? message : '';
  }
  function paint() {
    for (const clip of clips) {
      const current = session?.clip === clip ? session : null;
      const state = current?.state || 'idle';
      const loading = state === 'loading';
      const buffering = state === 'buffering';
      const playing = state === 'playing' || buffering;
      const selected = Boolean(current);
      const duration = current && Number.isFinite(current.media.duration) && current.media.duration > 0
        ? current.media.duration : clip.duration;
      const elapsed = current && Number.isFinite(current.media.currentTime)
        ? current.media.currentTime : 0;
      if (current && duration) clip.duration = duration;
      clip.button.classList.toggle('is-selected', selected);
      clip.button.dataset.state = state;
      clip.button.setAttribute('aria-pressed', String(playing));
      clip.button.setAttribute('aria-busy', String(loading || buffering));
      const verb = loading ? 'Cancel loading ' : playing ? 'Pause ' : state === 'ended' ? 'Replay ' : 'Play ';
      clip.button.setAttribute('aria-label',verb + clip.title + ', ' + clip.label);
      clip.shape.setAttribute('d', loading ? shapes.cancel : playing ? shapes.pause : shapes.play);
      clip.time.textContent = loading ? 'Loading…' : buffering ? 'Buffering…'
        : selected ? clock(elapsed) + ' / ' + (duration ? clock(duration) : '–:––')
        : duration ? clock(duration) : '–:––';
      const fraction = selected && duration ? Math.min(1, Math.max(0,elapsed / duration)) : 0;
      const position = (192*fraction).toFixed(2);
      clip.wave.rect.setAttribute('width',position);
      clip.wave.cursor.setAttribute('x1',position);
      clip.wave.cursor.setAttribute('x2',position);
      clip.wave.cursor.setAttribute('visibility',selected&&!loading?'visible':'hidden');
      const seekable = Boolean(current && duration && !loading && current.media.readyState >= 1);
      clip.seek.hidden = !seekable;
      clip.seek.disabled = !seekable;
      if (seekable) {
        clip.seek.max = String(duration);
        clip.seek.value = String(Math.min(elapsed,duration));
        clip.seek.setAttribute('aria-valuetext',clock(elapsed)+' of '+clock(duration));
      }
    }
  }
  function clearTimer(s) {
    if (s?.timer) clearTimeout(s.timer);
    if (s) s.timer = null;
  }
  function release() {
    const s = session;
    if (!s) return;
    session = null; // Ignore media events caused by teardown.
    clearTimer(s);
    s.media.pause();
    s.hls?.destroy();
    s.media.removeAttribute('src');
    s.media.load();
    s.media.remove();
  }
  function fail(s, message = 'Could not play this example. Try again.') {
    if (session !== s) return;
    release();
    paint();
    report(message, true);
  }
  function waitForPlayback(s) {
    clearTimer(s);
    s.timer = window.setTimeout(() => fail(s, 'The stream is taking too long. Try again.'), 20000);
  }
  function play(s) {
    if (session !== s) return;
    waitForPlayback(s);
    const attempt = s.media.play();
    if (attempt) attempt.catch(err => {
      if (session === s && s.state !== 'paused' && err?.name !== 'AbortError')
        fail(s, 'Playback could not start. Press Play again.');
    });
  }
  function paused(s) {
    if (session !== s) return;
    clearTimer(s);
    s.state = 'paused';
    s.media.pause();
    s.hls?.stopLoad();
    report('Paused ' + s.clip.title + ', ' + s.clip.label + '.');
    paint();
  }
  function playbackStart() {
    document.dispatchEvent(new CustomEvent('morph:playback-start', {detail:{kind:'demo'}}));
  }
  function resume(s) {
    if (session !== s) return;
    playbackStart();
    s.state = 'buffering';
    report('Loading ' + s.clip.title + ', ' + s.clip.label + '.');
    paint();
    s.hls?.startLoad(s.media.currentTime);
    play(s);
  }

  async function start(clip) {
    release();
    playbackStart();
    const media = document.createElement('audio');
    media.hidden = true;
    media.controls = false;
    media.preload = 'none';
    media.disableRemotePlayback = true;
    media.crossOrigin = 'anonymous';
    media.setAttribute('playsinline','');
    host.append(media);
    const s = {clip, media, hls:null, timer:null, state:'loading'};
    session = s;
    report('Loading ' + clip.title + ', ' + clip.label + '.');
    paint();

    media.addEventListener('playing', () => {
      if (session !== s) return;
      clearTimer(s);
      s.state = 'playing';
      report('Playing ' + clip.title + ', ' + clip.label + '.');
      paint();
    });
    media.addEventListener('waiting', () => {
      if (session !== s || s.state !== 'playing') return;
      s.state = 'buffering';
      waitForPlayback(s);
      report('Buffering ' + clip.title + ', ' + clip.label + '.');
      paint();
    });
    for (const event of ['timeupdate','durationchange','loadedmetadata'])
      media.addEventListener(event,() => { if (session === s) paint(); });
    media.addEventListener('ended', () => {
      if (session !== s) return;
      clearTimer(s);
      s.state = 'ended';
      s.hls?.stopLoad();
      report('Finished ' + clip.title + ', ' + clip.label + '.');
      paint();
    });
    media.addEventListener('error', () => fail(s));

    // Prefer native HLS on Apple WebKit. Chromium may advertise native
    // HLS but fail to decode audio-only TS playback, so prefer MSE there.
    // No Mux SDK, analytics, CMCD or remote scripts.
    const nativeHls = Boolean(media.canPlayType('application/vnd.apple.mpegurl') ||
      media.canPlayType('application/x-mpegURL'));
    const ua = navigator.userAgent;
    const appleWebKit = /iPhone|iPad|iPod/.test(ua) ||
      (/AppleWebKit/.test(ua) && !/Chrome|Chromium|CriOS|Edg|OPR|Android|FxiOS/.test(ua));
    const native = () => {media.src = clip.url;play(s);};
    if (nativeHls && appleWebKit) native();
    else {
      try {
        waitForPlayback(s);
        const Hls = await loadHls();
        if (session !== s) return;
        if (!Hls.isSupported()) {
          if (nativeHls) native();
          else fail(s, 'This browser cannot play HLS streams. Try Safari or a recent Chromium browser.');
          return;
        }
        s.hls = new Hls({
          enableWorker: false,
          lowLatencyMode: false,
          startFragPrefetch: false,
          maxBufferLength: 10,
          maxMaxBufferLength: 20,
          backBufferLength: 0,
          debug: false,
          xhrSetup(xhr, url) {
            const endpoint = new URL(url);
            const approved = endpoint.hostname === 'stream.mux.com' ||
              endpoint.hostname.endsWith('.edgemv.mux.com');
            if (endpoint.protocol !== 'https:' || !approved)
              throw new Error('Unapproved stream host.');
            xhr.withCredentials = false;
          },
        });
        s.hls.on(Hls.Events.MEDIA_ATTACHED, () => {
          if (session === s) s.hls.loadSource(clip.url);
        });
        s.hls.on(Hls.Events.MANIFEST_PARSED, () => { if (session === s) play(s); });
        s.hls.on(Hls.Events.ERROR, (_event, data) => {
          if (data.fatal) fail(s);
        });
        waitForPlayback(s);
        s.hls.attachMedia(media);
      } catch { fail(s); }
    }
  }
  function toggle(clip) {
    const s = session;
    if (s?.clip === clip) {
      if (s.state === 'loading') {
        release();
        paint();
        report('Loading cancelled.');
      } else if (s.state === 'playing' || s.state === 'buffering') paused(s);
      else if (s.state === 'paused') resume(s);
      else void start(clip);
    } else void start(clip);
  }
  for (const group of clean) {
    const row = el('div','comparison-row');
    const intro = el('div','comparison-intro');
    intro.append(el('h3','comparison-name',group.title));
    if (group.description) intro.append(el('p','comparison-description',group.description));
    row.append(intro);
    const buttons = el('div','comparison-clips');
    for (const [index,sample] of group.samples.entries()) {
      const button = el('button','comparison-clip');
      button.type = 'button';
      if (index === 2) button.classList.add('comparison-result');
      const {svg,shape} = icon();
      const visual = el('span','comparison-icon');
      visual.append(svg);
      const label = el('span','comparison-label',sample.label);
      const time = el('span','comparison-time');
      time.setAttribute('aria-hidden','true');
      const text = el('span','comparison-text');
      text.append(label,time);
      const wave = waveform(sample.peaks,clips.length);
      const content = el('span','comparison-content');
      content.append(text,wave.svg);
      button.append(visual,content);
      const seek = el('input','comparison-seek');
      seek.type = 'range';
      seek.min = '0';
      seek.max = String(sample.duration || 1);
      seek.step = '0.05';
      seek.value = '0';
      seek.hidden = true;
      seek.disabled = true;
      seek.setAttribute('aria-label','Seek '+group.title+', '+sample.label);
      const card = el('div','comparison-card');
      card.append(button,seek);
      const clip = {...sample,title:group.title,button,shape,time,wave,seek};
      clips.push(clip);
      function seekTo(value) {
        const s = session;
        if (s?.clip !== clip || seek.disabled || !Number.isFinite(s.media.duration)) return;
        try {
          s.media.currentTime = Math.min(s.media.duration,Math.max(0,value));
          paint();
        } catch { report('Seeking is not available in this stream.'); }
      }
      seek.addEventListener('input',()=>seekTo(Number(seek.value)));
      seek.addEventListener('keydown',event=>{
        const s=session;
        if (s?.clip!==clip || seek.disabled) return;
        const sign = ['ArrowRight','ArrowUp'].includes(event.key) ? 1 :
          ['ArrowLeft','ArrowDown'].includes(event.key) ? -1 : 0;
        if (!sign) return;
        event.preventDefault();
        seekTo(s.media.currentTime + sign*(event.shiftKey ? 5 : 1));
      });
      button.addEventListener('click',() => toggle(clip));
      buttons.append(card);
    }
    row.append(buttons);
    rows.append(row);
  }
  host.append(rows);
  const footer = el('div','comparison-footer');
  footer.append(
    el('p','comparison-credit','Source sounds: Dropgun Samples.'),
    el('p','comparison-locality','Examples stream via Mux.')
  );
  host.append(footer);
  status = el('p','comparison-sr');
  status.setAttribute('role','status');
  status.setAttribute('aria-live','polite');
  error = el('p','comparison-error');
  host.append(status,error);

  // Mutual exclusion across the two playback surfaces, without inspecting
  // or transmitting the user's local recordings.
  const onInstrumentPlay = event => {
    if (event.detail?.kind === 'local' && session) {
      release();
      paint();
      report('Example stopped.');
    }
  };
  document.addEventListener('morph:playback-start', onInstrumentPlay);
  const onPagehide = () => {
    if (!session) return;
    release();
    paint();
    report('');
  };
  const onVisibility = () => { if (document.hidden) onPagehide(); };
  document.addEventListener('visibilitychange',onVisibility);
  window.addEventListener('pagehide',onPagehide);
  paint();
  return () => {
    release();
    document.removeEventListener('morph:playback-start',onInstrumentPlay);
    document.removeEventListener('visibilitychange',onVisibility);
    window.removeEventListener('pagehide',onPagehide);
    host.replaceChildren();
  };
}
