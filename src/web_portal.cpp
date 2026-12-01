#include "web_portal.h"

static const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SpotifyDesk Setup</title>
<style>
  body{background:#121212;color:#fff;font-family:-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,sans-serif;margin:0;padding:20px}
  .card{max-width:480px;margin:0 auto;background:#181818;border:1px solid #282828;border-radius:16px;padding:24px}
  h1{margin:0 0 6px;font-size:22px;color:#1DB954}
  p.sub{margin:0 0 20px;color:#a7a7a7;font-size:13px}
  h2{font-size:14px;text-transform:uppercase;letter-spacing:1px;color:#1ED760;margin:20px 0 10px;border-bottom:1px solid #282828;padding-bottom:6px}
  label{display:block;font-size:12px;color:#b3b3b3;margin:10px 0 4px}
  input,select{width:100%;box-sizing:border-box;padding:10px 12px;border-radius:8px;border:1px solid #333;background:#222;color:#fff;font-size:14px}
  .row{display:flex;gap:10px}.row>div{flex:1}
  .btn{display:block;width:100%;padding:12px;margin-top:16px;border:none;border-radius:24px;background:#1DB954;color:#000;font-weight:700;font-size:15px;cursor:pointer}
  .btn.sec{background:#2a2a2a;color:#fff;border:1px solid #444;font-size:13px;padding:9px}
  .note{font-size:11px;color:#888;margin-top:6px;line-height:1.4}
</style>
</head>
<body>
<div class="card">
  <h1>SpotifyDesk</h1>
  <p class="sub">Guition 4.3" Touch Dashboard Configuration</p>
  <form method="POST" action="/save">
    <h2>Wi-Fi Network</h2>
    <label>SSID</label><input name="w_ssid" value="%W_SSID%" required>
    <label>Password</label><input type="password" name="w_pass" value="%W_PASS%">

    <h2>Spotify API</h2>
    <label>Client ID</label><input id="cid" name="sp_id" value="%SP_ID%">
    <label>Client Secret</label><input id="csec" type="password" name="sp_sec" value="%SP_SEC%">
    <label>Refresh Token</label><input id="rtok" name="sp_ref" value="%SP_REF%">
    <button type="button" class="btn sec" onclick="openAuth()">1. Authorize with Spotify (Redirect: http://127.0.0.1:8888/callback)</button>
    <label>2. Paste Redirected URL or Code Here</label>
    <input id="cburl" placeholder="http://127.0.0.1:8888/callback?code=...">
    <button type="button" class="btn sec" onclick="exchangeCode()">3. Exchange Code for Refresh Token</button>
    <div class="note">In Spotify Developer Dashboard, add <b>http://127.0.0.1:8888/callback</b> as a Redirect URI.</div>

    <h2>Clock &amp; Weather</h2>
    <div class="row">
      <div class="row">
        <div><label>Latitude (or City)</label><input name="lat" value="%LAT%" placeholder="51.5069"></div>
        <div><label>Longitude</label><input name="lon" value="%LON%" placeholder="-0.1243"></div>
      </div>
      <div><label>Clock Format</label>
        <select name="t24h">
          <option value="0" %SEL_12%>12-Hour</option>
          <option value="1" %SEL_24%>24-Hour</option>
        </select>
      </div>
    </div>
    <label>Timezone (AUTO or POSIX string)</label><input name="tz" value="%TZ%">

    <h2>Night Mode &amp; Display</h2>
    <div class="row">
      <div><label>Night Mode</label>
        <select name="n_en">
          <option value="1" %N_ON%>Enabled (Sunset)</option>
          <option value="0" %N_OFF%>Disabled</option>
        </select>
      </div>
      <div><label>Day %</label><input type="number" min="15" max="100" name="b_day" value="%B_DAY%"></div>
      <div><label>Night %</label><input type="number" min="5" max="80" name="b_ngt" value="%B_NGT%"></div>
    </div>

    <button class="btn" type="submit">Save &amp; Apply</button>
  </form>
</div>
<script>
function openAuth(){
  var cid=document.getElementById('cid').value.trim();
  if(!cid){alert('Enter Client ID first');return;}
  var scope=encodeURIComponent('user-read-playback-state user-modify-playback-state user-read-currently-playing');
  var redir=encodeURIComponent('http://127.0.0.1:8888/callback');
  window.open('https://accounts.spotify.com/authorize?response_type=code&client_id='+cid+'&scope='+scope+'&redirect_uri='+redir,'_blank');
}
async function exchangeCode(){
  var raw=document.getElementById('cburl').value.trim();
  var m=raw.match(/code=([^&]+)/);
  var code=m?m[1]:raw;
  if(!code){alert('Paste the redirected URL or code');return;}
  var fd=new FormData();
  fd.append('cid',document.getElementById('cid').value.trim());
  fd.append('csec',document.getElementById('csec').value.trim());
  fd.append('code',code);
  var r=await fetch('/exchange',{method:'POST',body:fd});
  var j=await r.json();
  if(j.ok){document.getElementById('rtok').value=j.refresh_token;alert('Refresh token obtained! Click Save & Apply.');}
  else{alert('Exchange failed: '+(j.err||'Check ID/Secret/Code'));}
}
</script>
</body>
</html>
)rawliteral";

void WebPortal::begin(AppConfig* cfg, ConfigManager* cfgMgr, SpotifyClient* spotify, volatile bool* configDirtyFlag) {
    _cfg = cfg;
    _cfgMgr = cfgMgr;
    _spotify = spotify;
    _dirty = configDirtyFlag;

    _server.on("/", HTTP_GET, [this]() { handleRoot(); });
    _server.on("/save", HTTP_POST, [this]() { handleSave(); });
    _server.on("/exchange", HTTP_POST, [this]() { handleExchange(); });
    _server.onNotFound([this]() { handleRoot(); });
    _server.begin();
}

void WebPortal::handleClient() {
    _server.handleClient();
}

void WebPortal::handleRoot() {
    String html = FPSTR(HTML_PAGE);
    html.replace("%W_SSID%", _cfg->wifiSsid);
    html.replace("%W_PASS%", _cfg->wifiPass);
    html.replace("%SP_ID%",  _cfg->spotifyClientId);
    html.replace("%SP_SEC%", _cfg->spotifyClientSecret);
    html.replace("%SP_REF%", _cfg->spotifyRefreshToken);
    String latVal = _cfg->weatherCity, lonVal = "";
    int cIdx = _cfg->weatherCity.indexOf(',');
    if (cIdx > 0) {
        latVal = _cfg->weatherCity.substring(0, cIdx); latVal.trim();
        lonVal = _cfg->weatherCity.substring(cIdx + 1); lonVal.trim();
    }
    html.replace("%LAT%", latVal);
    html.replace("%LON%", lonVal);
    html.replace("%TZ%",     _cfg->timezonePosix);
    html.replace("%SEL_12%", _cfg->use24hClock ? "" : "selected");
    html.replace("%SEL_24%", _cfg->use24hClock ? "selected" : "");
    html.replace("%N_ON%",   _cfg->nightModeEnabled ? "selected" : "");
    html.replace("%N_OFF%",  _cfg->nightModeEnabled ? "" : "selected");
    html.replace("%B_DAY%",  String(_cfg->dayBrightness));
    html.replace("%B_NGT%",  String(_cfg->nightBrightness));
    _server.send(200, "text/html", html);
}

void WebPortal::handleSave() {
    bool wifiChanged = (_cfg->wifiSsid != _server.arg("w_ssid")) || (_cfg->wifiPass != _server.arg("w_pass"));
    _cfg->wifiSsid            = _server.arg("w_ssid");
    _cfg->wifiPass            = _server.arg("w_pass");
    _cfg->spotifyClientId     = _server.arg("sp_id");
    _cfg->spotifyClientSecret = _server.arg("sp_sec");
    _cfg->spotifyRefreshToken = _server.arg("sp_ref");
    String latArg = _server.arg("lat"); latArg.trim();
    String lonArg = _server.arg("lon"); lonArg.trim();
    _cfg->weatherCity = lonArg.isEmpty() ? latArg : (latArg + ", " + lonArg);
    _cfg->timezonePosix       = _server.arg("tz");
    _cfg->use24hClock         = _server.arg("t24h") == "1";
    _cfg->nightModeEnabled    = _server.arg("n_en") == "1";
    _cfg->dayBrightness       = constrain(_server.arg("b_day").toInt(), 15, 100);
    _cfg->nightBrightness     = constrain(_server.arg("b_ngt").toInt(), 5, 80);

    _cfgMgr->save(*_cfg);
    if (_dirty) *_dirty = true;

    _server.send(200, "text/html",
        "<html><body style='background:#121212;color:#1DB954;font-family:sans-serif;text-align:center;padding-top:60px'>"
        "<h2>Saved!</h2><p style='color:#ccc'>Settings applied. " +
        String(wifiChanged ? "Rebooting to connect to Wi-Fi..." : "You can close this page.") +
        "</p></body></html>");

    if (wifiChanged) {
        delay(800);
        ESP.restart();
    }
}

void WebPortal::handleExchange() {
    String cid  = _server.arg("cid");
    String csec = _server.arg("csec");
    String code = _server.arg("code");
    String refTok;
    if (_spotify->exchangeAuthCode(cid, csec, code, "http://127.0.0.1:8888/callback", refTok)) {
        _server.send(200, "application/json", "{\"ok\":true,\"refresh_token\":\"" + refTok + "\"}");
    } else {
        _server.send(200, "application/json", "{\"ok\":false,\"err\":\"Token exchange failed\"}");
    }
}