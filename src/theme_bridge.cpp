#include "theme_bridge.h"

#include "log.h"
#include "string_util.h"

#include <algorithm>
#include <cwctype>
#include <string>

namespace ncmt {
namespace ThemeBridge {
namespace {

std::wstring Lower(const std::wstring& s) {
  std::wstring out;
  out.reserve(s.size());
  for (wchar_t c : s) out.push_back(static_cast<wchar_t>(std::towlower(c)));
  return out;
}

std::string ReplaceAll(std::string text, const std::string& from,
                       const std::string& to) {
  if (from.empty()) return text;
  size_t pos = 0;
  while ((pos = text.find(from, pos)) != std::string::npos) {
    text.replace(pos, from.size(), to);
    pos += to.size();
  }
  return text;
}

bool IsIdentifier(const std::wstring& s) {
  if (s.empty()) return false;
  for (wchar_t c : s) {
    if (!(std::iswalnum(c) || c == L'_' || c == L'$')) return false;
  }
  return true;
}

// Exposes the ThemeProvider's own React setter:
//   [d,f]=Object(o.useState)(()=>localStorage.getItem("currentTheme")||"light")
// becomes
//   ...;window.__ncmSetTheme=f;window.__ncmGetTheme=function(){return d};
// This is the exact state setter the client's theme picker uses, so changing it
// updates CSS variables, localStorage and getBackgroundUrl() together.
bool PatchThemeProvider(const std::wstring& body, std::wstring* out,
                        int* patchCount) {
  static const std::wstring kNeedle =
      L"localStorage.getItem(\"currentTheme\")||\"light\")";
  std::wstring result;
  result.reserve(body.size() + 1024);
  size_t last = 0;
  size_t search = 0;
  int count = 0;

  while (search < body.size()) {
    size_t pos = body.find(kNeedle, search);
    if (pos == std::wstring::npos) break;

    const size_t closeBracket = body.rfind(L']', pos);
    const size_t openBracket =
        (closeBracket == std::wstring::npos)
            ? std::wstring::npos
            : body.rfind(L'[', closeBracket);
    bool valid = openBracket != std::wstring::npos &&
                 closeBracket != std::wstring::npos &&
                 openBracket < closeBracket && closeBracket < pos;

    std::wstring state;
    std::wstring setter;
    if (valid) {
      const std::wstring bracket =
          body.substr(openBracket, closeBracket - openBracket + 1);
      const size_t comma = bracket.find(L',');
      if (comma != std::wstring::npos && comma > 1 &&
          comma + 1 < bracket.size()) {
        state = bracket.substr(1, comma - 1);
        setter = bracket.substr(comma + 1, bracket.size() - comma - 2);
        valid = IsIdentifier(state) && IsIdentifier(setter);
      } else {
        valid = false;
      }
    }

    if (valid) {
      const std::wstring between =
          body.substr(closeBracket + 1, pos - closeBracket - 1);
      valid = between.find(L"useState)(()=>") != std::wstring::npos;
    }

    if (!valid) {
      search = pos + kNeedle.size();
      continue;
    }

    const size_t insertAt = pos + kNeedle.size();
    result.append(body, last, insertAt - last);
    result += L";window.__ncmSetTheme=";
    result += setter;
    result += L";window.__ncmGetTheme=function(){return ";
    result += state;
    result += L"};";
    last = insertAt;
    search = insertAt;
    ++count;
  }

  if (count == 0) return false;
  result.append(body, last, std::wstring::npos);
  *out = std::move(result);
  *patchCount = count;
  return true;
}

}  // namespace

bool IsHtmlResource(const std::wstring& url) {
  const std::wstring lower = Lower(url);
  return lower.find(L"/pub/app.html") != std::wstring::npos ||
         lower.find(L"/pub/subapp.html") != std::wstring::npos;
}

bool IsBundleResource(const std::wstring& url) {
  const std::wstring lower = Lower(url);
  if (lower.find(L"/pub/hybrid/app.chunk.") == std::wstring::npos &&
      lower.find(L"/pub/hybrid/subapp.chunk.") == std::wstring::npos) {
    return false;
  }
  return lower.find(L".js") != std::wstring::npos;
}

bool IsTargetResource(const std::wstring& url) {
  const std::wstring lower = Lower(url);
  if (lower.find(L"orpheus://") == std::wstring::npos) return false;
  return IsHtmlResource(url) || IsBundleResource(url);
}

std::string BuildInitialSnippet(const Config& config, bool dark) {
  const std::string want = dark ? "dark" : "light";
  if (config.respect_custom_themes) {
    return "try{var __t=localStorage.getItem('currentTheme'),__s='" + want +
           "';if(!__t||__t==='light'||__t==='dark'){if(__t!==__s)"
           "localStorage.setItem('currentTheme',__s)}}catch(e){}";
  }
  return "try{var __s='" + want +
         "';if(localStorage.getItem('currentTheme')!==__s)"
         "localStorage.setItem('currentTheme',__s)}catch(e){}";
}

std::string BuildBridgeScript(const Config& config, bool dark) {
  const std::string enabled = config.enabled ? "1" : "0";
  const std::string respect = config.respect_custom_themes ? "1" : "0";
  const std::string want = dark ? "dark" : "light";
  const std::string js = R"JS((function(){
  if(window.__ncmThemeBridgeV2)return;
  window.__ncmThemeBridgeV2=1;
  var ENABLED=@ENABLED@;
  var RESPECT=@RESPECT@;
  var WANT='@WANT@';
  window.__ncmSystemTheme=WANT;
  function current(){try{return window.__ncmGetTheme?window.__ncmGetTheme():(localStorage.getItem('currentTheme')||'light')}catch(e){return 'light'}}
  function apply(want, force){
    try{
      WANT=want;
      if(!ENABLED)return;
      var c=current();
      if(RESPECT && !force && c!=='light' && c!=='dark')return;
      window.__ncmSystemTheme=want;
      if(window.__ncmSetTheme){window.__ncmSetTheme(want);return;}
      if(c!==want){
        localStorage.setItem('currentTheme',want);
        if(localStorage.getItem('currentTheme')===want && !window.__ncmtReloading){
          window.__ncmtReloading=true;
          location.reload();
        }
      }
    }catch(e){}
  }
  window.__ncmApplySystemTheme=apply;
  window.__ncmApplyConfig=function(cfg){
    try{
      ENABLED=cfg.enabled?1:0;
      RESPECT=cfg.respect?1:0;
    }catch(e){}
  };
  if(!@STARTUP@)return;
  var n=0;
  var t=setInterval(function(){
    if(window.__ncmSetTheme){clearInterval(t);apply(WANT);}
    else if(++n>50){clearInterval(t);apply(WANT);}
  },100);
})();)JS";
  std::string out = ReplaceAll(js, "@ENABLED@", enabled);
  out = ReplaceAll(out, "@RESPECT@", respect);
  out = ReplaceAll(out, "@WANT@", want);
  out = ReplaceAll(out, "@STARTUP@", config.startup_apply ? "1" : "0");
  return out;
}

std::string BuildUiScript(const Config& config, int port,
                          const std::string& token, bool dark) {
  (void)config;
  (void)dark;
  const std::string js = R"JS((function(){
  if(window.__ncmThemeUiInstalled)return;
  window.__ncmThemeUiInstalled=1;
  var PORT=@PORT@;
  var TOKEN='@TOKEN@';
  function boot(){
    if(document.getElementById('ncm-theme-follower-host'))return;
    var host=document.createElement('div');
    host.id='ncm-theme-follower-host';
    host.style.cssText='position:fixed;right:18px;bottom:92px;z-index:2147483000;pointer-events:none;';
    document.body.appendChild(host);
    var root=host.attachShadow({mode:'open'});
    root.innerHTML='<style>'+
      '.pill{pointer-events:auto;position:absolute;right:0;bottom:0;display:flex;align-items:center;gap:6px;'+
      'padding:8px 13px;border-radius:999px;border:1px solid var(--colorBlack10, rgba(0,0,0,.12));'+
      'background:var(--colorBackgroundWhite, #fff);color:var(--colorBlack1, #222);'+
      'font:12px/1.4 -apple-system,BlinkMacSystemFont,"Microsoft YaHei",sans-serif;'+
      'box-shadow:0 5px 18px rgba(0,0,0,.22);cursor:pointer;white-space:nowrap;user-select:none;}'+
      '.pill:hover{filter:brightness(.97);}'+
      '</style>'+
      '<button class="pill" id="pill" title="打开插件设置">⚙ 插件</button>';
    var pill=root.getElementById('pill');
    pill.addEventListener('click',function(e){
      e.stopPropagation();
      try{
        if(window.__ncmtOpenPlugins){window.__ncmtOpenPlugins();return;}
      }catch(err){}
      if(!PORT){pill.textContent='设置服务不可用';return;}
      var old=pill.textContent;
      pill.textContent='正在打开…';
      var img=new Image();
      img.onload=function(){pill.textContent='已打开设置';setTimeout(function(){pill.textContent=old;},1500);};
      img.onerror=function(){pill.textContent='打开设置失败';setTimeout(function(){pill.textContent=old;},2000);};
      img.src='http://127.0.0.1:'+PORT+'/open-settings?token='+encodeURIComponent(TOKEN);
    });
  }
  if(document.body){boot();}
  else{
    var t=setInterval(function(){
      if(document.body){clearInterval(t);boot();}
    },100);
  }
})();)JS";
  std::string out = ReplaceAll(js, "@PORT@", std::to_string(port));
  out = ReplaceAll(out, "@TOKEN@", token);
  return out;
}
bool ProcessResource(const std::wstring& url, const std::wstring& body,
                     const Config& config, bool dark, std::wstring* out,
                     std::string* action) {
  if (!out || !action) return false;
  if (IsHtmlResource(url)) {
    const std::wstring initial = Utf8ToUtf16(BuildInitialSnippet(config, dark));
    const std::wstring bridge = Utf8ToUtf16(BuildBridgeScript(config, dark));
    const std::wstring injection = L";" + initial + L";" + bridge + L";";

    static const wchar_t* kMarkers[] = {
        L"window.withDevServer=!1",
        L"window._enterAppTime=(new Date).getTime()",
    };

    for (const wchar_t* marker : kMarkers) {
      const size_t pos = body.find(marker);
      if (pos == std::wstring::npos) continue;
      const size_t end = pos + std::wcslen(marker);
      std::wstring result;
      result.reserve(body.size() + injection.size());
      result.append(body, 0, end);
      result += injection;
      result.append(body, end, std::wstring::npos);
      *out = std::move(result);
      *action = "html";
      return true;
    }

    // Last resort: inject a standalone script before </head>. This can be
    // blocked by a strict CSP, in which case the on_load_start bridge still
    // applies the theme after mount.
    const size_t headEnd = body.find(L"</head>");
    if (headEnd != std::wstring::npos) {
      const std::wstring script = L"<script>" + initial + L";" + bridge + L"</script>";
      std::wstring result;
      result.reserve(body.size() + script.size());
      result.append(body, 0, headEnd);
      result += script;
      result.append(body, headEnd, std::wstring::npos);
      *out = std::move(result);
      *action = "html-head";
      return true;
    }
    return false;
  }

  if (IsBundleResource(url)) {
    std::wstring patched;
    int count = 0;
    if (!PatchThemeProvider(body, &patched, &count)) {
      *action = "bundle-miss";
      return false;
    }
    *out = std::move(patched);
    *action = "bundle-" + std::to_string(count);
    return true;
  }

  return false;
}

}  // namespace ThemeBridge
}  // namespace ncmt
