(() => {
  const root = document.documentElement;
  const descriptions = {
    en: 'Morph by QenTerra. Transfer the spectral character between two recordings and hear each direction in your browser. Free VST3 and AU for macOS, VST3 for Windows.',
    ru: 'Morph от QenTerra. Перенесите спектральный характер между двумя записями и послушайте оба направления в браузере. Бесплатные VST3 и AU для macOS, VST3 для Windows.'
  };
  const supported = lang => Object.hasOwn(descriptions, lang);
  const fromUrl = () => new URLSearchParams(location.search).get('lang');
  function initialLanguage() {
    if (supported(fromUrl())) return fromUrl();
    for (const locale of [...(navigator.languages || []), navigator.language]) {
      const language = String(locale || '').split(/[-_]/)[0].toLowerCase();
      if (supported(language)) return language;
    }
    return 'en';
  }
  function metricNumber(node) {
    const match = String(node?.textContent || '').replace(/\s/g, '').match(/\d[\d,]*/);
    return match ? match[0].replace(/,/g, '') : '';
  }
  function localizeMetrics() {
    const group = document.querySelector('.product-metrics');
    if (!group) return;
    const downloads = group.querySelector('[data-metric="downloads"]');
    const stars = group.querySelector('[data-metric="stars"]');
    const counts = group.dataset.releaseCounts;
    const locale = root.lang === 'ru' ? 'ru-RU' : 'en-US';
    const downloadRaw = counts ? counts.split(':')[0] : metricNumber(downloads);
    const starRaw = counts ? counts.split(':')[1] : metricNumber(stars);
    if (downloads && downloadRaw !== '') downloads.textContent = Number(downloadRaw).toLocaleString(locale);
    if (stars && starRaw !== '') stars.textContent = Number(starRaw).toLocaleString(locale);
    const downloadLink = downloads?.closest('a');
    const starLink = stars?.closest('a');
    const numeric = value => /^[\d\s.,]+$/.test(String(value || '').trim());
    if (downloadLink && numeric(downloads?.textContent)) {
      downloadLink.setAttribute('aria-label', root.lang === 'ru' ? downloads.textContent + ' загрузок' : downloads.textContent + ' downloads');
    }
    if (starLink && numeric(stars?.textContent)) {
      starLink.setAttribute('aria-label', root.lang === 'ru' ? stars.textContent + ' звёзд GitHub' : stars.textContent + ' GitHub stars');
    }
  }
  function show(language) {
    root.lang = language;
    document.querySelector('meta[name=description]').content = descriptions[language];
    for (const button of document.querySelectorAll('[data-language]')) {
      const active = language === button.dataset.language;
      button.setAttribute('aria-checked', String(active));
      button.tabIndex = active ? 0 : -1;
    }
    localizeMetrics();
    document.dispatchEvent(new CustomEvent('morph:language', {detail:{language}}));
  }
  show(initialLanguage());

  const motion = matchMedia('(prefers-reduced-motion: reduce)');
  const portrait = matchMedia('(orientation: portrait)');
  const cramped = matchMedia('(max-width: 40rem)');
  const locked = () => portrait.matches && cramped.matches;

  document.addEventListener('DOMContentLoaded', () => {
    const switcher = document.querySelector('.product-languages');
    const turn = document.querySelector('.product-turn');
    show(root.lang);
    if (switcher) switcher.hidden = false;

    function choose(language, keyboard) {
      if (!supported(language) || language === root.lang) return;
      if (switcher) switcher.classList.toggle('instant', keyboard);
      const apply = () => {
        show(language);
        const url = new URL(location.href);
        if (url.protocol.startsWith('http')) {
          url.searchParams.set('lang', language);
          try { history.replaceState(history.state, '', url); } catch {}
        }
      };
      apply();
    }
    if (switcher) {
      switcher.addEventListener('click', event => {
        choose(event.target.closest('[data-language]')?.dataset.language, event.detail === 0);
      });
      switcher.addEventListener('keydown', event => {
        const buttons = [...switcher.querySelectorAll('[data-language]')];
        const index = buttons.indexOf(event.target);
        if (index < 0) return;
        const keys = {ArrowLeft: -1, ArrowUp: -1, ArrowRight: 1, ArrowDown: 1};
        let next;
        if (Object.hasOwn(keys, event.key)) next = (index + keys[event.key] + buttons.length) % buttons.length;
        else if (event.key === 'Home') next = 0;
        else if (event.key === 'End') next = buttons.length - 1;
        else return;
        event.preventDefault();
        choose(buttons[next].dataset.language, true);
        buttons[next].focus();
      });
    }

    const jump = document.querySelector('.product-download-jump');
    const download = document.getElementById('download');
    if (jump && download) {
      jump.addEventListener('click', event => {
        event.preventDefault();
        download.scrollIntoView({behavior: motion.matches ? 'auto' : 'smooth', block: 'start'});
        const url = new URL(location.href);
        url.hash = 'download';
        try { history.replaceState(history.state, '', url); } catch {}
      });
    }

    function syncLock() {
      const on = locked();
      document.body.classList.toggle('is-peek', on);
      document.querySelector('#morph-instrument')?.toggleAttribute('inert', on);
      if (!turn) return;
      turn.hidden = !on;
    }
    for (const query of [portrait, cramped]) query.addEventListener('change', syncLock);
    syncLock();

    const wave = document.querySelector('.product-wave');
    const plugin = document.getElementById('morph-instrument');
    if (wave && plugin) {
      const waveCtx = wave.getContext('2d');
      const textLayer = document.createElement('canvas');
      const textCtx = textLayer.getContext('2d');
      const angle = 40 * Math.PI / 180;
      const paper = '#eeeae1';
      const accent = '#ab8eb1';
      let frame = 0;
      let started = performance.now();
      let copyQueued = 0;
      const hiddenText = node => {
        const parent = node.parentElement;
        if (!parent || parent.closest('#morph-instrument, .product-wave, .product-turn, .product-skip, [hidden]')) return true;
        const lang = parent.closest('[lang]');
        if (lang && getComputedStyle(lang).display === 'none') return true;
        return getComputedStyle(parent).visibility === 'hidden';
      };
      const fit = (canvas, width, height, ratio) => {
        const pixelW = Math.round(width * ratio);
        const pixelH = Math.round(height * ratio);
        if (canvas.width !== pixelW || canvas.height !== pixelH) {
          canvas.width = pixelW;
          canvas.height = pixelH;
        }
        if (canvas === wave) {
          canvas.style.width = `${width}px`;
          canvas.style.height = `${height}px`;
        }
      };
      const copyText = () => {
        const ratio = Math.min(devicePixelRatio || 1, 2);
        const width = innerWidth;
        const height = Math.ceil(Math.max(document.documentElement.scrollHeight, innerHeight));
        fit(wave, width, height, ratio);
        fit(textLayer, width, height, ratio);
        textCtx.setTransform(ratio, 0, 0, ratio, 0, 0);
        textCtx.clearRect(0, 0, width, height);
        textCtx.fillStyle = paper;
        textCtx.textBaseline = 'alphabetic';
        const range = document.createRange();
        for (const rootNode of [document.querySelector('main'), document.querySelector('.product-footer')]) {
          if (!rootNode) continue;
          const walker = document.createTreeWalker(rootNode, NodeFilter.SHOW_TEXT);
          while (walker.nextNode()) {
            const node = walker.currentNode;
            if (!node.nodeValue || hiddenText(node)) continue;
            const style = getComputedStyle(node.parentElement);
            textCtx.font = `${style.fontStyle} ${style.fontWeight} ${style.fontSize} ${style.fontFamily}`;
            if ('letterSpacing' in textCtx) textCtx.letterSpacing = style.letterSpacing === 'normal' ? '0px' : style.letterSpacing;
            const ascent = textCtx.measureText('Н').fontBoundingBoxAscent || 0;
            for (let i = 0; i < node.nodeValue.length; i += 1) {
              range.setStart(node, i);
              range.setEnd(node, i + 1);
              const box = range.getBoundingClientRect();
              if (!box.width) continue;
              textCtx.fillText(node.nodeValue[i], box.left, box.top + scrollY + ascent);
            }
          }
        }
      };
      const ribbon = () => {
        const box = plugin.getBoundingClientRect();
        const minSide = Math.min(innerWidth, innerHeight);
        const maxSide = Math.max(innerWidth, innerHeight);
        const stroke = Math.max(210, minSide * 0.3);
        const amp = Math.max(54, minSide * 0.068);
        return {
          cx: box.left + box.width / 2,
          cy: box.top + scrollY + box.height / 2,
          span: Math.hypot(innerWidth, innerHeight) + stroke + amp + 180,
          stroke,
          amp,
          wavelength: maxSide * 1.42,
          phase: motion.matches ? 0.7 : ((performance.now() - started) / 28000) * Math.PI * 2
        };
      };
      const paint = () => {
        const ratio = Math.min(devicePixelRatio || 1, 2);
        const shape = ribbon();
        const height = Math.ceil(Math.max(document.documentElement.scrollHeight, innerHeight));
        fit(wave, innerWidth, height, ratio);
        waveCtx.setTransform(ratio, 0, 0, ratio, 0, 0);
        waveCtx.clearRect(0, 0, innerWidth, height);
        waveCtx.beginPath();
        for (let along = -shape.span; along <= shape.span; along += 6) {
          const wobble = shape.amp * Math.sin(along / shape.wavelength * Math.PI * 2 + shape.phase);
          const x = shape.cx + along * Math.cos(angle) - wobble * Math.sin(angle);
          const y = shape.cy + along * Math.sin(angle) + wobble * Math.cos(angle);
          if (along === -shape.span) waveCtx.moveTo(x, y);
          else waveCtx.lineTo(x, y);
        }
        waveCtx.strokeStyle = accent;
        waveCtx.lineWidth = shape.stroke;
        waveCtx.lineCap = 'round';
        waveCtx.lineJoin = 'round';
        waveCtx.stroke();
        waveCtx.globalCompositeOperation = 'source-atop';
        waveCtx.setTransform(1, 0, 0, 1, 0, 0);
        waveCtx.drawImage(textLayer, 0, 0);
        waveCtx.globalCompositeOperation = 'source-over';
      };
      const tick = () => {
        frame = 0;
        paint();
        if (!wave.classList.contains('is-paused')) frame = requestAnimationFrame(tick);
      };
      const pauseWave = () => {
        const paused = motion.matches || document.hidden || wave.dataset.visible === '0';
        wave.classList.toggle('is-paused', paused);
        if (paused) {
          if (frame) cancelAnimationFrame(frame);
          frame = 0;
          paint();
        } else if (!frame) frame = requestAnimationFrame(tick);
      };
      const scheduleCopy = () => {
        if (copyQueued) return;
        copyQueued = requestAnimationFrame(() => {
          copyQueued = 0;
          copyText();
          paint();
        });
      };
      new IntersectionObserver(entries => {
        wave.dataset.visible = entries[0].isIntersecting ? '1' : '0';
        pauseWave();
      }).observe(plugin);
      document.addEventListener('visibilitychange', pauseWave);
      document.addEventListener('morph:language', scheduleCopy);
      addEventListener('resize', scheduleCopy);
      motion.addEventListener('change', pauseWave);
      new MutationObserver(records => {
        if (records.every(record => (record.target.nodeType === 1 ? record.target : record.target.parentElement)?.closest('#morph-instrument'))) return;
        scheduleCopy();
      }).observe(document.querySelector('main'), {childList:true, subtree:true, characterData:true});
      document.fonts.ready.then(scheduleCopy);
      for (const query of [portrait, cramped]) query.addEventListener('change', scheduleCopy);
      copyText();
      pauseWave();
    }
  });
  const revealPage = () => {
    if (!root.classList.contains('is-loading')) return;
    root.classList.remove('is-loading');
    root.removeAttribute('aria-busy');
    document.querySelector('.page-skeleton')?.remove();
  };
  const revealWhenReady = () => {
    const fonts = document.fonts?.ready ?? Promise.resolve();
    fonts.then(revealPage, revealPage);
  };
  if (document.readyState === 'complete') revealWhenReady();
  else addEventListener('load', revealWhenReady, {once: true});
})();
