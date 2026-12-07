[English](README.md) · [简体中文](README.zh-CN.md)

# opencode-computer-use-umbriel

Computer-use skill for AI agents on the [Umbriel](https://github.com/noctalia-dev/umbriel) Wayland compositor (wlroots).

An agent skill that lets an LLM agent drive the Umbriel desktop directly:

- **watch** — screenshots via `grim` (wlr-screencopy), stitched per-output into one full-layout canvas; wakes DPMS-off outputs first (grim hangs otherwise)
- **find** — full window table (id / app_id / title / geometry / pid) from one `umbriel subscribe windows` line
- **act** — pointer via `cu-vp`, a self-contained C client of `zwlr_virtual_pointer-unstable-v1`: **absolute** motion on the whole layout, so it lands pixel-exact and never touches pointer acceleration (unlike `ydotool`'s relative sweeps)
- **type** — `ydotool` keycodes for ASCII; CJK/non-ASCII via `wl-copy` + `Ctrl+V` with clipboard restore
- **guard** — refuses to inject input while the session is locked (`loginctl` `LockedHint`)

Everything speaks **logical (layout) coordinates** — the same space `umbriel outputs` reports — so screenshot pixels map onto click coordinates by a single `scale` factor, independently of HiDPI scale.

This is the Umbriel/wlroots edition. A KDE Plasma 6 edition (spectacle + kdotool + KWin-script window control) lives in [`lovesion/opencode-computer-use-kde`](https://github.com/lovesion/opencode-computer-use-kde).

## Layout

```
opencode-computer-use-umbriel/
├── SKILL.md                # agent-facing operating manual (drop into a skill dir, name it computer-use)
├── README.md               # this file
├── LICENSE                 # MIT
└── scripts/
    ├── cu                  # the `cu` CLI (python3, stdlib + Pillow)
    ├── session-env.sh      # session environment discovery for agent shells (no DISPLAY/WAYLAND_DISPLAY)
    ├── calib.html          # objective click-coordinate calibration page
    └── src/                # cu-vp source: build yourself, no AUR dependency
        ├── build.sh
        ├── cu-vp.c
        └── wlr-virtual-pointer-unstable-v1.xml   # protocol spec (MIT, © 2019 Josef Gajdusek)
```

## Install

Requirements:

```
umbriel             # wlroots compositor (e.g. from CachyOS)
grim                # wlr-screencopy screenshots
ydotool (ydotoold)  # keyboard/typing; enable the ydotoold user service, /dev/uinput ACL or input group
wl-clipboard        # wl-copy / wl-paste
python3 + pillow    # cu runtime
gcc, wayland-scanner, wayland-client   # to build cu-vp
```

1. Build the virtual-pointer helper (self-contained, vendored protocol XML — no wlr-protocols package needed):

```bash
cd scripts/src && sh build.sh      # → ../cu-vp
```

2. Copy the repo into your agent's skill directory:

```bash
cp -r opencode-computer-use-umbriel ~/.config/opencode/skills/computer-use
# or for Claude Code / Codex:
# cp -r opencode-computer-use-umbriel ~/.claude/skills/computer-use
```

The skill loads from `SKILL.md`; the agent drives it through `scripts/cu`.

## Usage

```bash
CU=~/.config/opencode/skills/computer-use/scripts/cu

$CU env                          # self-check: session vars / tools / lock state / layout
$CU outputs [--json]             # output table: logical pos, size, scale, power
$CU windows [regex] [--json]     # window table: id / app_id / geometry / title (* = active)
$CU active                       # active window JSON
$CU focus <regex> [--warp]       # activate a window (--warp also moves pointer to window center)
$CU close [regex]                # close window(s)
$CU launch <cmd...>              # spawn via the compositor (activation token)
$CU pos                          # pointer position (last position this tool set; see pitfalls)

$CU shot                         # full-layout screenshot (1600px JPEG) + coord mapping
$CU shot --grid 100              # overlay logical-coordinate grid (recommended)
$CU shot --crop X,Y,W,H --grid 50 # local 1:1 zoom crop
$CU shot --kind window           # active window = cropped to its rect (clicks work here too)
$CU at <meta.json> <ix> <iy>     # image pixel → logical coordinate
$CU imgclick <meta.json> <ix> <iy> # click at image pixel (auto-mapped)

$CU move X Y                     # absolute pointer placement (0–1px)
$CU click [X Y] [--button r|m|l] [--repeat 2]
$CU drag X1 Y1 X2 Y2
$CU scroll [N] [--direction up|down] [--horizontal]
$CU type "text"                  # ASCII types via ydotool; CJK via clipboard + Ctrl+V
$CU key ctrl+shift+t             # combo keys (names in KEYMAP inside cu)
$CU clip / $CU clip --set "text" # read / write clipboard
$CU msg '<action> ...'           # escape hatch → umbriel msg (dpms, window move, workspaces…)
```

### Typical agent loop

1. `$CU shot --grid 100` (or `--crop` 1:1 on a known window) — never guess coordinates from a downscaled screenshot.
2. Prefer `$CU windows <regex>` for geometry as the baseline, then fine-tune with the grid.
3. `$CU focus <regex>` to activate (optionally `--warp`).
4. Verify focus with `$CU active` before typing/clicking.
5. `$CU click / type / key / drag`.
6. Re-screenshot to verify; prefer objective verification (files, clipboard) when possible.

## Why this design

- Wayland has no global input injection. wlroots compositors export `zwlr_virtual_pointer_v1`, which (unlike uinput) lets the client specify an **absolute** landing pixel on the whole layout, immune to pointer acceleration — that's `cu-vp`.
- Keyboard stays on uinput (`ydotool`) because a virtual *keyboard* is fine (no acceleration issue) and `ydotool type/key` covers combos and terminal typing.
- Multi-output screenshots are taken per-output (`grim -o`) and stitched onto one canvas keyed by each output's logical origin x scale, so image pixels map linearly onto layout coordinates even with HiDPI.
- Agent shells usually have no `DISPLAY`/`WAYLAND_DISPLAY`; `session-env.sh` recovers the real session environment from the compositor/shell process (`noctalia`/`umbriel`/…).

## Measured accuracy (2026-12-02, Umbriel 0.1.0.r1737, single eDP-1 2560x1600 @ scale 1.0)

Verified against `scripts/calib.html` (a page that writes each click's `clientX/clientY` into its own window title):

| Item | Result |
| --- | --- |
| `cu-vp abs` → app-received coords | (300,250) and (800,650), **0px error** |
| `imgclick` (1:1 full screenshot) | 0px |
| `imgclick` (downscaled to 1280 wide, scale=2.0) | 0px |
| `--kind window` crop + click | 0px |
| `drag` 1412,832 → 1612,1032 | app received 500,300 → 700,500 (0px) |
| `scroll` up×5 | terminal viewport moved |
| `type` CJK + Enter + ctrl+c | content on screen matches |
| grim while output DPMS-off | auto `umbriel msg dpms-on` then captures (otherwise blocked forever) |

**Conclusion: the absolute-input chain is pixel-accurate; the remaining error is human eyeballing of screenshots.** Always use `--grid` or 1:1 `--crop`.

## Known pitfalls

1. **No way to read the pointer position**: Wayland has no "query cursor" protocol and Umbriel's CLI doesn't provide one. `cu pos` returns the last position *this tool* set (`~/.local/state/cu/pointer.json`). If a human moved the mouse, `cu move X Y` re-aligns first.
2. **`cu-vp` needs `zwlr_virtual_pointer_manager_v1`** on the compositor (Umbriel has it). On compositors that don't export it, `cu` falls back to ydotool relative moves (acceleration-distorted, **inaccurate**). Rebuild: `scripts/src/build.sh`.
3. **Absolute coords are layout coords**: `cu-vp abs X Y W H` takes the whole layout size, derived by `cu` from `umbriel outputs`. Single output verified; multi-output + mixed scale not yet.
4. **grim hangs when an output is DPMS-off**: `cu shot` runs `umbriel msg dpms-on` first (side effect: **turns the screen back on** — mind unattended runs).
5. **Drags must stay in one connection**: each `cu-vp` invocation creates a fresh virtual-pointer device, so a fresh process between press and release loses the held-button state. `cu drag` therefore uses the single-process `cu-vp drag` subcommand.
6. **`umbriel subscribe windows` streams**: `cu` reads the first line then kills it. Never put `umbriel subscribe windows | head -1` inside `$( )` in a shell — it blocks. Use `umbriel windows` (human) or `cu windows --json` (ids/geometry).
7. **`umbriel windows` carries no window id**; `umbriel subscribe windows` JSON has the 32-hex id.
8. **Eyeball error** remains the largest coordinate-error source (100 logical px ≈ 62 image px in a 1600-wide screenshot). Use `--grid` or `--crop` 1:1.
9. **Pointer-capturing surfaces** (games, Looking Glass, remote desktops) warp the pointer internally — move the window instead or use the keyboard path.
10. **Non-ASCII**: ydotool types keycodes, so CJK goes via `wl-copy` + `Ctrl+V` with clipboard restore; password fields that block paste need `key` per-keystroke.
11. **Lock check** relies on `loginctl LockedHint` (noctalia sets it on lock). DPMS-off is NOT a lock: injection still works and wakes the screen.

## Calibration / regression

Don't test on windows the user is actively using:

```bash
CU=scripts/cu   # repo: /path/to/opencode-computer-use-umbriel/scripts/cu
eval "$( scripts/session-env.sh )"
setsid google-chrome --user-data-dir=/tmp/cu-prof --no-first-run \
    --no-default-browser-check --app=file://$PWD/scripts/calib.html \
    --window-size=900,700 &

# the page writes mousedown/mouseup clientX/Y into the window title; read it back:
$CU windows calib
$CU move <winx+expectedx> <winy+expectedy> && $CU click
```

## License

MIT. The vendored `wlr-virtual-pointer-unstable-v1.xml` is © 2019 Josef Gajdusek, MIT (attribution kept in the file). <code>cu</code>, <code>cu-vp.c</code>, <code>session-env.sh</code> and <code>calib.html</code> are original unless noted.