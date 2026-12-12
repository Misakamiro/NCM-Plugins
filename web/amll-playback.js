class NcmtMusicStatus extends QL {
  onStateChanged() {
    const previous = this.musicId;
    super.onStateChanged();
    const playing = this.store?.playing;
    const playId = playing?.playId || '';
    const track = playing?.curPlaying?.track;
    const duration = Number(playing?.resourceDuration) * 1000 || (String(track?.id) === this.musicId ? Number(track.duration) : 0);
    const changed = previous !== this.musicId;
    const initializing = this.playId === undefined;
    const newStream = playId && playId !== this.playId;
    this.playId = playId;
    if (changed) {
      cancelAnimationFrame(this.progressDispatchHandle);
      this.tweenAtom = Symbol('tween-atom');
      this.lastProgress = this.musicPlayProgress = this.musicDuration = 0;
      this.audioId = '';
      this.hasPlaySignal = false;
      this.musicAlbumImage = '';
      this.searchForAlbumCoverAtom = Symbol('search-for-album-cover-atom');
    }
    if (newStream) this.audioId = playId;
    const missing = !this.musicDuration;
    if (missing && Number.isFinite(duration) && duration > 0) this.musicDuration = duration;
    if (initializing) return;
    if (playId && this.pendingLoad?.playId === playId) {
      const {audioId,data} = this.pendingLoad;
      this.pendingLoad = null;
      this.onMusicLoad(audioId,data);
      return;
    }
    if (changed && this.musicId) {
      this.dispatchTypedEvent('load',new Event('load'));
      this.searchForAlbumCover();
    } else if (missing && this.musicDuration) {
      this.dispatchTypedEvent('durationchange',new Event('durationchange'));
    }
  }
  onMusicLoad(audioId, data) {
    const playId = data?.playId || audioId;
    if (!playId && !data?.duration && this.receivedLoad) return;
    if (playId && this.playId && this.playId !== playId) {
      this.pendingLoad = {playId,audioId,data};
      return;
    }
    const duration = Number(data?.duration);
    const seconds = Number.isFinite(duration) && duration > 0 ? duration : this.musicDuration / 1000;
    this.receivedLoad = true;
    super.onMusicLoad(audioId || this.audioId,{duration:seconds});
  }
  onPlayProgress(audioId, seconds, total, interpolated) {
    if (audioId && this.audioId && audioId !== this.audioId) return;
    super.onPlayProgress(audioId,seconds,total,interpolated);
  }
  onMusicUnload(audioId) {
    if (audioId && this.audioId && audioId !== this.audioId) return;
    super.onMusicUnload(audioId);
    this.tweenAtom = Symbol('tween-atom');
  }
  onPlayStateChanged(audioId, state) {
    if (audioId && this.audioId && audioId !== this.audioId) return;
    const action = String(state).split('|')[1] || state;
    if (action !== 'resume' && action !== 'pause') return;
    this.hasPlaySignal = true;
    super.onPlayStateChanged(audioId,'|'+action);
  }
  syncPlayButton(active) {
    if (!this.hasPlaySignal && active !== (this.getPlayState() === 'playing')) {
      super.onPlayStateChanged(this.audioId,active?'|resume':'|pause');
    }
  }
  seekToPosition(position) {
    cancelAnimationFrame(this.progressDispatchHandle);
    this.tweenAtom = Symbol('tween-atom');
    this.lastProgress = position / 1000;
    super.seekToPosition(position);
    this.dispatchTypedEvent('progress',new CustomEvent('progress',{detail:{progress:position}}));
  }
}

function useNcmtReducedMotion() {
  const [reduced,setReduced] = M.useState(()=>matchMedia('(prefers-reduced-motion: reduce)').matches);
  M.useEffect(()=>{
    const query = matchMedia('(prefers-reduced-motion: reduce)');
    const change = event=>setReduced(event.matches);
    query.addEventListener('change',change);
    return ()=>query.removeEventListener('change',change);
  },[]);
  return reduced;
}
