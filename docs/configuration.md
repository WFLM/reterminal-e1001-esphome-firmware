# Configuration

The package `packages/e1001.yaml` sets up the board, the pins and the display
component. Your own file adds the pages and may change the options below.
Everything goes under `reterminal_e1001:`; ESPHome merges that block with the
package's block of the same name.

```yaml
reterminal_e1001:
  pages:
    - name: Home
      url: http://192.0.2.10:5000/1
    - name: Energy
      url: http://192.0.2.10:5000/2
  cycle_pages: true
  header: bottom
  header_time_format: "%H:%M"
  image_gray_limit: 75
  partial_gray_updates: 3
  full_refresh_every: 10
  full_refresh_interval: 1h
```

## `pages` (required)

A list of at least one page, shown in this order. The right and left buttons
step through it.

- `url`: the page image. It must be a plain `http://` URL (no HTTPS) that
  returns an 800×480 PNG; any PNG color type works, transparency is drawn
  over white. The server must send `Content-Length` or close the connection
  at the end (no chunked encoding). Images up to 2 MB.
- `name` (optional): shown in the header as `1/2 HOME`. Default `Page 1`,
  `Page 2`, …. The header font has A–Z, 0–9, space and `- : / _`; lowercase
  is shown in capitals, other characters as blanks.

A URL that does not start with `http://`, has no host, or has a colon without a
port is rejected when you compile. Changing the page list needs a new flash.

## `cycle_pages`

What the buttons do at the ends of the page list. With `true` (default), the
first page comes after the last one, and the other way round. With `false`, the
right button does nothing on the last page and the left button does nothing on
the first.

## `header`

The device draws a 31 px bar over the page: the time on the left, the page
(`index/count NAME`) in the center, the Wi-Fi and battery icons on the right.

| Value | Bar |
|-------|-----|
| `bottom` (default) | y 449–479 |
| `top` | y 0–30 |
| `none` | no bar |

Leave that strip of your dashboard empty; the bar covers it.

`header_time_format` is the `strftime` format of the time, default `%H:%M`
(e.g. `%I:%M %p` for a 12-hour clock). Until the clock is synced the bar shows
`--:--`. Updates run at second 55, so the bar shows the minute that is about to
begin (the clock runs 10 s ahead); it is then right for the whole minute. A
clock drawn on the dashboard itself is rendered at the start of each minute
and shows the minute that is ending, so prefer the header clock.

## `rotation_deg`

`0` (default) or `180`. With `180` the whole picture is turned for a device
mounted upside down: the page, the header bar and the status screens.
`header: bottom` is then the bottom as you see it. The buttons keep their
functions.

## How a change is refreshed

Every minute the device compares the new page with the panel, in tiles of 8×8
pixels. Changed tiles that touch, or have at most one unchanged tile between
them, form a window. For each window it counts the non-white pixels before and
after the change, and the share of them that are gray:

- below `image_gray_limit` percent: a **value**, refreshed in black and white
  without a flash. Its gray edges turn black until the next full refresh.
- at or above `image_gray_limit`, or when gray covers at least half of the
  window in the old or the new page (a value on a gray card): an **image**,
  refreshed in 4 grays. Only the window flashes. A slight speckle may remain
  in it until the next full refresh. The waveform is the firmware's own (see
  [hardware.md](hardware.md#gray-window-waveform)).

`image_gray_limit` is 1–100, default 75. Anti-aliased text is typically
30–50 % gray, shaded icons 90–100 %. Each changed spot is judged on its own
before nearby spots are joined into one window, so a changed icon next to a
changed value makes the whole window an image.

`partial_gray_updates` (0–10, default 3) limits how many updates may refresh
images in gray between two full refreshes. When it is used up, an image change
does a full refresh. `0` means every image change does a full refresh.

## Full refreshes

A full 4-gray refresh restores true grays everywhere and clears ghosting. It
happens:

- at boot, on a page change, and on the green button;
- every `full_refresh_every`-th update (1–1000, default 10; 1 = always full).
  Only updates that refreshed something count; minutes without a change do
  not;
- when `full_refresh_interval` has passed since the last one (default `1h`;
  `0s` turns this off);
- when an update has more than 16 windows, windows covering more than a third
  of the screen, or more than 4 images;
- when an image changed and `partial_gray_updates` is used up.

## Sleep mode and the empty-battery screen

- The `Display Sleep Mode` switch keeps its state across reboots; it is off on
  the first boot.
- While the display sleeps, the buttons do not change it, but they still report
  to Home Assistant. Waking up does a full refresh.
- A sleeping screen is redrawn once every 24 hours, as the panel makers advise,
  so that the picture does not stick.
- The empty-battery screen appears at 1 % or less and takes priority over sleep
  mode. At 3 % or more the device returns to sleep or to the page.

## Substitutions

Set these under `substitutions:` in your file:

- `timezone`: the time zone of the header clock, e.g. `Europe/London`. Set it:
  the default is `UTC`, and it overrides ESPHome's automatic detection.
- `temperature_offset`: degrees Celsius added to the temperature, e.g. `"-1.5"`.
  Default `"0"`. The sensor sits inside the case and may read a bit high. The
  humidity is corrected to match.
- `component_source`: where ESPHome gets the component from. The default is this
  repository at the release tag; point it to your fork if you have one.

`full_refresh_every` and `full_refresh_interval` also work as substitutions.

## Entity names

Home Assistant keys ESPHome entities by their names. If you move from an older
config, keep your old names and your automations keep working. Every entity of
the package has an id you can extend: `room_temperature`, `room_humidity`,
`battery_voltage`, `battery_level`, `display_sleep_mode`, `beep_button`, `led`,
`green_button`, `right_button`, `left_button`, `wifi_rssi`, `wifi_ip_address`,
and `firmware_version`. For example:

```yaml
sensor:
  - id: !extend battery_level
    name: "E1001 Battery Level"
```

## Examples

Header at the top, a 12-hour clock:

```yaml
reterminal_e1001:
  pages:
    - url: http://192.0.2.10:5000/1
  header: top
  header_time_format: "%I:%M %p"
```

No gray partial refresh at all (every image change flashes the whole screen):

```yaml
reterminal_e1001:
  pages:
    - url: http://192.0.2.10:5000/1
  partial_gray_updates: 0
```
