# Wi-Fi awareness and sensing

One laptop dashboard reads an ESP32 over USB. Use the two tabs at the top to change experiments. The dashboard runs on the laptop, so the phone and laptop open different addresses.

## Run the dashboard on a fresh clone

From this folder, use Python 3.9 or later and a USB data cable. On Linux run

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
scripts/run-dashboard.sh
```

On Windows run `py -m pip install -r requirements.txt` and `py dashboard.py --open-browser`. If several adapters are present, give the port explicitly, for example `py dashboard.py COM5 --open-browser`.

The launcher opens [the laptop dashboard](http://127.0.0.1:8090/) on the first board message. To rehearse without a board, add `--demo`. This plays synthetic signal and radio readings. Stop it with Ctrl+C and restart without the flag before the live test.

## Wi-Fi awareness

Use a team phone. Explain that the portal automatically reports browser and device details to the laptop. Anyone looking at the dashboard may see them. Get agreement before using a visitor's device.

On the phone, join **Free_Public_WiFi**. If the portal does not open, stay connected and visit <http://192.168.4.1/>. This network has no internet. The dashboard keeps up to 25 reports in memory. Stop the dashboard to clear them. Only board diagnostics are saved to disk.

## Sensing

Connect one stationary phone. Open [Sensing](http://127.0.0.1:8090/#sensing) and wait for calibration. Try the walk test, then inspect **Signal details**. A drop from −50 to −65 dBm means a weaker signal. Reflections and nearby radio traffic can change it even when nobody walks.

| Board program | Available measurements |
| --- | --- |
| Exhibition firmware in this folder | Portal and basic motion tests using the first connected device. Signal strength arrives about every 1.2 seconds. Allow about 15 seconds for a quiet baseline. |
| Ripple firmware | Faster signal measurements, guided barrier tests, radio history and Bluetooth counts when supplied. Seat comparisons need 48 channel readings per sample (CSI). The exhibition portal is unavailable in this mode. |

Changing tabs leaves the board program alone. The dashboard detects the serial format. Run only one USB reader. Keep the exhibition firmware for both the portal and basic sensing. The direct Ripple page can provide the Wi-Fi traffic needed for CSI when using Ripple firmware. Returning to the awareness tab closes the sensing view and clears browser-only trials.

With the updated Ripple firmware, join **Kanti_Wifi_Exhibiton** without a password. If your phone does not show a sign-in prompt, stay connected and open [http://192.168.4.1/](http://192.168.4.1/) manually. The Tux welcome page links to the movement experiment. Up to four devices can join. The **Wi-Fi awareness** tab shows a card for each connection with its signal history, variation and latest phone tests. On the Tux page, tap **Share these details** to add the displayed browser fingerprint to that card. Signal readings start as soon as the device joins. A disconnected device drops off the live list. **Test this Wi-Fi connection** measures HTTP round trips and failed requests. The **Sensing** tab follows one reference link for the room experiment. Each phone’s own movement page uses its own link.

On the exhibition computer, copy this folder and follow the Linux setup above. Connect the ESP32 with a USB data cable. The computer can stay on its regular Wi-Fi or Ethernet. Open the laptop dashboard on port 8090 and select **Sensing**. If several USB serial adapters are connected, pass the ESP32 device path to the launcher, for example `scripts/run-dashboard.sh /dev/ttyUSB0`.

## Maintenance

`dashboard.py` serves both tabs and reads serial at 115200 baud. `ripple.py` calculates the baseline and variation. `dashboard.html` and `ripple.html` contain the views. Keep all four files together. Run `python3 -m unittest` here to check the signal calculations.

The included `firmware/sci_exbh.bin` is the exhibition application. The Linux setup script `scripts/flash-setup.sh` offers a flash option. To rebuild the exhibition firmware from `src/main.cpp`, use `pio run`. Stop the dashboard before uploading. No firmware update is needed for the new tab.

[Computer setup](BOOTH-SETUP.md) · [Experiment sheet](EXPERIMENTS.md)
