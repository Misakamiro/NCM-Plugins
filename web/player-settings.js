function playerSettings(view, plugin, showView) {
  const {get,set,reset,subscribe} = plugin.settings;
  const quick = view.querySelector('.nc-quick');
  const pane = view.querySelector('.nc-settings');
  const controls = [
    ['歌词', [
      ['captions','歌词显示',[
        ['ncmt-font-size','歌词字号',16,60,1,' px'],['show-translated-line','显示翻译'],['show-roman-line','显示音译'],
        ['swap-trans-roman-line','显示顺序',[[false,'原文、翻译、音译'],[true,'原文、音译、翻译']]]],
      ],['audio-lines','动效与同步',[
        ['lyric-blur-effect','模糊非当前行'],['lyric-scale-effect','当前行放大'],['lyric-spring-effect','弹簧滚动'],
        ['play-position-offset','歌词偏移','step'],['lyric-hide-passed','隐藏已播放歌词'],['font-color','歌词颜色','color']]]]],
    ['播放器', [['music-2','播放信息',[
      ['show-album-image','显示专辑封面'],['show-music-name','显示歌名'],['show-music-artists','显示歌手'],['show-album-name','显示专辑名'],
      ['pause-when-music-loaded','加载歌曲后暂停'],['use-play-position-lerp','平滑播放进度']]]]],
    ['背景', [['image','动态背景',[
      ['enable-background','启用背景'],['background-type','背景类型',[['liquid-eplor','流体'],['fake-liquid','简化流体'],['custom-solid-color','纯色']]],
      ['background-custom-solid-color','纯色背景颜色','color'],['background-static-mode','静态模式'],['background-max-fps','最大帧率',5,120,5,' FPS'],
      ['background-render-scale','渲染精度',0.1,1,0.05,'×'],['background-flow-speed','流动速度',0,10,0.1,'×'],['show-background-fft-low-freq','显示低频频谱']]]]],
    ['歌词源', [['list-music','优先顺序',[['lyric-sources','歌词源','sources'],['show-amll-ttml-db-tip','显示社区歌词来源']]]]],
    ['其他', [['settings-2','播放与连接',[
      ['enable-ws-player','连接外部歌词播放器'],['ws-player-url','播放器地址','url'],['keep-builtin-player-when-connected','连接时继续显示内嵌歌词']]]]]
  ];
  const keys = controls.flatMap(([,groups]) => groups.flatMap(([,label,rows]) => rows.map(([key]) => key)));
  let category = 0;
  const toggle = (key,label) => `<button class="nc-switch" role="switch" data-toggle="${key}" aria-label="${label}"></button>`;
  const stepper = (key,label) => `<div class="nc-step" data-step="${key}">${action('minus','减小'+label,'minus',15)}<b></b>${action('plus','增大'+label,'plus',15)}</div>`;
  quick.innerHTML = `<div>${icon('languages',18)}翻译${toggle('show-translated-line','翻译')}</div><div>${icon('captions',18)}音译${toggle('show-roman-line','音译')}</div>
    <hr><div>${icon('type',18)}歌词字号${stepper('ncmt-font-size','歌词字号')}</div><div>${icon('clock-3',18)}歌词偏移${stepper('play-position-offset','歌词偏移')}</div>
    <hr><button data-action="settings">${icon('sliders-horizontal',18)}全部设置${icon('chevron-right',16)}</button>`;
  pane.innerHTML = `<div class="nc-heading"><strong>AMLL 设置</strong><button data-action="reset">${icon('rotate-ccw',14)}恢复默认</button></div>
    <div class="nc-tabs">${controls.map(([label],index)=>`<button data-category="${index}">${label}</button>`).join('')}</div><div class="nc-scroll"></div>
    <div class="nc-choices" id="nc-amll-choices" role="listbox"></div>`;
  const list = pane.querySelector('.nc-scroll');
  const menu = pane.querySelector('.nc-choices');
  const choices = new Map();
  let trigger;
  function closeChoice() {
    if (!trigger) return false;
    trigger.setAttribute('aria-expanded','false');
    if (menu.contains(document.activeElement)) trigger.focus({preventScroll:true});
    menu.removeAttribute('data-open');
    trigger = null;
    return true;
  }
  function openChoice(button) {
    if (trigger === button) return closeChoice();
    closeChoice();
    trigger = button;
    const key = button.dataset.choice;
    const current = get(key);
    const label = button.previousElementSibling;
    menu.setAttribute('aria-label',label.textContent);
    menu.innerHTML = choices.get(key).map(([value,text],index)=>
      `<div role="option" tabindex="-1" aria-selected="${value === current}" data-index="${index}">${text}${icon('check',17)}</div>`).join('');
    const bounds = pane.getBoundingClientRect();
    const anchor = button.getBoundingClientRect();
    const localScale = pane.clientHeight / bounds.height;
    const below = (bounds.bottom - anchor.bottom) * localScale - 6;
    const above = (Math.min(anchor.top,label.getBoundingClientRect().top) - bounds.top) * localScale - 6;
    menu.style.maxHeight = '';
    const up = below < menu.offsetHeight && above > below;
    menu.toggleAttribute('data-above',up);
    menu.style.top = up ? 'auto' : `${pane.clientHeight - below}px`;
    menu.style.bottom = up ? `${pane.clientHeight - above}px` : 'auto';
    menu.style.maxHeight = `${Math.max(0,up ? above : below)}px`;
    menu.setAttribute('data-open','');
    button.setAttribute('aria-expanded','true');
    (menu.querySelector('[aria-selected=true]') || menu.firstElementChild).focus();
  }
  function choose(item) {
    if (!trigger || !item) return;
    const key = trigger.dataset.choice;
    const [value] = choices.get(key)[item.dataset.index];
    closeChoice();
    if (value !== get(key)) set(key,value);
  }
  menu.onclick = event=>choose(event.target.closest('[role=option]'));
  pane.addEventListener('keydown',event=>{
    if (event.isComposing) return;
    const {target,key} = event;
    if (target.matches('[data-choice]') && (key === 'ArrowDown' || key === 'ArrowUp')) {
      event.preventDefault();
      event.stopPropagation();
      openChoice(target);
      return;
    }
    if (!trigger || !menu.contains(target)) return;
    if (key === 'Tab') return closeChoice();
    if (!['ArrowDown','ArrowUp','Home','End','Enter',' '].includes(key)) return;
    event.preventDefault();
    event.stopPropagation();
    if (key === 'Enter' || key === ' ') return choose(target);
    if (key === 'Home') menu.firstElementChild.focus();
    if (key === 'End') menu.lastElementChild.focus();
    if (key === 'ArrowDown') target.nextElementSibling?.focus();
    if (key === 'ArrowUp') target.previousElementSibling?.focus();
  });
  window.addEventListener('pointerdown',({target})=>{
    if (trigger && !trigger.contains(target) && !menu.contains(target)) closeChoice();
  },true);
  list.addEventListener('scroll',closeChoice);
  window.addEventListener('blur',closeChoice);
  window.addEventListener('resize',closeChoice);
  function option([key,label,kind,max,step,suffix]) {
    if (kind === 'sources') return '<div class="nc-sources"></div>';
    let field;
    if (typeof kind === 'number') field = `<input aria-label="${label}" data-key="${key}" type="range" min="${kind}" max="${max}" step="${step}"><output data-unit="${suffix}"></output>`;
    else if (Array.isArray(kind)) {
      choices.set(key,kind);
      field = `<button class="nc-choice" data-choice="${key}" aria-haspopup="listbox" aria-controls="nc-amll-choices" aria-expanded="false"><span></span>${icon('chevron-down',16)}</button>`;
    } else if (kind === 'step') field = stepper(key,label);
    else if (kind) field = `<input type="${kind}" data-key="${key}" aria-label="${label}">`;
    else field = toggle(key,label);
    return `<div class="nc-option${Array.isArray(kind) ? ' nc-choice-row' : ''}"><span>${label}</span>${field}</div>`;
  }
  function refresh() {
    for (const button of view.querySelectorAll('[data-toggle]')) button.setAttribute('aria-checked',String(get(button.dataset.toggle)));
    for (const button of list.querySelectorAll('[data-choice]')) {
      const key = button.dataset.choice;
      const text = choices.get(key).find(([value])=>value === get(key))?.[1] || '';
      button.firstElementChild.textContent = text;
      button.setAttribute('aria-label',button.previousElementSibling.textContent+'：'+text);
    }
    for (const group of view.querySelectorAll('[data-step]')) {
      const key = group.dataset.step;
      group.querySelector('b').textContent = get(key) + (key === 'ncmt-font-size' ? '' : ' ms');
    }
    for (const input of list.querySelectorAll('[data-key]')) {
      const value = get(input.dataset.key);
      if (input !== document.activeElement || input.type !== 'url') input.value = value;
      if (input.type === 'range') {
        rangeFill(input);
        input.nextElementSibling.textContent = value + input.nextElementSibling.dataset.unit;
      }
    }
    const sources = list.querySelector('.nc-sources');
    if (sources) {
      sources.replaceChildren();
      const entries = get('lyric-sources');
      entries.forEach((source,index) => {
        const row = document.createElement('div');
        row.className = 'nc-option';
        row.dataset.source = index;
        row.innerHTML = `<span></span>${action('up','上移','arrow-up',16)}${action('down','下移','arrow-down',16)}`;
        row.firstChild.textContent = ({'builtin:amll-ttml-db':'AMLL TTML DB','builtin:ncm':'网易云音乐'})[source.type] || source.desc || source.type;
        row.children[1].disabled = !index;
        row.children[2].disabled = index === entries.length - 1;
        sources.append(row);
      });
    }
    const size = get('ncmt-font-size')+'px';
    if (view.style.getPropertyValue('--nc-size') !== size) {
      view.style.setProperty('--nc-size',size);
      requestAnimationFrame(()=>plugin.resizeLyrics?.(true));
    }
    view.style.setProperty('--amll-lyric-font-color',get('font-color'));
    view.querySelector('.nc-cover').style.visibility = get('show-album-image') ? '' : 'hidden';
    view.querySelector('.nc-title').hidden = !get('show-music-name');
  }
  function renderOptions() {
    closeChoice();
    pane.querySelectorAll('[data-category]').forEach((button,index)=>button.setAttribute('aria-selected',String(index === category)));
    list.innerHTML = controls[category][1].map(([symbol,title,items])=>`<section><div class="nc-sub">${icon(symbol,17)}${title}</div>${items.map(option).join('')}</section>`).join('');
    list.scrollTop = 0;
    refresh();
  }
  function click(event) {
    const button = event.target.closest('button');
    if (!button) return;
    if (button.dataset.choice) return openChoice(button);
    const {toggle,category:tab,action:cmd} = button.dataset;
    if (toggle) set(toggle,!get(toggle));
    if (tab !== undefined) { category = Number(tab); renderOptions(); }
    if (cmd === 'settings') showView('settings');
    if (cmd === 'reset' && window.confirm('恢复 AMLL 默认设置？')) reset(keys);
    if (cmd === 'minus' || cmd === 'plus') {
      const key = button.parentElement.dataset.step;
      const font = key === 'ncmt-font-size';
      set(key,Math.max(font ? 16 : -60000,Math.min(font ? 60 : 60000,get(key)+(cmd === 'plus' ? 1 : -1)*(font ? 1 : 100))));
    }
    if (cmd === 'up' || cmd === 'down') {
      const index = Number(button.parentElement.dataset.source);
      const entries = get('lyric-sources').slice();
      entries.splice(index+(cmd === 'up' ? -1 : 1),0,entries.splice(index,1)[0]);
      set('lyric-sources',entries);
    }
  }
  quick.onclick = pane.onclick = click;
  pane.oninput = ({target}) => { if (target.type === 'range') set(target.dataset.key,Number(target.value)); };
  pane.onchange = ({target}) => {
    const key = target.dataset.key;
    if (target.type === 'range' || !key) return;
    if (target.type === 'url' && !/^wss?:\/\//i.test(target.value)) { target.value = get(key); return; }
    set(key,typeof get(key) === 'boolean' ? target.value === 'true' : target.value);
  };
  renderOptions();
  subscribe(refresh);
  return closeChoice;
}
