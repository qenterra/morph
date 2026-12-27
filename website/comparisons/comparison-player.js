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
  rect.setAttribute('width','192');
  rect.setAttribute('transform','scale(0 1)');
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


const copy = {
  en: {
    heading: 'Listen to Morph',
    lead: 'Play the sources, then the result.',
    loading: 'Loading…',
    buffering: 'Buffering…',
    cancel: 'Cancel loading ',
    pause: 'Pause ',
    replay: 'Replay ',
    play: 'Play ',
    fail: 'Could not play this example. Try again.',
    timeout: 'The stream is taking too long. Try again.',
    startFail: 'Playback could not start. Press Play again.',
    paused: 'Paused ',
    loadingClip: 'Loading ',
    playing: 'Playing ',
    bufferingClip: 'Buffering ',
    finished: 'Finished ',
    hls: 'This browser cannot play HLS streams. Try Safari or a recent Chromium browser.',
    cancelled: 'Loading cancelled.',
    seek: 'Seek ',
    seekFail: 'Seeking is not available in this stream.',
    credit: 'Source sounds: Dropgun Samples.',
    locality: 'Examples stream via Mux.',
    stopped: 'Example stopped.',
    of: ' of ',
    titles: {'Choir × Vocals': 'Choir × Vocals', 'Cello × Lead': 'Cello × Lead'},
    descriptions: {
      'The vocals’ changing brightness, the choir’s steadier level.': 'The vocals’ changing brightness, the choir’s steadier level.',
      'Follows the lead’s dips without dropping as far.': 'Follows the lead’s dips without dropping as far.'
    },
    labels: {
      'Source A (Choir)': 'Choir',
      'Source B (Vocals)': 'Vocals',
      'Source A (Cello)': 'Cello',
      'Source B (Lead)': 'Lead',
      'Morph result': 'Result'
    }
  },
  ru: {
    heading: 'Послушайте Morph',
    lead: 'Сначала исходники, потом результат.',
    loading: 'Загрузка…',
    buffering: 'Буфер…',
    cancel: 'Отменить загрузку ',
    pause: 'Пауза ',
    replay: 'Повторить ',
    play: 'Слушать ',
    fail: 'Этот пример не запустился. Попробуйте ещё раз.',
    timeout: 'Поток слишком долго отвечает. Попробуйте ещё раз.',
    startFail: 'Воспроизведение не началось. Нажмите Play ещё раз.',
    paused: 'Пауза: ',
    loadingClip: 'Загрузка: ',
    playing: 'Играет: ',
    bufferingClip: 'Буфер: ',
    finished: 'Готово: ',
    hls: 'Этот браузер не играет HLS. Откройте Safari или свежий Chromium.',
    cancelled: 'Загрузка отменена.',
    seek: 'Перемотка: ',
    seekFail: 'В этом потоке нельзя перематывать.',
    credit: 'Исходные звуки: Dropgun Samples.',
    locality: 'Примеры транслируются через Mux.',
    stopped: 'Пример остановлен.',
    of: ' из ',
    titles: {'Choir × Vocals': 'Хор × вокал', 'Cello × Lead': 'Виолончель × лид'},
    descriptions: {
      'The vocals’ changing brightness, the choir’s steadier level.': 'Яркость вокала меняется, уровень хора держится ровнее.',
      'Follows the lead’s dips without dropping as far.': 'Идёт за провалами лида, но не падает так низко.'
    },
    labels: {
      'Source A (Choir)': 'Хор',
      'Source B (Vocals)': 'Вокал',
      'Source A (Cello)': 'Виолончель',
      'Source B (Lead)': 'Лид',
      'Morph result': 'Результат'
    }
  }
};
const pageCopy = () => copy[document.documentElement.lang === 'ru' ? 'ru' : 'en'];
const shown = (table, value) => table[value] || value;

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
  const heading = el('h2','', pageCopy().heading);
  heading.id = 'morph-comparisons-title';
  host.setAttribute('aria-labelledby',heading.id);
  const lead = el('p','', pageCopy().lead);
  const top = el('div','comparisons-header');
  top.append(heading, lead);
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
  function paintClock(clip, current) {
    const media = current?.media;
    if (Number.isFinite(media?.duration) && media.duration > 0) clip.duration = media.duration;
    const duration = clip.duration;
    const elapsed = Number.isFinite(media?.currentTime) ? Math.max(0,media.currentTime) : 0;
    const time = clock(elapsed), total = duration ? clock(duration) : '–:––';
    const text = pageCopy();
    const label = current?.state === 'loading' ? text.loading : current?.state === 'buffering' ? text.buffering
      : current ? time + ' / ' + total : total;
    if (clip.time.textContent !== label) clip.time.textContent = label;
    const fraction = duration ? Math.min(1,elapsed/duration) : 0;
    if (clip.fraction !== fraction) {
      clip.fraction = fraction;
      clip.wave.rect.setAttribute('transform','scale('+fraction+' 1)');
      clip.wave.cursor.setAttribute('transform','translate('+(192*fraction)+' 0)');
    }
    if (!clip.seek.disabled && duration) {
      if (clip.seek.max !== String(duration)) clip.seek.max = String(duration);
      // The control has a 50 ms step; the waveform itself uses the full clock.
      const step = Math.round(Math.min(elapsed,duration) * 20);
      if (clip.seekStep !== step) {
        clip.seek.value = String(Math.min(elapsed,duration));
        clip.seekStep = step;
      }
      const speech = time+pageCopy().of+total;
      if (clip.seek.getAttribute('aria-valuetext') !== speech) clip.seek.setAttribute('aria-valuetext',speech);
    }
  }
  function paintClip(clip, current = null) {
    const state = current?.state || 'idle';
    const loading = state === 'loading', buffering = state === 'buffering';
    const playing = state === 'playing' || buffering;
    clip.button.classList.toggle('is-selected',Boolean(current));
    clip.button.dataset.state = state;
    clip.button.setAttribute('aria-pressed',String(playing));
    clip.button.setAttribute('aria-busy',String(loading || buffering));
    const text = pageCopy();
    const verb = loading ? text.cancel : playing ? text.pause : state === 'ended' ? text.replay : text.play;
    clip.button.setAttribute('aria-label',verb + shown(text.titles, clip.title) + ', ' + shown(text.labels, clip.label));
    clip.shape.setAttribute('d',loading ? shapes.cancel : playing ? shapes.pause : shapes.play);
    clip.wave.cursor.setAttribute('visibility',current && !loading ? 'visible':'hidden');
    const seekable = Boolean(current && (current.media.duration > 0 || clip.duration) && !loading && current.media.readyState >= 1);
    clip.seek.hidden = !seekable; clip.seek.disabled = !seekable;
    if (!seekable) clip.seekStep = null;
    paintClock(clip,current);
  }
  function stopFrames(s) {
    if (s.frame !== null) cancelAnimationFrame(s.frame);
    s.frame = null;
  }
  function startFrames(s) {
    if (session !== s || s.state !== 'playing' || s.media.paused || s.media.seeking ||
        s.media.ended || document.hidden || s.frame !== null) return;
    s.frame = requestAnimationFrame(() => {
      s.frame = null;
      if (session !== s) return;
      paintClock(s.clip,s);
      startFrames(s);
    });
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
    stopFrames(s);
    s.media.pause();
    s.hls?.destroy();
    s.media.removeAttribute('src');
    s.media.load();
    s.media.remove();
    paintClip(s.clip);
  }
  function fail(s, message = pageCopy().fail) {
    if (session !== s) return;
    release();
    report(message, true);
  }
  function waitForPlayback(s) {
    clearTimer(s);
    s.timer = window.setTimeout(() => fail(s, pageCopy().timeout), 20000);
  }
  function play(s) {
    if (session !== s) return;
    waitForPlayback(s);
    const attempt = s.media.play();
    if (attempt) attempt.catch(err => {
      if (session === s && s.state !== 'paused' && err?.name !== 'AbortError')
        fail(s, pageCopy().startFail);
    });
  }
  function paused(s) {
    if (session !== s) return;
    clearTimer(s);
    s.state = 'paused';
    stopFrames(s);
    if (!s.media.paused) s.media.pause();
    s.hls?.stopLoad();
    report(pageCopy().paused + shown(pageCopy().titles, s.clip.title) + ', ' + shown(pageCopy().labels, s.clip.label) + '.');
    paintClip(s.clip,s);
  }
  function playbackStart() {
    document.dispatchEvent(new CustomEvent('morph:playback-start', {detail:{kind:'demo'}}));
  }
  function resume(s) {
    if (session !== s) return;
    playbackStart();
    s.state = 'buffering';
    report(pageCopy().loadingClip + shown(pageCopy().titles, s.clip.title) + ', ' + shown(pageCopy().labels, s.clip.label) + '.');
    paintClip(s.clip,s);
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
    const s = {clip, media, hls:null, timer:null, frame:null, state:'loading'};
    session = s;
    report(pageCopy().loadingClip + shown(pageCopy().titles, clip.title) + ', ' + shown(pageCopy().labels, clip.label) + '.');
    paintClip(clip,s);

    media.addEventListener('playing', () => {
      if (session !== s || media.paused) return;
      clearTimer(s);
      s.state = 'playing';
      report(pageCopy().playing + shown(pageCopy().titles, clip.title) + ', ' + shown(pageCopy().labels, clip.label) + '.');
      paintClip(clip,s);
      startFrames(s);
    });
    function buffer() {
      if (session !== s || s.state !== 'playing') return;
      s.state = 'buffering';
      stopFrames(s);
      waitForPlayback(s);
      report(pageCopy().bufferingClip + shown(pageCopy().titles, clip.title) + ', ' + shown(pageCopy().labels, clip.label) + '.');
      paintClip(clip,s);
    }
    media.addEventListener('waiting',buffer);
    // A network stall can occur while buffered audio is still playing.
    media.addEventListener('stalled',() => {
      if (session !== s) return;
      if (media.readyState < 3) buffer(); else paintClock(clip,s);
    });
    for (const event of ['play','timeupdate'])
      media.addEventListener(event,() => { if (session === s) paintClock(clip,s); });
    for (const event of ['durationchange','loadedmetadata'])
      media.addEventListener(event,() => { if (session === s) paintClip(clip,s); });
    media.addEventListener('pause',() => {
      if (session === s && media.paused && !media.ended && s.state !== 'paused') paused(s);
    });
    media.addEventListener('seeking',() => {
      if (session === s) { stopFrames(s); paintClock(clip,s); }
    });
    media.addEventListener('seeked',() => {
      if (session === s) { paintClock(clip,s); startFrames(s); }
    });
    media.addEventListener('ended', () => {
      if (session !== s) return;
      clearTimer(s);
      stopFrames(s);
      s.state = 'ended';
      s.hls?.stopLoad();
      report(pageCopy().finished + shown(pageCopy().titles, clip.title) + ', ' + shown(pageCopy().labels, clip.label) + '.');
      paintClip(clip,s);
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
          else fail(s, pageCopy().hls);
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
        report(pageCopy().cancelled);
      } else if (s.state === 'playing' || s.state === 'buffering') paused(s);
      else if (s.state === 'paused') resume(s);
      else void start(clip);
    } else void start(clip);
  }
  for (const group of clean) {
    const row = el('div','comparison-row');
    const intro = el('div','comparison-intro');
    const name = el('h3','comparison-name',shown(pageCopy().titles, group.title));
    intro.append(name);
    const description = group.description ? el('p','comparison-description',shown(pageCopy().descriptions, group.description)) : null;
    if (description) intro.append(description);
    group.view = {name, description};
    row.append(intro);
    const buttons = el('div','comparison-clips');
    for (const [index,sample] of group.samples.entries()) {
      const button = el('button','comparison-clip');
      button.type = 'button';
      if (index === 2) button.classList.add('comparison-result');
      const {svg,shape} = icon();
      const visual = el('span','comparison-icon');
      visual.append(svg);
      const label = el('span','comparison-label',shown(pageCopy().labels, sample.label));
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
      seek.setAttribute('aria-label',pageCopy().seek + shown(pageCopy().titles, group.title) + ', ' + shown(pageCopy().labels, sample.label));
      const card = el('div','comparison-card');
      card.append(button,seek);
      const clip = {...sample,title:group.title,button,shape,time,wave,seek,labelNode:label};
      clips.push(clip);
      function seekTo(value) {
        const s = session;
        if (s?.clip !== clip || seek.disabled || !Number.isFinite(s.media.duration)) return;
        try {
          s.media.currentTime = Math.min(s.media.duration,Math.max(0,value));
          paintClock(clip,s);
        } catch { report(pageCopy().seekFail); }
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
  const credit = el('p','comparison-credit',pageCopy().credit);
  const locality = el('p','comparison-locality',pageCopy().locality);
  footer.append(credit, locality);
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
      report(pageCopy().stopped);
    }
  };
  document.addEventListener('morph:playback-start', onInstrumentPlay);
  const onPagehide = () => {
    if (!session) return;
    release();
    report('');
  };
  const onVisibility = () => { if (document.hidden) onPagehide(); };
  document.addEventListener('visibilitychange',onVisibility);
  window.addEventListener('pagehide',onPagehide);
  function localize() {
    const text = pageCopy();
    const setText = (node, value) => {
      node.textContent = value;
    };
    setText(heading, text.heading);
    setText(lead, text.lead);
    setText(credit, text.credit);
    setText(locality, text.locality);
    for (const group of clean) {
      if (!group.view) continue;
      setText(group.view.name, shown(text.titles, group.title));
      if (group.view.description) setText(group.view.description, shown(text.descriptions, group.description));
    }
    for (const clip of clips) {
      setText(clip.labelNode, shown(text.labels, clip.label));
      clip.seek.setAttribute('aria-label', text.seek + shown(text.titles, clip.title) + ', ' + shown(text.labels, clip.label));
      paintClip(clip, session?.clip === clip ? session : null);
    }
  }
  document.addEventListener('morph:language', localize);
  for (const clip of clips) paintClip(clip);
  return () => {
    document.removeEventListener('morph:language', localize);
    release();
    document.removeEventListener('morph:playback-start',onInstrumentPlay);
    document.removeEventListener('visibilitychange',onVisibility);
    window.removeEventListener('pagehide',onPagehide);
    host.replaceChildren();
  };
}
