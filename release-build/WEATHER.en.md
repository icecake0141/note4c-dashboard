# Wi-Fi and forecast setup for NOTE4C

[日本語](WEATHER.md) · **English** · [Offline build](README.en.md)

The weather build shows a forecast on the home and weather screens after setup. It uses Japan time and switches to tomorrow at 18:00. Select markets individually at setup. **Device testing is pending.** The setup window is in Japanese.

## Requirements

Use a four-color NOTE4C running the weather build, its own verified.json backup record, a USB data cable and a 2.4 GHz WPA2/WPA3 Personal network. A matching backup record is required. Do not substitute another device's file. Use Python 3.10 or later with Tkinter and pyserial. Skip the first command if pyserial is installed.

```powershell
python -m pip install pyserial
python -B release-build/setup_weather.py
```

## Steps

1. Close any serial monitor. Connect the device and click 選択… (Select) to choose its backup record.
2. Enter SSID (1–32 UTF-8 bytes) and パスワード (password, 8–63 bytes).
3. Enter a place name of at least two characters. Click 国内を検索 (Search Japan) and select a result. Alternatively enter 緯度 (latitude) and 経度 (longitude) directly. A nearby town is sufficient.
4. Wake the device with Down. Click 本体に保存 (Save to device) and verify the coordinates rounded to two decimal places.
5. Keep USB connected until results appear. The tool checks the USB identity and v3 firmware response before sending settings. It then checks storage, Wi-Fi and forecast retrieval separately.

If identification fails, check the cable and backup record, wake the device and wait for any update to finish. Offline and older builds cannot accept this setup. For connection errors, check the 2.4 GHz network and re-enter all fields. For time or weather errors, check internet access and the selected region. Forecast updates run at startup and setup, with scheduled slots at 05:00 and 18:00 Japan time.

Saving replaces the previous profile before connection is tested. 設定を消去 (Clear settings) removes only the weather build's saved entry after confirmation. It does not securely wipe flash, other builds or backups.

## Privacy and data sources

The application does not write Wi-Fi credentials to PC files or logs. USB traffic and temporary device memory are unencrypted. Settings survive deep sleep but must be entered again after power loss. Use a trusted computer and cable and keep backups private. Matching a USB identifier is a precaution against selecting the wrong device, not cryptographic authentication.

Searching sends the place name to [Open-Meteo Geocoding](https://open-meteo.com/en/docs/geocoding-api), using GeoNames data. Manual coordinates skip that search. The device sends coordinates to [Open-Meteo Weather](https://open-meteo.com/en/docs) over HTTPS for forecasts and uses NICT NTP for time synchronization.

## Build and test

From the development root, in a PowerShell session with ESP-IDF 6.0.3 activated, run the following.

```powershell
./release-build/build.ps1 -Weather
python -B release-build/test_weather.py
```

The application image is note4c-weather.bin under a unique output folder. The preview illustrates static assets. The live forecast is drawn at runtime. No flash operation is performed. Omit -Weather to build the offline version.

## Optional markets

Before saving, select 全世界株式 (Mitsubishi UFJ global equity fund), 金 (Pictet currency-hedged gold fund) or 米ドル／円 (JPY per USD calculated from ECB euro reference rates). All start off. The device contacts the selected providers over HTTPS. The two funds show net asset values. Data can lag or be missing. Check each result separately. Review [Open-Meteo terms](https://open-meteo.com/en/terms) and provider rights before redistribution. The free weather service is for noncommercial use.
