# NOTE4C offline build

[日本語](README.md) · **English**

For live forecasts see [Wi-Fi and weather setup](WEATHER.en.md). Networking is opt-in.

Build a test application for the four-color NOTE4C from the development repository. It uses synthetic screens and the existing device controls. It requires no personal settings, downloaded data, existing calendar images or device backups.

**Hardware testing and redistribution review are pending.** The output is an application image only. Do not use it as a complete flash or recovery image.

## Preview the screens

Use Windows, PowerShell 7.6 or later, Python 3.10 or later, Meiryo and Segoe UI. Run from the development root.

```powershell
./release-build/build.ps1 -AssetsOnly
python -B release-build/test_build.py "<directory printed after Assets>"
```

Open preview.png there to inspect the home screen, menu, forecast and chart. Battery and sleep indicators are drawn at runtime. Tests check all 30 frames and six menu selections, missing calendar inputs, malformed data and selected private markers.

## Compile for ESP32-S3

Start PowerShell with ESP-IDF 6.0.3 activated, including IDF_PATH and its Python environment. Install the SDK and toolchain beforehand.

```powershell
./release-build/build.ps1
```

Each run stages selected inputs in a fresh short directory under TEMP to avoid Windows path length issues. Only a verified note4c-offline.bin and preview.png are copied to the ignored release-build/out directory under a unique run ID. Keep temporary logs and intermediate files private because they can contain machine paths.

## Behavior

Buttons, LED, sleep, clock, calendar and battery readings use the device code. The clock uses Japan time and reports an unset clock until synchronized. USB time reception remains enabled. Forecasts and charts are examples. The vocabulary deck has three original cards. Networking, audio and partial refresh are disabled, so the menu also uses full refreshes.

[Verification](verify.py) checks known patterns and structural constraints. Review rendered text and distribution rights separately. The build does not flash a device, change Git history or sync the distribution repository.

## Options and licenses

The defaults above apply when no switches are given. Combine `-Weather -FastMenu -Sound` for all features. Sound uses esp_codec_dev 1.5.11 (Apache-2.0) via the IDF component manager or a trusted local component supplied with `-CodecDir`. Fast menu builds include the [MIT waveform notice](../fast-test/LICENSE-waveform.txt). Retain required notices. Review the display reference code, font redistribution and external data terms before public release. No blanket license is granted here.
