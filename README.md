# Pacal WM v0.95dev

![Pacal WM Desktop with ASCII/ANSI Art Background](screenshots/pacalwm_ansi_v095b.png)

**Pacal WM** is a lightweight, retro X11 window manager written in Free Pascal. It pays homage to the legendary Borland Turbo Pascal 7.0 / Turbo Vision text-mode desktop environments and early PC text-mode windowing systems under DOS. Rather than confining retro aesthetics to a terminal emulator, Pacal WM brings authentic 16-color VGA palettes, character-cell-aligned geometry, double-line window frames, text-mode drop shadows, desktop icon tiles for minimized applications, and keyboard-hotkey-driven menus directly to X11.

The philosophy behind Pacal WM is simplicity, nostalgia, and directness: fast native compilation with Free Pascal, zero bloated widget toolkit dependencies, and an unapologetically classic DOS/VGA text-mode user interface where every window feels like a Borland IDE dialog and every menu feels instantly familiar to anyone who grew up with PC computing in the late 80s and 90s.

---

### The Name: Why "Pacal"?

The name is a beloved double entendre:
1. **Pascal:** The Free Pascal and Borland Turbo Pascal heritage that powers the codebase and defines its design language.
2. **Pacal (Hungarian):** In Hungarian, *pacal* refers to tripe (as in the iconic, hearty comfort dish *pacalpörkölt* being a kind of tripe stew). Among Hungarian developers, referring to the Pascal programming language as "pacal" has long been a fond, quintessential programmer pun. Say it like 'pah-tsahl', IPA: /ˈpɒt͡sɒl/.

---

## Features

- **Turbo Vision Aesthetic:**
  - Double-line window borders with active/inactive VGA styling, `[■]` close, `[v]` minimize, `[^]` / `[=]` maximize/restore, titlebar double-click maximize, and character-cell drop shadows over a stippled desktop.
- **Top Menu & Pacalbar:**
  - Borland-style menu bar with red hotkey triggers: **P**acal (`Win+P`), **W**indow (`Win+W`).
  - Smooth keyboard navigation: `Left`/`Right` arrows jump between top-level menus or open/close submenus, plus glowing unique letter hotkeys.
  - **Virtual Desktops:** `[1] 2 3 4` (up to 9) workspace indicators on the top bar; click or use `Win+1..9` / `Ctrl+Alt+Left/Right`.
  - **System Tray (XEmbed & SNI):** Native X11 system tray (`_NET_SYSTEM_TRAY_S0`) supporting both classic XEmbed icons and modern StatusNotifierItem apps (via `snixembed`).
  - **Volume, Network & Status:** Interactive `VOL:[##..]` (scroll wheel + hardware `XF86Audio*` media keys), `NET:UP/DOWN` with `nmtui` launch, memory, battery, and clock.
- **Multi-Display (`xrandr`) & Movable Pacalbar:**
  - Automatic multi-monitor detection via `xrandr` with per-display tiling and cascading.
  - **Window → Move bar to next display** moves the top Pacalbar between monitors and remembers your preferred display (`bardisplay=` in `~/.pacal.conf`) across restarts.
- **Window Arrangers & Retro Tiles:**
  - **Cascade (`Win+C`):** Cascades floating windows on the active display.
  - **Tile (`Win+E`):** Tiles up to the 8 most recently used windows on the active display.
  - **Layout Undo / Redo (`Win+Z` / `Win+Y`, `Win+Shift+Z` / `Win+Shift+Y`):** Global Undo/Redo on the current desktop (including Z-order and minimized windows), or single-window Undo/Redo for the focused window.
  - **Splits (`Win+H` / `Win+V`):** Toggles a horizontal or vertical split on the focused window for the next opened window — combine with `Win+E` tiling to mimic classic tiling WM layouts.
  - **Desktop Tiles:** Minimized windows become bottom-edge tiles in filtered high-contrast VGA tones.
- **Application Launcher & Text Rendering:**
  - Dynamic XDG `.desktop` scanner (`Terminal=true` apps automatically open in `alacritty`, falling back to `uxterm` / `xterm`), with clean Latin-1 / Eastern European diacritic mapping for Pacal WM's own UI bitmap fonts.

  > [!NOTE]
  > This UTF-8 → Latin-1 handling applies **strictly and exclusively to Pacal WM's own internal UI text elements** (window titlebars, top bar status, menus, and dialogs). It does **not** modify system locale, environment variables, or application rendering: all your applications (browsers, terminals, text editors, office suites) run with full native UTF-8 support and your system's language settings untouched!
- **Graceful Exit:**
  - Clean shutdown asks open windows to save/close and dynamically terminates systray-parked applications.
- **Built-in TUI Configuration Utility (`pacalcfg`) & Screenshot Utility (`pacalshot`):**
  - `pacalcfg`: 24-bit VGA Dark Blue (`#000088`) TUI for live editing of colors, font size, desktop count, `Win+D` launcher (`pacal` or `rofi`), and ASCII/ANSI art background (`bgmode` + file picker via `dialog`/`zenity`/`kdialog`).
- **ASCII/ANSI Art Backgrounds:** Per-display character-cell desktop wallpapers in `mono`, `vga` (16-color), or `truecolor` modes, cached under `~/.config/pacalwm/`. Automatically uses `chafa` → `img2txt` (`libcaca`) → `jp2a` (falling back to the classic stippled `bgcolor` desktop if none are installed).
  - `pacalshot`: Lightweight capture tool (`--file`, `--clip`, `--full`) using `maim`/`scrot`/`import`, `xclip`, and `notify-send`.

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Alt + Enter` / `Win + Enter` | Launch default terminal (`alacritty`) |
| `Alt + F4` / `Win + Shift + Q` | Close active window |
| `Alt + Tab` / `Win + Tab` | Cycle window focus on active desktop |
| `Win + 1..9` / `Win + Shift + 1..9` | Switch to workspace 1..9 / move window to workspace 1..9 |
| `Win + D` | Open Applications launcher (`pacal` menu or `rofi`, configurable) |
| `Win + C` / `Win + E` | **Cascade** / **Tile** windows on active display |
| `Win + Z` / `Win + Y` | **Global Undo / Redo** layout & Z-order on current desktop |
| `Win + Shift + Z` / `Y` | **Single-window Undo / Redo** for focused window |
| `Win + Left-Click` | **Drag** any window (framed or frameless) from anywhere inside |
| `Win + G` | **Grow** focused window into surrounding free space (handy for filling a hole after closing a window in a tiled layout) |
| `Win + H` / `Win + V` | Toggle **Horizontal** / **Vertical** split on focused window for next opened window |
| `Win + H` / `Win + V` | Split focused window horizontally / vertically on next window launch |
| `Win + Arrows` / `Win + Shift + Arrows` | Move focus directionally / swap window with neighbor |
| `Win + L` | Lock screen (`i3lock` / desktop locker) |
| `Print` / `Shift + Print` / `Win + Shift + S` | Fullscreen clip / area clip / area screenshot to file *putting full file path to clipboard* |
| `Ctrl + Alt + Left/Right` | Switch to previous / next virtual desktop |
| `Win + P` / `Win + W` | Open **Pacal** / **Window** menu |
| `Arrows` / `Enter` / `Escape` | Navigate menus & submenus (`Left`/`Right` also switches top menus) |
| `Ctrl + Alt + Backspace` | Exit Pacal WM |

---

## Building and Installing

**Requirements:**
- `fpc` (>= 3.2.0)
- `libx11-dev`
- _`Xephyr` (optional, for nested testing via `./test-pas.sh`)_.

```bash
make check-deps
make all
sudo make install   # installs pacalwm, pacalcfg, pacalshot, pacalabout, pacalwm-session, and xsession entry
```

To uninstall: `sudo make uninstall`. On Arch/Manjaro, you can also build with `makepkg -si`.

### Optional Helper Programs
Pacal WM works out of the box and automatically integrates with these tools if installed. You can also view their live installed/missing status anytime via **Help / About** (`pacalabout`). Listed in usage → fallback order:

- **Terminal:** `alacritty` → `uxterm` → `xterm`
- **App launcher (`Win+D`):** `rofi` → built-in Pacal menu
- **Multi-display:** `xrandr`
- **Image converter (per-display stretching):** `magick` (`imagemagick`) → `convert` → `gm` (`graphicsmagick`)
- **Img2ASCII converter (backgrounds):** `chafa` (recommended for `truecolor`) → `img2txt` (`libcaca`) → `jp2a`
- **File picker (`pacalcfg`):** `dialog` → `zenity` → `kdialog` (falls back to terminal path prompt)
- **Screenshot capture (`pacalshot`):** `maim` → `scrot` → `import` (`imagemagick`)
- **Clipboard & notifications:** `xclip`, `notify-send` (`libnotify`)
- **Volume control:** `pactl` → `wpctl` → `amixer`
- **Opening mixer:** `pavucontrol` → `alsamixer`
- **Network manager:** `nmtui` (systray: `nm-applet`)
- **Systray bridge:** `snixembed`
- **Screen locker (`Win+L`):** `i3lock` → `qdbus` → `loginctl` → `xflock4` → `gnome-screensaver-command` → `slock` → `xscreensaver-command`
- **Session daemons:** `dunst`, `xfce4-power-manager`, `xrdb`

Once installed, **Pacal WM** appears in your login manager (SDDM, LightDM, GDM). `pacalwm-session` automatically starts a Polkit agent, `dunst`, `nm-applet`, `xfce4-power-manager`, loads `~/.Xresources`, and runs `~/.config/pacalwm/autostart` if executable.

---

## Configuration

Pacal WM stores its configuration in `~/.pacal.conf` (auto-generated with defaults if missing):

```ini
# PacalWM configuration file (~/.pacal.conf)
charsize=10x22
bgcolor=grey
wframecolor=blue
buttoncolor=yellow
framecolor=white
tilecolor=random
desktops=4
windlaunch=pacal
bardisplay=0
bgmode=vga
bgart=none
```

- `windlaunch`: `pacal` (centered Pacal applications menu) or `rofi` (uses `rofi -show run -theme Indego` when installed) for `Win + D`.
- `bardisplay`: `0`-based `xrandr` monitor index where the top Pacalbar is placed (updated automatically when using **Window → Move bar to next display**).
- `bgmode`: `mono`, `vga`, or `truecolor` for ASCII/ANSI art desktop backgrounds.
- `bgart`: Path to a PNG/JPG image (or `none` for the classic stippled desktop). Uses `chafa` (recommended for `truecolor`), `img2txt` (`libcaca`), or `jp2a` with per-display caching in `~/.config/pacalwm/`.

You can edit settings visually via **Window → Settings...** and apply them live with **Window → Reload config**.

### Preloaded Backgrounds

Pacal WM includes 10 copyright-free backgrounds installed to `/usr/share/backgrounds/pacalwmbg/`, available directly in **Window → Settings... → `bgart` → Built-in Pacal WM background** (and automatically set as the first-run default in `truecolor` mode when `chafa` is installed):

<p>
  <img src="backgrounds/pacalwm_bg_abstract-green-jp-2.jpg" width="150" alt="Background 1" />
  <img src="backgrounds/pacalwm_bg_abstract-warm-dunes-4.jpg" width="150" alt="Background 2" />
  <img src="backgrounds/pacalwm_bg_bluish-daylight-seashore-4.jpg" width="150" alt="Background 3" />
  <img src="backgrounds/pacalwm_bg_bluish-daylight-seashore-5.jpg" width="150" alt="Background 4" />
  <img src="backgrounds/pacalwm_bg_dark-mountain-range-silhouette-2.jpg" width="150" alt="Background 5" />
  <br/>
  <img src="backgrounds/pacalwm_bg_lone-ancient-tree-silhouette-3.jpg" width="150" alt="Background 6" />
  <img src="backgrounds/pacalwm_bg_second-abstract-green-jp-3.jpg" width="150" alt="Background 7" />
  <img src="backgrounds/pacalwm_bg_space-scene-with-original.jpg" width="150" alt="Background 8" />
  <img src="backgrounds/pacalwm_bg_thin-line-engineering-technical-6.jpg" width="150" alt="Background 9" />
  <img src="backgrounds/pacalwm_bg_vast-desert-landscape-1.jpg" width="150" alt="Background 10" />
</p>

---

## License

Pacal WM is released under the [MIT License](LICENSE).

*Copyright (c) 2026 Contributors. Contains AI-assisted coding.*
