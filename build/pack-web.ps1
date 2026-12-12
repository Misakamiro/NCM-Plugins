param([string]$Root = (Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$bundle = Join-Path $Root 'third_party\amll-3.1.0\Apple.Music-like.lyrics.plugin'
if ((Get-FileHash -LiteralPath $bundle).Hash -ne 'A6788460DBEA35C7910584DD0148E547D09014C279822C4A82C7D662F0982B0D') { throw 'Unexpected AMLL archive' }
$archive = [IO.Compression.ZipFile]::OpenRead($bundle)
function Read-Entry([string]$name) {
    $reader = [IO.StreamReader]::new($archive.GetEntry($name).Open())
    try { $reader.ReadToEnd() } finally { $reader.Dispose() }
}
try {
    $manifest = Read-Entry 'manifest.json' | ConvertFrom-Json
    if ($manifest.version -ne '3.1.0') { throw 'Invalid AMLL version' }
    $lyrics = (Read-Entry 'amll-bncm.js').Replace("`r`n", "`n")
    $style = Read-Entry 'style.css'
} finally { $archive.Dispose() }
function Adapt([string]$before, [string]$after) {
    if (!$script:lyrics.Contains($before)) { throw "AMLL interface missing: $before" }
    $script:lyrics = $script:lyrics.Replace($before, $after)
}
Adapt ('key: "show-tutoial",' + "`n  default: !0") ('key: "show-tutoial",' + "`n  default: !1")
Adapt 'document.getElementById("root")?._reactRootContainer?._internalRoot?.current?.child?.child?.memoizedProps?.store' 'findStore()'
Adapt 'A ? this.unsubscribeStore = A.subscribe(() => {' 'if(A){this.store=A.getState();this.onStateChanged()} A ? this.unsubscribeStore = A.subscribe(() => {'
Adapt 'new QL()' 'new NcmtMusicStatus()'
Adapt 'this.musicPlayProgress = 0, this.musicId = String(A?.resourceTrackId || "").trim(), this.musicAlbumId = String(A?.resourceTrackId || ""), this.musicAlbumName = String(A?.resourceName || "");' 'this.musicId = String(A?.resourceTrackId || "").trim(), this.musicAlbumId = String(A?.resourceAlbumId || ""), this.musicAlbumName = String(A?.resourceAlbumName || "");'
Adapt 'const r = xd(await n.text()).lyricLines;' 'const r = xd(await n.text()).lyricLines; if (!r.length) return;'
Adapt 'if (Math.abs(t - this.lastProgress) > 1 || t <= 0.01) {' 'if (!Number.isFinite(t) || t < 0) {'
Adapt 'this.lastProgress = t, this.playState === OA.Playing ? this.musicPlayProgress = Math.max(' 'if (t < this.lastProgress - .35) this.musicPlayProgress = 0; this.lastProgress = t, this.playState === OA.Playing ? this.musicPlayProgress = Math.max('
Adapt 'e.addEventListener("click", NO), ge("已找到歌词页面按钮", e);' 'void 0;'
Adapt '".miniVinylWrapper"' '"body"'
Adapt '"betterncm" in window' 'true'
$start = $lyrics.IndexOf('`https://gitcode.net/sn/amll-ttml-db/')
$end = $lyrics.IndexOf('], n = await Promise.any(', $start)
if ($start -lt 0 -or $end -lt $start) { throw 'Missing TTML endpoints' }
$lyrics = $lyrics.Substring(0,$start) + '`https://raw.githubusercontent.com/amll-dev/amll-ttml-db/main/ncm-lyrics/${e}.ttml`' + $lyrics.Substring($end)
Adapt 'function HL(e) {' 'const ncmtDefaults = new Map([["ncmt-font-size",40]]); function HL(e) { ncmtDefaults.set(e.key,e.default);'
Adapt 'const Mf = ad();' @'
const Mf = ad();
plugin.settings = {
  ready: () => Mf.get(WC),
  get: key => Mf.get(qE).get(key) ?? ncmtDefaults.get(key),
  set(key,value) {
    if (ncmtDefaults.has(key)) Mf.set(qE,new Map(Mf.get(qE)).set(key,value));
  },
  reset(keys) {
    const values = new Map(Mf.get(qE));
    for (const key of keys) values.delete(key);
    Mf.set(qE,values);
  },
  subscribe: callback => Mf.sub(qE,callback),
  show: Bo, hide: hn
};
'@
Adapt 'h.jsx(DO, {}),' 'null,'
Adapt 'h.jsx(b7, {})' 'h.jsxs(h.Fragment,{children:[h.jsx(v7,{}),h.jsx("div",{className:"nc-lines",children:h.jsx(CG,{albumCoverRef:{current:null}})})]})'
Adapt 'h.jsx(Xb, {})' 'null'
Adapt 'const w = e.albumCoverRef?.current;' 'plugin.resizeLyrics = measure => A.current?.lyricPlayer?.calcLayout(true,!!measure); const w = e.albumCoverRef?.current;'
Adapt '), CG = (e) => {' '), CG = (e) => { const reducedMotion = useNcmtReducedMotion();'
Adapt 'enableSpring: Q,' 'enableSpring: Q && !reducedMotion,'
Adapt 'const v7 = () => {' 'const v7 = () => { const playing = O(qI) === OA.Playing, reducedMotion = useNcmtReducedMotion();'
Adapt 'staticMode: o,' 'playing: A, staticMode: o || reducedMotion || !playing || r === 0,'
Adapt 'return d(0), () => {' 'if (!A || !playing || !e || o || reducedMotion || r === 0) return; return d(0), () => {'
Adapt ('  }, [' + "`n    s.color,`n    e,`n    C,`n    g`n  ]), s.color !== Ri.Active && e) {") ('  }, [' + "`n    A, playing, reducedMotion, o, r, s.color, e, C, g`n  ]), s.color !== Ri.Active && e) {")
$lyrics += "`n" + [IO.File]::ReadAllText((Join-Path $Root 'web\amll-playback.js'))
$style = $style -replace 'body\.amll-lyric-page-open[^{}]+\{[^}]*\}',''
$ui = [IO.File]::ReadAllText((Join-Path $Root 'web\plugin-ui.js'))
$css = [IO.File]::ReadAllText((Join-Path $Root 'web\plugin-ui.css'))
$player = (@('lucide-icons.js','player-settings.js','comments.js','player.js') | ForEach-Object { [IO.File]::ReadAllText((Join-Path $Root ('web\' + $_))) }) -join "`n"
$ui = $ui.Replace('__NCMT_PLAYER__',$player)
$css += [IO.File]::ReadAllText((Join-Path $Root 'web\player.css'))
$ui = $ui.Replace('__NCMT_STYLES__', ($css | ConvertTo-Json -Compress)).Replace('__NCMT_AMLL_STYLES__', ($style | ConvertTo-Json -Compress))
$encoding = [Text.UTF8Encoding]::new($false)
$obj = Join-Path $Root 'build\obj'
[IO.Directory]::CreateDirectory($obj) | Out-Null
[IO.File]::WriteAllText((Join-Path $obj 'ui.js'),$ui,$encoding)
[IO.File]::WriteAllText((Join-Path $obj 'amll.js'),$lyrics,$encoding)
& node (Join-Path $Root 'build\check-web.cjs') $obj
if ($LASTEXITCODE) { throw 'Invalid embedded script' }
