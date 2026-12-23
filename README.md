# reTerminal E1001 ESPHome Firmware

Turn a Seeed reTerminal E1001 (a 7.5" e-paper device) into a display for your
Home Assistant dashboard.

Build a regular Home Assistant dashboard, and the E1001 displays it in 4 shades
of gray. It updates every minute and only redraws the parts that changed, so
the whole screen doesn't flash on every refresh.

## What you get

- Multiple pages, switched with the buttons on the device
- A compact status bar with the time, Wi-Fi, and battery
- A display sleep mode (for example, at night or when no one is home)
- A buzzer you can use in automations
- A built-in temperature and humidity sensor

## How it works

`Home Assistant dashboard → renderer → PNG images → E1001`

The E1001 can't open web pages on its own, so a small helper handles that:

1. **The renderer** ([hass-lovelace-kindle-screensaver](https://github.com/sibbl/hass-lovelace-kindle-screensaver))
   runs in Docker. Every minute, it opens your dashboard and saves each page as
   a PNG image.
2. **The E1001** downloads the current page's image once a minute and redraws
   only the parts that changed.

## Quick start

You'll need:

- Home Assistant 2026.11 or newer (on older versions, install
  [HACS](https://hacs.xyz/) and use it instead of the Marketplace)
- ESPHome 2026.11.1 or newer
- A computer with Docker for the renderer (on Home Assistant OS, see
  [these notes](docs/home-assistant-os.md))
- A USB-C data cable for the first flash

Clone this repository:

```bash
git clone https://github.com/WFLM/reterminal-e1001-esphome-firmware.git
cd reterminal-e1001-esphome-firmware
```

### 1. Create the dashboard

1. In Home Assistant, open **Settings → Marketplace** (or HACS on older
   versions) and install the latest version of
   [kiosk-mode](https://github.com/NemesisRE/kiosk-mode). It hides the Home
   Assistant header and sidebar on the rendered pages.
2. Create a dashboard with the URL `e1001-display`.
3. Add a view for each page with the paths `page-1` and `page-2`.
4. Use a **white background** and leave the bottom 31 pixels empty for the
   status bar.
5. Create a **long-lived access token** for the renderer: **Profile → Security →
   Long-lived access tokens**.

> [!TIP]
> For better security, create a separate non-admin Home Assistant user for the
> renderer and generate the token while logged in as that user.

Don't worry if the layout looks off in your browser. What matters is the image
you'll see in step 2.

### 2. Start the renderer

1. Create the `.env` file:

   ```bash
   cd renderer
   cp .env.example .env
   ```

2. Open `.env` and set `HA_BASE_URL` (your Home Assistant address) and
   `HA_ACCESS_TOKEN` (the token from step 1).
3. Start the renderer:

   ```bash
   docker compose up -d
   ```

4. Wait a minute and open `http://<renderer-host>:5000/1` in a browser. You
   should see your first page in 4 shades of gray.

`<renderer-host>` is the IP address of the computer with Docker.

> [!NOTE]
> In `HA_BASE_URL`, use an IP address or a regular domain name. Names ending in
> `.local` often don't work inside Docker.

**Want more or fewer pages?** For each page, you need a view with the path
`page-N` in the dashboard, a line
`HA_SCREENSHOT_URL_N=/e1001-display/page-N?kiosk` in `renderer/compose.yaml`
(page 1 uses `HA_SCREENSHOT_URL` without `_1`), and an entry under `pages:` in
step 3. Number the pages without gaps.

### 3. Set up the ESPHome config

1. Copy `example/e1001.yaml` into your ESPHome config folder.
2. Add the keys from `example/secrets.yaml.example` to your `secrets.yaml` and
   fill in your values. If you already have a `secrets.yaml`, don't overwrite
   it.
3. In `e1001.yaml`, set your time zone and your renderer's address:

   ```yaml
   substitutions:
     timezone: Europe/London

   reterminal_e1001:
     pages:
       - name: Home
         url: http://<renderer-host>:5000/1
       - name: Energy
         url: http://<renderer-host>:5000/2
   ```

   The page names appear in the status bar. Leave the rest of the file as is.

### 4. Flash the device

1. Connect the E1001 to your computer with the USB-C cable.
2. Install the firmware from the ESPHome dashboard, or run
   `esphome run e1001.yaml`. You only need the cable the first time; later
   updates go over Wi-Fi.
3. Wait a minute for the first page to appear, or press the green button to
   show it right away.
4. In Home Assistant, open **Settings → Devices & services** and add the
   discovered device. If prompted for an encryption key, use
   `api_encryption_key` from your `secrets.yaml`.

## Updating

In `e1001.yaml`, change the version at the end of the `packages:` line (for
example, `@1.1.0`) to the
[latest release](https://github.com/WFLM/reterminal-e1001-esphome-firmware/tags)
and reinstall the firmware.

## Configuration

The defaults work well for most dashboards. To change something, add it under
`reterminal_e1001:` in `e1001.yaml` (next to `pages:`), for example:

```yaml
reterminal_e1001:
  header: top
  full_refresh_every: 20
  pages:
    # ...
```

| Option | Default | What it does |
|--------|---------|--------------|
| `pages` | required | The pages to show: a `url` and an optional `name` for each. |
| `cycle_pages` | `true` | After the last page, go back to the first. With `false`, the buttons stop at the first and last page. |
| `header` | `bottom` | Where the status bar goes: `bottom`, `top`, or `none`. |
| `header_time_format` | `%H:%M` | Clock format. For a 12-hour clock, use `"%I:%M %p"`. |
| `rotation_deg` | `0` | Set to `180` if the device is mounted upside down. |
| `full_refresh_every` | `10` | Redraw the whole screen every Nth update to clear ghosting. |
| `full_refresh_interval` | `1h` | Also redraw the whole screen after this interval. `0s` disables it. |
| `partial_gray_updates` | `3` | How many times icons and charts can be redrawn on their own before a full refresh. |
| `image_gray_limit` | `75` | How gray a changed area must be (in percent) to count as an image rather than text. |

Limits, examples, and details for each option are in
[docs/configuration.md](docs/configuration.md).

## Buttons

| Button | What it does |
|--------|--------------|
| Green | Redraws the whole screen |
| Right | Next page |
| Left | Previous page |

## In Home Assistant

The device adds these entities:

- **Display Sleep Mode**: a switch that puts the display to sleep
- **Beep**: a button that plays a short beep
- **LED**: the small green light on the back, next to the USB port
- **Temperature** and **Humidity**: the built-in sensor, updated every minute
- **Battery Level** and **Battery Voltage**: sensors updated every minute
- **Green Button**, **Right Button**, and **Left Button**: the device buttons,
  usable in automations
- **WiFi RSSI**, **IP Address**, and **Firmware**: diagnostics

### Beep

The **Beep** button is handy in Home Assistant automations: have the E1001 beep
when someone rings the doorbell, the laundry is done, or a window is left open.

The buzzer is **loud and shrill**, so think twice before using it at night.

For example, this automation triggers a beep when a window has been open for 10
minutes:

```yaml
triggers:
  - trigger: state
    entity_id: binary_sensor.kitchen_window
    to: "on"
    for: "00:10:00"
actions:
  - action: button.press
    target:
      entity_id: button.e1001_beep
```

Buzzer model and pins: [docs/hardware.md](docs/hardware.md).

## Display sleep mode

This pauses the screen, not the device. It isn't a power-saving mode: it keeps
the screen from updating and flashing when you're not looking (for example, at
night or when no one is home). Fewer updates also mean less wear on the screen.

Turn on the **Display Sleep Mode** switch in Home Assistant, manually or in an
automation, and the screen shows a crescent moon. Turn it off, and your page
comes back. Wi-Fi, sensors, and the buzzer keep working.

## Battery

The E1001 is meant to stay plugged in. On battery, it lasts about a day because
Wi-Fi is always on. When the battery drops to 1%, the screen shows an empty
battery until it's charged again.

## How the display updates

When an e-paper screen is fully redrawn, it flashes black and white for a few
seconds. To avoid that, the E1001 redraws only what changed:

- **Text and numbers** change without flashing.
- **Icons and charts** flash for about 3 seconds, but only in their own area.

The whole screen is still redrawn from time to time to clear ghosting. It's also
redrawn when you switch pages or press the green button, or when a lot changes
at once. The exact rules are in
[docs/configuration.md](docs/configuration.md#how-a-change-is-refreshed).

If you press a button while the screen is refreshing, it takes effect right
after that.

### Tips for a good-looking dashboard

- **Use a pure white background** and put text and numbers directly on it. On a
  gray card, even changing a number makes that area flash.
- **Use black for things that change often.** A gray element that changes every
  minute causes frequent full refreshes.
- **Use the clock in the status bar**, not one on your dashboard. A dashboard
  clock will be a minute behind.

## Good to know

- Anyone on your network can open the rendered pages because the renderer has no
  password. Don't expose port 5000 to the internet.
- The E1001 downloads images over plain HTTP only. Your Home Assistant can still
  use HTTPS.
- To add or remove a page, you need to reinstall the firmware. This takes about
  a minute over Wi-Fi.
- This firmware is only for the reTerminal E1001, not other models.

## Troubleshooting

First, check the device logs: click **Logs** in the ESPHome dashboard or run
`esphome logs e1001.yaml`.

| Problem | What to check |
|---------|---------------|
| The screen never updates | The device needs the current time from the internet. Make sure it can reach an NTP server. |
| `Unable to connect to …` | The renderer isn't running, or its address in `pages:` is wrong. |
| `Unexpected HTTP status line: … 404` | The page number in the URL is wrong. |
| `PNG dimensions do not match …` | Set the renderer to 800×480. |
| The whole screen flashes on every change | Your background isn't pure white, or too many icons change at once. |

All log messages are explained in
[docs/troubleshooting.md](docs/troubleshooting.md).

## Development

Want to change the firmware? Build and test instructions are in
[docs/development.md](docs/development.md).

## Credits

- [hass-lovelace-kindle-screensaver](https://github.com/sibbl/hass-lovelace-kindle-screensaver)
  renders dashboards.
- [pngle](https://github.com/kikuchan/pngle) decodes PNG images.
- The display driver is based in part on Waveshare's `EPD_7in5_V2` example.
- The status bar font comes from the Adafruit GFX library.

## License

[MIT](LICENSE). Code from Waveshare and Adafruit keeps its own license, included
in the respective source files.
