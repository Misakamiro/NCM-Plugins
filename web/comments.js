function playerComments(pane,status) {
  pane.innerHTML = `<div class="nc-heading"><strong>评论 <small></small></strong><div class="nc-tabs"><button data-order="hot">热门</button><button data-order="latest">最新</button></div></div>
    <div class="nc-scroll"></div><div class="nc-feedback" aria-live="polite"></div>
    <form><input placeholder="写下你的评论..." aria-label="写下你的评论" maxlength="140">${action('cancel','取消回复','x',16)}${action('emoji','表情','smile',19)}<button type="submit" title="发送" aria-label="发送">${icon('arrow-up',21)}</button></form><div class="nc-emoji" hidden></div>`;
  const list = pane.querySelector('.nc-scroll');
  const total = pane.querySelector('small');
  const message = pane.querySelector('.nc-feedback');
  const input = pane.querySelector('input');
  const cancel = pane.querySelector('[data-action=cancel]');
  const picker = pane.querySelector('.nc-emoji');
  const send = pane.querySelector('button[type=submit]');
  let threadId,order = 'hot',reply,version = 0,offset = 0;
  const drafts = new Map();
  function setReply(item) {
    reply = item;
    cancel.hidden = !item;
    input.placeholder = item ? `回复 ${item.user.nickname}` : '写下你的评论...';
  }
  function leave() {
    version++;
    if (threadId && input.value) drafts.set(threadId,{text:input.value,reply});
    else drafts.delete(threadId);
    picker.hidden = true;
  }
  async function request(path,fields,write=false) {
    const expected = version;
    const params = new URLSearchParams({threadId,...fields});
    const controller = new AbortController();
    const timeout = setTimeout(()=>controller.abort(),10000);
    try {
      const response = await fetch('https://music.163.com/api/'+path+(write?'':'?'+params),{
        credentials:'include', referrerPolicy:'no-referrer', redirect:'error', signal:controller.signal,
        method:write?'POST':'GET', body:write?params:undefined
      });
      const result = await response.json();
      if (expected !== version) return;
      if (result.code !== 200) {
        message.textContent = [301,401,-460].includes(result.code) ? '请先在网易云音乐登录' : result.message || result.msg || '请求未完成';
        return;
      }
      return result;
    } catch {
      if (expected === version) message.textContent = write ? '操作结果未确认，请刷新后查看' : '评论加载失败，请重试';
    } finally { clearTimeout(timeout); }
  }
  function row(item,nested=false) {
    const block = document.createElement('article');
    block.innerHTML = `<img alt=""><div><strong></strong><time></time><p></p><div class="nc-reactions"><button>回复</button><button class="nc-floor"></button><button class="nc-vote" title="点赞">${icon('thumbs-up',14)}<span></span></button></div><div class="nc-replies" hidden></div></div>`;
    const avatar = item.user?.avatarUrl;
    if (/^https?:\/\//i.test(avatar)) block.querySelector('img').src = avatar.replace(/^http:/,'https:')+'?param=80y80';
    block.querySelector('strong').textContent = item.user?.nickname || '云音乐用户';
    block.querySelector('time').textContent = item.timeStr || new Date(item.time).toLocaleDateString('zh-CN');
    block.querySelector('p').textContent = item.content;
    block.querySelector('button').onclick = ()=>{ setReply(item); input.focus(); };
    const vote = block.querySelector('.nc-vote');
    function displayVote() {
      vote.setAttribute('aria-pressed',String(!!item.liked));
      vote.title = item.liked ? '取消点赞' : '点赞';
      vote.lastChild.textContent = item.likedCount || 0;
    }
    displayVote();
    vote.onclick = async()=>{
      vote.disabled = true; message.textContent = '';
      const result = await request('v1/comment/'+(item.liked?'unlike':'like'),{commentId:item.commentId},true);
      if (result) {
        item.likedCount = Math.max(0,(item.likedCount || 0)+(item.liked?-1:1));
        item.liked = !item.liked; displayVote();
      }
      vote.disabled = false;
    };
    const floor = block.querySelector('.nc-floor');
    const replies = block.querySelector('.nc-replies');
    const count = item.replyCount || item.showFloorComment?.replyCount || item.showFloorComment?.totalCount || item.showFloorComment?.commentCount;
    floor.hidden = nested || !(count || item.showFloorComment?.showReplyCount || item.showFloorComment?.showFloorComment);
    const label = count ? `查看 ${count} 条回复` : '查看回复';
    floor.innerHTML = label + icon('chevron-down',13);
    async function loadReplies(time=-1) {
      floor.disabled = true;
      const result = await request('resource/comment/floor/get',{parentCommentId:item.commentId,time,limit:20});
      floor.disabled = false;
      if (!result) return;
      const data = result.data || result;
      replies.querySelector('[data-more]')?.remove();
      const items = data.comments || [];
      for (const entry of items) replies.append(row(entry,true));
      if (!items.length && time === -1) replies.textContent = '暂无回复';
      if (items.length && (data.hasMore || data.more)) {
        const more = document.createElement('button');
        more.textContent = '更多回复'; more.dataset.more = '';
        more.onclick = async()=>{ more.disabled = true; await loadReplies(items[items.length-1].time); more.disabled = false; };
        replies.append(more);
      }
    }
    floor.onclick = async()=>{
      if (!replies.childNodes.length) await loadReplies();
      if (!replies.childNodes.length) return;
      replies.hidden = !replies.hidden;
      floor.textContent = replies.hidden ? label : '收起回复';
    };
    return block;
  }
  async function load(more=false) {
    if (!more) {
      version++; offset = 0; list.replaceChildren(); list.scrollTop = 0;
      for (const button of pane.querySelectorAll('[data-order]')) button.setAttribute('aria-selected',String(button.dataset.order===order));
    }
    const previous = list.querySelector('[data-more]');
    if (previous) previous.disabled = true;
    const expected = version;
    message.textContent = '正在加载评论…';
    const hotPage = order === 'hot' && more;
    const base = 'v1/resource/'+(hotPage?'hotcomments/':'comments/')+threadId;
    let result = await request(base,{limit:20,offset});
    if (expected !== version) return;
    if (result && !more) total.textContent = Number(result.total || 0).toLocaleString('zh-CN');
    let items = result?.comments || [];
    let hasMore = result?.more;
    if (order === 'hot' && result) {
      if (!more && !result.hotComments?.length && result.moreHot) result = await request('v1/resource/hotcomments/'+threadId,{offset,limit:20});
      if (expected !== version) return;
      items = result?.hotComments || []; hasMore = result?.moreHot || result?.hasMore;
    }
    previous?.remove();
    if (result) {
      message.textContent = items.length || offset ? '' : '暂无'+(order==='hot'?'热门':'')+'评论';
      for (const item of items) list.append(row(item));
      offset += items.length;
    }
    if (!result || hasMore && items.length) {
      const button = document.createElement('button');
      button.textContent = result ? '加载更多' : '重试'; button.dataset.more = '';
      button.onclick = ()=>load(offset>0); list.append(button);
    }
  }
  pane.querySelectorAll('[data-order]').forEach(button=>button.onclick = ()=>{ order = button.dataset.order; load(); });
  cancel.onclick = ()=>setReply(null);
  for (const symbol of ['😊','😍','🥹','👏','❤️','🎧','🎵','✨']) {
    const button = document.createElement('button'); button.textContent = symbol;
    button.onclick = ()=>{ if (input.value.length+symbol.length <= input.maxLength) input.setRangeText(symbol,input.selectionStart,input.selectionEnd,'end'); picker.hidden = true; input.focus(); };
    picker.append(button);
  }
  pane.querySelector('[data-action=emoji]').onclick = ()=>picker.hidden = !picker.hidden;
  pane.querySelector('form').onsubmit = async event=>{
    event.preventDefault();
    const content = input.value.trim();
    if (!content || send.disabled || threadId !== 'R_SO_4_'+status.getMusicId()) return;
    message.textContent = ''; send.disabled = true; input.readOnly = true;
    const submittedThread = threadId;
    const result = await request(reply?'v1/resource/comments/reply':'resource/comments/add',reply?{commentId:reply.commentId,content}:{content},true);
    if (threadId !== submittedThread) return;
    send.disabled = false; input.readOnly = false;
    if (!result) return;
    drafts.delete(threadId); setReply(null); input.value = ''; order = 'latest'; load();
  };
  function open() {
    leave(); threadId = 'R_SO_4_'+status.getMusicId();
    const draft = drafts.get(threadId);
    total.textContent = ''; input.value = draft?.text || ''; setReply(draft?.reply);
    const supported = /^R_SO_4_[1-9]\d*$/.test(threadId);
    send.disabled = input.disabled = !supported;
    input.readOnly = false;
    for (const button of pane.querySelectorAll('[data-order]')) button.disabled = !supported;
    if (supported) load();
    else { list.replaceChildren(); message.textContent = '当前歌曲暂无在线评论'; }
  }
  return {open,leave};
}
