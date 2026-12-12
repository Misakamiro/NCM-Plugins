function icon(name,size=20,filled=false) {
  return `<svg aria-hidden="true" width="${size}" height="${size}" viewBox="0 0 24 24" fill="${filled?'currentColor':'none'}" stroke="currentColor" stroke-width="${name==='ellipsis'?2.6:1.8}" stroke-linecap="round" stroke-linejoin="round">${icons[name]}</svg>`;
}
function action(command,title,symbol,size,filled) {
  return `<button type="button" data-action="${command}" aria-label="${title}" title="${title}">${icon(symbol,size,filled)}</button>`;
}
function rangeFill(input) {
  input.style.setProperty('--fill',(input.value-input.min)/(input.max-input.min || 1)*100+'%');
}
function bindPlayerMotion(view,shell) {
  const reduced = matchMedia('(prefers-reduced-motion: reduce)');
  const nearby = new Set();
  const rebounds = new Map();
  let frame, pointer;
  function clearNear() {
    cancelAnimationFrame(frame);
    frame = 0;
    for (const element of nearby) element.style.removeProperty('--nc-near');
    nearby.clear();
  }
  function reset() {
    clearNear();
    for (const [button,animation] of rebounds) {
      animation.cancel();
      delete button.dataset.ncRebound;
    }
    rebounds.clear();
  }
  function update() {
    frame = 0;
    const {target,clientX,clientY} = pointer;
    const group = target.closest('.nc-quick,article,form,.nc-option,.nc-heading,.nc-tabs');
    const controls = group ? group.querySelectorAll('button:not(.nc-choice),input[type=range]') : shell.querySelectorAll('.nc-top button,.nc-left button,.nc-left input[type=range],[data-more]');
    const next = new Map();
    for (const element of controls) {
      if (element.disabled) continue;
      const bounds = element.getBoundingClientRect();
      if (!bounds.width || !bounds.height) continue;
      const dx = Math.max(0,Math.abs(clientX-bounds.left-bounds.width/2)-element.offsetWidth/2);
      const dy = Math.max(0,Math.abs(clientY-bounds.top-bounds.height/2)-element.offsetHeight/2);
      const proximity = 1-Math.hypot(dx,dy)/36;
      if (proximity>0) next.set(element,proximity.toFixed(3));
    }
    for (const element of nearby) if (!next.has(element)) element.style.removeProperty('--nc-near');
    nearby.clear();
    for (const [element,amount] of next) {
      element.style.setProperty('--nc-near',amount);
      nearby.add(element);
    }
  }
  view.addEventListener('pointermove',event=>{
    if (reduced.matches || !view.classList.contains('nc-open') || event.pointerType==='touch') return;
    pointer = event;
    if (!frame) frame = requestAnimationFrame(update);
  },{passive:true});
  function animate(button,frames,duration) {
    rebounds.get(button)?.cancel();
    button.dataset.ncRebound = '';
    const animation = button.animate(frames,{duration});
    rebounds.set(button,animation);
    animation.onfinish = ()=>{
      if (rebounds.get(button)!==animation) return;
      rebounds.delete(button);
      delete button.dataset.ncRebound;
    };
  }
  shell.addEventListener('pointerdown',event=>{
    const button = event.target.closest('button');
    const previous = rebounds.get(button);
    if (!previous) return;
    const start = getComputedStyle(button).transform;
    animate(button,[{transform:start,easing:'ease-out'},{transform:'scale(.80)'}],55);
  },true);
  shell.addEventListener('click',event=>{
    const button = event.target.closest('button:not(:disabled)');
    if (!button || reduced.matches || button.matches('.nc-choice')) return;
    const text = button.matches('.nc-quick>button,.nc-tabs button,[data-more]') || !button.querySelector('svg');
    const start = getComputedStyle(button).transform;
    const frames = (text ? [1.09,.97,1.045,.99] : [1.46,.94,1.34,1.04]).map((amount,index)=>({
      transform:`scale(${amount})`,offset:[.24,.48,.70,.86][index],easing:'ease-in-out'
    }));
    animate(button,[{transform:start,offset:0,easing:'ease-out'},...frames],370);
  },true);
  view.addEventListener('pointerleave',clearNear);
  view.addEventListener('pointercancel',reset);
  shell.addEventListener('scroll',reset,true);
  window.addEventListener('blur',reset);
  reduced.addEventListener('change',reset);
  return reset;
}

function createPlayer(plugin) {
  const view = document.getElementById('amll-view');
  const status = plugin.musicStatus;
  const store = findStore();
  const shell = document.createElement('div');
  shell.className = 'nc-shell';
  shell.innerHTML = `<div class="nc-top"><button data-action="back" title="收起歌词"></button><div>
    ${action('min','最小化','minus',17)}${action('max','最大化或还原','square',14)}${action('exit','关闭主面板','x',18)}</div></div>
    <div class="nc-layout"><div class="nc-left">
      <div class="nc-cover"><img alt=""></div>
      <div class="nc-song"><div class="nc-info"><div class="nc-title"></div><div class="nc-artist"></div></div>
        <div class="nc-actions">${action('like','喜欢','heart',21)}${action('collect','收藏到歌单','folder-plus',21)}${action('comments','评论','message-circle',20)}${action('more','歌词选项','ellipsis',19)}</div>
        <div hidden class="nc-quick"></div>
      </div>
      <div class="nc-duration"><input type="range" aria-label="播放进度" min="0" max="1" step="1" value="0"><div><span></span><span></span></div></div>
      <div class="nc-transport">${action('shuffle','随机播放','shuffle',19)}${action('prev','上一首','skip-back',25,true)}${action('play','播放','play',33,true)}${action('next','下一首','skip-forward',25,true)}${action('repeat','循环播放','repeat',19)}</div>
      <div class="nc-volume">${action('mute','静音或恢复音量','volume-1',17,true)}<input type="range" aria-label="音量" min="0" max="1" step="0.01">${action('louder','增大音量','volume-2',18,true)}</div>
    </div><div class="nc-settings" hidden></div><div class="nc-comments" hidden></div></div><div role="status" hidden></div>`;
  view.append(shell);
  const resetMotion = bindPlayerMotion(view,shell);
  const find = selector => shell.querySelector(selector);
  const control = name => find(`[data-action="${name}"]`);
  const quick = find('.nc-quick');
  const duration = find('.nc-duration input');
  const volume = find('.nc-volume input');
  const native = selector => document.querySelector('#root '+selector);
  const testId = id => native(`[data-testid="tid_${id}"]`);
  const nativePlay = () => native('#btn_pc_minibar_play') || testId('playbar_play_btn');
  const favorite = () => native('footer :is([title="取消喜欢"],[title="喜欢"],[aria-label="喜欢"],[aria-label="取消喜欢"],[data-action="like"])') || native('footer [title^="喜欢("]');
  let page = 'lyrics', fromSettings = false, previousFocus, hideTimer, noticeTimer, beforeMute = .5, currentSong = '';
  const comments = playerComments(find('.nc-comments'),status);
  function notice(text) {
    const message = find('[role=status]');
    message.hidden = false; message.textContent = text;
    clearTimeout(noticeTimer); noticeTimer = setTimeout(()=>message.hidden = true,2400);
  }
  function menu(open) {
    quick.hidden = !open;
    control('more').setAttribute('aria-expanded',String(open));
  }
  function changePage(next) {
    closeChoice();
    resetMotion();
    menu(false);
    if (page === 'comments' && next !== page) comments.leave();
    page = next;
    view.dataset.page = next;
    find('.nc-comments').hidden = next !== 'comments';
    find('.nc-settings').hidden = next !== 'settings';
    control('comments').setAttribute('aria-pressed',String(next === 'comments'));
    control('back').title = next === 'lyrics' ? '收起歌词' : fromSettings ? '返回插件设置' : '返回歌词';
    control('back').innerHTML = next === 'lyrics' ? icon('chevron-down',25) : icon('chevron-left',20) + control('back').title;
    if (next === 'comments' && view.classList.contains('nc-open')) comments.open();
    if (next === 'lyrics') requestAnimationFrame(()=>plugin.resizeLyrics?.());
  }
  function open(next) {
    if (!view.classList.contains('nc-open')) previousFocus = document.activeElement;
    clearTimeout(hideTimer);
    fromSettings = next === 'settings';
    changePage(next);
    view.classList.add('nc-open');
    view.setAttribute('aria-hidden','false');
    plugin.settings.show();
    updateSong(); updateControls();
    control('back').focus({preventScroll:true});
  }
  function close() {
    if (!view.classList.contains('nc-open')) return;
    closeChoice();
    resetMotion();
    menu(false); comments.leave();
    view.classList.remove('nc-open');
    view.setAttribute('aria-hidden','true');
    plugin.settings.hide();
    previousFocus?.focus({preventScroll:true});
    hideTimer = setTimeout(()=>{ if (!view.classList.contains('nc-open')) changePage('lyrics'); },190);
  }
  function back() {
    if (!quick.hidden) menu(false);
    else if (page === 'lyrics' || fromSettings) close();
    else changePage('lyrics');
  }
  function updateSong() {
    const changed = currentSong !== status.getMusicId();
    currentSong = status.getMusicId();
    const cover = find('.nc-cover img');
    const src = store.getState().playing?.resourceCoverUrl || status.getMusicCoverImage();
    if (src && src !== cover.getAttribute('src')) cover.src = src;
    else if (!src) cover.removeAttribute('src');
    const title = find('.nc-title');
    title.textContent = title.title = status.getMusicName();
    const {get} = plugin.settings;
    const artist = find('.nc-artist');
    artist.textContent = artist.title = [get('show-music-artists') && status.getMusicArtists().map(item=>item.name).join(' / '),get('show-album-name') && status.getMusicAlbumName()].filter(Boolean).join(' · ');
    if (changed && page === 'comments' && view.classList.contains('nc-open')) comments.open();
    updatePosition();
  }
  const clock = ms => `${Math.floor(ms/60000)}:${String(Math.floor(ms/1000)%60).padStart(2,'0')}`;
  function updatePosition() {
    if (!view.classList.contains('nc-open') || duration.matches(':active')) return;
    const total = status.getMusicDuration();
    duration.disabled = !(total > 0);
    duration.max = total;
    duration.value = status.musicPlayProgress;
    paintTime();
  }
  function paintTime() {
    rangeFill(duration);
    const elapsed = duration.disabled ? status.musicPlayProgress : Number(duration.value);
    find('.nc-duration span').textContent = clock(elapsed);
    find('.nc-duration span:last-child').textContent = duration.disabled ? '--:--' : '−'+clock(duration.max-elapsed);
  }
  function updateVolume(value) {
    volume.value = value ?? .5;
    rangeFill(volume);
    control('mute').innerHTML = icon(Number(volume.value) ? 'volume-1' : 'volume-x',17,true);
  }
  function setVolume(value) {
    status.setVolume(value); updateVolume(value);
  }
  function updateControls() {
    const play = nativePlay();
    if (play) status.syncPlayButton(play.classList.contains('play-pause-btn') || !!play.querySelector('[title^="暂停"]'));
    const playing = status.getPlayState() === 'playing';
    view.dataset.playing = String(playing);
    const liked = isLiked();
    const mode = readMode();
    const changeIcon = (name,symbol,title,active,size) => {
      const button = control(name);
      if (button.dataset.icon === symbol+active) return;
      button.dataset.icon = symbol+active;
      button.innerHTML = icon(symbol,size,name === 'like' && active || name === 'play');
      button.title = title; button.setAttribute('aria-label',title);
      button.setAttribute('aria-pressed',String(active));
    };
    changeIcon('play',playing?'pause':'play',playing?'暂停':'播放',playing,33);
    changeIcon('like','heart',liked?'取消喜欢':'喜欢',liked,21);
    changeIcon('repeat',mode==='playcycle'?'repeat-1':'repeat',mode==='playcycle'?'单曲循环':'列表循环',mode==='playcycle'||mode==='playorder',19);
    control('shuffle').setAttribute('aria-pressed',String(mode==='playrandom'));
  }
  function isLiked() {
    const likes = store.getState()['async:hostResource']?.likeTracksMap;
    if (likes) return !!likes[status.getMusicId()];
    const target = favorite();
    return /取消喜欢|已喜欢/.test(target?.getAttribute('title') || '') || target?.getAttribute('aria-pressed') === 'true';
  }
  function toggleLike() {
    const current = store.getState().playing.curPlaying;
    if (!store.dispatch || String(current?.track?.id) !== status.getMusicId()) return clickNative(favorite());
    store.dispatch({type:'async:hostResource/setLike',payload:{isLike:!isLiked(),resource:current.track,resourceType:current.resourceType,originEventCurrentTarget:control('like')}});
  }
  function readMode() {
    const mode = store.getState().playing.playingMode;
    if (mode) return ({playRandom:'playrandom',playCycle:'playorder',playOneCycle:'playcycle',playOrder:'playonce'})[mode] || mode;
    try { return JSON.parse(localStorage.getItem('NM_SETTING_PLAYER') || '{}').mode; } catch { return ''; }
  }
  function clickNative(element) {
    if (!element) { notice('当前歌曲暂不支持此操作'); return; }
    const target = element.closest('button,[role=button]') || element;
    if (target.click) target.click();
    else target.dispatchEvent(new MouseEvent('click',{bubbles:true}));
  }
  function windowAction(cmd) {
    const names = {min:'最小化',max:'最大化|向下还原|还原',exit:'关闭'};
    if (cmd === 'min' && store.dispatch) return store.dispatch({type:'app/minimizeWindow'});
    const target = Array.from(document.querySelectorAll('#root header [title],#page_pc_main_nav [title]')).find(element=>new RegExp('^('+names[cmd]+')$').test(element.title || element.getAttribute('title')));
    if (!target && cmd === 'max' && store.dispatch) return store.dispatch({type:store.getState().app?.isMaximized?'app/restoreWindow':'app/maximizeWindow'});
    clickNative(target);
  }
  const handlers = {
    back, min:()=>windowAction('min'), max:()=>windowAction('max'), exit:()=>windowAction('exit'),
    more:()=>menu(quick.hidden), comments:()=>changePage(page === 'comments' ? 'lyrics' : 'comments'),
    play:()=>clickNative(nativePlay()), prev:()=>clickNative(testId('playbar_prev_btn')), next:()=>clickNative(testId('playbar_next_btn')),
    like:toggleLike, collect:()=>clickNative(testId('minibar_default_collect_btn') || testId('playbar_collect_btn')),
    shuffle:()=>changeMode(true), repeat:()=>changeMode(false),
    mute:()=>{ const level = Number(volume.value); if (level) beforeMute = level; setVolume(level ? 0 : beforeMute); },
    louder:()=>setVolume(Math.min(1,Number(volume.value)+.1))
  };
  function changeMode(shuffle) {
    const mode = readMode();
    const next = shuffle ? mode === 'playrandom' ? 'playonce' : 'playrandom' : mode === 'playorder' ? 'playcycle' : mode === 'playcycle' ? 'playonce' : 'playorder';
    const playingMode = {playrandom:'playRandom',playorder:'playCycle',playcycle:'playOneCycle',playonce:'playOrder'}[next];
    if (store.dispatch) store.dispatch({type:'playing/switchPlayingMode',payload:{playingMode,triggerScene:'miniBar',HeartBeatFlage:false}});
    else clickNative(testId('playmode_btn')?.querySelector('button'));
    updateControls();
  }
  shell.addEventListener('click',event=>{
    const button = event.target.closest('[data-action]');
    if (button && !button.closest('.nc-settings,.nc-quick,.nc-comments')) handlers[button.dataset.action]?.();
  });
  view.addEventListener('pointerdown',event=>{ if (!quick.hidden && !event.target.closest('.nc-quick,[data-action="more"]')) menu(false); });
  window.addEventListener('keydown',event=>{
    if (!view.classList.contains('nc-open') || event.isComposing || event.key !== 'Escape') return;
    event.stopImmediatePropagation(); event.preventDefault();
    if (!closeChoice()) back();
  },true);
  duration.oninput = paintTime;
  duration.onchange = ()=>status.seekToPosition(Number(duration.value));
  volume.oninput = ()=>setVolume(Number(volume.value));
  status.addEventListener('progress',updatePosition);
  status.addEventListener('durationchange',updatePosition);
  status.addEventListener('load',updateSong);
  status.addEventListener('load',updateControls);
  status.addEventListener('album-updated',updateSong);
  status.addEventListener('volume',event=>updateVolume(event.detail.volume));
  for (const type of ['pause','resume']) status.addEventListener(type,updateControls);
  const footer = native('footer');
  if (footer) new MutationObserver(()=>{ if (view.classList.contains('nc-open')) updateControls(); }).observe(footer,{subtree:true,childList:true,attributeFilter:['title','aria-pressed','class','data-testid']});
  const closeChoice = playerSettings(view,plugin,changePage);
  plugin.settings.subscribe(updateSong);
  updateVolume(status.volume);
  updateSong(); changePage('lyrics');
  return {open,close};
}
