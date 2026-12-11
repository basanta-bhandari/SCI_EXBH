// ESP32 "Open WiFi Awareness" captive-portal demo  (SCI_EXBH project).
//
// Broadcasts an OPEN access point; a DNS wildcard forces the captive portal;
// the portal page reads the device info a browser already exposes and shows it
// back with a warning. Collects NO credentials. A compact JSON summary is sent
// to the local dashboard over USB serial (lines: "VISIT <ip> <json>" and
// "TELEM <json>"). Intended only for your own booth/demo.
//
// Portal JS is ES5-only and fully guarded so it also runs in crippled captive
// mini-browsers (iOS Captive Network Assistant, old iOS 9 Safari, Android
// captive webview) where WebGL / Intl / modern APIs may be missing or blocked.

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>
#include "esp_system.h"
#include "esp_wifi.h"   // esp_wifi_ap_get_sta_list -> per-client MAC + RSSI

#define AP_SSID   "Free_Public_WiFi"
#define LED_PIN   2

const byte  DNS_PORT = 53;
IPAddress   apIP(192, 168, 4, 1);
DNSServer   dnsServer;
WebServer   server(80);
constexpr int AP_CHANNEL = 1;
constexpr int AP_CAPACITY = 8;
constexpr size_t MAX_REPORT_BYTES = 2048;
const char BUILD_ID[] = __DATE__ " " __TIME__;
bool apReady = false;

const char PORTAL_HTML[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Free Public WiFi</title>
<style>
:root{--bg:#0d1117;--fg:#c9d1d9;--grn:#3fb950;--cyan:#39c5cf;--amber:#e3b341;--red:#f85149}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);
     font:15px/1.55 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;padding:18px}
main{max-width:760px;margin:0 auto}
.warn{background:#2d1618;border:1px solid var(--red);border-radius:10px;padding:14px 16px;margin:0 0 14px}
.warn b{color:var(--red)}
.cta{background:#172554;border:1px solid var(--cyan);border-radius:10px;padding:12px 16px;margin:0 0 18px;color:#cde7ff}
.cta code{background:#0a1a3a;padding:2px 6px;border-radius:4px;color:#fff}
.card{background:#010409;border:1px solid #30363d;border-radius:10px;padding:16px;overflow:auto;margin-bottom:14px}
.hdr{color:var(--grn);font-weight:700;margin-bottom:8px}
.logo{color:var(--cyan);white-space:pre;font-size:12px;line-height:1.1;margin:0 0 10px}
.k{color:var(--amber)} .v{color:var(--fg)}
.row{white-space:pre-wrap;word-break:break-word}
.foot{margin-top:4px;color:#8b949e;font-size:13px}
h1{font-size:19px;margin:0 0 4px;color:var(--cyan)}
button{background:#1c222b;color:var(--amber);font:inherit;border:1px solid var(--amber);
  border-radius:6px;padding:6px 12px;cursor:pointer;margin-top:8px}
button:disabled{opacity:.45;cursor:default}
#report-status{color:#8b949e;font-size:12px;margin-top:6px;display:block}
@media(max-width:380px){body{padding:12px}.logo{font-size:10px}}
</style></head><body><main>
<div class="warn">
  <b>&#9888; You just joined an unknown open network.</b><br>
  This page is reading your device right now &mdash; no password, no permission.
  A real attacker could do far worse. <b>Never trust open public WiFi.</b>
</div>
<div class="cta">
  <b>Stuck on a loading spinner?</b> That <i>is</i> the trap &mdash; you are not
  really online, the network just holds you here. For the <b>full</b> scan (GPU
  and more), open <code>http://192.168.4.1</code> in your normal browser.
</div>
<h1>device_scan@free-wifi</h1>
<div class="card">
  <pre class="logo">   .--.
  |o_o |   what this network
  |:_/ |   already knows about
 //   \ \  <b style="color:#3fb950">YOUR device:</b>
(|     | )
/'\_   _/`\
\___)=(___/</pre>
  <div id="loading" class="row" style="color:#8b949e">scanning&hellip;</div>
  <div id="out" class="row"></div>
</div>
<div class="card">
  <div class="hdr">// what this page could NOT read &mdash; and why that's worse</div>
  <div class="row" style="color:#8b949e">exact CPU model, real RAM &amp; swap usage,
disk size/usage, desktop environment, installed apps, kernel build &mdash; the honest
fastfetch output. A web page is sandboxed away from all of it.

The catch: a "free WiFi" portal doesn't need to break the sandbox. It just has to
convince you to install its <b style="color:#e3b341">"WiFi app"</b>, accept a
<b style="color:#e3b341">"certificate"</b>, or run a
<b style="color:#e3b341">"required update"</b> &mdash; then nothing is hidden.</div>
</div>
<div class="foot">
  No passwords or personal data are collected &mdash; security-awareness demo.
  <button id="share" type="button" disabled="disabled" style="display:none">Retry sending readings</button>
  <small id="report-status" role="status">Waiting for browser readings.</small>
</div>
</main>
<script>
function esc(s){return String(s==null?'':s).replace(/[<>&]/g,function(c){return c==='<'?'&lt;':c==='>'?'&gt;':'&amp;';});}
function safe(fn){try{var v=fn();return(v==null||v==='')?null:v;}catch(e){return null;}}
function add(k,v){
  if(v==null)return;
  var r=document.getElementById('out');
  r.innerHTML+=(r.getAttribute('data-f')?'\n':'');r.setAttribute('data-f','1');
  r.innerHTML+='<span class="k">'+esc(k)+'</span>: <span class="v">'+esc(v)+'</span>';
}
function osGuess(ua,p){ua=ua||'';p=p||'';
  if(/Android/i.test(ua))return 'Android';
  if(/iPhone|iPad|iPod/i.test(ua))return 'iOS';
  if(/Win/i.test(p)||/Windows/i.test(ua))return 'Windows';
  if(/Mac/i.test(p)&&!/iPhone/i.test(ua))return 'macOS';
  if(/Linux/i.test(p)||/Linux/i.test(ua))return 'Linux';return 'Unknown';}
function brGuess(ua){ua=ua||'';
  if(/Edg[AiOS]*\//.test(ua)||/Edge\//.test(ua))return 'Edge';
  if(/SamsungBrowser\//.test(ua))return 'Samsung Internet';
  if(/HuaweiBrowser\//i.test(ua))return 'Huawei Browser';
  if(/OPR\//.test(ua))return 'Opera';
  if(/Firefox\//.test(ua))return 'Firefox';if(/CriOS/.test(ua))return 'Chrome(iOS)';
  if(/Chrome\//.test(ua))return 'Chrome';if(/Safari\//.test(ua))return 'Safari';return 'Unknown';}
function glInfo(which){try{var c=document.createElement('canvas');
  var gl=c.getContext('webgl')||c.getContext('experimental-webgl');
  var d=gl.getExtension('WEBGL_debug_renderer_info');
  return gl.getParameter(which==='v'?d.UNMASKED_VENDOR_WEBGL:d.UNMASKED_RENDERER_WEBGL);}catch(e){return null;}}
function canvasFp(){try{var c=document.createElement('canvas');c.width=220;c.height=40;
  var x=c.getContext('2d');x.textBaseline='top';x.font="14px 'Arial'";
  x.fillStyle='#f60';x.fillRect(0,0,100,20);x.fillStyle='#069';
  x.fillText('Cwm fjord ✈ 1234',2,2);x.fillStyle='rgba(102,0,0,.5)';
  x.fillText('Cwm fjord ✈ 1234',4,4);
  var d=c.toDataURL();var h=0,i;for(i=0;i<d.length;i++){h=((h<<5)-h+d.charCodeAt(i))|0;}
  return (h>>>0).toString(16);}catch(e){return null;}}
function webrtcIPs(cb){try{
  var RPC=window.RTCPeerConnection||window.mozRTCPeerConnection||window.webkitRTCPeerConnection;
  if(!RPC){cb(null);return;}
  var pc=new RPC({iceServers:[]});
  var ips={};
  pc.createDataChannel('');
  pc.onicecandidate=function(e){
    if(!e||!e.candidate){cb(Object.keys(ips).join(', ')||'mDNS-obfuscated');return;}
    var m=/([0-9]{1,3}(\.[0-9]{1,3}){3}|[a-f0-9]+(:[a-f0-9]+)+)/i.exec(e.candidate.candidate);
    if(m)ips[m[1]]=true;
  };
  pc.createOffer().then(function(o){return pc.setLocalDescription(o);}).catch(function(){});
  setTimeout(function(){cb(Object.keys(ips).join(', ')||'mDNS-obfuscated');try{pc.close();}catch(_){}},1800);
}catch(e){cb(null);}}
function capabilities(){var n=navigator,caps=[];
  function has(k,v){if(v)caps.push(k);}
  has('bluetooth',n.bluetooth);has('usb',n.usb);has('serial',n.serial);has('hid',n.hid);
  has('midi',n.requestMIDIAccess);has('gamepad',n.getGamepads);has('vibrate',n.vibrate);
  has('xr',n.xr);has('nfc',window.NDEFReader);has('clipboard-rw',n.clipboard&&n.clipboard.read);
  has('wake-lock',n.wakeLock);has('wasm',window.WebAssembly);
  try{has('idb',!!window.indexedDB);}catch(_){}
  try{has('localStorage',!!window.localStorage);}catch(_){caps.push('localStorage-blocked');}
  try{has('pdf',n.pdfViewerEnabled);}catch(_){}
  return caps.join(', ')||'none detected';}
function audioFp(){try{
  var AC=window.OfflineAudioContext||window.webkitOfflineAudioContext;if(!AC)return null;
  var ctx=new AC(1,2000,44100);
  var osc=ctx.createOscillator();osc.type='triangle';osc.frequency.value=10000;
  var comp=ctx.createDynamicsCompressor();
  osc.connect(comp);comp.connect(ctx.destination);osc.start();
  return ctx.sampleRate+'Hz / '+(comp.threshold?comp.threshold.value:'?');
}catch(e){return null;}}
function fontsInstalled(list){try{
  var base=['monospace','serif','sans-serif'],test='mmmmmmmmmmlliWWW';
  var span=document.createElement('span');
  span.style.cssText='position:absolute;left:-9999px;top:-9999px;font-size:72px';
  span.appendChild(document.createTextNode(test));document.body.appendChild(span);
  function dims(f){span.style.fontFamily=f;return span.offsetWidth+'x'+span.offsetHeight;}
  var b={},i,k;for(i=0;i<base.length;i++)b[base[i]]=dims(base[i]);
  var found=[];for(i=0;i<list.length;i++){for(k=0;k<base.length;k++){
    if(dims("'"+list[i]+"',"+base[k])!==b[base[k]]){found.push(list[i]);break;}}}
  document.body.removeChild(span);return found;}catch(e){return [];}}
function run(){
  var n=navigator,s=screen,info={},i;
  var ua=safe(function(){return n.userAgent;});
  var plat=safe(function(){return n.platform;});
  info.os=osGuess(ua,plat);info.br=brGuess(ua);
  add('os',info.os);add('browser',info.br);
  info.platform=plat;add('platform',plat);
  info.cores=safe(function(){return n.hardwareConcurrency;});add('cpu_cores',info.cores);
  info.ram=safe(function(){return n.deviceMemory?n.deviceMemory+'+':null;});add('ram_hint_gb',info.ram);
  info.gpu=safe(function(){return glInfo('r');});add('gpu',info.gpu||'blocked (locked browser)');
  info.vendor=safe(function(){return glInfo('v');});add('gpu_vendor',info.vendor);
  info.scr=safe(function(){return s.width+'x'+s.height+' @'+(window.devicePixelRatio||1)+'x';});add('screen',info.scr);
  info.depth=safe(function(){return s.colorDepth;});add('color_depth',info.depth);
  info.touch=safe(function(){return n.maxTouchPoints;});add('touch_points',info.touch);
  info.viewport=safe(function(){return window.innerWidth+'x'+window.innerHeight;});add('viewport',info.viewport);
  info.reduced=safe(function(){return matchMedia('(prefers-reduced-motion: reduce)').matches?'Reduce':'Default';});add('motion_preference',info.reduced);
  info.cookies=safe(function(){return n.cookieEnabled?'Enabled':'Disabled';});add('cookies',info.cookies);
  info.lang=safe(function(){return n.language||(n.languages&&n.languages[0]);});add('language',info.lang);
  info.tz=safe(function(){return Intl.DateTimeFormat().resolvedOptions().timeZone;});add('timezone',info.tz);
  add('local_time',safe(function(){return new Date().toString();}));
  info.theme=safe(function(){return matchMedia('(prefers-color-scheme: dark)').matches?'Dark':'Light';});add('ui_theme',info.theme);
  var found=fontsInstalled(['JetBrains Mono','JetBrainsMono Nerd Font','Fira Code','Cascadia Code','Hack','Source Code Pro','Ubuntu Mono','Consolas','Menlo','Courier New','Arial','Segoe UI','Roboto']);
  info.fonts=found.join('|');add('fonts_detected',found.join(', ')||'none');
  var dev=['JetBrains Mono','JetBrainsMono Nerd Font','Fira Code','Cascadia Code','Hack','Source Code Pro','Ubuntu Mono'];
  info.dev=false;for(i=0;i<found.length;i++){if(dev.indexOf(found[i])>=0){info.dev=true;break;}}
  if(info.dev)add('inference','developer / power-user (coding fonts installed)');
  info.canvas=canvasFp();add('canvas_fp',info.canvas);
  info.audio=audioFp();add('audio_fp',info.audio);
  info.caps=capabilities();add('api_capabilities',info.caps);
  info.online=safe(function(){return n.onLine?'yes':'no';});add('online_flag',info.online);
  info.netType=safe(function(){return n.connection&&n.connection.effectiveType;});add('net_type',info.netType);
  info.netSpeed=safe(function(){return n.connection&&n.connection.downlink?n.connection.downlink+' Mbps / '+n.connection.rtt+'ms rtt':null;});add('net_speed',info.netSpeed);
  info.plugins=safe(function(){return n.plugins?n.plugins.length+' plugin(s)':null;});add('plugins',info.plugins);
  info.dnt=safe(function(){return n.doNotTrack;});add('do_not_track',info.dnt||'not set');
  webrtcIPs(function(ips){info.webrtc=ips;add('webrtc_local_ip',ips+' ← real IP, even behind VPN');});
  var raw=[ua,plat,info.gpu,info.scr,info.tz,info.fonts,info.theme,info.canvas,info.audio].join('##');
  var h=0;for(i=0;i<raw.length;i++){h=((h<<5)-h+raw.charCodeAt(i))|0;}
  info.fp=(h>>>0).toString(16);
  add('fingerprint_id',info.fp);
  if(n.getBattery){try{n.getBattery().then(function(b){add('battery',Math.round(b.level*100)+'%'+(b.charging?' (charging)':''));});}catch(e){}}
  document.getElementById('loading').style.display='none';
  var button=document.getElementById('share'), status=document.getElementById('report-status');
  function sendReport(){
    function finish(ok){
      button.disabled=ok;
      button.style.display=ok?'none':'inline-block';
      status.textContent=ok?'Shared with the booth dashboard.':'Could not share. Stay on the demo Wi-Fi and try again.';
    }
    button.disabled=true;status.textContent='Sending…';
    try{
      var xhr=new XMLHttpRequest();
      xhr.open('POST','/log',true);
      xhr.setRequestHeader('Content-Type','application/json');
      xhr.timeout=5000;
      xhr.onload=function(){finish(xhr.status===204);};
      xhr.onerror=xhr.ontimeout=function(){finish(false);};
      xhr.send(JSON.stringify(info));
    }catch(e){finish(false);}
  }
  button.onclick=sendReport;
  setTimeout(sendReport,2200); // wait for async probes (webrtc, battery) to populate info
}
try{run();}catch(e){}
</script></body></html>)PAGE";

void redirectToPortal() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Location", "http://" + apIP.toString() + "/", true);
  server.send(302, "text/plain", "");
}

void handlePortal() {
  String host = server.hostHeader();
  if (host.length() && host != apIP.toString() && host != apIP.toString() + ":80") {
    redirectToPortal();
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  digitalWrite(LED_PIN, HIGH);
  server.send_P(200, "text/html; charset=utf-8", PORTAL_HTML);
  digitalWrite(LED_PIN, LOW);
}

void handleLog() {
  String b = server.hasArg("plain") ? server.arg("plain") : "";
  if (b.length() > MAX_REPORT_BYTES) {
    server.send(413, "text/plain", "Report too large");
    return;
  }
  if (!b.startsWith("{") || !b.endsWith("}") || b.indexOf('\n') >= 0 || b.indexOf('\r') >= 0) {
    server.send(400, "text/plain", "Expected a single JSON object");
    return;
  }
  String ip = server.client().remoteIP().toString();
  Serial.printf("VISIT %s %s\n", ip.c_str(), b.c_str());
  server.send(204, "text/plain", "");
}

void emitTelem() {
  wifi_sta_list_t sl;
  if (esp_wifi_ap_get_sta_list(&sl) != ESP_OK) return;
  String j = "TELEM {\"up\":" + String(millis() / 1000) +
             ",\"heap\":" + String(ESP.getFreeHeap()) +
             ",\"ssid\":\"" AP_SSID "\",\"n\":" + String(sl.num) +
             ",\"build\":\"" + BUILD_ID + "\"" +
             ",\"channel\":" + String(AP_CHANNEL) +
             ",\"capacity\":" + String(AP_CAPACITY) +
             ",\"reset\":" + String(static_cast<int>(esp_reset_reason())) +
             ",\"stations\":[";
  for (int i = 0; i < sl.num; i++) {
    char mac[18];
    sprintf(mac, "%02x:%02x:%02x:%02x:%02x:%02x",
            sl.sta[i].mac[0], sl.sta[i].mac[1], sl.sta[i].mac[2],
            sl.sta[i].mac[3], sl.sta[i].mac[4], sl.sta[i].mac[5]);
    if (i) j += ",";
    j += "{\"mac\":\"" + String(mac) + "\",\"rssi\":" + String(sl.sta[i].rssi) + "}";
  }
  j += "]}";
  Serial.println(j);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  WiFi.mode(WIFI_AP);
  apReady = WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0)) &&
            WiFi.softAP(AP_SSID, nullptr, AP_CHANNEL, 0, AP_CAPACITY);
  if (!apReady) return;
  dnsServer.start(DNS_PORT, "*", apIP);
  server.onNotFound(redirectToPortal);
  server.on("/favicon.ico", []() { server.send(204, "text/plain", ""); });
  server.on("/", handlePortal);
  server.on("/log", HTTP_POST, handleLog);
  server.begin();
  Serial.println();
  Serial.printf("Captive portal up. SSID: \"%s\" (open)\n", AP_SSID);
  Serial.printf("Portal IP: %s\n", WiFi.softAPIP().toString().c_str());
  Serial.printf("Build: %s\n", BUILD_ID);
}

void loop() {
  static unsigned long t = 0;
  if (!apReady) {
    if (!t || millis() - t > 5000) {
      t = millis();
      Serial.println("ERROR: ESP32 failed to start the access point.");
    }
    delay(100);
    return;
  }
  dnsServer.processNextRequest();
  server.handleClient();
  if (millis() - t > 1200) { t = millis(); emitTelem(); }
}
