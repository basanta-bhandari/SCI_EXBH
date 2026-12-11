# SCI_EXBH

Two ICT science-exhibition projects. Each folder runs on its own.

| Module | What it is | Run |
| --- | --- | --- |
| [`ESP_WIFI/`](ESP_WIFI/) | ESP32 "Free Public WiFi" captive portal that shows visitors what an open network learns about their device, plus a live booth dashboard. | `ESP_WIFI/scripts/run-dashboard.sh` → <http://127.0.0.1:8090> |
| [`LEARN_AI/`](LEARN_AI/) | **Tutor**, an AI tutor that checks what you know, plans a path to your goal, teaches step by step and keeps a knowledge graph. | `LEARN_AI/start.sh` → <http://localhost:3000> |

```sh
git clone https://github.com/basanta-bhandari/SCI_EXBH.git
cd SCI_EXBH
```

Then follow the README in each folder.

## Requirements

- **ESP_WIFI**: Python 3 + `pyserial`, an ESP32 (CH340) on USB. Flashing needs `esptool` or PlatformIO.
- **LEARN_AI**: Node.js 22+, internet on first run (install + build), and an AI provider API key.

## License

`LEARN_AI/` is a modified fork of [LearnHarness](https://github.com/amosblomqvist/learnharness) by Amos Blomqvist, licensed **AGPL-3.0** (see `LEARN_AI/LICENSE`). This repository is its source.
