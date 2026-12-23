# Installing on a four-color NOTE4C

[日本語](SETUP.md) · [Hardware](README.en.md)

**PC testing only.** Boot, sleep, battery life and rollback still need hardware testing. Try the [browser demo](demo/index.html) first.

```mermaid
flowchart LR
 A[Confirm four-color board] --> B[Read twice]
 B --> C{Data and layout OK?}
 C -->|No| D[Stop]
 C -->|Yes| E[Write spare slot]
 E --> F{Readback matches?}
 F -->|No| D
 F -->|Yes| G[Switch boot slot]
 G --> H[Set Wi-Fi and region]
```

## Prepare the application

Follow the [Windows build guide](release-build/README.en.md). Run `./release-build/build.ps1 -Weather` for online features. Optional `-FastMenu` enables accelerated transitions for compatible black/yellow menu changes. Use normal refresh if ghosting occurs. Add `-Sound` for short synthesized tones.

## Back up before testing

Visually confirm the four-color model. USB identifiers alone cannot establish the model. Connect one charged device using a USB data cable. Run these PowerShell commands individually. Set `$port` from the listing, then set `$folder` to the directory printed by backup. Type the requested confirmation when prompted.

```powershell
python -m pip install esptool==5.7.0 pyserial
python -B release-build/device_setup.py list
python -B release-build/device_setup.py backup --port $port
python -B release-build/device_setup.py check --folder $folder
```

Two identical 16 MB reads produce flash.dpapi protected with [Windows DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata) and verified.json containing the device identifier. Keep both private under local application data. Check them under the original Windows account on the same PC. Backups remain available even for unsupported layouts.

## Test and revert

Only the [specified layout](firmware/note4c.csv) with the first OTA slot active and the second empty is supported. Secure boot and encrypted flash are unsupported. Stop if any check fails. Set `$app` to the app-only binary and `$hash` to the SHA-256 recorded during a trusted build. A checksum alone cannot establish authorship. Keep power and USB connected throughout.

```powershell
python -B release-build/device_setup.py install --port $port --folder $folder --app $app --sha256 $hash
```

Reconnect and [configure Wi-Fi and weather](release-build/WEATHER.en.md). To return to the original application, use the same files and backup.

```powershell
python -B release-build/device_setup.py restore --port $port --folder $folder --app $app --sha256 $hash
```

Rollback reselects the original application and erases the matching test image. Shared storage remains unchanged by rollback. An interrupted write may require separate recovery.
