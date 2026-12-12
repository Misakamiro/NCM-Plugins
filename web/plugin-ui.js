(() => {
  if (window.__ncmtSession) {
    window.__ncmtSession(context);
    return;
  }
  let current = context;
  const config = { ...context.config };
  const initialAMLL = config.amll;
  let state = 'waiting';
  let section, entry, detachTab, player, scheduled = false;
  const bundleCss = __NCMT_AMLL_STYLES__;
  const endpoint = (path, values) => new Promise((resolve, reject) => {
    const request = new Image();
    const timeout = setTimeout(() => reject(new Error('本地服务超时')), 5000);
    request.onload = () => { clearTimeout(timeout); resolve(); };
    request.onerror = () => { clearTimeout(timeout); reject(new Error('请求未完成')); };
    request.src = `http://127.0.0.1:${current.port}/${path}?` + new URLSearchParams({token:current.token, ...values, nonce:Date.now()});
  });
  function acknowledge() {
    if (state !== 'waiting' && document.getElementById('root')?.childElementCount && (state !== 'amll-ready' || document.getElementById('amll-view')?.isConnected))
      endpoint('ack', {browser:current.browser, epoch:current.epoch, state}).catch(() => {});
  }
  window.__ncmtSession = next => {
    current = next;
    window.__ncmtSync(next.config);
    acknowledge();
  };
  const waitFor = (lookup, timeout = 30000) => new Promise((resolve, reject) => {
    const until = performance.now() + timeout;
    function check() {
      const result = lookup();
      if (result) resolve(result);
      else if (performance.now() > until) reject(new Error('客户端未就绪'));
      else setTimeout(check, 120);
    }
    check();
  });
  function findStore() {
    const root = document.getElementById('root');
    if (!root) return;
    const container = Object.keys(root).find(key => key.startsWith('__reactContainer$'));
    const fibers = [root._reactRootContainer?._internalRoot?.current || root[container]?.stateNode?.current];
    for (let index = 0; index < Math.min(fibers.length, 128); index++) {
      const fiber = fibers[index];
      if (!fiber) continue;
      const store = fiber.memoizedProps?.store;
      if (store?.getState && store.subscribe && store.getState()?.playing) return store;
      fibers.push(fiber.child, fiber.sibling);
    }
  }
  const miniBarSelector = '[data-testid="tid_minibar_default_wrap"],.default-bar-wrapper,[class*="DefaultBarWrapper_"]';
  const playingKey = () => {
    const playing = findStore()?.getState().playing;
    return playing && `${playing.resourceTrackId}:${playing.playId}`;
  };
  let pendingDetail;
  function cancelPending() {
    pendingDetail?.unsubscribe?.();
    pendingDetail = null;
  }
  function openDetail(source) {
    cancelPending();
    if (state === 'amll-ready') return player.open('lyrics');
    const key = playingKey();
    pendingDetail = {source,key,unsubscribe:findStore()?.subscribe(()=>{
      if (playingKey() !== key) cancelPending();
    })};
  }
  function bindCover() {
    let press, consumed, dragging, nativeClick;
    function detailTarget(target) {
      if (!target.closest || !config.amll || state === 'amll-error' || target.closest(detailSelector)) return;
      if (target.closest('.author,.vip-tag,.red-star-comment-wrapper,[href*="/artist"],input,select,textarea,[role=slider],[class*="progress"],[class*="Progress"]')) return;
      const cover = target.closest('[class*="miniVinylWrapper"],#btn_pc_minibar_vinyl,[data-testid="tid_btn_pc_minibar_vinyl"],footer [data-action="lyric"],#x-g-mn .m-pinfo .cover');
      if (cover) return cover;
      const wrap = target.closest(miniBarSelector);
      if (!wrap || target.closest('[data-testid$="_btn"],[id^="btn_pc_"],[data-action],[class*="playControl"],[class*="volume"],.right,.center')) return;
      if (target.closest('[data-testid="tid_minibar_title"],.title-container')) return wrap;
      if (!target.closest('button,a,[role=button]') && (target===wrap || target.closest('.side,.left,.info-wrapper,[class*="songPlayInfo_"],[class*="togetherSongPlayInfo_"]'))) return wrap;
    }
    const cancel = () => { press = null; cancelPending(); };
    window.addEventListener('mousedown',event=>{
      if (event.button) return;
      consumed = false;
      nativeClick = event.shiftKey;
      cancel();
      const source = detailTarget(event.target);
      if (source) press = {source,key:playingKey(),shift:event.shiftKey,x:event.clientX,y:event.clientY};
    },true);
    window.addEventListener('mousemove',event=>{
      if (press && Math.hypot(event.clientX-press.x,event.clientY-press.y)>6) press.moved = true;
      if (dragging && !(event.buttons&1)) endDrag();
    },true);
    window.addEventListener('mouseup',event=>{
      if (event.button) return;
      const start = press;
      press = null;
      if (dragging) settleDrag();
      const source = detailTarget(event.target);
      if (start?.shift || event.shiftKey) { nativeClick = true; return; }
      if (!start && !source) return;
      consumed = true;
      event.stopImmediatePropagation();
      if (start && source && !start.moved && !dragging && start.source.isConnected && start.key===playingKey()) openDetail(source);
    },true);
    for (const name of ['click','dblclick']) window.addEventListener(name,event=>{
      if (event.button || event.shiftKey || (nativeClick && event.detail)) return;
      const source = detailTarget(event.target);
      if (!source) return;
      event.preventDefault();
      event.stopImmediatePropagation();
      if (name==='click' && (!consumed || event.detail===0) && !dragging) openDetail(source);
    },true);
    function endDrag() {
      cancel();
      if (!dragging) return;
      const source = dragging;
      dragging = null;
      (source.isConnected ? source : document).dispatchEvent(new DragEvent('dragend',{bubbles:true}));
    }
    function settleDrag() {
      const source = dragging;
      if (source) setTimeout(()=>{ if (dragging===source) endDrag(); },0);
    }
    window.addEventListener('dragstart',event=>{
      if (event.target.closest?.('#root')) { cancel(); dragging=event.target; }
    },true);
    window.addEventListener('dragend',()=>{ dragging=null; press=null; },true);
    window.addEventListener('drop',settleDrag,true);
    window.addEventListener('lostpointercapture',event=>{
      if (!event.buttons && dragging) settleDrag();
    },true);
    for (const name of ['blur','pagehide','hashchange']) window.addEventListener(name,endDrag);
    window.addEventListener('keydown',event=>{ if (event.key==='Escape') endDrag(); },true);
    window.addEventListener('pointercancel',cancel,true);
    document.addEventListener('visibilitychange',()=>{ if (document.hidden) endDrag(); });
  }
  __NCMT_PLAYER__
  async function requestLyrics(input, options = {}) {
    const url = typeof input === 'string' ? input : input.url;
    if (!url?.startsWith('https://raw.githubusercontent.com/amll-dev/amll-ttml-db/')) return window.fetch(input, options);
    if (!/^https:\/\/raw\.githubusercontent\.com\/amll-dev\/amll-ttml-db\/main\/ncm-lyrics\/\d+\.ttml$/.test(url)) throw new Error('无社区歌词');
    const controller = new AbortController();
    const abort = () => controller.abort();
    if (options.signal?.aborted) abort();
    options.signal?.addEventListener('abort', abort, {once:true});
    const timer = setTimeout(abort, 3500);
    try {
      const response = await window.fetch(url, {signal:controller.signal, credentials:'omit', referrerPolicy:'no-referrer', redirect:'error'});
      if (!response.ok) throw new Error('无社区歌词');
      const text = await response.text();
      return new Response(text, {headers:{'Content-Type':'application/ttml+xml'}});
    } finally {
      clearTimeout(timer);
      options.signal?.removeEventListener('abort', abort);
    }
  }
  function amllStorage() {
    const key = path => {
      const normalized = path.replace(/\\/g,'/').replace(/^\/+/, '');
      if (!/^amll-data\/[\w./-]+$/.test(normalized) || normalized.includes('..')) throw new Error('不支持的存储路径');
      return 'ncmt.v3.' + normalized;
    };
    const read = async path => {
      if (path === '/plugins/amll/style.css') return bundleCss;
      const value = localStorage.getItem(key(path));
      if (value === null && path.endsWith('amll-settings.json')) return '{}';
      if (value === null) throw new Error('文件不存在');
      return value;
    };
    const write = async (path, data) => {
      const text = typeof data === 'string' ? data : await new Blob([data]).text();
      localStorage.setItem(key(path), text);
    };
    return {readFileText:read, readFile:async path => new Blob([await read(path)]), writeFile:write, writeFileText:write,
      exists:async path => /(^|\/)amll-data\/?$/.test(path) || localStorage.getItem(key(path)) !== null,
      mkdir:async () => {}, readDir:async () => [], remove:async path => localStorage.removeItem(key(path))};
  }
  async function mountAMLL() {
    await waitFor(() => findStore() && window.channel?.registerCall && window.channel?.call);
    let load;
    const plugin = {pluginPath:'/plugins/amll', manifest:{name:'类苹果歌词', slug:'Apple-Musiclike-lyrics', version:'3.1.0'},
      onLoad:callback => {load = callback;}, onConfig() {}};
    plugin.mainPlugin = plugin;
    const api = {fs:amllStorage(), ncm:{getNCMVersion:() => window.APP_CONF?.appver || '3.1.44',
      openUrl:url => {if (/^https:\/\//i.test(url)) window.open(url,'_blank','noopener,noreferrer');}},
      utils:{waitForElement:selector => waitFor(() => document.querySelector(selector)), waitForFunction:waitFor,
        debounce:(callback,delay) => {let timer;return (...args) => {clearTimeout(timer);timer=setTimeout(() => callback(...args),delay);};}}};
    const legacy = window.legacyNativeCmder || {_envAdapter:{callAdapter:(name,callback,args) => window.channel.call(name,callback,...args)}};
    await runAMLL(plugin,api,legacy,window.channel,requestLyrics,findStore);
    await load();
    await waitFor(() => document.getElementById('amll-view') && plugin.settings?.ready() && plugin.musicStatus, 15000);
    player = createPlayer(plugin);
  }
  const detailSelector = '#mod_pc_lyric_record,[class*="VinylPageContainer_"],[data-page="song-detail"],.songDetailPage';
  function visibleDetail(detail) {
    const bounds = detail.getBoundingClientRect();
    return bounds.width && bounds.height && bounds.top < innerHeight && bounds.bottom > 0 &&
      bounds.right > 0 && bounds.left < innerWidth && getComputedStyle(detail).visibility !== 'hidden';
  }
  const shellSelectors = '#page_pc_main_tab,#page_pc_main_nav,#page_pc_home,#page_pc_mini_bar,#mod_pc_mini_bar,#page_pc_setting,[data-ncmt-bar],[data-ncmt-content],#page_pc_songplay_comment,[data-testid="tid_commentpage_header_info"],'+miniBarSelector;
  const shellLayers = new Set();
  const scrollSelector = '[class*="RightContainer_"] > [class*="AppScrollContainer_"],#page_pc_main_tab :is([data-testid="tid_left_scroll_container"],[class*="LeftScrollContainer_"])';
  const scrollAreas = new Set();
  const stickySelector = '[class*="StyledStickyOper_"]';
  const listSelector = '[data-testid="tid_scroll_container"],[class*="AppScrollContainer_"]';
  const stickyBars = new Map();
  const clipped = new Set();
  let stickyFrame, dock;
  function dockTop() {
    const edge = dock?.getBoundingClientRect();
    return edge?.height && edge.bottom >= innerHeight - 2 && edge.top > 0 ? edge.top : innerHeight;
  }
  function fitSticky() {
    stickyFrame = 0;
    const limits = new Map();
    const playerTop = dockTop();
    for (const [bar,area] of stickyBars) {
      if (!bar.isConnected || !area.isConnected) continue;
      if (bar.getAnimations().some(animation=>animation.playState==='running' && ['opacity','transform'].includes(animation.transitionProperty))) queueSticky();
      const header = bar.getBoundingClientRect();
      const viewport = area.getBoundingClientRect();
      const style = getComputedStyle(bar);
      if (!header.height || !header.width || header.bottom <= viewport.top || header.top >= viewport.bottom ||
          header.right <= viewport.left || header.left >= viewport.right || style.visibility === 'hidden' || style.opacity === '0') continue;
      if (style.position === 'sticky' && header.top > viewport.top + (parseFloat(style.top)||0) + 1) continue;
      const bottom = Math.min(viewport.bottom,playerTop);
      function clip(node) {
        const bounds = node.getBoundingClientRect();
        if (!bounds.width || bounds.top >= header.bottom) return;
        const previous = limits.get(node);
        limits.set(node,{
          top:Math.max(previous?.top || 0,header.bottom - bounds.top),
          end:Math.min(previous?.end ?? Infinity,bottom - bounds.top)
        });
      }
      if (!area.contains(bar)) clip(area);
      else {
        for (let branch=bar; branch!==area; branch=branch.parentElement) {
          for (const sibling of branch.parentElement.children) {
            if (sibling!==branch && !sibling.matches(stickySelector)) clip(sibling);
          }
        }
      }
    }
    for (const node of clipped) if (!limits.has(node)) {
      node.style.removeProperty('--ncmt-clip');
      delete node.dataset.ncmtClip;
      clipped.delete(node);
    }
    for (const [node,{top,end}] of limits) {
      if (!clipped.has(node)) { node.dataset.ncmtClip=''; clipped.add(node); }
      const inset = `${top}px 0px calc(100% - ${end}px)`;
      if (node.style.getPropertyValue('--ncmt-clip')!==inset) node.style.setProperty('--ncmt-clip',inset);
    }
  }
  function queueSticky() {
    if (stickyBars.size && !stickyFrame) stickyFrame=requestAnimationFrame(fitSticky);
  }
  const stickyObserver = new ResizeObserver(queueSticky);
  function trackSticky(root) {
    const bars = root ? document.querySelectorAll(stickySelector) : [];
    if (!bars.length && !stickyBars.size) return;
    cancelAnimationFrame(stickyFrame);
    stickyObserver.disconnect();
    stickyBars.clear();
    for (const bar of bars) {
      let area = bar.closest(listSelector);
      for (let parent=bar.parentElement; !area && parent; parent=parent.parentElement) {
        area = Array.from(parent.querySelectorAll(listSelector)).find(list=>list.clientHeight &&
          !bar.contains(list) && !list.closest(detailSelector) && getComputedStyle(list).visibility!=='hidden');
      }
      if (!area || area===bar || bar.contains(area)) continue;
      stickyBars.set(bar,area);
      stickyObserver.observe(bar);
      stickyObserver.observe(area);
    }
    fitSticky();
  }
  function fitScrollAreas() {
    const bottom = dockTop();
    const sizes = Array.from(scrollAreas,area=>[area,Math.max(0,bottom-area.getBoundingClientRect().top)]);
    for (const [area,height] of sizes) {
      if (bottom === innerHeight) area.style.removeProperty('--ncmt-scroll-height');
      else area.style.setProperty('--ncmt-scroll-height',height+'px');
    }
    queueSticky();
  }
  const layoutObserver = new ResizeObserver(fitScrollAreas);
  function trackDock(root) {
    const next = root && Array.from(root.querySelectorAll(miniBarSelector)).find(bar=>!bar.closest(detailSelector) && bar.offsetHeight && getComputedStyle(bar).visibility !== 'hidden');
    const areas = new Set(next ? root.querySelectorAll(scrollSelector) : []);
    if (next === dock && areas.size === scrollAreas.size && Array.from(areas).every(area=>scrollAreas.has(area))) return;
    layoutObserver.disconnect();
    if (dock) delete dock.dataset.ncmtDock;
    for (const area of scrollAreas) area.style.removeProperty('--ncmt-scroll-height');
    scrollAreas.clear();
    dock = next;
    if (!dock) return;
    dock.dataset.ncmtDock = '';
    layoutObserver.observe(dock);
    for (const area of areas) {
      scrollAreas.add(area);
      layoutObserver.observe(area);
    }
    const nav = root.querySelector('#page_pc_main_nav');
    if (nav) layoutObserver.observe(nav);
    fitScrollAreas();
  }
  function refreshSurfaces() {
    const root = document.getElementById('root');
    const next = new Set();
    if (root && config.glass && config.glassActive) {
      for (const anchor of root.querySelectorAll(shellSelectors)) {
        if (anchor.closest(detailSelector)) continue;
        for (let layer = anchor; layer && layer !== root; layer = layer.parentElement) {
          if (next.has(layer)) break;
          next.add(layer);
        }
      }
    }
    for (const layer of shellLayers) {
      if (!next.has(layer)) { delete layer.dataset.ncmtSurface; shellLayers.delete(layer); }
    }
    for (const layer of next) {
      if (!shellLayers.has(layer)) { layer.dataset.ncmtSurface = ''; shellLayers.add(layer); }
    }
    trackDock(config.glass && config.glassActive ? root : null);
    trackSticky(config.glass && config.glassActive ? root : null);
  }
  function setTint(percent) {
    const opacity = .08 + (Number(percent)-40) / 55 * .48;
    document.documentElement.style.setProperty('--ncmt-density',opacity.toFixed(4));
  }
  function glass() {
    const requested = config.glass && config.glassActive;
    const nativeOpen = requested && Array.from(document.querySelectorAll(detailSelector)).some(visibleDetail);
    const active = requested && !nativeOpen;
    document.documentElement.classList.toggle('ncmt-glass', active);
    document.documentElement.classList.toggle('ncmt-panels', requested);
    const preview = section?.isConnected && section.querySelector('[data-setting=glassOpacity]:focus');
    setTint(preview?.value || config.glassOpacity);
    const theme = localStorage.getItem('currentTheme');
    if (theme) document.documentElement.classList.toggle('ncmt-dark', theme === 'dark');
  }
  function render() {
    if (!section?.isConnected) return;
    for (const input of section.querySelectorAll('[data-setting]')) {
      const value = config[input.dataset.setting];
      if (input.type === 'radio') input.checked = input.value === value;
      else if (input.type === 'checkbox') input.checked = value;
      else if (document.activeElement !== input) input.value = value;
    }
    section.querySelector('fieldset').disabled = !config.enabled;
    section.querySelector('[data-lyrics]').disabled = !config.amll || state !== 'amll-ready';
    section.querySelector('[data-reload]').hidden = initialAMLL === config.amll;
    section.querySelector('[data-glass-hint]').textContent = config.glass && !config.glassActive ? '重启网易云音乐后生效。若仍不可用，将保留原生界面。' : '开启或关闭后，重启网易云音乐生效';
    section.querySelector('[data-error]').hidden = !config.amll || state !== 'amll-error';
    previewGlass(section.querySelector('[data-setting=glassOpacity]'));
  }
  function previewGlass(input) {
    input.style.setProperty('--fill', (input.value - 40) / 55 * 100 + '%');
    section.querySelector('output').textContent = input.value + '%';
    setTint(input.value);
  }
  window.__ncmtSync = values => {
    const refresh = Object.keys(values).some(key => config[key] !== values[key]);
    Object.assign(config, values);
    if (!config.amll) { cancelPending(); player?.close(); }
    if (document.body) glass();
    if (refresh) { refreshSurfaces(); render(); }
  };
  async function save(event) {
    const input = event.target;
    const key = input.dataset.setting;
    if (!key) return;
    const value = input.type === 'checkbox' ? input.checked : input.type === 'range' ? Number(input.value) : input.value;
    input.disabled = true;
    const notice = section.querySelector('[role=status]');
    try {
      await endpoint('set',{[key==='glassOpacity'?'glass_opacity':key]:typeof value === 'boolean' ? Number(value) : value});
      window.__ncmtSync({[key]:value});
      notice.textContent = '';
    } catch {
      if (input.type === 'range') input.value = config[key];
      render(); glass(); notice.textContent = '保存失败，已还原设置';
    } finally { input.disabled = false; }
  }
  function createSection() {
    const block = document.createElement('section');
    block.id = 'ncmt-plugins';
    block.innerHTML = `<h3>插件</h3><div>
      <div class="ncmt-set"><label><input type="checkbox" data-setting="enabled">跟随系统主题</label>
        <fieldset><div><span>跟随模式</span><label><input type="radio" name="ncmt-mode" value="apps" data-setting="source">应用模式</label><label><input type="radio" name="ncmt-mode" value="system" data-setting="source">系统模式</label></div>
        <label><input type="checkbox" data-setting="respect">保留自定义主题</label></fieldset>
      </div>
      <div class="ncmt-set"><div><label><input type="checkbox" data-setting="amll">Apple Music-like Lyrics</label><button type="button" data-lyrics>歌词设置 <span>›</span></button></div>
        <button type="button" data-reload hidden>重新载入后生效，立即重载</button><small data-error hidden>AMLL 加载失败，已保留原生歌词</small>
      </div>
      <div class="ncmt-set"><label><input type="checkbox" data-setting="glass">实时毛玻璃</label>
        <div class="ncmt-opacity"><span>玻璃浓度</span><input aria-label="玻璃浓度" type="range" min="40" max="95" data-setting="glassOpacity"><output></output></div>
        <small data-glass-hint></small>
      </div><div role="status"></div></div>`;
    block.addEventListener('change',save);
    block.addEventListener('input',event => { if (event.target.dataset.setting === 'glassOpacity') previewGlass(event.target); });
    block.querySelector('[data-reload]').onclick = () => location.reload();
    block.querySelector('[data-lyrics]').onclick = () => player?.open('settings');
    return block;
  }
  function tab() {
    if (entry?.isConnected && section?.isConnected) return;
    const root = document.getElementById('root');
    if (!root) return;
    const nativeTab = root.querySelector('[data-testid="tid_setting_about_link"]');
    if (!nativeTab && !root.querySelector('nav,#about,.cmd-anchor')) return;
    const labels = nativeTab ? [nativeTab] : Array.from(root.querySelectorAll('nav *,#about h3,.cmd-anchor a,h3')).filter(node => !node.childElementCount && node.textContent.trim() === '关于网易云音乐');
    let item, title;
    for (const label of labels) {
      let node = label;
      while (node && node !== root) {
        const siblings = node.parentElement.children;
        if (siblings.length >= 3 && siblings.length < 20 && Array.from(siblings).some(other => other.textContent.trim() === '常规')) break;
        node = node.parentElement;
      }
      if (node === root || !node) title = label;
      else item = node;
    }
    title = root.querySelector('#about .about-title, #page_pc_setting #about') || title;
    const anchorBar = nativeTab?.closest('.cmd-anchor');
    if (!item && anchorBar) item = Array.from(anchorBar.children).find(child => child.contains(nativeTab) && !child.textContent.includes('常规'));
    if (!item || !title) return;
    let target = title.closest('#about') || title;
    while (target.id !== 'about' && target.parentElement !== root && !Array.from(target.parentElement.children).some(sibling => sibling !== target && sibling.textContent.includes('常规') && !sibling.contains(item))) target = target.parentElement;
    if (target.contains(item)) return;
    detachTab?.();
    const bar = item.parentElement;
    const content = target.parentElement;
    const button = document.createElement(item.tagName === 'LI' ? 'li' : 'button');
    button.dataset.ncmtTab = '';
    button.setAttribute('role','tab');
    button.tabIndex = 0;
    button.textContent = '插件';
    bar.dataset.ncmtBar = '';
    content.dataset.ncmtContent = '';
    bar.insertBefore(button,item);
    section = createSection();
    content.insertBefore(section,target);
    entry = button;
    let scroller = content;
    while (scroller !== document.body && !/auto|scroll|overlay/.test(getComputedStyle(scroller).overflowY)) scroller = scroller.parentElement;
    const scrollTarget = scroller === document.body ? window : scroller;
    const viewport = scrollTarget === window ? document.scrollingElement : scroller;
    let pluginScroll;
    const offset = () => Math.max(bar.getBoundingClientRect().bottom,scroller.getBoundingClientRect().top,0);
    function select(active) {
      if (button.getAttribute('aria-selected') === String(active)) return;
      bar.classList.toggle('ncmt-selected',active);
      button.setAttribute('aria-selected',String(active));
    }
    const position = () => {
      const bounds = section.getBoundingClientRect();
      const top = offset();
      if (pluginScroll !== undefined && Math.abs(viewport.scrollTop - pluginScroll) <= 1) return select(true);
      pluginScroll = undefined;
      const atEnd = viewport.scrollTop + viewport.clientHeight >= viewport.scrollHeight - 1;
      select(!atEnd && bounds.top <= top + 3 && bounds.bottom > top + 3);
    };
    button.onclick = event => {
      event.stopPropagation(); event.preventDefault();
      const desired = viewport.scrollTop + section.getBoundingClientRect().top - offset();
      pluginScroll = Math.max(0,Math.min(desired,viewport.scrollHeight - viewport.clientHeight));
      scrollTarget.scrollTo({top:pluginScroll,behavior:'instant'});
      select(true);
    };
    button.onkeydown = event => { if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); button.click(); } };
    const deselect = event => {
      if (button.contains(event.target)) return;
      pluginScroll = undefined;
      select(false);
    };
    bar.addEventListener('click',deselect,true);
    scrollTarget.addEventListener('scroll',position,{passive:true});
    detachTab = () => {
      scrollTarget.removeEventListener('scroll',position);
      bar.removeEventListener('click',deselect,true);
      delete bar.dataset.ncmtBar; delete content.dataset.ncmtContent;
      bar.classList.remove('ncmt-selected');
      button.remove(); section.remove();
      detachTab = null;
    };
    render(); position();
  }
  function mount() {
    const style = document.createElement('style');
    style.textContent = __NCMT_STYLES__;
    document.head.append(style);
    tab(); refreshSurfaces(); glass();
    function stickyChanges(records) {
      if (config.glass && config.glassActive && records.some(record=>record.type==='childList' &&
          [...record.addedNodes,...record.removedNodes].some(node=>node.matches?.(stickySelector) || node.querySelector?.(stickySelector)))) {
        trackSticky(document.getElementById('root'));
      } else if (stickyBars.size && records.some(record=>record.type==='childList' || stickyBars.has(record.target))) queueSticky();
    }
    new MutationObserver(stickyChanges).observe(document.body,{childList:true});
    new MutationObserver(records => {
      stickyChanges(records);
      if (scheduled || !records.some(record => record.type === 'childList' || (config.glassActive && record.target.matches(detailSelector)))) return;
      scheduled = true;
      setTimeout(() => {
        scheduled = false;
        if (detachTab && (!entry.isConnected || !section.isConnected)) detachTab();
        tab(); refreshSurfaces(); glass();
      },150);
    }).observe(document.getElementById('root'),{childList:true,subtree:true,attributeFilter:['class','style','hidden']});
    new MutationObserver(glass).observe(document.body,{attributes:true,attributeFilter:['class']});
    document.addEventListener('transitionrun',event=>{ if (stickyBars.has(event.target)) queueSticky(); });
    document.addEventListener('transitionend',event => {
      if (config.glassActive && event.target.matches?.(detailSelector)) glass();
      if (stickyBars.has(event.target)) queueSticky();
    });
    document.addEventListener('scroll',queueSticky,{passive:true,capture:true});
    window.addEventListener('resize',queueSticky);
    window.addEventListener('hashchange',glass);
    window.addEventListener('resize',fitScrollAreas);
    window.addEventListener('pageshow',acknowledge);
    document.addEventListener('visibilitychange',acknowledge);
    state = 'ready'; acknowledge(); setInterval(acknowledge,25000);
    if (!initialAMLL) return;
    bindCover();
    mountAMLL().then(() => {
      state='amll-ready';
      if (pendingDetail?.source.isConnected && (!pendingDetail.key || pendingDetail.key===playingKey()) && !document.hidden && config.amll) player.open('lyrics');
    }, error => {
      console.error('[NCMT] AMLL initialization failed', error);
      state='amll-error';
    }).finally(() => {cancelPending();render();acknowledge();});
  }
  waitFor(() => document.body && document.getElementById('root')?.childElementCount, 90000).then(mount).catch(() => {
    state='failed'; delete window.__ncmtSession;
    endpoint('ack',{browser:current.browser,epoch:current.epoch,state}).catch(()=>{});
  });
})();
