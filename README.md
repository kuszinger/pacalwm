# Pacal WM

![Pacal WM in Action - Tiling Mode with Settings and Midnight Commander](screenshots/pacalwmshot_2.png)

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
  - Double-line window borders with active window coloring (`WFrameColor`) and inactive window styling.
  - Classic titlebar buttons: `[■]` close, `[v]` minimize, and `[^]` / `[=]` maximize/restore.
  - Titlebar double-click to toggle between maximized and restored window geometry.
  - Character-cell drop shadows with text-mode stippled desktop background pattern.
- **Top Menu & Status Bar:**
  - Classic Borland / Twin-style menu bar with red hotkey triggers: **P**acal (`Alt+P`), **W**indow (`Alt+W`), and **H**elp (`Alt+H`).
  - **Virtual Desktops:** Workspace indicators `[1] 2 3 4` on the top bar. Click any number to switch, or use `Ctrl + Alt + Left/Right` or `Win + <1-9>`. Windows and minimized tiles stay strictly on the desktop where they were created.
  - **System Tray (XEmbed & SNI):** Native X11 system tray (`_NET_SYSTEM_TRAY_S0`) hosted on the top bar, integrating `snixembed` for modern StatusNotifierItem applications (such as Viber, Telegram, Discord, etc.).
  - Interactive volume indicator (`VOL:[##..]`) with mouse wheel volume control via `pactl`.
  - Network state indicator (`NET:UP/DOWN`) with click-to-view interface details and one-click `nmtui` launch.
  - Real-time system monitoring: memory usage, battery percentage, and clock.
- **Window Arrangers:**
  - **Cascade (`Win+C`):** Cascades all active floating windows with stepping offsets, preserving visible titlebars and borders.
  - **Tile (`Win+E`):** Intelligently tiles up to the 4 most recently used (MRU) windows:
    - **1 window:** Maximized across workspace.
    - **2 windows:** 50% / 50% side-by-side split.
    - **3 windows:** 2 up, 1 full-width below.
    - **4 windows:** 2×2 grid.
    - **>4 windows:** Tiles the 4 most active, keeping others in the background or minimized.
- **Retro Desktop Tiles:**
  - Minimized windows transform into classic desktop tiles positioned along the bottom edge.
  - Filtered random background colors: uses only normal/dark VGA tones, never matching the text/border color, ensuring high contrast.
- **Application Launcher & Safe Text Rendering:**
  - Dynamic XDG `.desktop` menu scanner searching user `$HOME` (`~/.local/share/applications`, `~/Desktop`) and system paths.
  - Automatically wraps command-line tools (`Terminal=true`, such as `htop`, `vim`, `ranger`) inside the default terminal emulator (`alacritty`).
  - Dynamic menu width calculation with safety ellipsis truncation (`...`) preventing text overruns.
  - **UTF-8 Diacritics & Latin-1 Fallback:** Classic X11 bitmap fonts index 8-bit glyph tables via single-byte strings (`ISO-8859-1`). Modern desktop systems emit multi-byte UTF-8 sequences for international characters across all languages. Pacal WM directly preserves standard Latin-1 accented characters (`á, é, í, ó, ö, ú, ü`, `Á, É, Í, Ó, Ö, Ú, Ü`, etc.) and maps extended characters (such as double-acute `ő, ű` → `ö, ü` and Eastern European diacritics) to clean visual equivalents.
 
  > [!NOTE]
  > This UTF-8 / Latin-1 handling applies **strictly and exclusively to Pacal WM's own internal UI text elements** (window titlebars, top bar status, menus, and tribute dialogs). It does **not** modify system locale, environment variables, or application rendering: all your applications (browsers, terminals, text editors, office suites) run with full native UTF-8 support and your system's language settings untouched! A genuine retro desktop touch.


- **Built-in TUI Configuration Utility (`pacalcfg`):**
  - Standalone character-mode settings program written in Free Pascal.
  - Runs in rich 24-bit truecolor VGA Dark Blue (`#000088`), matching the classic Borland IDE blue screen.
  - Allows live adjustments of colors (`bgcolor`, `wframecolor`, `buttoncolor`, `framecolor`, `tilecolor`), `charsize`, `desktops`, and the `Win + D` application launcher (`windlaunch`: `rofi` or `pacal`), complete with color swatches and live window preview.
  - Real-time terminal resize adaptation with direct ANSI cursor control.
- **Screenshot Utility (`pacalshot`):**
  - Lightweight screenshot companion utility installed to `/usr/bin/pacalshot`.
  - Automatically selects available capture backends (`maim`, `scrot`, or ImageMagick `import`) and integrates with `xclip` and `notify-send`.
  - Modes and parameters:
    - `pacalshot` (or `pacalshot --file`): Interactively captures a selected screen area to `~/Pictures/Screenshots/shot_YYYYMMDD_HHMMSS.png`, sends a desktop notification with thumbnail, and copies the `@[/path/to/shot.png]` markdown/prompt link to the clipboard.
    - `pacalshot --clip`: Interactively captures a selected screen area directly to the X11 clipboard as raw `image/png` without saving a file (matches classic `Shift + Print`).
    - `pacalshot --full`: Captures the entire display, saving it to disk and copying image data to the clipboard.

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Alt + Enter` / `Win + Enter` | Launch default terminal (`alacritty`) |
| `Alt + F4` | Close active window |
| `Win + Shift + Q` | Close active window (i3 style) |
| `Alt + Tab` | Cycle window focus (windows on active desktop) |
| `Win + 1..9` | Switch directly to workspace 1..9 |
| `Win + Shift + 1..9` | Move focused window to workspace 1..9 and switch to it |
| `Win + D` | Open Applications launcher (`rofi -show run -theme Indego` if available, or centered Pacal menu) |
| `Win + C` | **Cascade** all active windows (press again to undo/restore positions) |
| `Win + E` | **Tile** top active windows (press again to undo/restore positions; single window maximizes to `[=]`) |
| `Win + L` | **Lock screen** (invokes `i3lock` / desktop locker) |
| `Print` | Fullscreen screenshot directly to clipboard (`image/png`, i3 style) |
| `Shift + Print` | Area screenshot directly to clipboard (`image/png`, i3 style) |
| `Win + Shift + S` / `Win + Print` | Area screenshot to file (`~/Pictures/Screenshots`) & copy `@[/path]` reference |
| `Win + Arrows` | Move focus directionally (closest window in direction) |
| `Win + Shift + Arrows` | Swap position & size with nearest window in that direction |
| `Ctrl + Alt + Left/Right` | Switch to previous / next virtual desktop |
| `Win + P` | Open **Pacal** / Applications menu |
| `Win + W` | Open **Window** management menu |
| `Win + H` | Open **Help** menu |
| `Arrows` / `Enter` / `Space` | Navigate and trigger menu and submenu items |
| `Right` / `Left` Arrow | Open submenu / collapse back to parent menu |
| Dynamic letter keys | Fast single-key activation using glowing unique hotkeys (e.g. `Win+P` -> `O` for Office -> `W` for Writer) |
| `Escape` | Dismiss active menu or submenu |
| `Ctrl + Alt + Backspace` | Exit Pacal WM |

---

## Building and Testing

### Requirements
- [Free Pascal Compiler](https://www.freepascal.org/) (`fpc` >= 3.2.0)
- X11 development libraries (`libx11-dev`)
- [Alacritty](https://alacritty.org/) (recommended default terminal and TUI host; falls back to `xterm`)
- [Xephyr](https://www.x.org/releases/X11R7.7/doc/man/man1/Xephyr.1.xhtml) (optional, for nested testing)

### Compilation
```bash
make check-deps
make all
```

### Installation

#### Option A: Direct Installation via Makefile (Any Distribution)
```bash
sudo make install
```
This installs:
- `/usr/bin/pacalwm` — Window manager binary
- `/usr/bin/pacalcfg` — TUI color & font configuration utility
- `/usr/bin/pacalshot` — Screenshot utility with file and clipboard modes
- `/usr/bin/pacalwm-session` — Session startup wrapper script
- `/usr/share/xsessions/pacalwm.desktop` — XSession entry for login managers (SDDM, LightDM, GDM)

To uninstall:
```bash
sudo make uninstall
```

#### Option B: Arch / Manjaro Linux Package (`PKGBUILD`)
To build and install cleanly through `pacman`:
```bash
makepkg -si
```

---

## Desktop Session & Login Managers (SDDM, LightDM, GDM)

Once installed, **Pacal WM** appears in your display manager session selection menu (SDDM, LightDM, GDM).

When started via `pacalwm-session`, it initializes essential background daemons:
- **Polkit Authentication Agent:** Detects and starts KDE (`polkit-kde`), GNOME (`polkit-gnome`), MATE, or LXDE agents so password prompts for root actions work seamlessly.
- **Desktop Notifications:** Starts `dunst` if installed.
- **Network Management:** Starts `nm-applet` if installed.
- **Power Management:** Starts `xfce4-power-manager` if installed.
- **X Resources:** Automatically loads `~/.Xresources` via `xrdb -merge`.
- **User Autostart Hook:** Executes `~/.config/pacalwm/autostart` (or `~/.pacal-autostart`) if present and executable.

### Running in Xephyr (Nested Test Session)
```bash
./test-pas.sh
```

---

## Configuration

Pacal WM stores its user configuration in `~/.pacal.conf`. If missing, it is automatically generated with defaults:

```ini
# PacalWM configuration file (~/.pacal.conf)
charsize=10x22
bgcolor=grey
wframecolor=blue
buttoncolor=yellow
framecolor=white
tilecolor=random
desktops=4
```

You can visually edit these parameters at any time by selecting **Window -> Settings...** from the top menu, then applying your changes live with **Window -> Reload config**.

---

## License

Pacal WM is released under the [MIT License](LICENSE).

## To be done
- Adding Alt + dynamic shortcuts to navigate "system menus", create them dynamically for app menus.
- Opening windows stretching over right and bottom edges needs to be resized automatically to put LR corner on screen.

*Copyright (c) 2026 Contributors. Contains AI-assisted coding.*
