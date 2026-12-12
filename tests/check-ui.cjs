const { chromium } = require('playwright');
const assert = require('node:assert/strict');
const path = require('node:path');
const combined = require('../build/check-web.cjs');
const output = path.resolve(__dirname,'../build/obj');
const gif = Buffer.from('R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7','base64');
const online = process.argv.includes('--online');
const sample = '<tt xmlns="http://www.w3.org/ns/ttml"><body dur="00:10.000"><div><p begin="00:00.100" end="00:05.000"><span begin="00:00.100" end="00:02.000">Alpha</span><span begin="00:02.000" end="00:05.000">Bravo</span></p><p begin="00:05.000" end="00:09.900"><span begin="00:05.000" end="00:09.900">Charlie</span></p></div></body></tt>';

async function sampleAlpha(page,x,y) {
  const png = await page.screenshot({omitBackground:true,clip:{x,y,width:2,height:2}});
  return page.evaluate(async bytes=>{
    const image = await createImageBitmap(new Blob([new Uint8Array(bytes)],{type:'image/png'}));
    const context = document.createElement('canvas').getContext('2d');
    context.drawImage(image,0,0);
    return context.getImageData(0,0,1,1).data[3];
  },Array.from(png));
}

async function checkAlpha(page, percent, x=109, expected=.08+(percent-40)/55*.48, y=255) {
  const alpha = await sampleAlpha(page,x,y);
  assert(Math.abs(alpha - expected * 255) <= 1,`expected alpha=${Math.round(expected*255)} at ${x},${y}, got ${alpha}`);
}

async function checkFrosted(panel) {
  const style=await panel.evaluate(element=>[getComputedStyle(element).backgroundColor,getComputedStyle(element).backdropFilter]);
  assert.match(style[0],/^rgba\(.+, 0\.\d+\)$/);
  assert.match(style[1],/blur\([1-9]/);
}

async function checkDock(page) {
  await page.evaluate(()=>{
    const shell=document.getElementById('shell-test');
    const contents=shell.querySelector('#contentContainer');
    contents.style.cssText='position:absolute;inset:0;display:flex;flex-direction:column';
    contents.innerHTML='<div style="height:72px"></div><div class="LeftScrollContainer_fixture" data-testid="tid_left_scroll_container" style="flex:auto;height:0;overflow:hidden scroll"></div>';
    const right=shell.querySelector('.AppScrollContainer_fixture');
    right.style.height='100vh';
    right.innerHTML='<main class="right-container"></main>';
    const bar=shell.querySelector('.default-bar-wrapper');
    bar.parentElement.style.cssText='position:fixed;left:0;bottom:0;width:100%;height:80px;z-index:998';
    bar.insertAdjacentHTML('beforebegin','<div class="MinibarHoverMask_fixture" style="position:absolute;inset:auto 0 0;height:200px;z-index:-1;background:linear-gradient(transparent,black)"></div>');
    bar.insertAdjacentHTML('afterbegin','<div id="native-track" style="height:3px;background:red"></div>');
    for (const list of [contents.lastElementChild,right.firstElementChild]) {
      list.innerHTML='<div style="height:1050px;background:#333"></div><div class="end" style="height:46px;background:#555">last</div>';
    }
  });
  const dock=page.locator('#shell-test .default-bar-wrapper');
  for (const [width,height,barHeight] of [[1057,752,80],[932,661,94],[1057,752,80]]) {
    await page.setViewportSize({width,height});
    await dock.evaluate((bar,size)=>bar.parentElement.style.height=size+'px',barHeight);
    await page.waitForTimeout(220);
    const bounds=await page.evaluate(()=>Array.from(document.querySelectorAll('#shell-test :is(.AppScrollContainer_fixture,.LeftScrollContainer_fixture)'),list=>{
      list.scrollTop=list.scrollHeight;
      return [list.getBoundingClientRect().bottom,list.querySelector('.end').getBoundingClientRect().bottom];
    }));
    assert.equal(bounds.length,2);
    for (const [edge,last] of bounds) assert(edge<=height-barHeight+1 && Math.abs(last-edge)<=1,JSON.stringify(bounds));
  }
  await checkFrosted(dock);
  await page.locator('#native-track').hover();
  assert.equal(await page.locator('#native-track').evaluate(element=>getComputedStyle(element).backgroundColor),'rgb(255, 0, 0)');
  assert.equal(await page.locator('.MinibarHoverMask_fixture').evaluate(element=>getComputedStyle(element).backgroundImage),'none');
  await page.evaluate(()=>{
    document.querySelector('#shell-test .right-container').insertAdjacentHTML('beforeend',`<div class="StyledStickyOper_fixture sticky-oper-enter-done" style="position:fixed;top:72px;left:210px;right:0;height:110px;z-index:10">
      <div class="StyledStickyMask_fixture" style="position:absolute;top:-72px;left:-210px;width:100vw;height:100vh;clip:rect(72px,100vw,182px,210px);background:black"><div class="StyledBackground_fixture" style="height:100%;background:black"></div></div>
      <button style="position:relative">专辑</button></div>`);
    document.body.insertAdjacentHTML('beforeend',`<div class="cmd-popover-wrapper" style="position:fixed;left:240px;top:200px;z-index:1030;background:black"><div class="SearchResults_fixture"><div data-testid="tid_mod_pc_search_rank_card" style="width:310px;height:220px;background:black">热搜榜</div></div></div>`);
  });
  await checkFrosted(page.locator('.cmd-popover-wrapper'));
  await checkFrosted(page.locator('[data-testid=tid_mod_pc_search_rank_card]'));
  assert.equal(await page.locator('.StyledStickyMask_fixture .StyledBackground_fixture').evaluate(node=>getComputedStyle(node).backgroundColor),'rgba(0, 0, 0, 0)');
  await checkAlpha(page,75,510,undefined,126);
  const barAlpha=await sampleAlpha(page,510,710);
  assert(barAlpha>await sampleAlpha(page,510,35) && barAlpha<255,'translucent dock tint '+barAlpha);
  await page.evaluate(()=>document.querySelectorAll('#shell-test :is(.LeftScrollContainer_fixture,.AppScrollContainer_fixture)').forEach(list=>list.scrollTop=0));
  assert.equal(await sampleAlpha(page,510,710),barAlpha);
  await page.screenshot({path:path.join(output,'fixture-glass.png'),omitBackground:true});
  await page.evaluate(()=>document.body.insertAdjacentHTML('beforeend',`<div id="popup-fixture">
    <div class="cmd-sidesheet-inner"><div id="page_pc_playlist" style="background:black">队列</div></div>
    <div class="cmd-tooltip-wrapper volumnTooltipCss_fixture offical-theme" style="background:black">音量</div>
    <div class="cmd-dropdown" style="background:black">菜单</div></div>`));
  for (const panel of ['.cmd-sidesheet-inner','.cmd-tooltip-wrapper','.cmd-dropdown']) await checkFrosted(page.locator(panel));
  assert.equal(await page.locator('#page_pc_playlist').evaluate(node=>getComputedStyle(node).backgroundColor),'rgba(0, 0, 0, 0)');
  await page.locator('#popup-fixture').evaluate(node=>node.remove());
  await page.evaluate(()=>window.__ncmtSync({glass:false}));
  assert.equal(await dock.evaluate(element=>getComputedStyle(element).backdropFilter),'none');
  assert.equal(await page.locator('.cmd-popover-wrapper').evaluate(element=>getComputedStyle(element).backgroundColor),'rgb(0, 0, 0)');
  await page.evaluate(()=>{document.querySelector('.cmd-popover-wrapper').remove(); window.__ncmtSync({glass:true});});
}

async function checkShell(page) {
  await page.evaluate(() => {
    const isolate = document.createElement('style');
    isolate.id = 'isolate-shell';
    isolate.textContent = '#root > :not(#shell-test) { visibility:hidden!important }';
    document.head.append(isolate);
    document.getElementById('root').insertAdjacentHTML('beforeend',`<div id="shell-test" class="AppEle_fixture" style="position:fixed;inset:0;z-index:50;background:#111">
      <div><div class="StyledComp_fixture StyledBackground_fixture app-background-enter-done" style="position:absolute;inset:0;background:linear-gradient(red,blue);z-index:-1"><div class="before" style="height:100%;background:#111"></div></div></div>
      <div id="page_pc_main_tab" style="position:absolute;inset:0 auto 0 0;width:210px;background:#222"><div id="contentContainer" style="height:100%;background:#333"></div></div>
      <section class="RightContainer_fixture" style="position:absolute;inset:0 0 0 210px">
        <div class="right-container-mask" style="position:absolute;inset:0;background:rgba(0,0,0,.85)"></div>
        <div id="page_pc_main_nav" style="position:relative;height:72px;background:#222"><div class="NavBGContainer_fixture" style="height:100%;background:#333"></div></div>
        <div class="AppScrollContainer_fixture" style="position:relative;height:500px;background:#111"><div id="page_pc_home" style="height:100%;background:linear-gradient(red,red)"><div style="width:100px;height:100px;background:#555"></div></div></div>
        <div id="page_pc_mini_bar" style="position:absolute;bottom:0;width:100%;height:80px"><div data-testid="tid_minibar_default_wrap" style="height:100%;background:#333"><div class="patch" style="height:100%;background:#222"></div></div></div>
      </section></div>`);
  });
  await page.waitForSelector('#shell-test[data-ncmt-surface]');
  await page.evaluate(()=>window.__ncmtSync({glassOpacity:53}));
  for (const [left,top] of [[109,255],[510,35],[510,244],[510,628]]) {
    await checkAlpha(page,53,left,undefined,top);
  }
  await checkAlpha(page,53,260,1,105);
  const scroller=page.locator('#shell-test .AppScrollContainer_fixture');
  await scroller.evaluate(area=>{
    area.querySelector('#page_pc_home').insertAdjacentHTML('beforeend','<div style="height:510px"></div><div id="last-row" style="height:50px;background:#555">last</div>');
  });
  await checkFrosted(page.locator('#shell-test [data-testid=tid_minibar_default_wrap]'));
  assert(await scroller.evaluate(area=>{
    area.scrollTop=area.scrollHeight;
    const last=document.getElementById('last-row').getBoundingClientRect();
    const viewport=area.getBoundingClientRect();
    area.scrollTop=0;
    return last.top>=viewport.top && last.bottom<=viewport.bottom+1;
  }));
  await page.evaluate(()=>{
    document.querySelector('#shell-test #page_pc_mini_bar').innerHTML='<div class="default-bar-wrapper DefaultBarWrapper_fixture" style="height:100%;background:#123"><span data-testid="tid_minibar_title"></span></div>';
    document.querySelector('#shell-test #page_pc_home').outerHTML=`<div id="page_pc_songplay_comment" data-testid="tid_comment_page" style="background:#333">
      <div class="header" data-testid="tid_commentpage_header_info" style="background:#333;height:110px"><div style="background:#333;height:100%"><button style="background:#555">歌曲</button></div></div>
      <div class="CommentTextAreaWrapper_fixture" style="position:sticky;top:0;height:42px"></div>
      <div class="Mask_fixture" style="position:fixed;top:72px;left:0;height:121px;pointer-events:none"><div class="StyledStickyMask_fixture" style="position:absolute;top:-72px;left:0;width:100vw;height:100vh;clip:rect(72px,100vw,185px,210px);background:#333"><div class="StyledBackground_fixture" style="height:100%;background:black"></div></div></div>
      <div id="mod_pc_comment_list"></div></div>`;
  });
  await page.waitForTimeout(250);
  await checkAlpha(page,53,510,undefined,105);
  await checkFrosted(page.locator('#shell-test .default-bar-wrapper'));
  await page.evaluate(()=>window.__ncmtSync({glass:false}));
  await checkAlpha(page,53,510,1,628);
  await checkAlpha(page,53,510,1,105);
  await checkAlpha(page,53,510,1,712);
  await page.evaluate(()=>{
    window.__ncmtSync({glass:true,glassOpacity:75});
    document.querySelector('#shell-test #page_pc_songplay_comment').remove();
  });
  await page.waitForTimeout(250);
  await checkAlpha(page,75,510);
  await checkDock(page);
  await page.evaluate(()=>{
    document.querySelector('#shell-test').remove();
    document.getElementById('isolate-shell').remove();
  });
}

async function checkShortAbout(page) {
  const tab=page.locator('[data-ncmt-tab]');
  const about=page.locator('nav > :last-child');
  await page.evaluate(()=>{
    const main=document.querySelector('main');
    main.firstElementChild.style.height='520px';
    main.lastElementChild.style.minHeight='80px';
    document.querySelector('nav > :last-child').onclick=()=>{main.scrollTop=main.scrollHeight;};
  });
  await about.click();
  await page.waitForTimeout(80);
  assert.equal(await tab.getAttribute('aria-selected'),'false','short About at scroll end');
  await tab.click();
  await page.waitForTimeout(80);
  assert.equal(await tab.getAttribute('aria-selected'),'true');
  await page.locator('main').evaluate(main=>{main.scrollTop=0;});
  await page.waitForTimeout(60);
  await page.locator('main').evaluate(main=>{main.scrollTop=main.scrollHeight;});
  await page.waitForTimeout(60);
  assert.equal(await tab.getAttribute('aria-selected'),'false','manual scroll to About');
  await page.locator('main').evaluate(main=>{
    main.firstElementChild.style.height='';
    main.lastElementChild.style.minHeight='450px';
    main.scrollTop=0;
  });
}

async function checkSticky(page) {
  for (const nested of [false,true]) {
    await page.evaluate(nested=>{
      const bar=`<div class="StyledStickyOper_fixture" style="position:${nested?'sticky':'absolute'};top:0;width:100%;height:62px;background:black;z-index:1"><button>播放</button></div>`;
      document.getElementById('root').insertAdjacentHTML('beforeend',`<div id="sticky-check" style="position:fixed;inset:70px 0 100px 230px;z-index:20">
        ${nested?'':bar}<div data-testid="tid_scroll_container" style="height:100%;overflow:auto"><div style="height:110px"></div>${nested?bar:''}<div style="background:red;height:1100px"></div></div></div>`);
      document.querySelector('#sticky-check [data-testid]').scrollTop=240;
    },nested);
    await page.waitForTimeout(230);
    const button=page.locator('#sticky-check button');
    await button.click({trial:true,timeout:1500});
    await checkAlpha(page,75,550,undefined,105);
    await checkAlpha(page,75,550,1,145);
    await button.evaluate(node=>node.parentElement.style.height='92px');
    await page.waitForTimeout(80);
    await checkAlpha(page,75,550,undefined,145);
    await page.locator('#sticky-check').evaluate(node=>node.remove());
  }
}

async function checkStickyRows(page) {
  await page.evaluate(()=>{
    document.getElementById('root').insertAdjacentHTML('afterbegin',`<section id="sticky-rows" class="RightContainer_rows" style="position:fixed;inset:0;z-index:30">
      <style>
        #root > :not(#sticky-rows) { visibility:hidden!important }
        #sticky-rows .song-row { display:block;width:100%;height:54px;background:#445;padding:0;border:0;color:white }
      </style>
      <div data-testid="tid_scroll_container" class="AppScrollContainer_rows" style="position:absolute;top:72px;left:204px;right:0;height:calc(100% - 155px);overflow:auto">
        <div class="StyledStickyOper_rows" style="position:fixed;top:72px;left:204px;right:20px;height:127px;z-index:31"><div>13 / 12 每日推荐</div><button>播放</button></div>
        <div id="song-box" style="height:100%;overflow:visible"><div style="height:210px"></div></div>
      </div>
      <div class="default-bar-wrapper" style="position:fixed;bottom:0;left:0;right:0;height:83px"></div>
    </section>`);
    const list=document.getElementById('song-box');
    list.innerHTML+=Array.from({length:38},(_,index)=>`<button class="song-row">歌曲 ${index+1}</button>`).join('');
    list.onclick=event=>{list.dataset.played=event.target.textContent;};
  });
  const area=page.locator('#sticky-rows [data-testid=tid_scroll_container]');
  const bar=page.locator('.StyledStickyOper_rows');
  const checkRows=async offsets=>{
    const samples=await area.evaluate(async (area,offsets)=>{
      const header=document.querySelector('.StyledStickyOper_rows');
      const dock=document.querySelector('#sticky-rows .default-bar-wrapper');
      const samples=[];
      for (const offset of offsets) {
        area.scrollTop=offset;
        await new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(done)));
        const start=Math.ceil(header.getBoundingClientRect().bottom);
        const end=dock.getBoundingClientRect().top;
        const songAt=top=>document.elementFromPoint(530,top)?.matches('.song-row');
        let visible=0;
        for (let top=start;top<end;top++) if (songAt(top)) visible++;
        const bleed=[start-1,end].some(top=>document.elementsFromPoint(530,top).some(node=>node.matches('.song-row')));
        samples.push({offset:area.scrollTop,visible,expected:end-start,bleed});
      }
      return samples;
    },offsets);
    for (const sample of samples) {
      assert.equal(sample.visible,sample.expected,`song row pixels at scrollTop=${sample.offset}: ${JSON.stringify(samples)}`);
      assert(!sample.bleed,'songs overlap header or dock');
    }
    return samples;
  };
  const samples=await checkRows([235,464,700,464,235,700]);
  assert.equal(samples[1].visible,470);
  await checkAlpha(page,75,530,undefined,145);
  await checkAlpha(page,75,530,1,660);
  await page.mouse.click(530,310);
  assert.equal(await page.locator('#song-box').getAttribute('data-played'),'歌曲 14');
  await bar.locator('button').click({trial:true});
  await page.waitForTimeout(200);
  await page.locator('#song-box').evaluate(list=>list.style.height='40%');
  await checkRows([700]);
  await page.locator('#song-box').evaluate(list=>list.style.height='auto');
  await checkRows([700]);
  await page.locator('#song-box').evaluate(list=>list.style.height='100%');
  await area.evaluate(area=>area.querySelector('#song-box').insertAdjacentHTML('beforeend','<button class="song-row">最后一首</button>'));
  await checkRows([10000]);
  assert.equal(await page.evaluate(()=>document.elementFromPoint(530,666).textContent),'最后一首');
  await page.setViewportSize({width:932,height:661});
  await checkRows([464,1000]);
  await page.setViewportSize({width:1057,height:752});
  await page.evaluate(()=>window.__ncmtSync({glass:false}));
  assert.equal(await page.locator('[data-ncmt-clip]').count(),0);
  await page.evaluate(()=>window.__ncmtSync({glass:true}));
  await checkRows([700]);
  await area.evaluate(area=>{area.scrollTop=0;area.querySelector('.StyledStickyOper_rows').hidden=true;});
  await page.waitForFunction(()=>!document.querySelector('[data-ncmt-clip]'),null,{timeout:1500});
  assert.equal(await page.evaluate(()=>document.elementFromPoint(530,300).textContent),'歌曲 1');
  await page.evaluate(()=>{localStorage.setItem('currentTheme','dark');window.__ncmtSync({});});
  await bar.evaluate(bar=>{bar.hidden=false;document.body.append(bar);});
  await checkRows([464,700]);
  await checkAlpha(page,75,530,undefined,145);
  await bar.evaluate(bar=>{
    bar.style.transition='transform .18s linear';
    bar.style.transform='translateY(12px)';
  });
  await page.waitForFunction(()=>document.querySelector('.StyledStickyOper_rows').getBoundingClientRect().bottom===211,null,{timeout:1500});
  await checkRows([700]);
  await bar.evaluate(bar=>bar.remove());
  await page.waitForFunction(()=>!document.querySelector('[data-ncmt-clip]'),null,{timeout:1500});
  await page.evaluate(()=>{localStorage.setItem('currentTheme','light');window.__ncmtSync({});});
  await page.locator('#sticky-rows').evaluate(node=>node.remove());
  console.log('PASS nested and portal sticky lists: all 470px visible, clickable rows, resize, append, end and return');
}

async function checkMotion(page,player) {
  await page.evaluate(()=>{
    const nativeButton=document.createElement('button');
    nativeButton.dataset.testid='tid_minibar_default_collect_btn';
    nativeButton.hidden=true;
    nativeButton.onclick=()=>document.body.insertAdjacentHTML('beforeend',`<div class="cmd-modal-wrap" style="position:fixed;inset:15% 29%;z-index:1100">
      <div class="cmd-modal-content" style="height:100%;background:black;color:white;border-radius:12px">
        <div class="cmd-modal-header" style="text-align:center;padding:38px 0 18px;font-size:20px">收藏到歌单</div>
        <div class="cmd-modal-body" style="background:black"><div data-testid="tid_favourite_modal"><div class="SortHeader_fixture" style="padding:10px 26px;background:black">默认排序　　常用优先</div></div></div>
      </div></div>`);
    document.querySelector('#root footer').append(nativeButton);
  });
  const collect=player.locator('[data-action=collect]');
  const box=await collect.boundingBox();
  const center=box.x+box.width/2;
  const scale=()=>collect.evaluate(button=>new DOMMatrix(getComputedStyle(button).transform).a);
  await page.mouse.move(center,box.y-28);
  await page.waitForTimeout(350);
  const nearby=await scale();
  assert(nearby>1 && nearby<1.15,'proximity scale '+nearby);
  await page.mouse.move(center,box.y+box.height/2);
  await page.waitForTimeout(350);
  assert(Math.abs(await scale()-1.28)<.01);
  await page.mouse.down();
  await page.waitForTimeout(115);
  assert(Math.abs(await scale()-.80)<.01);
  await page.mouse.up();
  const bounce=await collect.evaluate(button=>button.getAnimations().flatMap(animation=>animation.effect.getKeyframes().map(frame=>frame.transform).filter(Boolean)));
  assert(bounce.length>=5,'double rebound '+JSON.stringify(bounce));
  await page.mouse.move(500,320);
  await page.waitForTimeout(400);
  assert.equal(await scale(),1);
  assert.equal(await page.locator('.cmd-modal-content').evaluate(node=>getComputedStyle(node).backgroundColor),'rgb(0, 0, 0)');
  await page.evaluate(()=>window.__ncmtSync({glass:true,glassActive:true,glassOpacity:68}));
  assert(await page.evaluate(()=>document.documentElement.classList.contains('ncmt-glass')));
  await checkFrosted(page.locator('.cmd-modal-content'));
  await checkFrosted(page.locator('.SortHeader_fixture'));
  assert.equal(await page.locator('.cmd-modal-body').evaluate(node=>getComputedStyle(node).backgroundColor),'rgba(0, 0, 0, 0)');
  await page.screenshot({path:path.join(output,'fixture-collect.png')});
  await page.locator('.cmd-modal-wrap').evaluate(node=>node.remove());
  await page.locator('[data-testid=tid_minibar_default_collect_btn]').evaluate(node=>node.remove());
  await page.keyboard.press('Tab');
  assert.equal(await player.locator('[data-action=comments]').evaluate(button=>{button.focus();return getComputedStyle(button).outlineStyle;}),'none');
  for (const selector of ['.nc-duration input','.nc-volume input']) {
    const range=player.locator(selector);
    const bounds=await range.boundingBox();
    const thick=()=>range.evaluate(element=>{
      const probe=document.createElement('div');
      probe.style.position='absolute';
      probe.style.height=getComputedStyle(element).getPropertyValue('--nc-track-height');
      element.after(probe);
      const height=probe.getBoundingClientRect().height;
      probe.remove();
      return height;
    });
    await page.mouse.move(bounds.x+80,bounds.y-4);
    await page.waitForTimeout(80);
    const near=await thick();
    assert(near>5 && near<9,'range proximity '+near);
    await page.mouse.move(bounds.x+80,bounds.y+bounds.height/2);
    await page.mouse.down();
    await page.mouse.move(bounds.x+120,bounds.y+bounds.height/2);
    assert.equal(await thick(),12);
    assert.equal((await range.boundingBox()).height,bounds.height);
    await page.mouse.up();
  }
  await page.emulateMedia({reducedMotion:'reduce'});
  await page.mouse.move(center,box.y+box.height/2);
  await page.waitForTimeout(80);
  assert.equal(await scale(),1);
  await page.mouse.move(0,0);
  await page.emulateMedia({reducedMotion:'no-preference'});
  console.log('PASS proximity, press, release, slider drag, native collection dialog and reduced motion');
}

async function checkFocus(control) {
  const result=await control.evaluate(element=>{
    element.focus({preventScroll:true});
    const style=getComputedStyle(element);
    return [document.activeElement===element,style.outlineStyle,style.boxShadow];
  });
  assert.deepEqual(result,[true,'none','none']);
}

async function checkSettingChoices(page,player,shot) {
  const pane = player.locator('.nc-settings');
  const menu = pane.locator('[role=listbox]');
  const options = menu.locator('[role=option]');
  const order = pane.locator('[data-choice="swap-trans-roman-line"]');
  const background = pane.locator('[data-choice="background-type"]');
  const tab = index=>pane.locator(`[data-category="${index}"]`).click();
  const value = key=>page.evaluate(name=>window.testPlugin.settings.get(name),key);
  const closed = async button=>{
    await menu.waitFor({state:'hidden'});
    assert.equal(await button.getAttribute('aria-expanded'),'false');
    assert.equal(await player.getAttribute('data-page'),'settings');
  };
  async function inspect(button,labels,name,above=false,zoom=1) {
    await button.click();
    await menu.waitFor({state:'visible'});
    await pane.evaluate(element=>Promise.all(element.getAnimations({subtree:true}).map(animation=>animation.finished)));
    assert.equal(await button.getAttribute('aria-expanded'),'true');
    assert.deepEqual(await options.allTextContents(),labels);
    const selected = menu.locator('[aria-selected=true]');
    assert.equal(await selected.textContent(),await button.textContent());
    assert.equal(await selected.locator('svg').evaluate(icon=>getComputedStyle(icon).color),'rgb(255, 149, 168)');
    assert.equal(await button.evaluate(element=>getComputedStyle(element).transform),'none');
    assert(await button.locator('span').evaluate(text=>text.scrollWidth<=text.clientWidth && text.scrollHeight<=text.clientHeight));
    await checkFrosted(menu);
    const anchor = await button.boundingBox();
    const labelTop = await button.evaluate(element=>element.previousElementSibling.getBoundingClientRect().top);
    const box = await menu.boundingBox();
    const viewport = page.viewportSize();
    assert(Math.abs(box.width/zoom-196)<1 && Math.abs(box.x+box.width-anchor.x-anchor.width)<1,JSON.stringify({box,anchor}));
    const gap = above ? Math.min(labelTop,anchor.y)-box.y-box.height : box.y-anchor.y-anchor.height;
    assert(Math.abs(gap/zoom-6)<1,JSON.stringify({box,anchor,labelTop}));
    assert(box.x>=0 && box.y>=0 && box.x+box.width<=viewport.width && box.y+box.height<=viewport.height);
    assert(await options.evaluateAll(items=>items.every(item=>item.offsetHeight===40 && item.scrollWidth<=item.clientWidth)));
    await shot(name);
  }
  assert.equal(await pane.locator('select').count(),0,'AMLL choices must not open a native popup');
  const orderLabels = ['原文、翻译、音译','原文、音译、翻译'];
  const backgrounds = ['流体','简化流体','纯色'];
  const initialOrder = await value('swap-trans-roman-line');
  const initialBackground = await value('background-type');
  await inspect(order,orderLabels,'order');
  await page.keyboard.press('End');
  await page.keyboard.press('Escape');
  await closed(order);
  assert(await order.evaluate(element=>element===document.activeElement));
  assert.equal(await value('swap-trans-roman-line'),initialOrder);
  await page.keyboard.press('Enter');
  await page.keyboard.press('Home');
  await page.keyboard.press('ArrowDown');
  await page.keyboard.press('Enter');
  await closed(order);
  assert.equal(await value('swap-trans-roman-line'),true);
  await order.click();
  await options.first().click();
  assert.equal(await value('swap-trans-roman-line'),false);
  await tab(2);
  await inspect(background,backgrounds,'background-type');
  for (const [index,expected] of [[1,'fake-liquid'],[0,'liquid-eplor'],[2,'custom-solid-color']]) {
    if (index!==1) await background.click();
    await options.nth(index).click();
    await closed(background);
    assert.equal(await value('background-type'),expected);
    assert.equal(await background.textContent(),backgrounds[index]);
  }
  await page.waitForFunction(()=>{
    const saved=JSON.parse(localStorage.getItem('ncmt.v3.amll-data/amll-settings.json')||'{}');
    return saved['swap-trans-roman-line']===false && saved['background-type']==='custom-solid-color';
  });
  await background.click();
  await pane.locator('.nc-heading strong').click();
  await closed(background);
  await background.click();
  await tab(0);
  await menu.waitFor({state:'hidden'});
  assert.equal(await order.textContent(),orderLabels[0]);
  await tab(2);
  assert.equal(await background.textContent(),backgrounds[2]);
  await page.setViewportSize({width:580,height:570});
  await page.emulateMedia({reducedMotion:'reduce'});
  await inspect(background,backgrounds,'background-small',true);
  await pane.locator('.nc-scroll').evaluate(list=>list.scrollTop=50);
  await closed(background);
  assert.equal(await value('background-type'),'custom-solid-color');
  await page.evaluate(()=>window.testPlugin.settings.reset(['background-type','swap-trans-roman-line']));
  assert.equal(await value('background-type'),initialBackground);
  assert.equal(await value('swap-trans-roman-line'),initialOrder);
  await page.emulateMedia({reducedMotion:'no-preference'});
  await page.setViewportSize({width:1057,height:752});
  await tab(0);
  assert.equal(await order.textContent(),orderLabels[Number(initialOrder)]);
  await page.evaluate(()=>window.__ncmtSync({glass:true,glassActive:true,glassOpacity:68}));
  for (const zoom of [1.25,1.5]) {
    await player.evaluate((view,scale)=>view.style.zoom=scale,zoom);
    await inspect(order,orderLabels,`order-zoom-${zoom*100}`,zoom===1.5,zoom);
    await page.evaluate(()=>window.dispatchEvent(new Event('blur')));
    await closed(order);
  }
  await player.evaluate(view=>view.style.removeProperty('zoom'));
  console.log('PASS AMLL glass choices, placement, keyboard, typed persistence, dismiss and reset');
}

async function checkBarTargets(page) {
  await page.evaluate(()=>{
    const bar = document.querySelector('footer');
    bar.innerHTML = `<div class="side" style="padding:5px"><div class="left"><div class="songPlayInfo_fixture"><div class="info-wrapper" style="padding:8px">
      <div data-testid="tid_minibar_title" class="title-container"><span class="main-title"><a role="button"><span class="marquee-item">滚动歌名</span></a></span><a class="author"><span>歌手</span></a></div>
      <button data-testid="tid_minibar_default_collect_btn">收藏</button><div class="red-star-comment-wrapper" role="button">评论</div><input type="range"></div></div></div></div>`;
    window.barEvents=[];
    bar.addEventListener('click',event=>window.barEvents.push(event.target.textContent));
  });
  for (const modern of [false,true]) {
    if (modern) await page.evaluate(()=>{
      const bar=document.querySelector('footer');
      bar.removeAttribute('data-testid');
      bar.className='default-bar-wrapper DefaultBarWrapper_fixture';
    });
    for (const selector of ['.author span','button','.red-star-comment-wrapper']) await page.locator('footer '+selector).click();
    await page.locator('footer .marquee-item').click({modifiers:['Shift']});
    assert.deepEqual(await page.evaluate(()=>window.barEvents.splice(0)),['歌手','收藏','评论','滚动歌名']);
    await page.locator('footer input').click();
    assert.deepEqual(await page.evaluate(()=>window.barEvents.splice(0)),['']);
    for (const selector of ['.marquee-item','.info-wrapper','.side']) {
      const count=await page.evaluate(()=>window.nativeUp);
      await page.locator('footer '+selector).click({position:{x:selector==='.side'?1:3,y:3}});
      assert.deepEqual(await page.evaluate(()=>[window.nativeUp,window.barEvents.length,document.getElementById('amll-view').classList.contains('nc-open')]),[count,0,true]);
      await page.keyboard.press('Escape');
      await page.waitForTimeout(210);
    }
    await page.evaluate(()=>{
      const source=document.querySelector('footer .marquee-item');
      source.ondragstart=()=>{
        document.getElementById('root').classList.add('drop-disabled');
        document.body.insertAdjacentHTML('beforeend','<div class="StyledDragLayer_fixture">预览</div>');
      };
      source.ondragend=()=>{
        document.getElementById('root').classList.remove('drop-disabled');
        document.querySelector('.StyledDragLayer_fixture')?.remove();
      };
    });
    for (const stop of ['Escape','blur','mousemove','mouseup','lostpointercapture','dragend']) {
      await page.locator('footer .marquee-item').dispatchEvent('dragstart');
      assert.equal(await page.locator('.StyledDragLayer_fixture').count(),1);
      if (stop==='Escape') await page.keyboard.press(stop);
      else if (stop==='blur') await page.evaluate(()=>window.dispatchEvent(new Event('blur')));
      else await page.locator('footer .marquee-item').dispatchEvent(stop,{buttons:0});
      await page.waitForFunction(()=>!document.querySelector('.drop-disabled,.StyledDragLayer_fixture,.nc-open'),null,{timeout:1000});
    }
  }
  await page.evaluate(()=>{
    window.__ncmtSync({glass:true,glassActive:true});
    window.glassLost=false;
    window.glassObserver=new MutationObserver(changes=>{
      if (!document.documentElement.classList.contains('ncmt-glass') || changes.some(change=>!change.oldValue.includes('ncmt-glass'))) window.glassLost=true;
    });
    window.glassObserver.observe(document.documentElement,{attributes:true,attributeFilter:['class'],attributeOldValue:true});
  });
  for (let index=0;index<20;index++) {
    await page.locator('footer .marquee-item').click();
    await page.waitForTimeout(235);
    assert(await page.locator('#amll-view.nc-open').isVisible());
    await page.keyboard.press('Escape');
    await page.waitForTimeout(205);
    assert(!await page.locator('#amll-view').isVisible());
  }
  assert.equal(await page.evaluate(()=>{window.glassObserver.disconnect();return window.glassLost;}),false);
  console.log('PASS two minibar layouts, drag cleanup, 20 AMLL cycles without losing glass');
}

async function run() {
  const browser = await chromium.launch({channel:'msedge',headless:true});
  try {
    for (const enabled of [false,true]) {
      const page = await browser.newPage({viewport:{width:1057,height:752}});
      const coverImage = Buffer.from(await page.evaluate(()=>{
        const canvas = document.createElement('canvas');
        canvas.width = canvas.height = 320;
        const context = canvas.getContext('2d');
        const gradient = context.createLinearGradient(0,0,260,300);
        gradient.addColorStop(0,'#201420'); gradient.addColorStop(.47,'#c05472'); gradient.addColorStop(1,'#302437');
        context.fillStyle = gradient; context.fillRect(0,0,320,320);
        context.fillStyle = 'white'; context.font = '600 27px Segoe UI'; context.fillText('Playback fixture',26,252);
        return canvas.toDataURL().split(',')[1];
      }),'base64');
      const messages = [];
      const requests = [];
      const errors = [];
      page.setDefaultTimeout(5000);
      page.on('pageerror', error => errors.push(error.message));
      page.on('console', item => { if (item.text().includes('[NCMT]')) errors.push(item.text()); });
      await page.route('**/*', route => {
        const url = new URL(route.request().url());
        if (url.hostname === 'raw.githubusercontent.com') {
          requests.push(url.pathname);
          assert.equal(route.request().headers().cookie,undefined);
          assert.equal(route.request().headers().referer,undefined);
          if (url.pathname === '/amll-dev/amll-ttml-db/main/ncm-lyrics/186016.ttml') {
            if (online) return route.continue();
            return route.fulfill({body:sample,contentType:'application/ttml+xml',headers:{'access-control-allow-origin':'*'}});
          }
        }
        if (url.hostname === 'music.163.com' && url.pathname.includes('comment')) {
          requests.push(url.pathname);
          const entry = {commentId:52,user:{nickname:'听众'},content:'热门评论正文',timeStr:'昨天',liked:false,likedCount:9,replyCount:2};
          const payload = {code:200,total:1286,comments:[{...entry,content:'最新评论正文'}],hotComments:[entry],data:{comments:[{...entry,content:'楼层回复正文'}]}};
          return route.fulfill({json:payload,headers:{'access-control-allow-origin':'http://fixture.test','access-control-allow-credentials':'true'}});
        }
        if (url.pathname === '/api/song/lyric/v1') {
          requests.push('ncm:' + url.searchParams.get('id'));
          return route.fulfill({json:{code:200,lrc:{lyric:'[00:00.00]First line\n[00:05.00]Second line\n[00:10.00]Third line'}},headers:{'access-control-allow-origin':'*'}});
        }
        if (url.hostname === '127.0.0.1') {
          messages.push([url.pathname,Object.fromEntries(url.searchParams)]);
          return route.fulfill({body:gif,contentType:'image/gif'});
        }
        if (url.hostname === 'fixture.test' && url.pathname === '/cover.png') return route.fulfill({body:coverImage,contentType:'image/png'});
        if (url.hostname === 'fixture.test') return route.fulfill({contentType:'text/html',body:'<!doctype html><html><head><meta charset="utf-8"></head><body><div id="root"></div></body></html>'});
        return route.fulfill({status:404,body:'',headers:{'access-control-allow-origin':'*'}});
      });
      await page.goto('http://fixture.test/app.html');
      await page.evaluate(amll => {
        window.testContext = {port:8012,token:'fixture',browser:3,epoch:1,config:{enabled:false,amll,source:'apps',respect:true,glass:false,glassOpacity:75,glassActive:false}};
        window.APP_CONF = {appver:'3.1.44.205670'};
        window.nativeEvents = {};
        window.channel = {registerCall(name,handler){window.nativeEvents[name]=handler;},call(){},encryptId(){return 'fixture';}};
      },enabled);
      const script = combined(output,enabled).replace('await load();','window.testPlugin=plugin; await load();');
      await page.evaluate(script);
      await page.evaluate(() => {
        const root = document.getElementById('root');
        root.innerHTML='<nav style="width:772px;margin-left:236px"><button>账号</button><button>常规</button><button>关于网易云音乐</button></nav><main style="margin-left:236px;width:772px;height:430px;overflow:auto"><section><h3>常规</h3>常规内容</section><section style="min-height:450px"><h3>关于网易云音乐</h3>版本</section></main><footer data-testid="tid_minibar_default_wrap"><button class="miniVinylWrapper">封面</button><span data-testid="tid_minibar_title">标题</span></footer>';
        window.playing={resourceTrackId:12345,playId:'track-1',resourceName:'Playback fixture',resourceArtists:[{id:7,name:'测试歌手'}],resourceDuration:180,resourceCoverUrl:'http://fixture.test/cover.png'};
        const store={getState:()=>({playing:window.playing}),subscribe:handler=>{window.notifyStore=handler;return ()=>{};}};
        root._reactRootContainer={_internalRoot:{current:{child:{child:{memoizedProps:{store}}}}}};
      });
      await page.waitForFunction(()=>document.querySelector('[data-ncmt-tab]'),null,{timeout:5000});
      assert.equal(await page.locator('#ncmt-entry,#ncmt-panel').count(),0);
      await page.evaluate(() => {
        document.querySelector('nav').innerHTML='<span>账号</span><span>常规</span><span>系统</span><span>播放</span><span>消息与隐私</span><span>快捷键</span><span>音质与下载</span><span>桌面歌词</span><span>工具</span><span>关于网易云音乐</span>';
        window.__ncmtSync({glass:true,glassActive:true});
      });
      assert(await page.evaluate(()=>document.documentElement.classList.contains('ncmt-glass')));
      await checkAlpha(page,75);
      for (const percent of [40,95,75]) {
        await page.evaluate(glassOpacity=>window.__ncmtSync({glassOpacity}),percent);
        await checkAlpha(page,percent);
      }
      await checkAlpha(page,75,423);
      await checkShell(page);
      await checkShortAbout(page);
      await checkSticky(page);
      await checkStickyRows(page);
      console.log('PASS glass alpha, settings, both mini bars, comment header, opaque cards and glass off');
      await page.evaluate(()=>document.getElementById('root').insertAdjacentHTML('beforeend','<div id="mod_pc_lyric_record" style="height:160px">native</div>'));
      await page.waitForFunction(()=>!document.documentElement.classList.contains('ncmt-glass'),null,{timeout:3000});
      await page.evaluate(()=>document.getElementById('mod_pc_lyric_record').remove());
      await page.waitForFunction(()=>document.documentElement.classList.contains('ncmt-glass'),null,{timeout:3000});
      await page.evaluate(()=>document.getElementById('root').insertAdjacentHTML('beforeend','<div class="songDetailPage" hidden style="height:120px">detail</div>'));
      await page.waitForTimeout(650);
      await page.evaluate(()=>document.querySelector('.songDetailPage').hidden=false);
      await page.waitForFunction(()=>!document.documentElement.classList.contains('ncmt-glass'),null,{timeout:3000});
      await page.evaluate(()=>document.querySelector('.songDetailPage').hidden=true);
      await page.waitForFunction(()=>document.documentElement.classList.contains('ncmt-glass'),null,{timeout:3000});
      await page.locator('[data-ncmt-tab]').click({timeout:5000});
      assert.equal(await page.locator('[data-ncmt-bar] > *').count(),11);
      assert(await page.locator('[data-ncmt-bar]').evaluate(bar=>bar.scrollWidth<=bar.clientWidth && getComputedStyle(bar).flexWrap==='nowrap'));
      const background = ()=>page.locator('#ncmt-plugins').evaluate(node=>getComputedStyle(node).backgroundColor);
      assert.equal(await background(),'rgba(0, 0, 0, 0)');
      await page.evaluate(()=>window.__ncmtSync({glass:false}));
      assert.equal(await background(),'rgb(255, 255, 255)');
      await page.evaluate(()=>{localStorage.setItem('currentTheme','dark');window.__ncmtSync({});});
      assert.equal(await background(),'rgb(33, 34, 36)');
      await page.evaluate(()=>{localStorage.removeItem('currentTheme');window.__ncmtSync({});});
      assert.equal(await background(),'rgb(33, 34, 36)');
      await page.evaluate(()=>{localStorage.setItem('currentTheme','light');window.__ncmtSync({});});
      assert.equal(await background(),'rgb(255, 255, 255)');
      await page.evaluate(()=>{localStorage.setItem('currentTheme','dark');window.__ncmtSync({});});
      await page.evaluate(()=>window.__ncmtSync({glass:true}));
      assert.equal(await background(),'rgba(0, 0, 0, 0)');
      await page.locator('[data-setting=enabled]').click();
      await page.waitForFunction(()=>!document.querySelector('[data-setting=source]').matches(':disabled'),null,{timeout:4000});
      await page.locator('[data-setting=glassOpacity]').fill('65');
      await page.waitForTimeout(150);
      assert(messages.some(([key,params])=>key==='/set' && params.enabled==='1'));
      assert(messages.some(([key,params])=>key==='/set' && params.glass_opacity==='65'));
      await page.evaluate(()=>window.testContext.epoch++);
      await page.evaluate(script);
      assert.equal(await page.locator('#ncmt-entry,#ncmt-panel').count(),0);
      assert.equal(await page.locator('[data-ncmt-tab]').count(),1);
      if (enabled) {
        await page.waitForFunction(()=>!document.querySelector('[data-lyrics]').disabled,null,{timeout:10000}).catch(error=>{throw new Error([error.message,...errors,messages.map(([,params])=>params.state).join(',')].join('\n'));});
        await page.screenshot({path:path.join(output,'fixture-plugins.png')});
        await page.locator('[data-lyrics]').click();
        await page.waitForTimeout(250);
        await page.screenshot({path:path.join(output,'fixture-amll-settings.png')});
        await page.waitForFunction(()=>window.testPlugin?.musicStatus?.getMusicId()==='12345',null,{timeout:5000});
        assert.equal(await page.evaluate(()=>window.testPlugin.musicStatus.getMusicDuration()),180000);
        await page.evaluate(()=>{
          window.nativeEvents['audioplayer.onLoad']('track-1',{duration:180});
          window.nativeEvents['audioplayer.onPlayState']('track-1','track-1|resume');
          window.nativeEvents['audioplayer.onPlayProgress']('track-1',14,180);
          window.testPlugin.musicStatus.onMusicLoad('',{duration:0});
          window.notifyStore();
        });
        const times = page.locator('#amll-view .nc-duration span');
        await page.waitForFunction(()=>document.querySelector('.nc-duration input').value==='14000',null,{timeout:2500});
        assert.deepEqual(await times.allTextContents(),['0:14','−2:46']);
        assert.equal(await page.evaluate(()=>window.testPlugin.musicStatus.audioId),'track-1');
        const playback = await page.evaluate(()=>{
          const status = window.testPlugin.musicStatus;
          const events = window.nativeEvents;
          events['audioplayer.onLoad']('track-1',{duration:180});
          events['audioplayer.onPlayState']('track-1','track-1|resume');
          events['audioplayer.onPlayProgress']('track-1',14,180);
          window.notifyStore();
          const progress = status.musicPlayProgress;
          events['audioplayer.onPlayProgress']('track-1',2,180);
          const seek = status.musicPlayProgress;
          events['audioplayer.onLoad']('track-2',{duration:160});
          if (status.getMusicDuration()!==180000) throw new Error('early next load replaced current duration');
          let changed = false;
          status.addEventListener('load',()=>{changed = status.getMusicId()==='67890';});
          window.playing={...window.playing,resourceTrackId:67890,playId:'track-2',resourceName:'Second fixture',resourceDuration:0};
          window.notifyStore();
          events['audioplayer.onLoad']('track-1',{duration:180});
          events['audioplayer.onPlayProgress']('track-1',55,180);
          events['audioplayer.onPlayState']('track-2','track-2|resume');
          return [progress,seek,changed,status.getMusicId(),status.getMusicDuration()];
        });
        assert.deepEqual(playback,[14000,2000,true,'67890',160000]);
        const player = page.locator('#amll-view');
        assert.equal(await page.evaluate(()=>window.testPlugin.musicStatus.musicPlayProgress),0);
        await page.waitForTimeout(570);
        const geometry = ()=>player.evaluate(view=>Array.from(view.querySelectorAll('.nc-cover,.nc-song,.nc-duration,.nc-transport,.nc-volume'),element=>{
          const {x,y,width,height}=element.getBoundingClientRect();
          return [x,y,width,height].map(Math.round);
        }));
        const positions = await geometry();
        console.log('Layout: '+JSON.stringify(positions));
        assert(Math.abs(positions[0][0]-81)<=2 && Math.abs(positions[0][1]-120)<=3 && positions[0][2]===312);
        assert(Math.abs(positions[1][1]-464)<=3 && Math.abs(positions[3][1]-576)<=3);
        const font = player.locator('[data-key="ncmt-font-size"]');
        assert.equal(await font.inputValue(),'40');
        await font.fill('43');
        await player.locator('.nc-settings [data-toggle="show-translated-line"]').click();
        await page.waitForFunction(()=>JSON.parse(localStorage.getItem('ncmt.v3.amll-data/amll-settings.json')||'{}')['ncmt-font-size']===43,null,{timeout:5000});
        await page.keyboard.press('Escape');
        await page.waitForTimeout(225);
        assert(!await player.isVisible());
        await page.evaluate(()=>{
          const cover = document.querySelector('.miniVinylWrapper');
          cover.addEventListener('click',()=>window.nativeClicks=(window.nativeClicks||0)+1);
          cover.parentElement.addEventListener('mouseup',()=>window.nativeUp=(window.nativeUp||0)+1);
        });
        await page.locator('.miniVinylWrapper').click({modifiers:['Shift']});
        assert.equal(await page.evaluate(()=>window.nativeClicks),1);
        assert(!await page.evaluate(()=>document.body.classList.contains('amll-lyric-page-open')));
        await page.evaluate(()=>window.__ncmtSync({glass:true,glassActive:true}));
        await page.locator('.miniVinylWrapper').click();
        assert.deepEqual(await page.evaluate(()=>[window.nativeClicks,window.nativeUp]),[1,1]);
        assert(await page.evaluate(()=>document.body.classList.contains('amll-lyric-page-open')));
        assert(await page.evaluate(()=>document.documentElement.classList.contains('ncmt-glass')));
        await page.waitForFunction(()=>document.getElementById('amll-view').textContent.includes('First line'),null,{timeout:8000});
        await page.waitForTimeout(320);
        assert.deepEqual(await geometry(),positions);
        const command = name=>player.locator(`[data-action="${name}"]`).first().click({timeout:3000});
        const shot = name=>page.screenshot({path:path.join(output,'fixture-'+name+'.png')});
        await shot('lyrics');
        await page.waitForFunction(()=>document.querySelector('.amll-background-render-wrapper canvas')?.width>0,null,{timeout:3500});
        const backgroundFrame=()=>page.screenshot({clip:{x:300,y:28,width:280,height:60}});
        const firstFrame=await backgroundFrame();
        await page.waitForTimeout(400);
        assert(!firstFrame.equals(await backgroundFrame()),'playing background should move');
        assert.equal(await player.locator('[data-action=back]').evaluate(button=>{button.focus();return getComputedStyle(button).outlineStyle;}),'none');
        await page.evaluate(()=>window.nativeEvents['audioplayer.onPlayState']('track-2','track-2|pause'));
        await page.waitForTimeout(660);
        const paused=await geometry();
        assert.equal(paused[0][2],234);
        assert.deepEqual(paused.slice(1),positions.slice(1));
        await page.evaluate(()=>window.nativeEvents['audioplayer.onPlayState']('track-2','track-2|resume'));
        await page.waitForTimeout(560);
        assert.deepEqual(await geometry(),positions);
        await page.emulateMedia({reducedMotion:'reduce'});
        assert.equal(await player.locator('.nc-cover').evaluate(element=>getComputedStyle(element).transitionDuration),'0s');
        await page.emulateMedia({reducedMotion:'no-preference'});
        const active = player.locator('.nc-lines [class*="lyricMainLine-"]').first();
        await active.waitFor({state:'visible'});
        const metrics = await active.evaluate(line=>{
          const rect = line.getBoundingClientRect();
          return [rect.x,rect.y,parseFloat(getComputedStyle(line).fontSize)];
        });
        console.log('Lyric line:',metrics);
        assert(metrics[0] > 450 && metrics[1] > 55 && metrics[1] < 660 && metrics[2]===43);
        await page.evaluate(()=>window.__ncmtSync({glass:false}));
        await checkMotion(page,player);
        await command('more');
        await checkFrosted(player.locator('.nc-quick'));
        await checkFocus(player.locator('.nc-quick button').first());
        assert.equal(await player.locator('.nc-quick [data-toggle="show-translated-line"]').getAttribute('aria-checked'),'false');
        await shot('quick');
        await command('settings');
        await checkFocus(player.locator('.nc-settings .nc-tabs button').first());
        await checkFocus(player.locator('.nc-duration input'));
        await checkSettingChoices(page,player,shot);
        for (const index of [1,2,3,4,0]) {
          await player.locator(`[data-category="${index}"]`).click();
          assert(await player.locator('.nc-settings .nc-option').count()>0);
        }
        await command('back');
        await command('comments');
        const comments = player.locator('.nc-comments');
        await comments.getByText('热门评论正文').waitFor({timeout:4000});
        await checkFocus(comments.locator('.nc-vote').first());
        await checkFocus(comments.locator('input'));
        assert.equal(await player.evaluate(view=>view.scrollTop),0);
        assert.deepEqual(await geometry(),positions);
        await shot('comments');
        assert(!await active.isVisible());
        await comments.locator('.nc-floor').first().click();
        await comments.getByText('楼层回复正文').waitFor({timeout:3000});
        await comments.locator('.nc-vote').first().click();
        await comments.locator('.nc-vote[aria-pressed=true]').waitFor({timeout:3000});
        await comments.getByText('回复',{exact:true}).first().click();
        await comments.locator('input').fill('隔离测试');
        await comments.locator('[type=submit]').click();
        await comments.getByText('最新评论正文').waitFor({timeout:3000});
        assert(requests.includes('/api/v1/resource/comments/reply'));
        for (const [width,height] of [[1366,860],[820,630],[580,720],[1057,752]]) {
          await page.setViewportSize({width,height});
          await page.waitForTimeout(70);
          const overlap = await player.evaluate(view=>{
            const left=view.querySelector('.nc-left').getBoundingClientRect();
            const right=view.querySelector('.nc-comments').getBoundingClientRect();
            return left.right>right.left+1 && left.bottom>right.top+1 || right.right>innerWidth || right.bottom>innerHeight;
          });
          assert(!overlap,'overlap at '+width);
        }
        await command('back');
        assert.equal(await player.getAttribute('data-page'),'lyrics');
        await command('back');
        await page.waitForTimeout(240);
        assert(!await player.isVisible());
        await page.locator('[data-testid=tid_minibar_title]').click();
        assert.equal(await page.evaluate(()=>window.nativeUp),1);
        await page.waitForTimeout(230);
        assert(await player.isVisible());
        const community = requests.findIndex(value=>value.endsWith('/67890.ttml'));
        assert(community>=0 && requests.indexOf('ncm:67890')>community,JSON.stringify(requests));
        console.log('PASS AMLL load, seek, late metadata and lyric fallback');
        const playbackControls = await page.evaluate(()=>{
          const status = window.testPlugin.musicStatus;
          const play = document.createElement('button');
          play.id = 'btn_pc_minibar_play';
          play.className = 'play-pause-btn';
          document.querySelector('footer').append(play);
          const calls = [];
          play.onclick = () => calls.push(play.classList.toggle('play-pause-btn') ? 'resume' : 'pause');
          window.channel.call = (name,callback,...args) => calls.push([name,args[0],args[2]]);
          status.pause();
          status.resume();
          status.seekToPosition(21500);
          return calls;
        });
        assert.deepEqual(playbackControls,['pause','resume',['audioplayer.seek','track-2',21.5]]);
        const slider=player.locator('.nc-duration input');
        const bounds=await slider.boundingBox();
        await page.mouse.move(bounds.x+12,bounds.y+bounds.height/2);
        await page.mouse.down();
        await page.mouse.move(bounds.x+bounds.width/2,bounds.y+bounds.height/2,{steps:4});
        await page.evaluate(()=>window.nativeEvents['audioplayer.onPlayProgress']('track-2',23,160));
        await page.waitForTimeout(60);
        assert(Math.abs(Number(await slider.inputValue())-80000)<600);
        await page.mouse.up();
        assert(Math.abs(await page.evaluate(()=>window.testPlugin.musicStatus.musicPlayProgress)-80000)<600);
        await slider.press('Home');
        assert.equal(await page.evaluate(()=>window.testPlugin.musicStatus.musicPlayProgress),0);
        console.log('PASS background frames, pause/resume, reduced motion, scrub preview and reverse seek');
        const pending = page.waitForResponse(response=>response.url().endsWith('/186016.ttml'),{timeout:9000});
        await page.evaluate(()=>{
          window.playing={...window.playing,resourceTrackId:186016,playId:'track-3',resourceName:'TTML fixture',resourceDuration:0};
          window.notifyStore();
          window.playing.resourceDuration=160;
          window.notifyStore();
        });
        assert.equal(await page.evaluate(()=>window.testPlugin.musicStatus.getMusicDuration()),160000);
        const response = await pending;
        assert.equal(response.status(),200);
        const source = await response.text();
        const timing = await page.evaluate(text=>{
          const xml = new DOMParser().parseFromString(text,'application/xml');
          const line = Array.from(xml.getElementsByTagNameNS('*','p')).find(row=>row.querySelectorAll('span[begin][end]').length>1);
          const words = Array.from(line?.querySelectorAll('span[begin][end]') || []);
          if (words.length < 2) return null;
          const begin = words[0].getAttribute('begin').split(':').reduce((total,part)=>total*60+Number(part),0);
          window.nativeEvents['audioplayer.onPlayProgress']('track-3',begin+0.1,160);
          return {count:words.length,line:words.map(word=>word.textContent).join('').replace(/\s/g,'')};
        },source);
        assert(timing?.count>1 && timing.line.length>1);
        await page.waitForFunction(line=>document.getElementById('amll-view').textContent.replace(/\s/g,'').includes(line),timing.line,{timeout:9000});
        await page.waitForTimeout(900);
        const rendered = await page.locator('#amll-view').evaluate(view=>view.textContent.replace(/\s/g,''));
        assert(rendered.includes(timing.line) && !rendered.includes('Firstline'),'TTML should remain selected when other sources finish');
        console.log('PASS controls, TTML word timings and rendered text, online='+online+', bytes='+Buffer.byteLength(source));
        await page.keyboard.press('Escape');
        await page.waitForTimeout(220);
        await checkBarTargets(page);
        const fixture = await page.evaluate(()=>({context:window.testContext,playing:window.playing}));
        await page.reload();
        await page.evaluate(({context,playing})=>{
          window.testContext=context;
          window.APP_CONF={appver:'3.1.44.205670'};
          window.delayedChannel={registerCall(){},call(){},encryptId(){return 'fixture';}};
          const store={getState:()=>({playing}),subscribe:()=>()=>{}};
          const root=document.getElementById('root');
          root.innerHTML='<footer><button class="miniVinylWrapper">封面</button></footer>';
          root._reactRootContainer={_internalRoot:{current:{memoizedProps:{store}}}};
        },fixture);
        await page.evaluate(script);
        await page.waitForFunction(()=>document.querySelector('[data-ncmt-surface]') || document.querySelector('style')?.textContent.includes('ncmt-glass'));
        await page.locator('.miniVinylWrapper').click();
        await page.evaluate(()=>{window.channel=window.delayedChannel;});
        await page.waitForFunction(()=>window.testPlugin?.settings?.ready(),null,{timeout:8000});
        await page.waitForSelector('#amll-view.nc-open',{timeout:4000});
        assert.deepEqual(await page.evaluate(()=>[window.testPlugin.settings.get('ncmt-font-size'),window.testPlugin.settings.get('show-translated-line')]),[43,false]);
        console.log('PASS original AMLL setting survives full reload');
      } else assert.equal(await page.locator('#amll-view').count(),0);
      assert(messages.some(([key,params])=>key==='/ack' && params.epoch==='2'));
      assert.deepEqual(errors,[]);
      console.log('PASS delayed root, independent switches, epoch recovery, AMLL='+enabled);
      await page.close();
    }
  } finally {await browser.close();}
}
run().catch(error=>{console.error(error);process.exitCode=1;});
