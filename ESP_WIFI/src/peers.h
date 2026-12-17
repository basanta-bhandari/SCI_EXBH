// State for stations associated with this access point. Used by the Arduino loop.
#include <esp_netif_sta_list.h>
#include <esp_wifi.h>

namespace Peers {
constexpr unsigned capacity = 4;
struct Reading { uint32_t ms; int rssi; };
struct Device {
  bool active = false;
  uint8_t mac[6]{};
  uint32_t id = 0, count = 0;
  int rssi = 0;
  Reading readings[32]{};
  String profile, walk, check;
};
Device slots[capacity];
uint32_t nextId, lastReport, lastProfiles;

Device *byMac(const uint8_t *mac) {
  for (auto &d : slots)
    if (d.active && !memcmp(d.mac, mac, 6)) return &d;
  return nullptr;
}

Device *requester(const IPAddress &address) {
  wifi_sta_list_t wifi{};
  esp_netif_sta_list_t ips{};
  if (esp_wifi_ap_get_sta_list(&wifi) != ESP_OK ||
      esp_netif_get_sta_list(&wifi, &ips) != ESP_OK) return nullptr;
  for (int i = 0; i < ips.num; ++i)
    if (ips.sta[i].ip.addr == uint32_t(address)) return byMac(ips.sta[i].mac);
  return nullptr;
}

void update(const wifi_sta_list_t &list, uint32_t now) {
  for (auto &d : slots) {
    bool present = false;
    for (int i = 0; d.active && i < list.num; ++i)
      if (!memcmp(d.mac, list.sta[i].mac, 6)) present = true;
    if (!present && d.active) d = Device{};
  }
  for (int i = 0; i < list.num; ++i) {
    const auto &sta = list.sta[i];
    auto *d = byMac(sta.mac);
    if (!d) {
      for (auto &slot : slots) if (!slot.active) {
        slot.active = true;
        slot.id = ++nextId;
        memcpy(slot.mac, sta.mac, 6);
        d = &slot;
        break;
      }
    }
    if (!d) continue;
    d->rssi = sta.rssi;
    if (sta.rssi < 0) {
      d->readings[d->count % 32] = {now, sta.rssi};
      ++d->count;
    }
  }
}

void broadcast(uint32_t now, int channel) {
  if (now - lastReport < 500) return;
  lastReport = now;
  String msg;
  msg.reserve(800);
  msg = "LINKS {\"ssid\":\"Kanti_Wifi_Exhibiton\",\"build\":\"Kanti multi-device\",\"up\":";
  msg += now / 1000;
  msg += ",\"capacity\":"; msg += capacity;
  msg += ",\"channel\":"; msg += channel;
  msg += ",\"heap\":"; msg += ESP.getFreeHeap();
  msg += ",\"stations\":[";
  int n = 0;
  for (auto &d : slots) {
    if (!d.active) continue;
    if (n++) msg += ',';
    char entry[120];
    snprintf(entry, sizeof(entry),
      "{\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"id\":%lu,\"rssi\":%d",
      d.mac[0], d.mac[1], d.mac[2], d.mac[3], d.mac[4], d.mac[5], (unsigned long)d.id, d.rssi);
    msg += entry;
    // Both values have already passed the result route's allowlist.
    msg += ",\"walk\":\""; msg += d.walk;
    msg += "\",\"check\":\""; msg += d.check; msg += "\"}";
  }
  msg += "],\"n\":"; msg += n; msg += '}';
  Serial.println(msg);
  if (now - lastProfiles >= 6000) {
    lastProfiles = now;
    for (auto &d : slots) if (d.active && d.profile.length())
      Serial.printf("PROFILE %lu %s\n", (unsigned long)d.id, d.profile.c_str());
  }
}
}
