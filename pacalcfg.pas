{
  MIT License

  Copyright (c) Contributors

  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files (the "Software"), to deal
  in the Software without restriction, including without limitation the rights
  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  SOFTWARE.
}

// Contains AI-assisted coding.

program PacalCfg;
{$mode objfpc}{$H+}

uses
  BaseUnix, Unix, crt, sysutils, classes;

const
  TIOCGWINSZ = $5413;
  DARK_BLUE_BG = #27'[48;2;0;0;136m';

  NUM_COLORS = 16;
  COLOR_NAMES: array[0..NUM_COLORS - 1] of string = (
    'black', 'blue', 'green', 'cyan',
    'red', 'magenta', 'brown', 'grey',
    'darkgray', 'lightblue', 'lightgreen', 'lightcyan',
    'lightred', 'lightmagenta', 'yellow', 'white'
  );

  // Exact 24-bit VGA palette matching pacalwm.pas ($0000AA, etc.)
  // regardless of terminal color theme
  ANSI_FG: array[0..NUM_COLORS - 1] of string = (
    #27'[38;2;0;0;0m',       // black
    #27'[38;2;0;0;170m',     // blue ($0000AA)
    #27'[38;2;0;170;0m',     // green ($00AA00)
    #27'[38;2;0;170;170m',   // cyan ($00AAAA)
    #27'[38;2;170;0;0m',     // red ($AA0000)
    #27'[38;2;170;0;170m',   // magenta ($AA00AA)
    #27'[38;2;170;85;0m',    // brown ($AA5500)
    #27'[38;2;170;170;170m', // grey ($AAAAAA)
    #27'[38;2;85;85;85m',    // darkgray ($555555)
    #27'[38;2;85;85;255m',   // lightblue ($5555FF)
    #27'[38;2;85;255;85m',   // lightgreen ($55FF55)
    #27'[38;2;85;255;255m',  // lightcyan ($55FFFF)
    #27'[38;2;255;85;85m',   // lightred ($FF5555)
    #27'[38;2;255;85;255m',  // lightmagenta ($FF55FF)
    #27'[38;2;255;255;85m',  // yellow ($FFFF55)
    #27'[38;2;255;255;255m'  // white ($FFFFFF)
  );

  ANSI_BG: array[0..NUM_COLORS - 1] of string = (
    #27'[48;2;0;0;0m',       // black
    #27'[48;2;0;0;170m',     // blue ($0000AA)
    #27'[48;2;0;170;0m',     // green ($00AA00)
    #27'[48;2;0;170;170m',   // cyan ($00AAAA)
    #27'[48;2;170;0;0m',     // red ($AA0000)
    #27'[48;2;170;0;170m',   // magenta ($AA00AA)
    #27'[48;2;170;85;0m',    // brown ($AA5500)
    #27'[48;2;170;170;170m', // grey ($AAAAAA)
    #27'[48;2;85;85;85m',    // darkgray ($555555)
    #27'[48;2;85;85;255m',   // lightblue ($5555FF)
    #27'[48;2;85;255;85m',   // lightgreen ($55FF55)
    #27'[48;2;85;255;255m',  // lightcyan ($55FFFF)
    #27'[48;2;255;85;85m',   // lightred ($FF5555)
    #27'[48;2;255;85;255m',  // lightmagenta ($FF55FF)
    #27'[48;2;255;255;85m',  // yellow ($FFFF55)
    #27'[48;2;255;255;255m'  // white ($FFFFFF)
  );

  NUM_CHARSIZES = 5;
  CHARSIZES: array[0..NUM_CHARSIZES - 1] of string = (
    '10x22', '8x16', '9x15', '8x14', '6x13'
  );

  NUM_WIND_MODES = 2;
  WIND_MODES: array[0..NUM_WIND_MODES - 1] of string = (
    'rofi', 'pacal'
  );

  NUM_BG_MODES = 3;
  BG_MODES: array[0..NUM_BG_MODES - 1] of string = (
    'mono', 'vga', 'truecolor'
  );

  NUM_FIELDS = 10;
  FIELD_LABELS: array[0..NUM_FIELDS - 1] of string = (
    'Background (bgcolor)',
    'Active Window (wframecolor)',
    'Window Buttons (buttoncolor)',
    'Border & Text (framecolor)',
    'Minimized Tile (tilecolor)',
    'Cell Size (charsize)',
    'Virtual Desktops (desktops)',
    'Win+D Launcher (windlaunch)',
    'BG Art Mode (bgmode)',
    'BG Art Image (bgart)'
  );

type
  TWinsize = record
    ws_row, ws_col, ws_xpixel, ws_ypixel: Word;
  end;

var
  TermCols: Integer = 80;
  TermRows: Integer = 24;
  LastCols: Integer = 0;
  LastRows: Integer = 0;

  ValBgColor: Integer = 7;     // 'grey'
  ValWFrameColor: Integer = 1; // 'blue'
  ValBtnColor: Integer = 14;   // 'yellow'
  ValFrameColor: Integer = 15; // 'white'
  ValTileColor: Integer = 1;   // 'blue' (16 = 'random')
  ValCharSize: Integer = 0;    // '10x22'
  ValDesktops: Integer = 4;    // 1..8
  ValWinDLaunch: Integer = 0;  // 0='rofi', 1='pacal'
  ValBgMode: Integer = 1;      // 0='mono', 1='vga', 2='truecolor'
  ValBgArt: string = '';
  ValBarDisplay: string = '';

  SelectedField: Integer = 0;
  ConfigPath: string;

procedure OutStr(const s: string);
// Writes raw bytes directly to standard output descriptor.
// Bypasses FPC crt driver filtering so truecolor 24-bit ANSI sequences reach the terminal intact.
begin
  if s <> '' then
    fpWrite(StdOutputHandle, Pointer(s), Length(s));
end;

procedure UpdateTermSize;
// Queries active terminal window dimensions using ioctl TIOCGWINSZ.
// Allows dynamic screen adaptation and live redraws whenever the window is resized.
var
  ws: TWinsize;
begin
  if fpIOCtl(StdInputHandle, TIOCGWINSZ, @ws) = 0 then
  begin
    if ws.ws_col >= 20 then TermCols := ws.ws_col;
    if ws.ws_row >= 10 then TermRows := ws.ws_row;
  end;
end;

procedure MoveTo(x, y: Integer);
// Positions the cursor at 1-based (x, y) terminal coordinates via direct ANSI escape codes.
// Bypasses crt unit's static WindMax boundary clamping to allow positioning across resized windows.
begin
  OutStr(#27'[' + IntToStr(y) + ';' + IntToStr(x) + 'H');
end;

function ColorIndex(const s: string): Integer;
// Maps a VGA color name string to its numeric palette index (0..15, or 16 for random).
// Returns 1 (blue) as a safe fallback if the name is not recognized.
var
  i: Integer;
  k: string;
begin
  k := LowerCase(Trim(s));
  if k = 'gray' then k := 'grey';
  if k = 'random' then Exit(16);
  for i := 0 to NUM_COLORS - 1 do
    if COLOR_NAMES[i] = k then Exit(i);
  Result := 1;
end;

function CharSizeIndex(const s: string): Integer;
// Maps a character cell size string (e.g. '10x22') to its index in the CHARSIZES table.
// Defaults to index 0 ('10x22') if not matched.
var
  i: Integer;
  k: string;
begin
  k := LowerCase(Trim(s));
  for i := 0 to NUM_CHARSIZES - 1 do
    if CHARSIZES[i] = k then Exit(i);
  Result := 0;
end;

function WinDModeIndex(const s: string): Integer;
// Maps Win+D launcher string ('rofi' or 'pacal') to index.
var
  i: Integer;
  k: string;
begin
  k := LowerCase(Trim(s));
  for i := 0 to NUM_WIND_MODES - 1 do
    if WIND_MODES[i] = k then Exit(i);
  Result := 0;
end;

procedure LoadConfig;
// Reads ~/.pacal.conf and extracts user settings into active program variables.
// If the configuration file does not exist, defaults are preserved.
var
  SL: TStringList;
  i, p: Integer;
  line, k, v: string;
begin
  ConfigPath := GetEnvironmentVariable('HOME') + '/.pacal.conf';
  if not FileExists(ConfigPath) then Exit;

  SL := TStringList.Create;
  try
    SL.LoadFromFile(ConfigPath);
    for i := 0 to SL.Count - 1 do
    begin
      line := Trim(SL[i]);
      if (line = '') or (line[1] = '#') then Continue;
      p := Pos('=', line);
      if p = 0 then Continue;
      k := LowerCase(Trim(Copy(line, 1, p - 1)));
      v := LowerCase(Trim(Copy(line, p + 1, Length(line))));
      if k = 'bgcolor' then ValBgColor := ColorIndex(v)
      else if k = 'wframecolor' then ValWFrameColor := ColorIndex(v)
      else if k = 'buttoncolor' then ValBtnColor := ColorIndex(v)
      else if k = 'framecolor' then ValFrameColor := ColorIndex(v)
      else if k = 'tilecolor' then ValTileColor := ColorIndex(v)
      else if k = 'charsize' then ValCharSize := CharSizeIndex(v)
      else if k = 'desktops' then
      begin
        ValDesktops := StrToIntDef(v, 4);
        if ValDesktops < 1 then ValDesktops := 1;
        if ValDesktops > 8 then ValDesktops := 8;
      end
      else if k = 'windlaunch' then ValWinDLaunch := WinDModeIndex(v)
      else if k = 'bgmode' then
      begin
        if v = 'mono' then ValBgMode := 0
        else if v = 'vga' then ValBgMode := 1
        else if v = 'truecolor' then ValBgMode := 2;
      end
      else if k = 'bgart' then
      begin
        ValBgArt := Trim(Copy(line, p + 1, Length(line)));
        if LowerCase(ValBgArt) = 'none' then ValBgArt := '';
      end
      else if k = 'bardisplay' then
        ValBarDisplay := v;
    end;
  finally
    SL.Free;
  end;
end;

procedure SaveConfig;
// Writes current configuration choices back to ~/.pacal.conf with comments.
// PacalWM can immediately reload these settings using its Window -> Reload config option.
var
  SL: TStringList;
  tileStr: string;
begin
  if ValTileColor = 16 then tileStr := 'random'
  else tileStr := COLOR_NAMES[ValTileColor];

  SL := TStringList.Create;
  try
    SL.Add('# PacalWM configuration file (~/.pacal.conf)');
    SL.Add('# VGA color names: black, blue, green, cyan, red, magenta, brown, grey,');
    SL.Add('#                  darkgray, lightblue, lightgreen, lightcyan, lightred,');
    SL.Add('#                  lightmagenta, yellow, white');
    SL.Add('# tilecolor also accepts: random (picks a random dark VGA color per tile)');
    SL.Add('');
    SL.Add('charsize=' + CHARSIZES[ValCharSize]);
    SL.Add('bgcolor=' + COLOR_NAMES[ValBgColor]);
    SL.Add('wframecolor=' + COLOR_NAMES[ValWFrameColor]);
    SL.Add('buttoncolor=' + COLOR_NAMES[ValBtnColor]);
    SL.Add('framecolor=' + COLOR_NAMES[ValFrameColor]);
    SL.Add('tilecolor=' + tileStr);
    SL.Add('desktops=' + IntToStr(ValDesktops));
    SL.Add('windlaunch=' + WIND_MODES[ValWinDLaunch]);
    SL.Add('bgmode=' + BG_MODES[ValBgMode]);
    if ValBgArt <> '' then
      SL.Add('bgart=' + ValBgArt)
    else
      SL.Add('bgart=none');
    if ValBarDisplay <> '' then
      SL.Add('bardisplay=' + ValBarDisplay);
    SL.SaveToFile(ConfigPath);
  finally
    SL.Free;
  end;
end;

procedure ClearBackground;
// Repaints the entire terminal canvas row by row with dark blue truecolor background.
// Eliminates black unpainted margins and ghost artifacts during terminal resizing.
var
  y: Integer;
  blank: string;
begin
  blank := StringOfChar(' ', TermCols);
  OutStr(#27'[2J'#27'[H' + DARK_BLUE_BG);
  for y := 1 to TermRows do
  begin
    MoveTo(1, y);
    OutStr(DARK_BLUE_BG + blank);
  end;
end;

procedure DrawHeader;
// Renders the title banner and horizontal separator line across the full terminal width.
begin
  MoveTo(1, 1);
  OutStr(DARK_BLUE_BG + #27'[93m  PACALWM SETTINGS - Turbo Vision / VGA Color Chooser'#27'[K');
  MoveTo(1, 2);
  OutStr(DARK_BLUE_BG + #27'[97m' + StringOfChar('=', TermCols) + #27'[K');
end;

procedure DrawFooter;
// Draws the keyboard legend bar anchored to the bottom row, adapting text to terminal width.
var
  msg: string;
begin
  if TermCols < 80 then
    msg := ' [Arrows] Edit  [Space] Pick  [Bksp] Clear  [Enter] Save  [Esc] Cancel'
  else
    msg := ' [Up/Down] Nav  [Left/Right] Value  [Space] Pick File  [Bksp] Clear  [Enter] Save  [Esc] Cancel';

  MoveTo(1, TermRows);
  OutStr(#27'[46m'#27'[30m' + msg + #27'[K'#27'[0m');
end;

procedure DrawField(idx, y: Integer);
// Renders an individual parameter row with selection indicator, value selector, and color swatch.
// Uses Clear-to-EOL to ensure clean background extension without line wrapping.
var
  isSel: Boolean;
  valStr: string;
  cIdx: Integer;
  buf: string;
begin
  if y >= TermRows then Exit;
  isSel := (SelectedField = idx);

  cIdx := -1;
  case idx of
    0: begin valStr := COLOR_NAMES[ValBgColor]; cIdx := ValBgColor; end;
    1: begin valStr := COLOR_NAMES[ValWFrameColor]; cIdx := ValWFrameColor; end;
    2: begin valStr := COLOR_NAMES[ValBtnColor]; cIdx := ValBtnColor; end;
    3: begin valStr := COLOR_NAMES[ValFrameColor]; cIdx := ValFrameColor; end;
    4:
      begin
        if ValTileColor = 16 then valStr := 'random'
        else begin valStr := COLOR_NAMES[ValTileColor]; cIdx := ValTileColor; end;
      end;
    5: valStr := CHARSIZES[ValCharSize];
    6: valStr := IntToStr(ValDesktops);
    7: valStr := WIND_MODES[ValWinDLaunch];
    8: valStr := BG_MODES[ValBgMode];
    9:
      begin
        if ValBgArt = '' then valStr := '(none)'
        else valStr := Copy(ExtractFileName(ValBgArt), 1, 11);
      end;
  end;

  MoveTo(2, y);
  buf := DARK_BLUE_BG;
  if isSel then
    buf := buf + #27'[93m ► '
  else
    buf := buf + '   ';

  if isSel then buf := buf + #27'[97m' else buf := buf + #27'[37m';
  buf := buf + Format('%27s: ', [FIELD_LABELS[idx]]);

  if isSel then
    buf := buf + #27'[46m'#27'[30m < ' + Format('%11s', [valStr]) + ' > '
  else
    buf := buf + #27'[100m'#27'[97m   ' + Format('%11s', [valStr]) + '   ';

  buf := buf + DARK_BLUE_BG + ' ';
  if cIdx >= 0 then
    buf := buf + ANSI_BG[cIdx] + ANSI_FG[cIdx] + ' [ # ] ' + DARK_BLUE_BG
  else if (idx = 4) and (ValTileColor = 16) then
    buf := buf + #27'[100m'#27'[95m [ ? ] ' + DARK_BLUE_BG
  else
    buf := buf + '       ';

  buf := buf + #27'[K';
  OutStr(buf);
end;

procedure DrawPreview;
// Renders live preview boxes for both active window frames and minimized tiles.
// Gives immediate visual feedback as color values change.
var
  wbg, wfg, btnfg: string;
  tbg, tfg: string;
  previewY: Integer;
  hasSideBySide: Boolean;
begin
  previewY := 4 + NUM_FIELDS + 1;
  if previewY + 6 >= TermRows then Exit;

  hasSideBySide := (TermCols >= 76);

  wbg := ANSI_BG[ValWFrameColor];
  wfg := ANSI_FG[ValFrameColor];
  btnfg := ANSI_FG[ValBtnColor];

  // Window Preview Header
  MoveTo(4, previewY);
  OutStr(DARK_BLUE_BG + #27'[93m=== Window Preview ==='#27'[K');

  // Preview Turbo Vision Window
  MoveTo(4, previewY + 2);
  OutStr(wbg + wfg + '+-[' + btnfg + '#' + wfg + ']------- Preview Window -------[' + btnfg + 'v' + wfg + '][' + btnfg + '^' + wfg + ']-+' + DARK_BLUE_BG);

  MoveTo(4, previewY + 3);
  OutStr(wbg + wfg + '|  Turbo Pascal / DOS X11 WM Frame             |' + DARK_BLUE_BG);

  MoveTo(4, previewY + 4);
  OutStr(wbg + wfg + '|  Background: ' + #27'[93m' + Format('%12s', [COLOR_NAMES[ValWFrameColor]]) + wfg + ' Border: ' + #27'[93m' + Format('%10s', [COLOR_NAMES[ValFrameColor]]) + wfg + ' |' + DARK_BLUE_BG);

  MoveTo(4, previewY + 5);
  OutStr(wbg + wfg + '+----------------------------------------------+' + DARK_BLUE_BG);

  // Preview Minimized Tile
  if hasSideBySide then
  begin
    MoveTo(54, previewY);
    OutStr(DARK_BLUE_BG + #27'[93m=== Minimized Tile ==='#27'[K');

    if ValTileColor = 16 then
    begin
      tbg := DARK_BLUE_BG;
      tfg := #27'[97m';
    end
    else
    begin
      tbg := ANSI_BG[ValTileColor];
      tfg := ANSI_FG[ValFrameColor];
    end;

    MoveTo(54, previewY + 2);
    OutStr(tbg + tfg + '+------------+' + DARK_BLUE_BG);

    MoveTo(54, previewY + 3);
    OutStr(tbg + tfg + '| Alacritty  |' + DARK_BLUE_BG);

    MoveTo(54, previewY + 4);
    OutStr(tbg + tfg + '| Terminal   |' + DARK_BLUE_BG);

    MoveTo(54, previewY + 5);
    OutStr(tbg + tfg + '+------------+' + DARK_BLUE_BG);
  end;
end;

procedure RedrawScreen;
// Repaints the full user interface: canvas, banner, option rows, previews, and footer.
var
  i: Integer;
begin
  ClearBackground;
  DrawHeader;
  for i := 0 to NUM_FIELDS - 1 do
    DrawField(i, 4 + i);
  DrawPreview;
  DrawFooter;
end;

procedure PickBgArtFile;
var
  tmpFile, chosen, startDir, cmd: string;
  SL: TStringList;
begin
  OutStr(#27'[?25h'#27'[?7h'#27'[0m'#27'[2J'#27'[H');
  tmpFile := '/tmp/pacalcfg_pick_' + IntToStr(fpGetPid) + '.txt';
  if (ValBgArt <> '') and FileExists(ValBgArt) then
    startDir := ValBgArt
  else
    startDir := GetEnvironmentVariable('HOME') + '/';

  chosen := '';
  cmd := 'if command -v dialog >/dev/null 2>&1; then ' +
         'dialog --title "Select Background Image (PNG/JPG)" --fselect "' + startDir + '" 20 65 2>"' + tmpFile + '"; ' +
         'elif command -v zenity >/dev/null 2>&1; then ' +
         'zenity --file-selection --title="Select Background Image" >"' + tmpFile + '" 2>/dev/null; ' +
         'elif command -v kdialog >/dev/null 2>&1; then ' +
         'kdialog --getopenfilename "' + startDir + '" >"' + tmpFile + '" 2>/dev/null; ' +
         'else exit 127; fi';

  if fpSystem(cmd) = 127 * 256 then
  begin
    WriteLn('Enter path to background image (PNG/JPG), or empty to cancel:');
    Write('> ');
    ReadLn(chosen);
    chosen := Trim(chosen);
  end
  else if FileExists(tmpFile) then
  begin
    SL := TStringList.Create;
    try
      SL.LoadFromFile(tmpFile);
      if SL.Count > 0 then chosen := Trim(SL[0]);
    finally
      SL.Free;
    end;
    DeleteFile(tmpFile);
  end;

  if (chosen <> '') and FileExists(chosen) and (not DirectoryExists(chosen)) then
    ValBgArt := chosen;

  OutStr(#27'[?25l'#27'[?7l');
  LastCols := 0;
end;

procedure AdjustField(delta: Integer);
// Increments or decrements the active option index with circular wrapping.
begin
  case SelectedField of
    0: ValBgColor := (ValBgColor + delta + NUM_COLORS) mod NUM_COLORS;
    1: ValWFrameColor := (ValWFrameColor + delta + NUM_COLORS) mod NUM_COLORS;
    2: ValBtnColor := (ValBtnColor + delta + NUM_COLORS) mod NUM_COLORS;
    3: ValFrameColor := (ValFrameColor + delta + NUM_COLORS) mod NUM_COLORS;
    4: ValTileColor := (ValTileColor + delta + (NUM_COLORS + 1)) mod (NUM_COLORS + 1);
    5: ValCharSize := (ValCharSize + delta + NUM_CHARSIZES) mod NUM_CHARSIZES;
    6:
      begin
        ValDesktops := ValDesktops + delta;
        if ValDesktops < 1 then ValDesktops := 8;
        if ValDesktops > 8 then ValDesktops := 1;
      end;
    7: ValWinDLaunch := (ValWinDLaunch + delta + NUM_WIND_MODES) mod NUM_WIND_MODES;
    8: ValBgMode := (ValBgMode + delta + NUM_BG_MODES) mod NUM_BG_MODES;
    9: PickBgArtFile;
  end;
end;

var
  ch: Char;
  running: Boolean;
begin
  // Main entry point for the PacalWM configuration utility.
  // Sets up raw ANSI terminal modes, loads settings, processes input, and polls for window resizes.
  LoadConfig;
  UpdateTermSize;

  OutStr(#27'[?25l'#27'[?7l'); // Hide cursor and disable autowrap
  running := True;

  LastCols := TermCols;
  LastRows := TermRows;
  RedrawScreen;

  while running do
  begin
    UpdateTermSize;
    if (TermCols <> LastCols) or (TermRows <> LastRows) then
    begin
      LastCols := TermCols;
      LastRows := TermRows;
      RedrawScreen;
    end;

    if KeyPressed then
    begin
      ch := ReadKey;
      if ch = #0 then
      begin
        ch := ReadKey;
        case ch of
          #72: // Up
            begin
              Dec(SelectedField);
              if SelectedField < 0 then SelectedField := NUM_FIELDS - 1;
            end;
          #80: // Down
            begin
              Inc(SelectedField);
              if SelectedField >= NUM_FIELDS then SelectedField := 0;
            end;
          #75: // Left
            AdjustField(-1);
          #77: // Right
            AdjustField(1);
        end;
      end
      else
      begin
        case ch of
          #27: // Esc
            running := False;
          #13: // Enter -> Save and exit
            begin
              SaveConfig;
              MoveTo(2, TermRows - 2);
              OutStr(#27'[42m'#27'[30m  [SUCCESS] Settings saved to ~/.pacal.conf! Exiting...  '#27'[0m');
              Delay(600);
              running := False;
            end;
          ' ':
            if SelectedField = 9 then PickBgArtFile;
          #8, #127:
            if SelectedField = 9 then ValBgArt := '';
          'q', 'Q':
            running := False;
        end;
      end;
      if running then
        RedrawScreen;
    end
    else
      Delay(30);
  end;

  // Restore cursor, autowrap and clear screen
  OutStr(#27'[?25h'#27'[?7h'#27'[0m'#27'[2J'#27'[H');
end.
