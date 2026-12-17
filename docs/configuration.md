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
  header: bottom
  header_time_format: "%H:%M"
  image_gray_limit: 75
  partial_gray_updates: 3
  full_refresh_every: 10
  full_refresh_interval: 1h
```

## `pages` (required)

A list of at least one page, shown in this order. The right and left buttons
step through it; after the last page comes the first.

- `url`: the page image. It must be a plain `http://` URL (no HTTPS) that
  returns an 800×480 PNG; any PNG color type works, transparency is drawn
  over white. The server must send `Content-Length` or close the connection
  at the end (no chunked encoding). Images up to 2 MB.
- `name` (optional): shown in the header as `1/2 HOME`. Default `Page 1`,
  `Page 2`, …. The header font has A–Z, 0–9, space and `- : / _`; lowercase
  is shown in capitals, other characters as blanks.

A URL that does not start with `http://` is rejected when you compile.
Changing the page list needs a new flash.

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

`0` (default) or `180`. With `180` the page image is turned for a device
mounted upside down. The header bar is drawn in panel coordinates and is not
turned yet, so set `header: none` together with `rotation_deg: 180`.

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
  in it until the next full refresh.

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
