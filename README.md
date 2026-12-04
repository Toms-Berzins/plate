# Plate

![Plate showing a print at 62 %](docs/screenshot.png)

Watch a Bambu Lab printer's current job from your Omarchy desktop: job name,
state, progress, layer, time left with finish time, and nozzle and bed
temperatures. It talks to the printer directly over LAN MQTT (port 8883), so
it needs no cloud account, and it follows the Omarchy theme and language live.

## Setup

Put the printer's details in `~/.config/plate/printer.env` (the same keys as
the Bambu MCP server's `.env`), readable only by you:

```sh
PRINTER_HOST=192.168.1.40
BAMBU_SERIAL=01P00A000000000
BAMBU_TOKEN=12345678   # LAN access code from the printer's network screen
```

## Shortcuts

| Key   | Action                              |
|-------|-------------------------------------|
| Space | Refresh, or reconnect when offline  |
| ?     | Show shortcuts                      |
| Q     | Quit                                |

## Build

```sh
bin/build     # build/plate
bin/test      # Qt Test, offscreen
bin/install   # makepkg -fsi, adds Plate to the app launcher
```
