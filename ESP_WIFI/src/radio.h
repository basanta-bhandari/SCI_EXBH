#pragma once
#include <Arduino.h>
#include <esp_bt.h>
#include <esp_wifi.h>

// A one-second histogram. Nothing identifying a transmitter leaves the radio.
namespace Radio {
constexpr int BINS = 16;
struct Counts {
  unsigned wifi[BINS], ble[BINS];
  unsigned management, data, uplink, noiseSamples;
  int noiseSum;
};
static Counts counts{};
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static unsigned channels[14]{};
static uint32_t previous;
static String report;
static volatile uint16_t completed;
static volatile uint8_t status;
static bool listening;

static int bin(int rssi) { return constrain((rssi + 100) / 5, 0, BINS - 1); }

static void wifi(const wifi_promiscuous_pkt_t *p, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_DATA && type != WIFI_PKT_MGMT) return;
  if (p->rx_ctrl.rx_state || p->rx_ctrl.sig_len < 2) return;
  int signal = p->rx_ctrl.rssi, noise = p->rx_ctrl.noise_floor;
  bool toAP = type == WIFI_PKT_DATA && (p->payload[1] & 3) == 1;
  portENTER_CRITICAL(&mux);
  counts.wifi[bin(signal)]++;
  if (type == WIFI_PKT_DATA) counts.data++;
  else counts.management++;
  if (toAP) counts.uplink++;
  if (noise < -10 && noise >= -125) {
    counts.noiseSum += noise;
    counts.noiseSamples++;
  }
  portEXIT_CRITICAL(&mux);
}

// Standard Bluetooth controller events. Only count legacy LE advertising
// reports and their signal levels. Skip addresses and advertising contents.
static int receive(uint8_t *p, uint16_t len) {
  if (len < 5 || p[0] != 4 || p[2] + 3 > len) return 0;
  if (p[1] == 0x0e && len >= 7) {
    status = p[6];
    completed = p[4] | (p[5] << 8);
  }
  if (p[1] != 0x3e || p[3] != 2) return 0;
  unsigned pos = 5;
  for (int i = 0; i < p[4] && pos + 9 < len; ++i) {
    const unsigned end = pos + 9 + p[pos + 8];
    if (end >= len) break;
    int rssi = (int8_t)p[end];
    if (rssi != 127) {
      portENTER_CRITICAL(&mux);
      counts.ble[bin(rssi)]++;
      portEXIT_CRITICAL(&mux);
    }
    pos = end + 1;
  }
  return 0;
}

static bool command(uint8_t *cmd) {
  completed = 0;
  uint32_t start = millis();
  while (!esp_vhci_host_check_send_available()) {
    if (millis() - start > 500) return false;
    delay(2);
  }
  esp_vhci_host_send_packet(cmd, 4 + cmd[3]);
  while (completed != (cmd[1] | cmd[2] << 8)) {
    if (millis() - start > 1000) return false;
    delay(2);
  }
  return status == 0;
}

static void begin() {
  report.reserve(300);
  static esp_vhci_host_callback_t cb = {[](){}, receive};
  if (!btStart() || esp_vhci_host_register_callback(&cb) != ESP_OK) return;
  uint8_t reset[] = {1, 3, 12, 0};
  uint8_t events[] = {1, 1, 12, 8, 0xff, 0xff, 0xfb, 0xff, 7, 0xf8, 0xbf, 0x3d};
  uint8_t leEvents[] = {1, 1, 32, 8, 2, 0, 0, 0, 0, 0, 0, 0};
  // Passive reception for 15 ms per 100 ms. No connections or scan requests.
  uint8_t params[] = {1, 11, 32, 7, 0, 160, 0, 24, 0, 0, 0};
  uint8_t enable[] = {1, 12, 32, 2, 1, 0};
  listening = command(reset) && command(events) && command(leEvents)
              && command(params) && command(enable);
}

static void tick(int channel, bool peer) {
  uint32_t now = millis(), elapsed = now - previous;
  if (elapsed < 1000) return;
  Counts c;
  portENTER_CRITICAL(&mux);
  c = counts;
  counts = {};
  portEXIT_CRITICAL(&mux);
  bool valid = previous && elapsed < 3000;
  previous = now;
  if (!valid) return;
  report = "A";
  auto field = [](int v){report += ','; report += v;};
  field(now); field(elapsed); field(channel); field(peer); field(listening);
  field(c.management); field(c.data); field(c.uplink);
  field(c.noiseSamples ? c.noiseSum / (int)c.noiseSamples : 0);
  for (auto v: channels) field(v);
  for (auto v: c.wifi) field(v);
  for (auto v: c.ble) field(v);
  Serial.println(report);
}
}
