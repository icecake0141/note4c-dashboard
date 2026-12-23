# NOTE4C E-Paper Dashboard

[日本語](README.md) · **English**

Check the forecast before heading out, glance at market trends, or flip through English vocabulary cards during a break. This independent project brings six menu items, a clock and a home screen to a four-color e-paper display with three buttons.

![Press Down to open the menu, select Words and press Front to read a card](docs/overview.en.svg)

**Try it offline.** Download and extract the repository, then open [demo/index.html](demo/index.html) in a browser. The demo uses fictional data and needs no device or network connection. Its controls are in Japanese. Use **▲ 上** for Up, **▼ 下** for Down, **前面** for Front, and **前面を長押し** to simulate holding Front.

## A quick tour

1. **Check the weather.** The home screen shows the forecast, high and low temperatures, and chance of rain. Press Down to open the menu while keeping the forecast visible.
2. **Try a flashcard.** From the menu, press Up twice to select 英単語 (Words), then press Front. Press Down for the next card, Up for the previous one, or Front to go home.
3. **Browse the calendar.** From home, press Up to open the current month. Use Up and Down to move between months. To see the clock, press Front from home.

| Menu item | What to try |
| --- | --- |
| 天気 · Weather | Compare temperatures and rain chances for morning, midday and evening. |
| 株式 · Stocks, 金 · Gold, 為替 · FX | Use Up and Down to switch charts. Hold Front to cycle through one week, one month, six months and one day. |
| 英単語 · Words | Read the example sentence and its Japanese translation. |
| 月間 · Calendar | Open the same calendar available via Up on the home screen. |

Hold Front to leave the menu. A short press returns home from a detail screen. The demo uses a fixed clock and forecast, loops through three cards and skips display refresh delays and automatic return.

## Hardware

The **ZECTRIX NOTE4C Devkit** combines a display, controller, rechargeable battery and physical buttons in one enclosure. E-paper retains the last image between updates.

```mermaid
flowchart LR
  B["Front, Up and Down buttons"] -->|Input| C["ESP32-S3"]
  U["USB Type-C"] -->|Time setup| C
  P["Battery"] -->|Voltage and charge status| C
  C -->|SPI| D["4.2-inch e-paper display"]
  C -->|Button sounds| A["ES8311 and speaker"]
  C --> L["Status LED"]
```

| Component | Role |
| --- | --- |
| E-paper | The 400 × 300 panel supports black, white, red and yellow. The lower area uses black and yellow for switching between market figures and the menu. |
| ESP32-S3 N16R8 | Handles button input and prepares frames. The board has 16 MB of flash and 8 MB of PSRAM. |
| Controls | The front button selects or returns. The two right-side buttons navigate. These assignments are specific to this project. |
| Power | The board has USB Type-C and a rechargeable battery rated at 2,000 mAh or more. Voltage gives an approximate charge level. |
| Connectivity and sound | The device design uses Wi-Fi for updates and the speaker for feedback. |

See the [official ZECTRIX development guide for PCB v1.0](https://wiki.zectrix.com/en/hardware/note4c/quick-start). The monochrome NOTE4 uses a different display drive scheme. Its firmware is incompatible with NOTE4C.

## What's included

- The [browser demo](demo/index.html) is a standalone simulation. It makes no network requests and saves no settings.
- The [C code](firmware/) handles button input, navigation, scheduled page selection, display buffers and battery estimates. A long press takes 0.8 seconds. Clock and calendar views return automatically about a minute after the refresh completes.
- The [study algorithm](firmware/study.c) avoids repeats within each round and keeps the last 100 selections for review.

**Test build** · [Install and revert](SETUP.en.md) · [Wi-Fi, region and market selection](release-build/WEATHER.en.md)

Build from source on Windows. The default version works offline. The weather version fetches forecasts and optionally adds three market series. Fast menu refresh and synthesized tones are optional. The repository contains source and synthetic examples only. Hardware validation and distribution rights review are pending.

## Run the tests

From the repository root, use a C11 compiler.

```sh
cc -std=c11 -Wall -Wextra firmware/controller.c tests/controller.c -o check-controller
./check-controller
cc -std=c11 -Wall -Wextra firmware/controller.c firmware/terminal.c firmware/study.c tests/dashboard.c -o check-dashboard
./check-dashboard
```

## Before publishing

Review any new files and update the allowlists in [.gitignore](.gitignore) and [tools/check.py](tools/check.py). After staging, run these commands with Python 3.9 or later.

```sh
python tools/check.py
git diff --cached
```

The check covers the staged snapshot. Review commit history, author names and email addresses separately. Read free-form text for personal details that automated checks may miss.
