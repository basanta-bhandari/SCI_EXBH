#include <Arduino.h>
#include <DNSServer.h>
#include <WiFi.h>
#include <WebServer.h>
#include "assets.h"
#include "radio.h"
#include "peers.h"
WebServer web(80);
DNSServer portalDns;
constexpr char EXHIBIT_SSID[] = "Kanti_Wifi_Exhibiton";
String history[32];
uint32_t seq=0, lastStation=0;
uint8_t router[6];
uint8_t sourceMac[6];
bool peer=false;
int ch=6;
void redirectToExhibit() {
  const String address = "http://" + WiFi.softAPIP().toString() + "/";
  web.sendHeader("Location", address, true);
  web.sendHeader("Cache-Control", "no-store");
  web.send(302, "text/plain", "Open the Kanti Wi-Fi exhibition page.");
}

void serve(){
  web.on("/", HTTP_GET, []() {
    const String address = WiFi.softAPIP().toString();
    const String host = web.hostHeader();
    if (host != address && host != address + ":80") {
      redirectToExhibit();
      return;
    }
    web.sendHeader("Cache-Control", "no-store");
    web.send_P(200, "text/html; charset=utf-8", portalPage);
  });
  web.on("/sense", HTTP_GET, []() {
    web.sendHeader("Cache-Control", "no-store");
    web.send_P(200, "text/html; charset=utf-8", dashboard);
  });
  // Phones may use these HTTP checks to discover the local exhibit page.
  const char *probePaths[] = {
    "/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html"
  };
  for (const char *path : probePaths) {
    web.on(path, HTTP_GET, redirectToExhibit);
  }
  web.on("/connection-test", HTTP_GET, []() {
    web.sendHeader("Cache-Control", "no-store");
    web.send(204, "text/plain", "");
  });
  web.on("/profile", HTTP_POST, []() {
    auto *device = Peers::requester(web.client().remoteIP());
    if (!device) { web.send(409, "text/plain", "Reconnect and try again"); return; }
    const String body = web.arg("plain");
    if (body.length() < 2 || body.length() > 1024 || body[0] != '{' ||
        body[body.length()-1] != '}') { web.send(400); return; }
    for (unsigned i = 0; i < body.length(); ++i)
      if ((uint8_t)body[i] < 32) { web.send(400); return; }
    device->profile = body;
    Serial.printf("PROFILE %lu %s\n", (unsigned long)device->id, body.c_str());
    web.send(204);
  });
  web.on("/phone-result", HTTP_POST, []() {
    const String result = web.arg("plain");
    // Browser results are short, anonymous and constrained to one serial line.
    const bool walk = result == "walk quiet-change" || result == "walk detected" ||
                      result == "walk no-change";
    bool check = result.startsWith("check ") && result.length() <= 19;
    for (unsigned i = 6; check && i < result.length(); ++i) {
      const char c = result[i];
      check = c == ',' || (c >= '0' && c <= '9');
    }
    if (!walk && !check) {
      web.send(400, "text/plain", "Invalid test result");
      return;
    }
    auto *device = Peers::requester(web.client().remoteIP());
    if (!device) { web.send(409); return; }
    if (walk) device->walk = result.substring(5);
    else device->check = result.substring(6);
    web.send(204, "text/plain", "");
  });
  web.on("/Ripple.pyz", [](){
    web.sendHeader("Content-Disposition","attachment; filename=Ripple.pyz");
    web.send_P(200,"application/octet-stream",(const char*)launcher,sizeof(launcher));
  });
  web.on("/samples", [](){
    uint32_t after=web.arg("after").toInt();
    String out;
    out.reserve(8192);
    auto *device = Peers::requester(web.client().remoteIP());
    if (!device) { web.send(409); return; }
    const bool reference = !memcmp(device->mac, sourceMac, 6);
    if (!reference) {
      out += String(device->count)+" "+String(millis())+" "+Radio::report+" "+String(device->id)+"-rssi\n";
      for (uint32_t i = device->count > 32 ? device->count - 32 : 0; i < device->count; ++i) {
        if (i < after && after <= device->count) continue;
        const auto &r = device->readings[i % 32];
        out += String(r.ms)+",R,"+String(r.rssi)+","+String(ch)+"\n";
      }
    } else {
      out+=String(seq)+" "+String(millis())+" "+Radio::report+" "+String(device->id)+"-ref\n";
      for(uint32_t n=seq>32?seq-32:0;n<seq;n++)
        if(n>=after || after>seq) out+=history[n%32];
    }
    web.sendHeader("Cache-Control","no-store");
    web.send(200,"text/plain",out);
  });
  web.begin();
}
#include <esp_wifi.h>

// Retain only signal measurements from a single access point.
struct Sample {
  int rssi;
  uint8_t channel;
  uint8_t amplitudes[48];
  bool csi;
};
QueueHandle_t samples;
uint32_t lastCSI;
void onCSI(void*, wifi_csi_info_t *info) {
  if (!info || !info->buf || info->len < 128 || memcmp(sourceMac,info->mac,6)) return;
  uint32_t now=millis();
  if (now-lastCSI < 45) return;
  Sample s{};
  s.csi=true;
  s.rssi=info->rx_ctrl.rssi;
  s.channel=info->rx_ctrl.channel;
  // Legacy long training field, skipping DC, band edges and invalid first word.
  int total=0;
  for (int i=0;i<48;i++) {
    int k=2*(i<24 ? i+40 : i-22);
    int q=info->buf[k], in=info->buf[k+1];
    s.amplitudes[i]=sqrtf(q*q+in*in);
    total+=s.amplitudes[i];
  }
  if(total<48) return;
  lastCSI=now;
  xQueueSend(samples,&s,0);
}
void onManagement(void *buf,wifi_promiscuous_pkt_type_t type) {
  Radio::wifi(static_cast<wifi_promiscuous_pkt_t*>(buf),type);
  if(type!=WIFI_PKT_MGMT) return;
  auto p=static_cast<wifi_promiscuous_pkt_t*>(buf);
  if(p->rx_ctrl.sig_len<24 || p->payload[0]!=0x80 || memcmp(sourceMac,p->payload+10,6)) return;
  Sample s{};
  s.rssi=p->rx_ctrl.rssi;
  s.channel=p->rx_ctrl.channel;
  xQueueSend(samples,&s,0);
}
void setup(){
  Serial.begin(115200);
  samples=xQueueCreate(24,sizeof(Sample));
  Radio::begin();
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect();
  WiFi.setSleep(true);  // ESP32 Wi-Fi and BLE coexistence requires modem sleep.
  Serial.println("SEARCH");
  int count=WiFi.scanNetworks(false,false,true,350);
  for(int i=0;i<count;i++){int n=WiFi.channel(i); if(n>=1&&n<=14) Radio::channels[n-1]++;}
  if(count>0){
    memcpy(router,WiFi.BSSID(0),6);
    memcpy(sourceMac,router,6);
    ch=WiFi.channel(0);
  }
  Peers::nextId = esp_random();
  if (!WiFi.softAP(EXHIBIT_SSID, nullptr, ch, false, Peers::capacity)) ESP.restart();
  if (!portalDns.start(53, "*", WiFi.softAPIP())) {
    Serial.println("Portal DNS unavailable. Open http://192.168.4.1/ manually.");
  }
  serve();
  WiFi.scanDelete();
  ESP_ERROR_CHECK(esp_wifi_set_channel(ch,WIFI_SECOND_CHAN_NONE));
  wifi_promiscuous_filter_t filter{};
  filter.filter_mask=WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
  ESP_ERROR_CHECK(esp_wifi_set_promiscuous_filter(&filter));
  ESP_ERROR_CHECK(esp_wifi_set_promiscuous_rx_cb(onManagement));
  ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
  wifi_csi_config_t config={true,false,false,false,true,false,0};
  ESP_ERROR_CHECK(esp_wifi_set_csi_config(&config));
  ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(onCSI,nullptr));
  ESP_ERROR_CHECK(esp_wifi_set_csi(true));
}
void loop(){
  portalDns.processNextRequest();
  web.handleClient();
  Radio::tick(ch,peer);
  if(millis()-lastStation>=160){
    lastStation=millis();
    wifi_sta_list_t list{};
    if(esp_wifi_ap_get_sta_list(&list)==ESP_OK){
      Peers::update(list, lastStation);
      Peers::broadcast(lastStation, ch);
      auto *reference = Peers::byMac(sourceMac);
      if (!reference && list.num) reference = Peers::byMac(list.sta[0].mac);
      const uint8_t *source = reference ? reference->mac : router;
      if ((reference != nullptr) != peer || memcmp(sourceMac, source, 6)) {
        peer = reference != nullptr;
        memcpy(sourceMac, source, 6);
        Serial.println("SEARCH");
        seq=0;
        xQueueReset(samples);
      }
      if(reference && reference->rssi<0){
        Sample s{};
        s.rssi=reference->rssi;
        s.channel=ch;
        xQueueSend(samples,&s,0);
      }
    }
  }
  Sample s;
  if(!xQueueReceive(samples,&s,pdMS_TO_TICKS(2)))return;
  String line;
  line.reserve(220);
  line+=s.csi?"C,":"R,";
  line+=String(s.rssi)+","+String(s.channel);
  if(s.csi) for(auto a:s.amplitudes) line+=","+String(a);
  Serial.println(line);
  history[seq%32]=String(millis())+","+line+"\n";
  seq++;
}
