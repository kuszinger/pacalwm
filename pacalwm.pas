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

program PacalWM;
{$mode objfpc}{$H+}

uses
  BaseUnix, Unix, SysUtils, Classes, x, xlib, xutil, keysym;

const
  VGA_BLUE       = $0000AA;
  VGA_CYAN       = $00AAAA;
  VGA_WHITE      = $FFFFFF;
  VGA_YELLOW     = $FFFF55;
  VGA_GRAY       = $AAAAAA;
  VGA_DARK_GRAY  = $555555;
  VGA_BLACK      = $000000;
  VGA_RED        = $AA0000;
  VGA_GREEN      = $00AA00;

  BORDER_SIDE    = 6;
  BORDER_BOTTOM  = 8;
  TILE_W         = 88;
  TILE_H         = 116;
  TILE_GAP       = 6;

  DARK_NORMAL_VGA: array[0..5] of culong = (
    $000000, // Black
    $0000AA, // Dark Blue
    $00AA00, // Dark Green
    $AA0000, // Red
    $AA00AA, // Magenta
    $AA5500  // Brown
  );

type
  TMenuAction = (maExec, maSubmenu, maTile, maCascade, maMinimizeAll, maRestoreAll, maTerm, maCloseWin, maNextWin, maSettings, maReloadConfig, maHelpUrl, maAbout, maExit, maFocusWin, maLockScreen, maSep, maNoop);

  TMenuItem = record
    LabelStr: string;
    CmdStr: string;
    ShortcutStr: string;
    Action: TMenuAction;
    SubIdx: Integer;
    HotkeyPos: Integer;
  end;

  TPopupMenu = record
    Win: TWindow;
    X, Y, W, H: Integer;
    RowH: Integer;
    Hover: Integer;
    IsSubmenu: Boolean;
    Items: array of TMenuItem;
  end;

  TFrame = record
    Client: TWindow;
    FrameWin: TWindow;
    ShadowWin: TWindow;
    TileWin: TWindow;
    Title: string;
    Maximized: Boolean;
    Minimized: Boolean;
    SavedX, SavedY, SavedW, SavedH: Integer;
    TileBg: culong;
    Desktop: Integer;
  end;

var
  Dpy: PDisplay;
  ScreenNum: cint;
  Root: TWindow;
  ScrW, ScrH: Integer;
  MainGC, MenuGC, SGC: TGC;
  Stipple: TPixmap;

  CharW: Integer = 10;
  CharH: Integer = 22;
  TitleH: Integer = 22;

  BgColor: culong = VGA_GRAY;
  WFrameColor: culong = VGA_BLUE;
  ButtonColor: culong = VGA_YELLOW;
  FrameColor: culong = VGA_WHITE;
  TileColor: culong = VGA_BLUE;
  TileRandom: Boolean = False;
  WinDLaunch: string = 'rofi';

  TopBarWin: TWindow;
  FontAscent: Integer = 16;
  FontW: Integer = 10;
  TextBaseY: Integer = 16;
  ActiveMenuTag: Integer = 0; // 0=none, 1=Pacal, 2=Window, 3=Help
  AboutWin: TWindow = 0;
  AboutOpen: Boolean = False;
  NumDesktops: Integer = 4;
  CurrentDesktop: Integer = 1;
  DskX: Integer = 202;
  DskEnd: Integer = 314;
  TrayIcons: array of TWindow;
  TrayAtom, TrayOpcodeAtom, ManagerAtom: TAtom;
  TrayX: Integer = 400;
  InfoX: Integer = 100;
  VolX: Integer = 100;
  VolEnd: Integer = 190;
  NetX: Integer = 208;
  NetEnd: Integer = 288;

  Frames: array of TFrame;
  FocusedIdx: Integer = -1;
  LastMinAll: array of TWindow;

  DragMode: Integer = 0; // 0=none, 1=move, 2=resize
  DragIdx: Integer = -1;
  DragStartX, DragStartY, DragOrigX, DragOrigY: Integer;

  MainMenu, SubMenu: TPopupMenu;
  MenuOpen: Boolean = False;
  SubMenuOpen: Boolean = False;

  CatNames: array of string;
  CatApps: array of array of TMenuItem;
  MRU: array of TWindow;

  LastClickTime: culong = 0;
  LastClickWin: TWindow = 0;

procedure CloseMenus; forward;
procedure RedrawTopBar; forward;
procedure SpawnCmd(const cmd: string); forward;
procedure OpenMainMenu(x, y: Integer); forward;

function GetRandomTileBg: culong;
// Selects a random dark or normal VGA background color for minimized desktop tiles.
// Excludes all light colors and never matches the active frame text or button color to guarantee contrast.
var
  c: culong;
  tries: Integer;
begin
  tries := 0;
  repeat
    c := DARK_NORMAL_VGA[Random(Length(DARK_NORMAL_VGA))];
    Inc(tries);
  until ((c <> FrameColor) and (c <> ButtonColor)) or (tries > 20);
  Result := c;
end;

procedure UpdateMRU(client: TWindow);
// Moves the specified client window to the head of the Most Recently Used list.
// Provides window recency ordering required by the tiling window arranger.
var
  i, pos: Integer;
begin
  pos := -1;
  for i := 0 to High(MRU) do
    if MRU[i] = client then begin pos := i; Break; end;
  if pos >= 0 then
  begin
    for i := pos downto 1 do
      MRU[i] := MRU[i - 1];
    MRU[0] := client;
  end
  else
  begin
    SetLength(MRU, Length(MRU) + 1);
    for i := High(MRU) downto 1 do
      MRU[i] := MRU[i - 1];
    MRU[0] := client;
  end;
end;

procedure RemoveMRU(client: TWindow);
// Removes a destroyed or unmapped client window from the Most Recently Used list.
// Keeps the MRU list clean and prevents stale window handles from being tiled.
var
  i, j: Integer;
begin
  for i := 0 to High(MRU) do
    if MRU[i] = client then
    begin
      for j := i to High(MRU) - 1 do
        MRU[j] := MRU[j + 1];
      SetLength(MRU, High(MRU));
      Break;
    end;
end;

function XErrorHandler(d: PDisplay; ev: PXErrorEvent): LongInt; cdecl;
// Suppresses asynchronous X11 protocol errors such as BadWindow and BadDrawable.
// These errors occur naturally when clients close their windows while WM requests are in flight.
begin
  // Ignore asynchronous X11 errors (e.g. BadWindow, BadDrawable)
  // that occur normally when client windows are destroyed while requests are in flight.
  Result := 0;
end;

function VgaColorByName(const s: string; defVal: culong): culong;
// Translates a case-insensitive VGA color name string into a 24-bit RGB pixel value.
// Returns defVal if the name string is not recognized.
var
  k: string;
begin
  k := LowerCase(Trim(s));
  if k = 'black' then Exit($000000);
  if k = 'blue' then Exit($0000AA);
  if k = 'green' then Exit($00AA00);
  if k = 'cyan' then Exit($00AAAA);
  if k = 'red' then Exit($AA0000);
  if k = 'magenta' then Exit($AA00AA);
  if k = 'brown' then Exit($AA5500);
  if (k = 'grey') or (k = 'gray') then Exit($AAAAAA);
  if k = 'darkgray' then Exit($555555);
  if k = 'lightblue' then Exit($5555FF);
  if k = 'lightgreen' then Exit($55FF55);
  if k = 'lightcyan' then Exit($55FFFF);
  if k = 'lightred' then Exit($FF5555);
  if k = 'lightmagenta' then Exit($FF55FF);
  if k = 'yellow' then Exit($FFFF55);
  if k = 'white' then Exit($FFFFFF);
  Result := defVal;
end;

function ToAsciiSafe(const s: string): string;
// Converts incoming UTF-8 text for display with 8-bit X11 bitmap fonts (ISO-8859-1).
// Preserves authentic Latin-1 accented characters (á, é, í, ó, ö, ú, ü, Á, É, Í, Ó, Ö, Ú, Ü, etc.)
// by translating their 2-byte UTF-8 encodings into standard single-byte Latin-1 codes.
// For characters outside Latin-1 (such as double-acute ő, ű), maps them cleanly to Latin-1 counterparts (ö, ü).
var
  i, len: Integer;
  b, b2: Byte;
  u: Word;
begin
  Result := '';
  i := 1;
  len := Length(s);
  while i <= len do
  begin
    b := Byte(s[i]);
    if b < 128 then
    begin
      if (b >= 32) and (b <= 126) then
        Result := Result + Char(b);
      Inc(i);
    end
    else if ((b and $E0) = $C0) and (i < len) then
    begin
      b2 := Byte(s[i + 1]);
      u := ((Word(b and $1F) shl 6) or Word(b2 and $3F));
      case u of
        // Characters directly available in ISO-8859-1 (160..255)
        160..255:
          Result := Result + Char(Byte(u));

        // Hungarian double-acute: ő ($0151 = 337) -> ö (246), ű ($0171 = 369) -> ü (252)
        337: Result := Result + Char(246); // ő -> ö
        369: Result := Result + Char(252); // ű -> ü
        336: Result := Result + Char(214); // Ő -> Ö
        368: Result := Result + Char(220); // Ű -> Ü

        // Other common Latin extended characters mapped to Latin-1
        256, 258, 260: Result := Result + Char(193); // Ā, Ă, Ą -> Á
        257, 259, 261: Result := Result + Char(225); // ā, ă, ą -> á
        262, 264, 268: Result := Result + Char(199); // Ć, Ĉ, Č -> Ç
        263, 265, 269: Result := Result + Char(231); // ć, ĉ, č -> ç
        270, 272:      Result := Result + 'D';
        271, 273:      Result := Result + 'd';
        274, 276, 278, 280, 282: Result := Result + Char(201); // Ē, Ĕ, Ė, Ę, Ě -> É
        275, 277, 279, 281, 283: Result := Result + Char(233); // ē, ĕ, ė, ę, ě -> é
        304:           Result := Result + Char(205); // İ -> Í
        305:           Result := Result + 'i';       // ı -> i
        321:           Result := Result + 'L';       // Ł -> L
        322:           Result := Result + 'l';       // ł -> l
        323, 325, 327: Result := Result + Char(209); // Ń, Ņ, Ň -> Ñ
        324, 326, 328: Result := Result + Char(241); // ń, ņ, ň -> ñ
        332, 334:      Result := Result + Char(211); // Ō, Ŏ -> Ó
        333, 335:      Result := Result + Char(243); // ō, ŏ -> ó
        340, 342, 344: Result := Result + 'R';       // Ŕ, Ŗ, Ř -> R
        341, 343, 345: Result := Result + 'r';       // ŕ, ŗ, ř -> r
        346, 348, 350, 352: Result := Result + 'S'; // Ś, Ŝ, Ş, Š -> S
        347, 349, 351, 353: Result := Result + 's'; // ś, ŝ, ş, š -> s
        354, 356, 358: Result := Result + 'T';       // Ţ, Ť, Ŧ -> T
        355, 357, 359: Result := Result + 't';       // ţ, ť, ŧ -> t
        360, 362, 364, 366: Result := Result + Char(218); // Ū, Ŭ, Ů, Ű -> Ú
        361, 363, 365, 367: Result := Result + Char(250); // ū, ŭ, ů, ű -> ú
        377, 379, 381: Result := Result + 'Z';       // Ź, Ż, Ž -> Z
        378, 380, 382: Result := Result + 'z';       // ź, ż, ž -> z
      else
        Result := Result + '?';
      end;
      Inc(i, 2);
    end
    else
    begin
      Inc(i);
    end;
  end;
end;

procedure LoadConfig;
// Parses ~/.pacal.conf for appearance options (colors, character cell dimensions).
// Automatically creates a well-commented default configuration file if none is found.
var
  Path, Line, K, V: string;
  SL: TStringList;
  i, p, cw, ch: Integer;
begin
  Path := GetEnvironmentVariable('HOME') + '/.pacal.conf';
  if not FileExists(Path) then
  begin
    SL := TStringList.Create;
    try
      SL.Add('# PacalWM configuration file (~/.pacal.conf)');
      SL.Add('# VGA color names: black, blue, green, cyan, red, magenta, brown, grey,');
      SL.Add('#                  darkgray, lightblue, lightgreen, lightcyan, lightred,');
      SL.Add('#                  lightmagenta, yellow, white');
      SL.Add('# tilecolor also accepts: random (picks a random dark VGA color per tile)');
      SL.Add('');
      SL.Add('charsize=10x22');
      SL.Add('bgcolor=grey');
      SL.Add('wframecolor=blue');
      SL.Add('buttoncolor=yellow');
      SL.Add('framecolor=white');
      SL.Add('tilecolor=blue');
      SL.SaveToFile(Path);
    finally
      SL.Free;
    end;
  end;

  SL := TStringList.Create;
  try
    SL.LoadFromFile(Path);
    for i := 0 to SL.Count - 1 do
    begin
      Line := Trim(SL[i]);
      if (Line = '') or (Line[1] = '#') then Continue;
      p := Pos('=', Line);
      if p = 0 then Continue;
      K := LowerCase(Trim(Copy(Line, 1, p - 1)));
      V := LowerCase(Trim(Copy(Line, p + 1, Length(Line))));
      if K = 'charsize' then
      begin
        p := Pos('x', V);
        if p > 0 then
        begin
          cw := StrToIntDef(Copy(V, 1, p - 1), 10);
          ch := StrToIntDef(Copy(V, p + 1, Length(V)), 22);
          if cw >= 6 then CharW := cw;
          if ch >= 12 then CharH := ch;
          TitleH := CharH;
        end;
      end
      else if K = 'bgcolor' then BgColor := VgaColorByName(V, VGA_GRAY)
      else if K = 'wframecolor' then WFrameColor := VgaColorByName(V, VGA_BLUE)
      else if K = 'buttoncolor' then ButtonColor := VgaColorByName(V, VGA_YELLOW)
      else if K = 'framecolor' then FrameColor := VgaColorByName(V, VGA_WHITE)
      else if K = 'tilecolor' then
      begin
        if V = 'random' then TileRandom := True
        else
        begin
          TileRandom := False;
          TileColor := VgaColorByName(V, VGA_BLUE);
        end;
      end
      else if K = 'desktops' then
      begin
        NumDesktops := StrToIntDef(V, 4);
        if NumDesktops < 1 then NumDesktops := 1;
        if NumDesktops > 8 then NumDesktops := 8;
      end
      else if K = 'windlaunch' then
      begin
        if (V = 'pacal') or (V = 'rofi') then
          WinDLaunch := V;
      end;
    end;
  finally
    SL.Free;
  end;
end;

function HasProgram(const name: string): Boolean;
// Checks if an executable is present in PATH or by full path.
var
  paths, p: string;
  idx: Integer;
begin
  if Pos('/', name) > 0 then
    Exit(FileExists(name));
  paths := GetEnvironmentVariable('PATH');
  while Length(paths) > 0 do
  begin
    idx := Pos(':', paths);
    if idx > 0 then
    begin
      p := Copy(paths, 1, idx - 1);
      Delete(paths, 1, idx);
    end
    else
    begin
      p := paths;
      paths := '';
    end;
    if (p <> '') and FileExists(p + '/' + name) then
      Exit(True);
  end;
  Result := False;
end;

procedure LaunchWinD;
// Launches application selector: invokes rofi if configured and available,
// falling back to centered Pacal main menu.
begin
  CloseMenus;
  if (WinDLaunch = 'rofi') and HasProgram('rofi') then
    SpawnCmd('rofi -show run -theme Indego')
  else
    OpenMainMenu((ScrW - 320) div 2, (ScrH - 360) div 2);
end;

procedure SpawnCmd(const cmd: string);
// Forks and executes an external shell command in a detached session.
// Prevents child processes from blocking the window manager or creating zombie processes.
var
  pid: TPid;
begin
  pid := fpFork;
  if pid = 0 then
  begin
    fpSetSid;
    fpExecl('/bin/sh', ['-c', cmd]);
    fpExit(127);
  end;
end;

function RunCapture(const cmd: string): string;
// Executes a shell command synchronously and captures its standard output into a string.
// Used for querying system indicators such as volume, memory, network, and battery status.
var
  f: Text;
  line: string;
begin
  Result := '';
  if POpen(f, cmd, 'r') = 0 then
  begin
    while not Eof(f) do
    begin
      ReadLn(f, line);
      if Result <> '' then Result := Result + LineEnding;
      Result := Result + line;
    end;
    PClose(f);
  end;
end;

procedure DrawTextStr(win: TWindow; gc: TGC; x, y: Integer; const s: string);
// Renders text using XDrawString after validating that the string is non-empty.
// Avoids unnecessary X11 protocol requests for blank strings.
begin
  if s <> '' then
    XDrawString(Dpy, win, gc, x, y, PChar(s), Length(s));
end;

function FindByClient(w: TWindow): Integer;
// Searches active frames for a matching client window ID.
// Returns the index in the Frames array, or -1 if the window is untracked.
var i: Integer;
begin
  for i := 0 to High(Frames) do
    if Frames[i].Client = w then Exit(i);
  Result := -1;
end;

function FindByFrame(w: TWindow): Integer;
// Searches active frames for a matching frame parent window ID.
// Returns the index in the Frames array, or -1 if not found.
var i: Integer;
begin
  for i := 0 to High(Frames) do
    if Frames[i].FrameWin = w then Exit(i);
  Result := -1;
end;

function FindByTile(w: TWindow): Integer;
// Searches active frames for a matching minimized desktop tile window ID.
// Returns the index in the Frames array, or -1 if not found.
var i: Integer;
begin
  for i := 0 to High(Frames) do
    if Frames[i].TileWin = w then Exit(i);
  Result := -1;
end;

function IsTransientOrPopup(w: TWindow): Boolean;
// Detects popups, combo boxes, tooltips, and notification windows.
// Prevents reparenting non-decorated utility popovers (such as LibreOffice and GTK dropdown menus).
var
  actualType: TAtom;
  actualFormat: cint;
  nItems, bytesAfter: culong;
  prop: PByte;
  atomVal: PAtom;
  netWmType, netTypeCombo, netTypeDMenu, netTypePMenu, netTypeTooltip, netTypeNotif: TAtom;
  i: culong;
begin
  Result := False;
  netWmType := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE', False);
  netTypeCombo := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_COMBO', False);
  netTypeDMenu := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_DROPDOWN_MENU', False);
  netTypePMenu := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_POPUP_MENU', False);
  netTypeTooltip := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_TOOLTIP', False);
  netTypeNotif := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_NOTIFICATION', False);

  prop := nil;
  if XGetWindowProperty(Dpy, w, netWmType, 0, 8, False, 4 {XA_ATOM},
    @actualType, @actualFormat, @nItems, @bytesAfter, @prop) = 0 then
  begin
    if (prop <> nil) and (nItems > 0) then
    begin
      atomVal := PAtom(prop);
      for i := 0 to nItems - 1 do
      begin
        if (atomVal^ = netTypeCombo) or (atomVal^ = netTypeDMenu) or
           (atomVal^ = netTypePMenu) or (atomVal^ = netTypeTooltip) or
           (atomVal^ = netTypeNotif) then
        begin
          Result := True;
          Break;
        end;
        Inc(atomVal);
      end;
      XFree(prop);
    end;
  end;
end;

function FetchTitle(client: TWindow): string;
// Queries _NET_WM_NAME (UTF8) and WM_NAME properties to retrieve a client's window title.
// Falls back to 'Untitled' if no title property is set by the client.
var
  netName, utf8Atom, actualType: TAtom;
  actualFormat: cint;
  nitems, bytesAfter: culong;
  prop: PChar;
  wmName: PChar;
begin
  Result := 'Untitled';
  netName := XInternAtom(Dpy, '_NET_WM_NAME', False);
  utf8Atom := XInternAtom(Dpy, 'UTF8_STRING', False);
  prop := nil;
  if (XGetWindowProperty(Dpy, client, netName, 0, 256, False, utf8Atom,
        @actualType, @actualFormat, @nitems, @bytesAfter, @prop) = Success) and (prop <> nil) then
  begin
    if nitems > 0 then Result := ToAsciiSafe(StrPas(prop));
    XFree(prop);
    if Result <> '' then Exit;
  end;
  wmName := nil;
  if (XFetchName(Dpy, client, @wmName) <> 0) and (wmName <> nil) then
  begin
    Result := ToAsciiSafe(StrPas(wmName));
    XFree(wmName);
  end;
  if Result = '' then Result := 'Untitled';
end;

procedure RedrawFrame(idx: Integer);
// Renders the classic Turbo Vision double-line frame, title, close [■], minimize [v], and maximize [^] buttons.
// Top border lines align through the vertical center of the titlebar character cell, matching DOS text-mode frames.
var
  attr: TXWindowAttributes;
  fw, fh, minX, maxX, tx, textW, topY1, topY2, rightBtnEnd: Integer;
  focused: Boolean;
  bg, fg, btnFg: culong;
  lbl, sym: string;

  procedure DrawHLine(x1, x2: Integer);
  begin
    if x2 > x1 then
    begin
      XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, x1, topY1, x2, topY1);
      if focused then
        XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, x1, topY2, x2, topY2);
    end;
  end;

begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  if Frames[idx].Minimized or (Frames[idx].Desktop <> CurrentDesktop) then Exit;
  if XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr) = 0 then Exit;
  fw := attr.width;
  fh := attr.height;
  focused := (FocusedIdx = idx);

  if focused then
  begin
    bg := WFrameColor;
    fg := FrameColor;
    btnFg := ButtonColor;
  end
  else
  begin
    bg := VGA_CYAN;
    fg := VGA_BLACK;
    btnFg := VGA_DARK_GRAY;
  end;

  topY1 := 10;
  topY2 := 12;

  XSetForeground(Dpy, MainGC, bg);
  // Fill titlebar and outer border strips only, preserving client window contents without flashing
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, 0, 0, fw, TitleH);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, 0, TitleH, BORDER_SIDE, fh - TitleH);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, fw - BORDER_SIDE, TitleH, BORDER_SIDE, fh - TitleH);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, 0, fh - BORDER_BOTTOM, fw, BORDER_BOTTOM);

  // Geometry coordinates for buttons and title
  minX := fw - 66;
  maxX := fw - 38;
  rightBtnEnd := maxX + 28;

  lbl := ' ' + Copy(Frames[idx].Title, 1, 34) + ' ';
  textW := Length(lbl) * FontW;
  tx := (fw - textW) div 2;
  if tx < 42 then tx := 42;
  if tx + textW > minX - 4 then tx := minX - textW - 4;

  XSetForeground(Dpy, MainGC, fg);

  // Outer border lines: sides, bottom, and centered top line segments
  XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, 2, topY1, 2, fh - 4);
  XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, 2, fh - 4, fw - 3, fh - 4);
  XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, fw - 3, topY1, fw - 3, fh - 4);

  // Top border segments running through the vertical center of the titlebar
  DrawHLine(2, 10);
  DrawHLine(38, tx - 2);
  DrawHLine(tx + textW + 2, minX - 2);
  DrawHLine(rightBtnEnd + 2, fw - 3);

  // Inner border lines when focused (double frame)
  if focused then
  begin
    XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, 4, topY2, 4, fh - 6);
    XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, 4, fh - 6, fw - 5, fh - 6);
    XDrawLine(Dpy, Frames[idx].FrameWin, MainGC, fw - 5, topY2, fw - 5, fh - 6);
  end;

  // Close [■]
  XSetForeground(Dpy, MainGC, bg);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, 10, 0, 28, TitleH);
  XSetForeground(Dpy, MainGC, fg);
  DrawTextStr(Frames[idx].FrameWin, MainGC, 12, 15, '[');
  XSetForeground(Dpy, MainGC, btnFg);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, 19, 7, 7, 8);
  XSetForeground(Dpy, MainGC, fg);
  DrawTextStr(Frames[idx].FrameWin, MainGC, 27, 15, ']');

  // Minimize [v] and Maximize [^]
  XSetForeground(Dpy, MainGC, bg);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, minX - 2, 0, rightBtnEnd - minX + 4, TitleH);
  XSetForeground(Dpy, MainGC, fg);
  DrawTextStr(Frames[idx].FrameWin, MainGC, minX, 15, '[ ]');
  DrawTextStr(Frames[idx].FrameWin, MainGC, maxX, 15, '[ ]');
  XSetForeground(Dpy, MainGC, btnFg);
  DrawTextStr(Frames[idx].FrameWin, MainGC, minX + 9, 15, 'v');
  if Frames[idx].Maximized then sym := '=' else sym := '^';
  DrawTextStr(Frames[idx].FrameWin, MainGC, maxX + 9, 15, sym);

  // Centered title
  XSetForeground(Dpy, MainGC, bg);
  XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, tx, 0, textW, TitleH);
  XSetForeground(Dpy, MainGC, fg);
  DrawTextStr(Frames[idx].FrameWin, MainGC, tx, 15, lbl);
end;

procedure RedrawTile(idx: Integer);
// Renders a minimized desktop tile with a double border and two lines of truncated title text.
// Uses the window's assigned tile background color and white frame border.
var
  s: string;
begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  if Frames[idx].TileWin = 0 then Exit;
  XSetForeground(Dpy, MainGC, Frames[idx].TileBg);
  XFillRectangle(Dpy, Frames[idx].TileWin, MainGC, 0, 0, TILE_W, TILE_H);
  XSetForeground(Dpy, MainGC, FrameColor);
  XDrawRectangle(Dpy, Frames[idx].TileWin, MainGC, 2, 2, TILE_W - 5, TILE_H - 5);
  XDrawRectangle(Dpy, Frames[idx].TileWin, MainGC, 4, 4, TILE_W - 9, TILE_H - 9);
  s := Frames[idx].Title;
  DrawTextStr(Frames[idx].TileWin, MainGC, 8, 22, Copy(s, 1, 8));
  if Length(s) > 8 then
    DrawTextStr(Frames[idx].TileWin, MainGC, 8, 40, Copy(s, 9, 8));
end;

procedure LayoutTiles;
// Computes and sets bottom-aligned grid positions for all currently minimized tiles.
// Places tiles in rows starting from the bottom edge upwards.
var
  i, count, perRow, row, col, tx, ty: Integer;
begin
  perRow := (ScrW - TILE_GAP) div (TILE_W + TILE_GAP);
  if perRow < 1 then perRow := 1;
  count := 0;
  for i := 0 to High(Frames) do
  begin
    if Frames[i].Minimized and (Frames[i].TileWin <> 0) and (Frames[i].Desktop = CurrentDesktop) then
    begin
      row := count div perRow;
      col := count mod perRow;
      tx := TILE_GAP + col * (TILE_W + TILE_GAP);
      ty := ScrH - (row + 1) * (TILE_H + TILE_GAP);
      XMoveWindow(Dpy, Frames[i].TileWin, tx, ty);
      XRaiseWindow(Dpy, Frames[i].TileWin);
      Inc(count);
    end;
  end;
end;

procedure FocusFrame(idx: Integer);
// Raises the selected window and its shadow, assigns X11 keyboard focus, and promotes it in MRU order.
// Redraws both the newly focused frame and the previously focused frame to update active borders.
var
  old: Integer;
  wins: array[0..2] of TWindow;
begin
  old := FocusedIdx;
  FocusedIdx := idx;
  if (old >= 0) and (old <= High(Frames)) and (old <> idx) then
    RedrawFrame(old);
  if (idx >= 0) and (idx <= High(Frames)) and (not Frames[idx].Minimized) then
  begin
    wins[0] := TopBarWin;
    wins[1] := Frames[idx].FrameWin;
    wins[2] := Frames[idx].ShadowWin;
    XRestackWindows(Dpy, @wins[0], 3);
    XSetInputFocus(Dpy, Frames[idx].Client, RevertToPointerRoot, CurrentTime);
    RedrawFrame(idx);
    UpdateMRU(Frames[idx].Client);
  end;
end;

procedure SwitchDesktop(dest: Integer);
// Switches active workspace, mapping matching windows/tiles and hiding non-matching ones.
// Selects and focuses the most recently used window on the target desktop.
var
  i, oldDesk, targetFocus, idx: Integer;
begin
  if (dest < 1) or (dest > NumDesktops) or (dest = CurrentDesktop) then Exit;
  oldDesk := CurrentDesktop;
  CurrentDesktop := dest;

  CloseMenus;

  // Unmap windows and tiles from the old desktop
  for i := 0 to High(Frames) do
  begin
    if Frames[i].Desktop = oldDesk then
    begin
      if Frames[i].Minimized then
      begin
        if Frames[i].TileWin <> 0 then
          XUnmapWindow(Dpy, Frames[i].TileWin);
      end
      else
      begin
        XUnmapWindow(Dpy, Frames[i].FrameWin);
        XUnmapWindow(Dpy, Frames[i].ShadowWin);
      end;
    end;
  end;

  // Map windows and tiles belonging to the new desktop
  for i := 0 to High(Frames) do
  begin
    if Frames[i].Desktop = CurrentDesktop then
    begin
      if Frames[i].Minimized then
      begin
        if Frames[i].TileWin <> 0 then
          XMapWindow(Dpy, Frames[i].TileWin);
      end
      else
      begin
        XMapWindow(Dpy, Frames[i].ShadowWin);
        XMapWindow(Dpy, Frames[i].FrameWin);
      end;
    end;
  end;

  LayoutTiles;

  // Focus topmost MRU window on the target desktop
  targetFocus := -1;
  for i := High(MRU) downto 0 do
  begin
    idx := FindByClient(MRU[i]);
    if (idx >= 0) and (Frames[idx].Desktop = CurrentDesktop) and not Frames[idx].Minimized then
    begin
      targetFocus := idx;
      Break;
    end;
  end;

  if targetFocus >= 0 then
    FocusFrame(targetFocus)
  else
  begin
    FocusedIdx := -1;
    XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
  end;

  RedrawTopBar;
end;

procedure InitSystray;
// Claims _NET_SYSTEM_TRAY_S0 ownership on TopBarWin and broadcasts the MANAGER ClientMessage.
// Allows system tray clients (and snixembed bridge for Viber, etc.) to dock their icons into the top bar.
var
  ev: TXEvent;
begin
  SetLength(TrayIcons, 0);
  TrayAtom := XInternAtom(Dpy, PChar('_NET_SYSTEM_TRAY_S' + IntToStr(ScreenNum)), False);
  TrayOpcodeAtom := XInternAtom(Dpy, '_NET_SYSTEM_TRAY_OPCODE', False);
  ManagerAtom := XInternAtom(Dpy, 'MANAGER', False);

  if XGetSelectionOwner(Dpy, TrayAtom) = None then
  begin
    XSetSelectionOwner(Dpy, TrayAtom, TopBarWin, CurrentTime);
    if XGetSelectionOwner(Dpy, TrayAtom) = TopBarWin then
    begin
      FillChar(ev, SizeOf(ev), 0);
      ev.xclient._type := ClientMessage;
      ev.xclient.window := Root;
      ev.xclient.message_type := ManagerAtom;
      ev.xclient.format := 32;
      ev.xclient.data.l[0] := CurrentTime;
      ev.xclient.data.l[1] := TrayAtom;
      ev.xclient.data.l[2] := TopBarWin;
      XSendEvent(Dpy, Root, False, StructureNotifyMask, @ev);
    end;
  end;
end;

procedure DockTrayIcon(iconWin: TWindow);
// Embeds a system tray icon into the top status bar and sends the XEmbed notification message.
var
  i, n: Integer;
  xembed: TXEvent;
begin
  if iconWin = 0 then Exit;
  for i := 0 to High(TrayIcons) do
    if TrayIcons[i] = iconWin then Exit;

  n := Length(TrayIcons);
  SetLength(TrayIcons, n + 1);
  TrayIcons[n] := iconWin;

  XSelectInput(Dpy, iconWin, StructureNotifyMask or PropertyChangeMask);
  XAddToSaveSet(Dpy, iconWin);
  XReparentWindow(Dpy, iconWin, TopBarWin, 0, 2);
  XResizeWindow(Dpy, iconWin, CharH - 4, CharH - 4);

  FillChar(xembed, SizeOf(xembed), 0);
  xembed.xclient._type := ClientMessage;
  xembed.xclient.window := iconWin;
  xembed.xclient.message_type := XInternAtom(Dpy, '_XEMBED', False);
  xembed.xclient.format := 32;
  xembed.xclient.data.l[0] := CurrentTime;
  xembed.xclient.data.l[1] := 0; // XEMBED_EMBEDDED_NOTIFY
  xembed.xclient.data.l[2] := 0;
  xembed.xclient.data.l[3] := TopBarWin;
  XSendEvent(Dpy, iconWin, False, NoEventMask, @xembed);

  XMapWindow(Dpy, iconWin);
  RedrawTopBar;
end;

procedure UndockTrayIcon(iconWin: TWindow);
// Removes a destroyed or unmapped system tray icon from the dock list and repaints the top bar.
var
  i, j: Integer;
begin
  for i := 0 to High(TrayIcons) do
  begin
    if TrayIcons[i] = iconWin then
    begin
      for j := i to High(TrayIcons) - 1 do
        TrayIcons[j] := TrayIcons[j + 1];
      SetLength(TrayIcons, Length(TrayIcons) - 1);
      RedrawTopBar;
      Break;
    end;
  end;
end;

type
  TNavDirection = (ndLeft, ndRight, ndUp, ndDown);

procedure NavigateFocus(dir: TNavDirection);
// Directional window focus navigation matching i3-style 2D movement (Win+Arrows).
// Selects the Cartesian closest non-minimized window in the given direction based on upper-left corners.
var
  curX, curY, i, bestIdx: Integer;
  targetX, targetY, dx, dy: Integer;
  distSq, bestDist: Int64;
  attr: TXWindowAttributes;
  eligible: Boolean;
begin
  if (FocusedIdx < 0) or (FocusedIdx > High(Frames)) or Frames[FocusedIdx].Minimized or (Frames[FocusedIdx].Desktop <> CurrentDesktop) then
  begin
    for i := 0 to High(Frames) do
      if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
      begin
        FocusFrame(i);
        Exit;
      end;
    Exit;
  end;

  if XGetWindowAttributes(Dpy, Frames[FocusedIdx].FrameWin, @attr) = 0 then Exit;
  curX := attr.x;
  curY := attr.y;

  bestIdx := -1;
  bestDist := High(Int64);

  for i := 0 to High(Frames) do
  begin
    if (i = FocusedIdx) or Frames[i].Minimized or (Frames[i].Desktop <> CurrentDesktop) then Continue;
    if XGetWindowAttributes(Dpy, Frames[i].FrameWin, @attr) = 0 then Continue;
    targetX := attr.x;
    targetY := attr.y;

    eligible := False;
    case dir of
      ndLeft:
        if targetX <= curX - CharW then eligible := True;
      ndRight:
        if targetX >= curX + CharW then eligible := True;
      ndUp:
        if targetY <= curY - CharH then eligible := True;
      ndDown:
        if targetY >= curY + CharH then eligible := True;
    end;

    if eligible then
    begin
      dx := targetX - curX;
      dy := targetY - curY;
      distSq := Int64(dx) * dx + Int64(dy) * dy;
      if distSq < bestDist then
      begin
        bestDist := distSq;
        bestIdx := i;
      end;
    end;
  end;

  if bestIdx >= 0 then
    FocusFrame(bestIdx);
end;

procedure SendConfigureNotify(idx: Integer);
// Sends a synthetic ICCCM ConfigureNotify event with root coordinates to the client.
// Informs clients (such as Alacritty and xterm) of geometry updates so their internal PTY grid resizes.
var
  ev: TXEvent;
  attr: TXWindowAttributes;
  rx, ry: Integer;
  child: TWindow;
begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  if XGetWindowAttributes(Dpy, Frames[idx].Client, @attr) = 0 then Exit;
  XTranslateCoordinates(Dpy, Frames[idx].FrameWin, Root, BORDER_SIDE, TitleH, @rx, @ry, @child);

  FillChar(ev, SizeOf(ev), 0);
  ev.xconfigure._type := ConfigureNotify;
  ev.xconfigure.display := Dpy;
  ev.xconfigure.event := Frames[idx].Client;
  ev.xconfigure.window := Frames[idx].Client;
  ev.xconfigure.x := rx;
  ev.xconfigure.y := ry;
  ev.xconfigure.width := attr.width;
  ev.xconfigure.height := attr.height;
  ev.xconfigure.border_width := 0;
  ev.xconfigure.above := None;
  ev.xconfigure.override_redirect := 0;
  XSendEvent(Dpy, Frames[idx].Client, False, StructureNotifyMask, @ev);
end;

procedure ResizeFrame(idx, fw, fh: Integer);
// Updates dimensions for the frame window, its drop shadow, and the reparented client window.
// Sends ConfigureNotify to notify the client and triggers a frame repaint.
begin
  if fw < 160 then fw := 160;
  if fh < 100 then fh := 100;
  XResizeWindow(Dpy, Frames[idx].FrameWin, fw, fh);
  XResizeWindow(Dpy, Frames[idx].ShadowWin, fw, fh);
  XResizeWindow(Dpy, Frames[idx].Client, fw - BORDER_SIDE * 2, fh - TitleH - BORDER_BOTTOM);
  SendConfigureNotify(idx);
  RedrawFrame(idx);
end;

procedure MinimizeFrame(idx: Integer);
// Minimizes a window by unmapping its frame and shadow, then creating an interactive desktop tile.
// Automatically shifts input focus to the next available non-minimized window.
var
  i: Integer;
begin
  if Frames[idx].Minimized then Exit;
  Frames[idx].Minimized := True;
  XUnmapWindow(Dpy, Frames[idx].FrameWin);
  XUnmapWindow(Dpy, Frames[idx].ShadowWin);
  Frames[idx].TileWin := XCreateSimpleWindow(Dpy, Root, 0, 0, TILE_W, TILE_H, 0, 0, Frames[idx].TileBg);
  XSelectInput(Dpy, Frames[idx].TileWin, ExposureMask or ButtonPressMask);
  XMapWindow(Dpy, Frames[idx].TileWin);
  LayoutTiles;
  RedrawTile(idx);
  if FocusedIdx = idx then
  begin
    FocusedIdx := -1;
    for i := High(Frames) downto 0 do
      if not Frames[i].Minimized then
      begin
        FocusFrame(i);
        Break;
      end;
  end;
end;

procedure RestoreFrame(idx: Integer);
// Restores a minimized window by destroying its desktop tile, remapping frame and shadow, and focusing it.
// Reflows remaining desktop tiles to keep the bottom area tidy.
begin
  if not Frames[idx].Minimized then Exit;
  Frames[idx].Minimized := False;
  if Frames[idx].TileWin <> 0 then
  begin
    XDestroyWindow(Dpy, Frames[idx].TileWin);
    Frames[idx].TileWin := 0;
    LayoutTiles;
  end;
  XMapWindow(Dpy, Frames[idx].ShadowWin);
  XMapWindow(Dpy, Frames[idx].FrameWin);
  FocusFrame(idx);
end;

procedure ToggleMaximize(idx: Integer);
// Toggles a window between its user-set floating geometry and maximized full-workspace dimensions.
// Preserves saved position and size so they can be accurately restored.
var
  attr: TXWindowAttributes;
begin
  if not Frames[idx].Maximized then
  begin
    XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr);
    Frames[idx].SavedX := attr.x;
    Frames[idx].SavedY := attr.y;
    Frames[idx].SavedW := attr.width;
    Frames[idx].SavedH := attr.height;
    XMoveWindow(Dpy, Frames[idx].FrameWin, 0, CharH);
    XMoveWindow(Dpy, Frames[idx].ShadowWin, CharW, CharH * 2);
    ResizeFrame(idx, ScrW, ScrH - CharH);
    Frames[idx].Maximized := True;
    SendConfigureNotify(idx);
  end
  else
  begin
    XMoveWindow(Dpy, Frames[idx].FrameWin, Frames[idx].SavedX, Frames[idx].SavedY);
    XMoveWindow(Dpy, Frames[idx].ShadowWin, Frames[idx].SavedX + CharW, Frames[idx].SavedY + CharH);
    ResizeFrame(idx, Frames[idx].SavedW, Frames[idx].SavedH);
    Frames[idx].Maximized := False;
    SendConfigureNotify(idx);
  end;
  RedrawFrame(idx);
end;

procedure CloseFrame(idx: Integer);
// Sends a WM_DELETE_WINDOW client message requesting graceful application shutdown.
// Conforms to ICCCM standard window closing protocol.
var
  wmDelete, wmProtocols: TAtom;
  ev: TXEvent;
begin
  wmDelete := XInternAtom(Dpy, 'WM_DELETE_WINDOW', False);
  wmProtocols := XInternAtom(Dpy, 'WM_PROTOCOLS', False);
  FillChar(ev, SizeOf(ev), 0);
  ev.xclient._type := ClientMessage;
  ev.xclient.window := Frames[idx].Client;
  ev.xclient.message_type := wmProtocols;
  ev.xclient.format := 32;
  ev.xclient.data.l[0] := wmDelete;
  ev.xclient.data.l[1] := CurrentTime;
  XSendEvent(Dpy, Frames[idx].Client, False, NoEventMask, @ev);
end;

procedure RedrawTopBar;
// Draws the top status bar: Pacal and Window menus with red hotkeys, volume meter, network, memory, battery, clock, and system tray.
// Inverts the active menu button when open to reflect Turbo Vision menu bar styling.
var
  volOut, memOut, netStr, batStr, infoStr, volBar: string;
  pct, steps, i, textW, curTrayX, iconSz, trayTotalW: Integer;
  sl: TStringList;
begin
  XSetForeground(Dpy, MenuGC, VGA_GRAY);
  XFillRectangle(Dpy, TopBarWin, MenuGC, 0, 0, ScrW, CharH);

  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XDrawLine(Dpy, TopBarWin, MenuGC, 0, CharH - 1, ScrW, CharH - 1);

  // PACAL menu trigger (Twin style: P in Red, acal in Black)
  if MenuOpen and (ActiveMenuTag = 1) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, TopBarWin, MenuGC, 6, 2, 58, CharH - 4);
    XSetForeground(Dpy, MenuGC, VGA_YELLOW);
    DrawTextStr(TopBarWin, MenuGC, 12, TextBaseY, 'P');
    XSetForeground(Dpy, MenuGC, VGA_WHITE);
    DrawTextStr(TopBarWin, MenuGC, 12 + FontW, TextBaseY, 'acal');
  end
  else
  begin
    XSetForeground(Dpy, MenuGC, VGA_RED);
    DrawTextStr(TopBarWin, MenuGC, 12, TextBaseY, 'P');
    XSetForeground(Dpy, MenuGC, VGA_BLACK);
    DrawTextStr(TopBarWin, MenuGC, 12 + FontW, TextBaseY, 'acal');
  end;

  // WINDOW menu trigger (W in Red, indow in Black)
  if MenuOpen and (ActiveMenuTag = 2) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, TopBarWin, MenuGC, 68, 2, 68, CharH - 4);
    XSetForeground(Dpy, MenuGC, VGA_YELLOW);
    DrawTextStr(TopBarWin, MenuGC, 74, TextBaseY, 'W');
    XSetForeground(Dpy, MenuGC, VGA_WHITE);
    DrawTextStr(TopBarWin, MenuGC, 74 + FontW, TextBaseY, 'indow');
  end
  else
  begin
    XSetForeground(Dpy, MenuGC, VGA_RED);
    DrawTextStr(TopBarWin, MenuGC, 74, TextBaseY, 'W');
    XSetForeground(Dpy, MenuGC, VGA_BLACK);
    DrawTextStr(TopBarWin, MenuGC, 74 + FontW, TextBaseY, 'indow');
  end;

  // HELP menu trigger (H in Red, elp in Black)
  if MenuOpen and (ActiveMenuTag = 3) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, TopBarWin, MenuGC, 140, 2, 50, CharH - 4);
    XSetForeground(Dpy, MenuGC, VGA_YELLOW);
    DrawTextStr(TopBarWin, MenuGC, 146, TextBaseY, 'H');
    XSetForeground(Dpy, MenuGC, VGA_WHITE);
    DrawTextStr(TopBarWin, MenuGC, 146 + FontW, TextBaseY, 'elp');
  end
  else
  begin
    XSetForeground(Dpy, MenuGC, VGA_RED);
    DrawTextStr(TopBarWin, MenuGC, 146, TextBaseY, 'H');
    XSetForeground(Dpy, MenuGC, VGA_BLACK);
    DrawTextStr(TopBarWin, MenuGC, 146 + FontW, TextBaseY, 'elp');
  end;

  // Volume
  volBar := 'VOL:[----]';
  volOut := RunCapture('pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null');
  pct := 0;
  sl := TStringList.Create;
  try
    sl.Delimiter := ' ';
    sl.DelimitedText := volOut;
    for i := 0 to sl.Count - 1 do
      if (Length(sl[i]) > 1) and (sl[i][Length(sl[i])] = '%') then
      begin
        pct := StrToIntDef(Copy(sl[i], 1, Length(sl[i]) - 1), 0);
        Break;
      end;
  finally
    sl.Free;
  end;
  steps := (pct + 24) div 25;
  if steps > 4 then steps := 4;
  if steps < 0 then steps := 0;
  volBar := 'VOL:[' + StringOfChar('#', steps) + StringOfChar('.', 4 - steps) + ']';

  // Net
  netStr := 'DOWN';
  if Trim(RunCapture('cat /sys/class/net/[!l]*/operstate 2>/dev/null | grep -m1 up')) = 'up' then
    netStr := 'UP';

  // Mem
  memOut := Trim(RunCapture('awk ''/MemTotal/{t=$2}/MemAvailable/{a=$2}END{if(t>0)printf "%d%%", int((t-a)*100/t)}'' /proc/meminfo'));
  if memOut = '' then memOut := '?';

  // Bat
  batStr := Trim(RunCapture('cat /sys/class/power_supply/BAT*/capacity 2>/dev/null | head -n1'));
  if batStr <> '' then batStr := ' BAT:' + batStr + '%';

  infoStr := volBar + ' | NET:' + netStr + ' | MEM:' + memOut + batStr + ' | ' + FormatDateTime('yyyy-mm-dd hh:nn', Now) + ' ';
  textW := Length(infoStr) * FontW;

  // Systray icons positioned at the very right edge of the top bar
  iconSz := CharH - 4;
  trayTotalW := 0;
  if Length(TrayIcons) > 0 then
    trayTotalW := Length(TrayIcons) * (iconSz + 4) + 6;

  TrayX := ScrW - trayTotalW;
  curTrayX := TrayX;
  for i := 0 to High(TrayIcons) do
  begin
    XMoveResizeWindow(Dpy, TrayIcons[i], curTrayX, 2, iconSz, iconSz);
    XMapWindow(Dpy, TrayIcons[i]);
    curTrayX := curTrayX + iconSz + 4;
  end;

  // System stats placed immediately to the left of the systray
  InfoX := ScrW - trayTotalW - textW - 8;
  if InfoX < 340 then InfoX := 340;
  VolX := InfoX;
  VolEnd := InfoX + 10 * FontW;
  NetX := VolEnd + 18;
  NetEnd := NetX + 80;

  // Workspace buttons [1] [2] ...
  DskX := 202;
  for i := 1 to NumDesktops do
  begin
    if i = CurrentDesktop then
    begin
      XSetForeground(Dpy, MenuGC, VGA_BLUE);
      XFillRectangle(Dpy, TopBarWin, MenuGC, DskX + (i - 1) * 36, 2, 32, CharH - 4);
      XSetForeground(Dpy, MenuGC, VGA_YELLOW);
      DrawTextStr(TopBarWin, MenuGC, DskX + (i - 1) * 36 + 2, TextBaseY, '[' + IntToStr(i) + ']');
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
      DrawTextStr(TopBarWin, MenuGC, DskX + (i - 1) * 36 + 2, TextBaseY, ' ' + IntToStr(i) + ' ');
    end;
  end;
  DskEnd := DskX + NumDesktops * 36;

  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  DrawTextStr(TopBarWin, MenuGC, InfoX, TextBaseY, infoStr);
  XRaiseWindow(Dpy, TopBarWin);
end;

procedure CloseMenus;
// Dismisses active popup menus and submenus, destroying their X11 windows and clearing open flags.
// Redraws the top status bar to return menu triggers to normal unselected state.
begin
  ActiveMenuTag := 0;
  if SubMenuOpen then
  begin
    XDestroyWindow(Dpy, SubMenu.Win);
    SubMenuOpen := False;
  end;
  if MenuOpen then
  begin
    XDestroyWindow(Dpy, MainMenu.Win);
    MenuOpen := False;
  end;
  RedrawTopBar;
end;

procedure RedrawPopup(var m: TPopupMenu);
// Renders popup menu windows with drop shadows, double borders, yellow hotkeys, cyan hover bars, and right-aligned shortcuts.
// Truncates long labels with an ellipsis (...) to prevent text from crossing the border.
var
  bw, bh, i, ry, hkP, sx, availW, maxChars: Integer;
  txtPre, txtHk, txtPost, itemLabel: string;
  fgCol, hkCol, scCol: culong;
begin
  bw := m.W - 6;
  bh := m.H - 6;
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XFillRectangle(Dpy, m.Win, MenuGC, 6, bh, bw, 6);
  XFillRectangle(Dpy, m.Win, MenuGC, bw, 6, 6, bh);

  XSetForeground(Dpy, MenuGC, VGA_BLUE);
  XFillRectangle(Dpy, m.Win, MenuGC, 0, 0, bw, bh);
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  XDrawRectangle(Dpy, m.Win, MenuGC, 2, 2, bw - 5, bh - 5);
  XDrawRectangle(Dpy, m.Win, MenuGC, 4, 4, bw - 9, bh - 9);

  for i := 0 to High(m.Items) do
  begin
    ry := 8 + i * m.RowH;
    if m.Items[i].Action = maSep then
    begin
      XSetForeground(Dpy, MenuGC, VGA_WHITE);
      XDrawLine(Dpy, m.Win, MenuGC, 8, ry + m.RowH div 2, bw - 8, ry + m.RowH div 2);
      Continue;
    end;

    if i = m.Hover then
    begin
      XSetForeground(Dpy, MenuGC, VGA_CYAN);
      XFillRectangle(Dpy, m.Win, MenuGC, 6, ry, bw - 12, m.RowH);
      fgCol := VGA_BLACK;
      hkCol := VGA_RED;
      scCol := VGA_DARK_GRAY;
    end
    else
    begin
      fgCol := VGA_WHITE;
      hkCol := VGA_YELLOW;
      scCol := VGA_CYAN;
    end;

    if m.Items[i].ShortcutStr <> '' then
      availW := bw - 24 - Length(m.Items[i].ShortcutStr) * CharW
    else if m.Items[i].Action = maSubmenu then
      availW := bw - 32
    else
      availW := bw - 20;

    maxChars := (availW - 14) div CharW;
    itemLabel := m.Items[i].LabelStr;
    if Length(itemLabel) > maxChars then
    begin
      if maxChars > 5 then
        itemLabel := Copy(itemLabel, 1, maxChars - 3) + '...'
      else
        itemLabel := Copy(itemLabel, 1, maxChars);
    end;

    hkP := m.Items[i].HotkeyPos;
    if (hkP >= 1) and (hkP <= Length(itemLabel)) then
    begin
      txtPre := '  ' + Copy(itemLabel, 1, hkP - 1);
      txtHk := itemLabel[hkP];
      txtPost := Copy(itemLabel, hkP + 1, Length(itemLabel));

      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(m.Win, MenuGC, 10, ry + 16, txtPre);

      XSetForeground(Dpy, MenuGC, hkCol);
      DrawTextStr(m.Win, MenuGC, 10 + Length(txtPre) * CharW, ry + 16, txtHk);

      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(m.Win, MenuGC, 10 + (Length(txtPre) + 1) * CharW, ry + 16, txtPost);
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(m.Win, MenuGC, 10, ry + 16, '  ' + itemLabel);
    end;

    if m.Items[i].ShortcutStr <> '' then
    begin
      sx := bw - 14 - Length(m.Items[i].ShortcutStr) * CharW;
      XSetForeground(Dpy, MenuGC, scCol);
      DrawTextStr(m.Win, MenuGC, sx, ry + 16, m.Items[i].ShortcutStr);
    end;

    if m.Items[i].Action = maSubmenu then
    begin
      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(m.Win, MenuGC, bw - 20, ry + 16, '>');
    end;
  end;
end;

procedure OpenSubmenu(x, y: Integer; subIdx: Integer);
// Dynamically sizes and displays a submenu for an application category or utility menu.
// Clamps popup coordinates to keep the menu fully within screen bounds.
var
  i, maxLen, len, calcW: Integer;
begin
  if SubMenuOpen then
  begin
    XDestroyWindow(Dpy, SubMenu.Win);
    SubMenuOpen := False;
  end;
  SubMenu.RowH := 22;
  SetLength(SubMenu.Items, Length(CatApps[subIdx]));
  maxLen := 12;
  for i := 0 to High(CatApps[subIdx]) do
  begin
    SubMenu.Items[i] := CatApps[subIdx][i];
    len := Length(SubMenu.Items[i].LabelStr);
    if SubMenu.Items[i].ShortcutStr <> '' then
      len := len + Length(SubMenu.Items[i].ShortcutStr) + 4;
    if len > maxLen then maxLen := len;
  end;
  calcW := (maxLen + 4) * CharW + 24;
  if calcW < 240 then calcW := 240;
  if calcW > ScrW - 20 then calcW := ScrW - 20;
  SubMenu.W := calcW;
  SubMenu.H := Length(SubMenu.Items) * SubMenu.RowH + 18;
  if x + SubMenu.W > ScrW - 4 then
    x := MainMenu.X - SubMenu.W + 4;
  if x < 0 then x := 0;
  if y + SubMenu.H > ScrH - 2 then y := ScrH - SubMenu.H - 2;
  if y < 0 then y := 0;
  SubMenu.X := x;
  SubMenu.Y := y;
  SubMenu.Hover := -1;
  SubMenu.IsSubmenu := True;
  SubMenu.Win := XCreateSimpleWindow(Dpy, Root, x, y, SubMenu.W, SubMenu.H, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, SubMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask);
  XMapWindow(Dpy, SubMenu.Win);
  XRaiseWindow(Dpy, SubMenu.Win);
  SubMenuOpen := True;
  RedrawPopup(SubMenu);
end;

procedure BuildXdgMenu;
// Scans $HOME and system directories for .desktop files, grouping applications into categories.
// Wraps console-based applications (Terminal=true) in alacritty so they launch inside a terminal window.
var
  SL, Seen: TStringList;
  SR: TSearchRec;
  HomeDir: string;
  Dirs: array of string;
  d, i, cIdx: Integer;
  line, nm, ex, cats, catName, appType: string;
  inEntry, hidden, isTerminal: Boolean;

  function GetCatIdx(const cname: string): Integer;
  var j: Integer;
  begin
    for j := 0 to High(CatNames) do
      if CatNames[j] = cname then Exit(j);
    Result := Length(CatNames);
    SetLength(CatNames, Result + 1);
    SetLength(CatApps, Result + 1);
    CatNames[Result] := cname;
  end;

  function MapCategory(const catList: string): string;
  begin
    if Pos('Utility', catList) > 0 then Exit('Accessories');
    if Pos('Development', catList) > 0 then Exit('Development');
    if Pos('Education', catList) > 0 then Exit('Education');
    if Pos('Game', catList) > 0 then Exit('Games');
    if Pos('Graphics', catList) > 0 then Exit('Graphics');
    if Pos('Network', catList) > 0 then Exit('Internet');
    if (Pos('AudioVideo', catList) > 0) or (Pos('Audio', catList) > 0) or (Pos('Video', catList) > 0) then Exit('Multimedia');
    if Pos('Office', catList) > 0 then Exit('Office');
    if Pos('Settings', catList) > 0 then Exit('Settings');
    if Pos('System', catList) > 0 then Exit('System');
    Result := 'Other';
  end;

  function StripFieldCodes(const raw: string): string;
  var p: Integer;
  begin
    Result := raw;
    p := Pos(' %', Result);
    if p > 0 then Result := Trim(Copy(Result, 1, p - 1));
  end;

begin
  SetLength(CatNames, 0);
  SetLength(CatApps, 0);

  HomeDir := GetEnvironmentVariable('HOME');
  if HomeDir = '' then
    HomeDir := '/home/' + GetEnvironmentVariable('USER');

  SetLength(Dirs, 5);
  Dirs[0] := HomeDir + '/.local/share/applications/';
  Dirs[1] := HomeDir + '/Desktop/';
  Dirs[2] := HomeDir + '/';
  Dirs[3] := '/usr/local/share/applications/';
  Dirs[4] := '/usr/share/applications/';

  Seen := TStringList.Create;
  SL := TStringList.Create;
  try
    for d := 0 to High(Dirs) do
    begin
      if (Dirs[d] <> '') and DirectoryExists(Dirs[d]) and (FindFirst(Dirs[d] + '*.desktop', faAnyFile, SR) = 0) then
      begin
        repeat
          nm := ''; ex := ''; cats := ''; appType := '';
          inEntry := False; hidden := False; isTerminal := False;
          try
            SL.LoadFromFile(Dirs[d] + SR.Name);
            for i := 0 to SL.Count - 1 do
            begin
              line := Trim(SL[i]);
              if (line <> '') and (line[1] = '[') then
              begin
                inEntry := (line = '[Desktop Entry]');
                Continue;
              end;
              if not inEntry then Continue;
              if (line = 'NoDisplay=true') or (line = 'Hidden=true') then
              begin
                hidden := True;
                Break;
              end;
              if (Copy(line, 1, 5) = 'Type=') and (appType = '') then
                appType := Trim(Copy(line, 6, Length(line)))
              else if (Copy(line, 1, 5) = 'Name=') and (nm = '') then
                nm := ToAsciiSafe(Trim(Copy(line, 6, Length(line))))
              else if (Copy(line, 1, 5) = 'Exec=') and (ex = '') then
                ex := StripFieldCodes(Trim(Copy(line, 6, Length(line))))
              else if (Copy(line, 1, 11) = 'Categories=') and (cats = '') then
                cats := Copy(line, 12, Length(line))
              else if Copy(line, 1, 9) = 'Terminal=' then
                isTerminal := (LowerCase(Trim(Copy(line, 10, Length(line)))) = 'true') or
                              (Trim(Copy(line, 10, Length(line))) = '1');
            end;

            if (appType <> '') and (appType <> 'Application') then
              hidden := True;

            if (not hidden) and (nm <> '') and (ex <> '') and (Seen.IndexOf(nm) = -1) then
            begin
              Seen.Add(nm);
              if isTerminal or (Pos('ConsoleOnly', cats) > 0) then
                ex := 'alacritty -e ' + ex;

              catName := MapCategory(cats);
              cIdx := GetCatIdx(catName);
              SetLength(CatApps[cIdx], Length(CatApps[cIdx]) + 1);
              with CatApps[cIdx][High(CatApps[cIdx])] do
              begin
                LabelStr := nm;
                CmdStr := ex;
                ShortcutStr := '';
                Action := maExec;
                SubIdx := -1;
                HotkeyPos := 1;
              end;
            end;
          except
          end;
        until FindNext(SR) <> 0;
        FindClose(SR);
      end;
    end;
  finally
    SL.Free;
    Seen.Free;
  end;

  // Add Window submenu
  cIdx := GetCatIdx('Window');
  SetLength(CatApps[cIdx], 8);
  CatApps[cIdx][0].LabelStr := 'Tile';          CatApps[cIdx][0].ShortcutStr := 'Win+E';        CatApps[cIdx][0].Action := maTile;        CatApps[cIdx][0].HotkeyPos := 1;
  CatApps[cIdx][1].LabelStr := 'Cascade';       CatApps[cIdx][1].ShortcutStr := 'Win+C';        CatApps[cIdx][1].Action := maCascade;     CatApps[cIdx][1].HotkeyPos := 1;
  CatApps[cIdx][2].LabelStr := '------------';  CatApps[cIdx][2].Action := maSep;
  CatApps[cIdx][3].LabelStr := 'Minimize All';  CatApps[cIdx][3].Action := maMinimizeAll;  CatApps[cIdx][3].HotkeyPos := 1;
  CatApps[cIdx][4].LabelStr := 'Restore All';   CatApps[cIdx][4].Action := maRestoreAll;   CatApps[cIdx][4].HotkeyPos := 1;
  CatApps[cIdx][5].LabelStr := '------------';  CatApps[cIdx][5].Action := maSep;
  CatApps[cIdx][6].LabelStr := 'Settings...';   CatApps[cIdx][6].Action := maSettings;     CatApps[cIdx][6].HotkeyPos := 1;
  CatApps[cIdx][7].LabelStr := 'Reload config'; CatApps[cIdx][7].Action := maReloadConfig; CatApps[cIdx][7].HotkeyPos := 8;

  // Add Pacal submenu (with Twin/Turbo shortcuts)
  cIdx := GetCatIdx('Pacal');
  SetLength(CatApps[cIdx], 7);
  CatApps[cIdx][0].LabelStr := 'Terminal';       CatApps[cIdx][0].ShortcutStr := 'Alt+Enter';   CatApps[cIdx][0].Action := maTerm;       CatApps[cIdx][0].HotkeyPos := 1;
  CatApps[cIdx][1].LabelStr := 'Close Window';   CatApps[cIdx][1].ShortcutStr := 'Win+Shift+Q'; CatApps[cIdx][1].Action := maCloseWin;   CatApps[cIdx][1].HotkeyPos := 1;
  CatApps[cIdx][2].LabelStr := 'Next Window';    CatApps[cIdx][2].ShortcutStr := 'Alt+Tab';     CatApps[cIdx][2].Action := maNextWin;    CatApps[cIdx][2].HotkeyPos := 1;
  CatApps[cIdx][3].LabelStr := '------------';   CatApps[cIdx][3].Action := maSep;
  CatApps[cIdx][4].LabelStr := 'Lock screen';    CatApps[cIdx][4].ShortcutStr := 'Win+L';       CatApps[cIdx][4].Action := maLockScreen; CatApps[cIdx][4].HotkeyPos := 1;
  CatApps[cIdx][5].LabelStr := '------------';   CatApps[cIdx][5].Action := maSep;
  CatApps[cIdx][6].LabelStr := 'Exit PacalWM';   CatApps[cIdx][6].ShortcutStr := 'Ctrl+Alt+BS'; CatApps[cIdx][6].Action := maExit;      CatApps[cIdx][6].HotkeyPos := 2;
end;

procedure LockScreen;
// Invokes the first available screen locker daemon, preferring i3lock, then KDE/GNOME/XFCE lockers.
begin
  SpawnCmd('if command -v i3lock >/dev/null 2>&1; then i3lock --color 000000; ' +
           'elif command -v qdbus >/dev/null 2>&1; then qdbus org.freedesktop.ScreenSaver /ScreenSaver Lock; ' +
           'elif command -v loginctl >/dev/null 2>&1; then loginctl lock-session; ' +
           'elif command -v xflock4 >/dev/null 2>&1; then xflock4; ' +
           'elif command -v gnome-screensaver-command >/dev/null 2>&1; then gnome-screensaver-command -l; ' +
           'elif command -v slock >/dev/null 2>&1; then slock; ' +
           'elif command -v xscreensaver-command >/dev/null 2>&1; then xscreensaver-command -lock; fi &');
end;

procedure MoveFocusedToDesktop(dest: Integer);
// Moves the currently focused window to the target desktop and switches to that desktop.
var
  idx: Integer;
begin
  if (dest < 1) or (dest > NumDesktops) then Exit;
  idx := FocusedIdx;
  if (idx < 0) or (idx > High(Frames)) then
  begin
    SwitchDesktop(dest);
    Exit;
  end;

  // Assign window to destination desktop
  Frames[idx].Desktop := dest;

  // Switch to destination desktop (which maps and focuses windows on that desktop)
  SwitchDesktop(dest);

  // Ensure moved window is focused on the new desktop
  FocusFrame(idx);
end;

procedure OpenWindowMenu(x, y: Integer);
// Displays the Window management menu: Tile, Cascade, Minimize All, Restore All, Settings, Reload config,
// followed by a list of all open windows across all workspaces for quick direct switching.
var
  i, maxLen, len, calcW, baseCount, winCount, curIdx, wDesk: Integer;
  wTitle, deskTag: string;
begin
  CloseMenus;
  ActiveMenuTag := 2;
  MainMenu.RowH := 22;

  // Count open windows
  winCount := Length(Frames);

  baseCount := 8;
  if winCount > 0 then
    SetLength(MainMenu.Items, baseCount + 1 + winCount)
  else
    SetLength(MainMenu.Items, baseCount);

  MainMenu.Items[0].LabelStr := 'Tile';          MainMenu.Items[0].ShortcutStr := 'Win+E';      MainMenu.Items[0].Action := maTile;        MainMenu.Items[0].HotkeyPos := 1;
  MainMenu.Items[1].LabelStr := 'Cascade';       MainMenu.Items[1].ShortcutStr := 'Win+C';      MainMenu.Items[1].Action := maCascade;     MainMenu.Items[1].HotkeyPos := 1;
  MainMenu.Items[2].LabelStr := '------------';  MainMenu.Items[2].Action := maSep;
  MainMenu.Items[3].LabelStr := 'Minimize All';  MainMenu.Items[3].Action := maMinimizeAll;  MainMenu.Items[3].HotkeyPos := 1;
  MainMenu.Items[4].LabelStr := 'Restore All';   MainMenu.Items[4].Action := maRestoreAll;   MainMenu.Items[4].HotkeyPos := 1;
  MainMenu.Items[5].LabelStr := '------------';  MainMenu.Items[5].Action := maSep;
  MainMenu.Items[6].LabelStr := 'Settings...';   MainMenu.Items[6].Action := maSettings;     MainMenu.Items[6].HotkeyPos := 1;
  MainMenu.Items[7].LabelStr := 'Reload config'; MainMenu.Items[7].Action := maReloadConfig; MainMenu.Items[7].HotkeyPos := 8;

  if winCount > 0 then
  begin
    MainMenu.Items[baseCount].LabelStr := '------------';
    MainMenu.Items[baseCount].CmdStr := '';
    MainMenu.Items[baseCount].ShortcutStr := '';
    MainMenu.Items[baseCount].Action := maSep;
    MainMenu.Items[baseCount].SubIdx := 0;
    MainMenu.Items[baseCount].HotkeyPos := 0;

    for i := 0 to winCount - 1 do
    begin
      curIdx := baseCount + 1 + i;
      wDesk := Frames[i].Desktop;
      deskTag := '[' + IntToStr(wDesk) + '] ';
      wTitle := Copy(Frames[i].Title, 1, 28);
      if Frames[i].Minimized then
        wTitle := wTitle + ' (min)';

      MainMenu.Items[curIdx].LabelStr := deskTag + wTitle;
      MainMenu.Items[curIdx].CmdStr := '';
      MainMenu.Items[curIdx].ShortcutStr := '';
      MainMenu.Items[curIdx].Action := maFocusWin;
      MainMenu.Items[curIdx].SubIdx := i; // Target frame index
      MainMenu.Items[curIdx].HotkeyPos := 0;
    end;
  end;

  maxLen := 14;
  for i := 0 to High(MainMenu.Items) do
  begin
    len := Length(MainMenu.Items[i].LabelStr);
    if MainMenu.Items[i].ShortcutStr <> '' then
      len := len + Length(MainMenu.Items[i].ShortcutStr) + 4;
    if len > maxLen then maxLen := len;
  end;
  calcW := (maxLen + 4) * CharW + 24;
  if calcW < 260 then calcW := 260;
  if calcW > ScrW - 20 then calcW := ScrW - 20;
  MainMenu.W := calcW;

  MainMenu.H := Length(MainMenu.Items) * MainMenu.RowH + 18;
  if x + MainMenu.W > ScrW - 2 then x := ScrW - MainMenu.W - 2;
  if y + MainMenu.H > ScrH - 2 then y := ScrH - MainMenu.H - 2;
  if x < 0 then x := 0;
  if y < 0 then y := 0;
  MainMenu.X := x;
  MainMenu.Y := y;
  MainMenu.Hover := -1;
  MainMenu.IsSubmenu := False;
  MainMenu.Win := XCreateSimpleWindow(Dpy, Root, x, y, MainMenu.W, MainMenu.H, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  MenuOpen := True;
  RedrawTopBar;
  RedrawPopup(MainMenu);
end;

procedure OpenMainMenu(x, y: Integer);
// Constructs and displays the main launcher menu listing application categories and window commands.
// Computes dynamic width based on the longest category name.
var
  i, n, maxLen, len, calcW: Integer;
begin
  CloseMenus;
  ActiveMenuTag := 1;
  BuildXdgMenu;
  MainMenu.RowH := 22;
  n := Length(CatNames);
  if n >= 2 then
  begin
    SetLength(MainMenu.Items, n + 1);
    for i := 0 to n - 3 do
    begin
      MainMenu.Items[i].LabelStr := CatNames[i];
      MainMenu.Items[i].CmdStr := '';
      MainMenu.Items[i].ShortcutStr := '';
      MainMenu.Items[i].Action := maSubmenu;
      MainMenu.Items[i].SubIdx := i;
      MainMenu.Items[i].HotkeyPos := 1;
    end;
    MainMenu.Items[n - 2].LabelStr := '------------';
    MainMenu.Items[n - 2].CmdStr := '';
    MainMenu.Items[n - 2].ShortcutStr := '';
    MainMenu.Items[n - 2].Action := maSep;
    MainMenu.Items[n - 2].SubIdx := 0;
    MainMenu.Items[n - 2].HotkeyPos := 0;

    MainMenu.Items[n - 1].LabelStr := 'Window';
    MainMenu.Items[n - 1].CmdStr := '';
    MainMenu.Items[n - 1].ShortcutStr := '';
    MainMenu.Items[n - 1].Action := maSubmenu;
    MainMenu.Items[n - 1].SubIdx := n - 2;
    MainMenu.Items[n - 1].HotkeyPos := 1;

    MainMenu.Items[n].LabelStr := 'Pacal';
    MainMenu.Items[n].CmdStr := '';
    MainMenu.Items[n].ShortcutStr := '';
    MainMenu.Items[n].Action := maSubmenu;
    MainMenu.Items[n].SubIdx := n - 1;
    MainMenu.Items[n].HotkeyPos := 1;
  end;

  maxLen := 12;
  for i := 0 to High(MainMenu.Items) do
  begin
    len := Length(MainMenu.Items[i].LabelStr);
    if MainMenu.Items[i].ShortcutStr <> '' then
      len := len + Length(MainMenu.Items[i].ShortcutStr) + 4;
    if MainMenu.Items[i].Action = maSubmenu then
      len := len + 4;
    if len > maxLen then maxLen := len;
  end;
  calcW := (maxLen + 4) * CharW + 24;
  if calcW < 240 then calcW := 240;
  if calcW > ScrW - 20 then calcW := ScrW - 20;
  MainMenu.W := calcW;

  MainMenu.H := Length(MainMenu.Items) * MainMenu.RowH + 18;
  if x + MainMenu.W > ScrW - 2 then x := ScrW - MainMenu.W - 2;
  if y + MainMenu.H > ScrH - 2 then y := ScrH - MainMenu.H - 2;
  if x < 0 then x := 0;
  if y < 0 then y := 0;
  MainMenu.X := x;
  MainMenu.Y := y;
  MainMenu.Hover := -1;
  MainMenu.IsSubmenu := False;
  MainMenu.Win := XCreateSimpleWindow(Dpy, Root, x, y, MainMenu.W, MainMenu.H, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  MenuOpen := True;
  RedrawTopBar;
  RedrawPopup(MainMenu);
end;

procedure CloseAbout;
// Dismisses the About tribute dialog if currently displayed.
begin
  if AboutOpen then
  begin
    XDestroyWindow(Dpy, AboutWin);
    AboutOpen := False;
  end;
end;

procedure RedrawAbout;
// Renders the retro Turbo Vision / Borland style About dialog with double borders, drop shadow, and centered text.
var
  bw, bh: Integer;

  procedure DrawCentered(y: Integer; const s: string; col: culong);
  var
    cx: Integer;
  begin
    cx := (bw - Length(s) * CharW) div 2;
    if cx < 10 then cx := 10;
    XSetForeground(Dpy, MenuGC, col);
    DrawTextStr(AboutWin, MenuGC, cx, y, s);
  end;

begin
  if not AboutOpen then Exit;
  bw := 480 - 8;
  bh := 270 - 8;

  // Drop shadow
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XFillRectangle(Dpy, AboutWin, MenuGC, 8, bh, bw, 8);
  XFillRectangle(Dpy, AboutWin, MenuGC, bw, 8, 8, bh);

  // Dialog body
  XSetForeground(Dpy, MenuGC, VGA_BLUE);
  XFillRectangle(Dpy, AboutWin, MenuGC, 0, 0, bw, bh);

  // Double border
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  XDrawRectangle(Dpy, AboutWin, MenuGC, 2, 2, bw - 5, bh - 5);
  XDrawRectangle(Dpy, AboutWin, MenuGC, 4, 4, bw - 9, bh - 9);

  // Close gadget [■] in top-left
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  DrawTextStr(AboutWin, MenuGC, 10, 18, '[');
  XSetForeground(Dpy, MenuGC, VGA_YELLOW);
  XFillRectangle(Dpy, AboutWin, MenuGC, 18, 10, 6, 7);
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  DrawTextStr(AboutWin, MenuGC, 25, 18, ']');

  // Title bar text
  DrawCentered(18, 'Pacal WM v0.12b', VGA_YELLOW);

  // Separator below title
  XSetForeground(Dpy, MenuGC, VGA_CYAN);
  XDrawLine(Dpy, AboutWin, MenuGC, 6, 26, bw - 7, 26);

  // Subtitle
  DrawCentered(52, 'a Turbo Vision tribute', VGA_CYAN);

  // Separator
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XDrawLine(Dpy, AboutWin, MenuGC, 20, 68, bw - 21, 68);

  // Info lines
  DrawCentered(96, '2026-2026', VGA_WHITE);
  DrawCentered(122, 'Released under the MIT License', VGA_WHITE);
  DrawCentered(148, 'https://github.com/kuszinger/pacalwm', VGA_GREEN);
  DrawCentered(174, 'Built on: Free Pascal 3.2.2 & libX11 (x86_64)', VGA_GRAY);

  // Separator
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XDrawLine(Dpy, AboutWin, MenuGC, 20, 194, bw - 21, 194);

  // [ OK ] Button with drop shadow
  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  XFillRectangle(Dpy, AboutWin, MenuGC, (bw - 100) div 2 + 3, bh - 32 + 3, 100, 22);
  XSetForeground(Dpy, MenuGC, VGA_CYAN);
  XFillRectangle(Dpy, AboutWin, MenuGC, (bw - 100) div 2, bh - 32, 100, 22);
  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  DrawTextStr(AboutWin, MenuGC, (bw - 100) div 2 + 18, bh - 16, '[  OK  ]');
end;

procedure ShowAboutDialog;
// Displays the retro Borland / Turbo Vision tribute modal dialog centered on the screen.
var
  w, h, x, y: Integer;
begin
  CloseAbout;
  w := 480;
  h := 270;
  x := (ScrW - w) div 2;
  y := (ScrH - h) div 2;
  if x < 0 then x := 0;
  if y < 0 then y := 0;

  AboutWin := XCreateSimpleWindow(Dpy, Root, x, y, w, h, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, AboutWin, ExposureMask or ButtonPressMask or KeyPressMask);
  XMapWindow(Dpy, AboutWin);
  XRaiseWindow(Dpy, AboutWin);
  AboutOpen := True;
  RedrawAbout;
end;

procedure OpenHelpMenu(x, y: Integer);
// Displays the Help menu: Help... (opens GitHub repository) and About... (displays tribute popup dialog).
// Computes dynamic width to accommodate item labels.
var
  i, maxLen, len, calcW: Integer;
begin
  CloseMenus;
  ActiveMenuTag := 3;
  MainMenu.RowH := 22;
  SetLength(MainMenu.Items, 3);
  MainMenu.Items[0].LabelStr := 'Help...';   MainMenu.Items[0].ShortcutStr := ''; MainMenu.Items[0].Action := maHelpUrl; MainMenu.Items[0].HotkeyPos := 1;
  MainMenu.Items[1].LabelStr := '------------';                                    MainMenu.Items[1].Action := maSep;
  MainMenu.Items[2].LabelStr := 'About...';  MainMenu.Items[2].ShortcutStr := ''; MainMenu.Items[2].Action := maAbout;   MainMenu.Items[2].HotkeyPos := 1;

  maxLen := 12;
  for i := 0 to High(MainMenu.Items) do
  begin
    len := Length(MainMenu.Items[i].LabelStr);
    if MainMenu.Items[i].ShortcutStr <> '' then
      len := len + Length(MainMenu.Items[i].ShortcutStr) + 4;
    if len > maxLen then maxLen := len;
  end;
  calcW := (maxLen + 4) * CharW + 24;
  if calcW < 180 then calcW := 180;
  MainMenu.W := calcW;

  MainMenu.H := Length(MainMenu.Items) * MainMenu.RowH + 18;
  if x + MainMenu.W > ScrW - 2 then x := ScrW - MainMenu.W - 2;
  if y + MainMenu.H > ScrH - 2 then y := ScrH - MainMenu.H - 2;
  if x < 0 then x := 0;
  if y < 0 then y := 0;
  MainMenu.X := x;
  MainMenu.Y := y;
  MainMenu.Hover := -1;
  MainMenu.IsSubmenu := False;
  MainMenu.Win := XCreateSimpleWindow(Dpy, Root, x, y, MainMenu.W, MainMenu.H, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  MenuOpen := True;
  RedrawTopBar;
  RedrawPopup(MainMenu);
end;

procedure OpenNetMenu;
// Displays an interactive network status popup showing nmcli interfaces and an option to launch nmtui.
// Gives quick network diagnostics directly from the top status bar.
var
  outStr: string;
  sl: TStringList;
  i: Integer;
begin
  CloseMenus;
  SubMenu.W := 520;
  SubMenu.RowH := 22;
  outStr := RunCapture('nmcli device status 2>/dev/null');
  sl := TStringList.Create;
  try
    sl.Text := outStr;
    SetLength(SubMenu.Items, 2 + sl.Count);
    SubMenu.Items[0].LabelStr := 'Configure...';
    SubMenu.Items[0].CmdStr := 'alacritty -e nmtui';
    SubMenu.Items[0].ShortcutStr := '';
    SubMenu.Items[0].Action := maExec;
    SubMenu.Items[0].SubIdx := 0;
    SubMenu.Items[0].HotkeyPos := 1;

    SubMenu.Items[1].LabelStr := '------------------';
    SubMenu.Items[1].CmdStr := '';
    SubMenu.Items[1].ShortcutStr := '';
    SubMenu.Items[1].Action := maSep;
    SubMenu.Items[1].SubIdx := 0;
    SubMenu.Items[1].HotkeyPos := 0;

    for i := 0 to sl.Count - 1 do
    begin
      SubMenu.Items[2 + i].LabelStr := ToAsciiSafe(sl[i]);
      SubMenu.Items[2 + i].CmdStr := '';
      SubMenu.Items[2 + i].ShortcutStr := '';
      SubMenu.Items[2 + i].Action := maNoop;
      SubMenu.Items[2 + i].SubIdx := 0;
      SubMenu.Items[2 + i].HotkeyPos := 0;
    end;
  finally
    sl.Free;
  end;
  SubMenu.H := Length(SubMenu.Items) * SubMenu.RowH + 18;
  SubMenu.X := NetX - 200;
  if SubMenu.X + SubMenu.W > ScrW - 2 then SubMenu.X := ScrW - SubMenu.W - 2;
  if SubMenu.X < 0 then SubMenu.X := 0;
  SubMenu.Y := CharH;
  SubMenu.Hover := -1;
  SubMenu.IsSubmenu := True;
  SubMenu.Win := XCreateSimpleWindow(Dpy, Root, SubMenu.X, SubMenu.Y, SubMenu.W, SubMenu.H, 0, 0, VGA_BLUE);
  XSelectInput(Dpy, SubMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask);
  XMapWindow(Dpy, SubMenu.Win);
  XRaiseWindow(Dpy, SubMenu.Win);
  SubMenuOpen := True;
  RedrawPopup(SubMenu);
end;

procedure DoCascade;
// Cascades all non-minimized windows with stepped offsets, matching classic Borland Turbo Pascal.
// Keeps titlebars and borders visible, raising and focusing the frontmost window.
var
  openIdx: array of Integer;
  i, k, count, stepX, stepY, maxStep, w, h, x, y: Integer;
begin
  SetLength(openIdx, 0);
  for i := 0 to High(Frames) do
    if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
    begin
      SetLength(openIdx, Length(openIdx) + 1);
      openIdx[High(openIdx)] := i;
    end;

  count := Length(openIdx);
  if count = 0 then Exit;

  stepX := CharW * 3;
  stepY := CharH + 2;
  if stepX < 24 then stepX := 24;
  if stepY < 22 then stepY := 22;

  maxStep := count - 1;
  if maxStep > 8 then maxStep := 8;

  w := ScrW - maxStep * stepX;
  h := (ScrH - CharH) - maxStep * stepY;
  if w < 240 then w := 240;
  if h < 160 then h := 160;

  for k := 0 to count - 1 do
  begin
    i := openIdx[k];
    Frames[i].Maximized := False;
    x := (k mod 9) * stepX;
    y := CharH + (k mod 9) * stepY;
    if x + w > ScrW then x := ScrW - w;
    if y + h > ScrH then y := ScrH - h;
    if x < 0 then x := 0;
    if y < CharH then y := CharH;

    XMoveWindow(Dpy, Frames[i].FrameWin, x, y);
    XMoveWindow(Dpy, Frames[i].ShadowWin, x + CharW, y + CharH);
    ResizeFrame(i, w, h);
    XRaiseWindow(Dpy, Frames[i].ShadowWin);
    XRaiseWindow(Dpy, Frames[i].FrameWin);
  end;
  XRaiseWindow(Dpy, TopBarWin);
  FocusFrame(openIdx[count - 1]);
end;

procedure DoTile;
// Tiles up to the 4 most recently used windows (1=maximize, 2=split, 3=2 up 1 below, 4=2x2 grid).
// Leaves any remaining windows untouched in the background or minimized.
var
  targets: array of Integer;
  i, j, count, topY, availH, halfW, halfH: Integer;
  found: Boolean;
begin
  SetLength(targets, 0);
  // Collect non-minimized windows in MRU order on current desktop
  for i := 0 to High(MRU) do
  begin
    j := FindByClient(MRU[i]);
    if (j >= 0) and not Frames[j].Minimized and (Frames[j].Desktop = CurrentDesktop) then
    begin
      found := False;
      for count := 0 to High(targets) do
        if targets[count] = j then begin found := True; Break; end;
      if not found then
      begin
        SetLength(targets, Length(targets) + 1);
        targets[High(targets)] := j;
        if Length(targets) = 4 then Break;
      end;
    end;
  end;
  // If MRU had fewer than 4, append remaining non-minimized frames on current desktop
  if Length(targets) < 4 then
  begin
    for i := High(Frames) downto 0 do
    begin
      if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
      begin
        found := False;
        for count := 0 to High(targets) do
          if targets[count] = i then begin found := True; Break; end;
        if not found then
        begin
          SetLength(targets, Length(targets) + 1);
          targets[High(targets)] := i;
          if Length(targets) = 4 then Break;
        end;
      end;
    end;
  end;

  count := Length(targets);
  if count = 0 then Exit;

  topY := CharH;
  availH := ScrH - topY;
  halfW := ScrW div 2;
  halfH := availH div 2;

  case count of
    1:
      begin
        Frames[targets[0]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], ScrW, availH);
        FocusFrame(targets[0]);
      end;
    2:
      begin
        for i := 0 to 1 do Frames[targets[i]].Maximized := False;
        // Left
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, availH);
        // Right
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, availH);
        FocusFrame(targets[0]);
      end;
    3:
      begin
        for i := 0 to 2 do Frames[targets[i]].Maximized := False;
        // Top-left
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        // Top-right
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, halfH);
        // Bottom (full width)
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, 0, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], ScrW, availH - halfH);
        FocusFrame(targets[0]);
      end;
    4:
      begin
        for i := 0 to 3 do Frames[targets[i]].Maximized := False;
        // Top-left
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        // Top-right
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, halfH);
        // Bottom-left
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, 0, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], halfW, availH - halfH);
        // Bottom-right
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, halfW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, halfW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[3], ScrW - halfW, availH - halfH);
        FocusFrame(targets[0]);
      end;
  end;
  XRaiseWindow(Dpy, TopBarWin);
end;

procedure ShutdownWM;
// Gracefully closes all client windows, flushes pending X requests, and halts the window manager.
var
  i: Integer;
begin
  for i := 0 to High(Frames) do
    XKillClient(Dpy, Frames[i].Client);
  XSync(Dpy, False);
  Halt(0);
end;

procedure DoMinimizeAll;
// Minimizes all active windows on current desktop to bottom tiles, recording their client IDs for quick restoration.
var
  i: Integer;
begin
  SetLength(LastMinAll, 0);
  for i := 0 to High(Frames) do
    if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
    begin
      SetLength(LastMinAll, Length(LastMinAll) + 1);
      LastMinAll[High(LastMinAll)] := Frames[i].Client;
    end;
  for i := 0 to High(Frames) do
    if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
      MinimizeFrame(i);
end;

procedure DoRestoreAll;
// Restores all windows recorded by the last DoMinimizeAll call, or all minimized windows on current desktop if none recorded.
var
  i, j: Integer;
  restoredAny: Boolean;
begin
  restoredAny := False;
  for i := 0 to High(LastMinAll) do
  begin
    j := FindByClient(LastMinAll[i]);
    if (j >= 0) and Frames[j].Minimized and (Frames[j].Desktop = CurrentDesktop) then
    begin
      RestoreFrame(j);
      restoredAny := True;
    end;
  end;
  if not restoredAny then
    for i := 0 to High(Frames) do
      if Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) then
        RestoreFrame(i);
end;

procedure LaunchSettings;
// Spawns the pacalcfg TUI color configuration utility inside a terminal emulator.
// Allows interactive visual editing of ~/.pacal.conf settings.
var
  cfgBin: string;
begin
  cfgBin := ExtractFilePath(ParamStr(0)) + 'pacalcfg';
  if not FileExists(cfgBin) then
    cfgBin := GetEnvironmentVariable('HOME') + '/dev/tpwm/pacalcfg';
  if not FileExists(cfgBin) then
    cfgBin := 'pacalcfg';
  SpawnCmd('alacritty --title "PacalWM Settings" -e "' + cfgBin + '" 2>/dev/null || xterm -title "PacalWM Settings" -e "' + cfgBin + '"');
end;

procedure ReloadConfiguration;
// Re-reads ~/.pacal.conf, re-renders the root background stipple, and repaints all active windows and tiles.
// Allows settings changes to take effect immediately without restarting the window manager.
var
  i, cx, cy: Integer;
begin
  LoadConfig;
  // Re-stipple background
  XSetForeground(Dpy, SGC, BgColor);
  XFillRectangle(Dpy, Stipple, SGC, 0, 0, CharW, CharH);
  XSetForeground(Dpy, SGC, VGA_DARK_GRAY);
  cy := 0;
  while cy < CharH do
  begin
    cx := 0;
    while cx < CharW do
    begin
      XFillRectangle(Dpy, Stipple, SGC, cx, cy, 2, 2);
      XFillRectangle(Dpy, Stipple, SGC, cx + 2, cy + 2, 2, 2);
      Inc(cx, 4);
    end;
    Inc(cy, 4);
  end;
  XSetWindowBackgroundPixmap(Dpy, Root, Stipple);
  XClearWindow(Dpy, Root);

  // Redraw existing windows and tiles
  for i := 0 to High(Frames) do
  begin
    if Frames[i].TileWin <> 0 then
    begin
      if not TileRandom then
        Frames[i].TileBg := TileColor
      else
        Frames[i].TileBg := GetRandomTileBg;
      RedrawTile(i);
    end;
    if not Frames[i].Minimized then
      RedrawFrame(i);
  end;
  RedrawTopBar;
end;

procedure HandleMenuClick(var m: TPopupMenu; y: Integer);
// Processes mouse clicks within popup menus, executing commands, submenus, tiling, or shutdown actions.
// Automatically dismisses menus after selecting an executable action.
var
  idx: Integer;
  it: TMenuItem;
begin
  idx := (y - 8) div m.RowH;
  if (idx < 0) or (idx > High(m.Items)) then
  begin
    CloseMenus;
    Exit;
  end;
  it := m.Items[idx];
  case it.Action of
    maSep, maNoop: Exit;
    maSubmenu: OpenSubmenu(m.X + m.W - 8, m.Y + 8 + idx * m.RowH, it.SubIdx);
    maExec:
      begin
        CloseMenus;
        SpawnCmd(it.CmdStr);
      end;
    maTile:
      begin
        CloseMenus;
        DoTile;
      end;
    maCascade:
      begin
        CloseMenus;
        DoCascade;
      end;
    maMinimizeAll:
      begin
        CloseMenus;
        DoMinimizeAll;
      end;
    maRestoreAll:
      begin
        CloseMenus;
        DoRestoreAll;
      end;
    maTerm:
      begin
        CloseMenus;
        SpawnCmd('alacritty');
      end;
    maCloseWin:
      begin
        CloseMenus;
        if FocusedIdx >= 0 then CloseFrame(FocusedIdx);
      end;
    maNextWin:
      begin
        CloseMenus;
        if Length(Frames) > 0 then
        begin
          idx := (FocusedIdx + 1) mod Length(Frames);
          FocusFrame(idx);
        end;
      end;
    maSettings:
      begin
        CloseMenus;
        LaunchSettings;
      end;
    maReloadConfig:
      begin
        CloseMenus;
        ReloadConfiguration;
      end;
    maHelpUrl:
      begin
        CloseMenus;
        SpawnCmd('xdg-open https://github.com/kuszinger/pacalwm');
      end;
    maAbout:
      begin
        CloseMenus;
        ShowAboutDialog;
      end;
    maLockScreen:
      begin
        CloseMenus;
        LockScreen;
      end;
    maFocusWin:
      begin
        CloseMenus;
        idx := it.SubIdx;
        if (idx >= 0) and (idx <= High(Frames)) then
        begin
          if Frames[idx].Desktop <> CurrentDesktop then
            SwitchDesktop(Frames[idx].Desktop);
          if Frames[idx].Minimized then
            RestoreFrame(idx)
          else
            FocusFrame(idx);
        end;
      end;
    maExit: ShutdownWM;
  end;
end;

var
  FontInfo: PXFontStruct;
  Ev: TXEvent;
  Fds: TFDSet;
  Tv: TTimeVal;
  LastTick: TDateTime;
  cx, cy, idx, nx, ny, nw, nh, dx, dy, i: Integer;
  fw, fh, maxW, maxH, maxX, maxY: Integer;
  attr: TXWindowAttributes;
  ks: TKeySym;
begin
  // Main entry point and event loop of PacalWM.
  // Connects to X11, configures error handling, grabs global hotkeys, creates the top status bar,
  // and manages window reparenting, dragging, resizing, and menu interaction.
  Randomize;
  SetLength(Frames, 0);
  LoadConfig;

  Dpy := XOpenDisplay(nil);
  if Dpy = nil then
  begin
    WriteLn('Cannot open X display');
    Halt(1);
  end;
  XSetErrorHandler(@XErrorHandler);
  ScreenNum := DefaultScreen(Dpy);
  Root := RootWindow(Dpy, ScreenNum);
  ScrW := DisplayWidth(Dpy, ScreenNum);
  ScrH := DisplayHeight(Dpy, ScreenNum);

  Stipple := XCreatePixmap(Dpy, Root, CharW, CharH, DefaultDepth(Dpy, ScreenNum));
  SGC := XCreateGC(Dpy, Stipple, 0, nil);
  XSetForeground(Dpy, SGC, BgColor);
  XFillRectangle(Dpy, Stipple, SGC, 0, 0, CharW, CharH);
  XSetForeground(Dpy, SGC, VGA_DARK_GRAY);
  cy := 0;
  while cy < CharH do
  begin
    cx := 0;
    while cx < CharW do
    begin
      XFillRectangle(Dpy, Stipple, SGC, cx, cy, 2, 2);
      XFillRectangle(Dpy, Stipple, SGC, cx + 2, cy + 2, 2, 2);
      Inc(cx, 4);
    end;
    Inc(cy, 4);
  end;
  XSetWindowBackgroundPixmap(Dpy, Root, Stipple);
  XClearWindow(Dpy, Root);
  XSelectInput(Dpy, Root, SubstructureRedirectMask or SubstructureNotifyMask or ButtonPressMask or KeyPressMask);

  FontInfo := nil;
  // Attempt to load standard fixed-width bitmap font matching configured CharH
  if CharH >= 22 then
    FontInfo := XLoadQueryFont(Dpy, '-*-fixed-medium-r-*-*-20-*-*-*-*-*-*');
  if (FontInfo = nil) and (CharH >= 20) then
    FontInfo := XLoadQueryFont(Dpy, '10x20');
  if (FontInfo = nil) and (CharH >= 18) then
    FontInfo := XLoadQueryFont(Dpy, '-*-fixed-medium-r-*-*-18-*-*-*-*-*-*');
  if FontInfo = nil then FontInfo := XLoadQueryFont(Dpy, '9x15');
  if FontInfo = nil then FontInfo := XLoadQueryFont(Dpy, '8x16');
  if FontInfo = nil then FontInfo := XLoadQueryFont(Dpy, 'fixed');
  MainGC := XCreateGC(Dpy, Root, 0, nil);
  MenuGC := XCreateGC(Dpy, Root, 0, nil);
  if FontInfo <> nil then
  begin
    FontAscent := FontInfo^.ascent;
    FontW := FontInfo^.max_bounds.width;
    if FontW < 6 then FontW := 8;
    TextBaseY := (CharH + FontAscent - FontInfo^.descent) div 2;
    if TextBaseY < FontAscent then TextBaseY := FontAscent;
    XSetFont(Dpy, MainGC, FontInfo^.fid);
    XSetFont(Dpy, MenuGC, FontInfo^.fid);
  end
  else
  begin
    FontAscent := 14;
    FontW := 9;
    TextBaseY := 16;
  end;

  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Return), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_F4), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Tab), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_BackSpace), ControlMask or Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_p), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_w), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_h), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Escape), 0, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_q), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_q), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Up), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Down), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Up), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Down), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), ControlMask or Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), ControlMask or Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), ControlMask or Mod1Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), ControlMask or Mod1Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + 1..9 (Jump to workspace 1..9)
  for i := 1 to 9 do
  begin
    XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_1 + (i - 1)), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
    XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_1 + (i - 1)), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
    // Win + Shift + 1..9 (Move focused window to workspace and jump)
    XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_1 + (i - 1)), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
    XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_1 + (i - 1)), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  end;

  // PrintScreen shortcuts:
  // Print (Fullscreen to clipboard)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), 0, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  // Shift + Print (Area selection to clipboard)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  // Win + Shift + S or Win + Print (Area screenshot to file and @[/path] to clipboard)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Print), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_s), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_s), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + D (Launch applications menu centered)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_d), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_d), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + C (Cascade windows)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_c), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_c), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + E (Tile windows)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_e), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_e), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + L (Lock screen)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_l), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_l), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  TopBarWin := XCreateSimpleWindow(Dpy, Root, 0, 0, ScrW, CharH, 0, 0, VGA_GRAY);
  XSelectInput(Dpy, TopBarWin, ExposureMask or ButtonPressMask or SubstructureNotifyMask);
  InitSystray;
  XMapWindow(Dpy, TopBarWin);
  RedrawTopBar;

  LastTick := Now;
  while True do
  begin
    while XPending(Dpy) > 0 do
    begin
      XNextEvent(Dpy, @Ev);
      case Ev._type of
        MapRequest:
          begin
            if FindByClient(Ev.xmaprequest.window) = -1 then
            begin
              XGetWindowAttributes(Dpy, Ev.xmaprequest.window, @attr);
              if (attr.override_redirect <> 0) or IsTransientOrPopup(Ev.xmaprequest.window) then
                XMapWindow(Dpy, Ev.xmaprequest.window)
              else
              begin
                idx := Length(Frames);
                SetLength(Frames, idx + 1);
                Frames[idx].Client := Ev.xmaprequest.window;
                Frames[idx].Maximized := False;
                Frames[idx].Minimized := False;
                Frames[idx].TileWin := 0;
                Frames[idx].Desktop := CurrentDesktop;
                Frames[idx].Title := FetchTitle(Ev.xmaprequest.window);
                if TileRandom then
                  Frames[idx].TileBg := GetRandomTileBg
                else
                  Frames[idx].TileBg := TileColor;

                // Clamp initial size so window does not exceed available screen area
                maxW := ScrW - 20;
                maxH := ScrH - CharH - 20;
                if maxW < 160 then maxW := 160;
                if maxH < 100 then maxH := 100;

                nw := attr.width;
                nh := attr.height;
                if nw + BORDER_SIDE * 2 > maxW then nw := maxW - BORDER_SIDE * 2;
                if nh + TitleH + BORDER_BOTTOM > maxH then nh := maxH - TitleH - BORDER_BOTTOM;
                if nw < 160 then nw := 160;
                if nh < 100 then nh := 100;

                fw := nw + BORDER_SIDE * 2;
                fh := nh + TitleH + BORDER_BOTTOM;

                // Place window randomly on screen, ensuring lower-right corner is fully visible
                maxX := ScrW - fw;
                maxY := ScrH - fh;
                if maxX <= 20 then
                  nx := 20
                else
                  nx := 20 + Random(maxX - 20);

                if maxY <= CharH + 6 then
                  ny := CharH + 6
                else
                  ny := (CharH + 6) + Random(maxY - (CharH + 6));

                Frames[idx].ShadowWin := XCreateSimpleWindow(
                  Dpy, Root, nx + CharW, ny + CharH,
                  fw, fh, 0, 0, VGA_BLACK);
                XMapWindow(Dpy, Frames[idx].ShadowWin);

                Frames[idx].FrameWin := XCreateSimpleWindow(
                  Dpy, Root, nx, ny,
                  fw, fh, 0, 0, WFrameColor);
                XSelectInput(Dpy, Frames[idx].FrameWin,
                  SubstructureRedirectMask or SubstructureNotifyMask or
                  ExposureMask or ButtonPressMask or ButtonReleaseMask or PointerMotionMask);

                XAddToSaveSet(Dpy, Frames[idx].Client);
                XReparentWindow(Dpy, Frames[idx].Client, Frames[idx].FrameWin, BORDER_SIDE, TitleH);
                XSetWindowBackgroundPixmap(Dpy, Frames[idx].FrameWin, None);
                XSetWindowBackgroundPixmap(Dpy, Frames[idx].Client, None);
                XResizeWindow(Dpy, Frames[idx].Client, nw, nh);
                XSelectInput(Dpy, Frames[idx].Client, PropertyChangeMask);
                XGrabButton(Dpy, AnyButton, AnyModifier, Frames[idx].Client, 1,
                  ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);

                XMapWindow(Dpy, Frames[idx].FrameWin);
                XMapWindow(Dpy, Frames[idx].Client);
                SendConfigureNotify(idx);
                FocusFrame(idx);
              end;
            end;
          end;
        ConfigureRequest:
          begin
            idx := FindByClient(Ev.xconfigurerequest.window);
            if idx >= 0 then
              ResizeFrame(idx, Ev.xconfigurerequest.width + BORDER_SIDE * 2,
                Ev.xconfigurerequest.height + TitleH + BORDER_BOTTOM)
            else
              XResizeWindow(Dpy, Ev.xconfigurerequest.window,
                Ev.xconfigurerequest.width, Ev.xconfigurerequest.height);
          end;
        UnmapNotify, DestroyNotify:
          begin
            if Ev._type = UnmapNotify then
            begin
              UndockTrayIcon(Ev.xunmap.window);
              idx := FindByClient(Ev.xunmap.window);
            end
            else
            begin
              UndockTrayIcon(Ev.xdestroywindow.window);
              idx := FindByClient(Ev.xdestroywindow.window);
            end;
            if (idx >= 0) and not ((Ev._type = UnmapNotify) and (Frames[idx].Minimized or (Frames[idx].Desktop <> CurrentDesktop))) then
            begin
              if Frames[idx].TileWin <> 0 then
              begin
                XDestroyWindow(Dpy, Frames[idx].TileWin);
                LayoutTiles;
              end;
              RemoveMRU(Frames[idx].Client);
              if Ev._type = UnmapNotify then
              begin
                XRemoveFromSaveSet(Dpy, Frames[idx].Client);
                XReparentWindow(Dpy, Frames[idx].Client, Root, 0, 0);
              end;
              XDestroyWindow(Dpy, Frames[idx].ShadowWin);
              XDestroyWindow(Dpy, Frames[idx].FrameWin);
              if idx < High(Frames) then
                Frames[idx] := Frames[High(Frames)];
              SetLength(Frames, High(Frames));
              if DragIdx = idx then DragMode := 0;
              if FocusedIdx = idx then
              begin
                FocusedIdx := -1;
                if Length(Frames) > 0 then
                  FocusFrame(High(Frames))
                else
                  XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
              end
              else if FocusedIdx = Length(Frames) then
                FocusedIdx := idx;
            end;
          end;
        ClientMessage:
          begin
            if (Ev.xclient.message_type = TrayOpcodeAtom) and (Ev.xclient.window = TopBarWin) then
            begin
              if Ev.xclient.data.l[1] = 0 then // SYSTEM_TRAY_REQUEST_DOCK
                DockTrayIcon(TWindow(Ev.xclient.data.l[2]));
            end;
          end;
        Expose:
          if Ev.xexpose.count = 0 then
          begin
            if Ev.xexpose.window = TopBarWin then RedrawTopBar
            else if AboutOpen and (Ev.xexpose.window = AboutWin) then RedrawAbout
            else if SubMenuOpen and (Ev.xexpose.window = SubMenu.Win) then RedrawPopup(SubMenu)
            else if MenuOpen and (Ev.xexpose.window = MainMenu.Win) then RedrawPopup(MainMenu)
            else
            begin
              idx := FindByTile(Ev.xexpose.window);
              if idx >= 0 then RedrawTile(idx)
              else
              begin
                idx := FindByFrame(Ev.xexpose.window);
                if idx >= 0 then RedrawFrame(idx);
              end;
            end;
          end;
        PropertyNotify:
          begin
            idx := FindByClient(Ev.xproperty.window);
            if idx >= 0 then
            begin
              Frames[idx].Title := FetchTitle(Frames[idx].Client);
              RedrawFrame(idx);
              if Frames[idx].TileWin <> 0 then RedrawTile(idx);
            end;
          end;
        ButtonPress:
          begin
            if AboutOpen then
            begin
              CloseAbout;
            end
            else
            begin
              idx := FindByClient(Ev.xbutton.window);
              if idx >= 0 then
              begin
                if idx <> FocusedIdx then
                  FocusFrame(idx);
                XAllowEvents(Dpy, ReplayPointer, CurrentTime);
              end
              else if Ev.xbutton.window = TopBarWin then
              begin
                if (Ev.xbutton.button = 4) and (Ev.xbutton.x >= VolX) and (Ev.xbutton.x <= VolEnd) then
                begin
                  RunCapture('pactl set-sink-volume @DEFAULT_SINK@ +5% 2>/dev/null');
                  RedrawTopBar;
                end
                else if (Ev.xbutton.button = 5) and (Ev.xbutton.x >= VolX) and (Ev.xbutton.x <= VolEnd) then
                begin
                  RunCapture('pactl set-sink-volume @DEFAULT_SINK@ -5% 2>/dev/null');
                  RedrawTopBar;
                end
                else if Ev.xbutton.x < 66 then OpenMainMenu(8, CharH)
                else if (Ev.xbutton.x >= 66) and (Ev.xbutton.x < 138) then OpenWindowMenu(68, CharH)
                else if (Ev.xbutton.x >= 138) and (Ev.xbutton.x < 196) then OpenHelpMenu(140, CharH)
                else if (Ev.xbutton.x >= DskX) and (Ev.xbutton.x < DskEnd) then
                  SwitchDesktop(1 + (Ev.xbutton.x - DskX) div 36)
                else if (Ev.xbutton.x >= NetX) and (Ev.xbutton.x <= NetEnd) then OpenNetMenu;
              end
            else if SubMenuOpen and (Ev.xbutton.window = SubMenu.Win) then
              HandleMenuClick(SubMenu, Ev.xbutton.y)
            else if MenuOpen and (Ev.xbutton.window = MainMenu.Win) then
              HandleMenuClick(MainMenu, Ev.xbutton.y)
            else
            begin
              CloseMenus;
              idx := FindByTile(Ev.xbutton.window);
              if idx >= 0 then RestoreFrame(idx)
              else if (Ev.xbutton.window = Root) and (Ev.xbutton.button = 3) then
                OpenMainMenu(Ev.xbutton.x_root, Ev.xbutton.y_root)
              else
              begin
                idx := FindByFrame(Ev.xbutton.window);
                if idx >= 0 then
                begin
                  FocusFrame(idx);
                  XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr);
                  if (Ev.xbutton.x >= attr.width - 14) and (Ev.xbutton.y >= attr.height - 14) then
                  begin
                    DragMode := 2; DragIdx := idx;
                    DragStartX := Ev.xbutton.x_root; DragStartY := Ev.xbutton.y_root;
                    DragOrigX := attr.width; DragOrigY := attr.height;
                  end
                  else if Ev.xbutton.y < TitleH then
                  begin
                    if (Ev.xbutton.x >= 10) and (Ev.xbutton.x <= 36) then CloseFrame(idx)
                    else if (Ev.xbutton.x >= attr.width - 68) and (Ev.xbutton.x < attr.width - 40) then MinimizeFrame(idx)
                    else if (Ev.xbutton.x >= attr.width - 40) and (Ev.xbutton.x <= attr.width - 10) then ToggleMaximize(idx)
                    else
                    begin
                      if (Ev.xbutton.button = 1) and (Ev.xbutton.window = LastClickWin) and
                         (Ev.xbutton.time - LastClickTime < 350) then
                      begin
                        LastClickTime := 0;
                        LastClickWin := 0;
                        DragMode := 0;
                        ToggleMaximize(idx);
                      end
                      else
                      begin
                        LastClickTime := Ev.xbutton.time;
                        LastClickWin := Ev.xbutton.window;
                        DragMode := 1; DragIdx := idx;
                        DragStartX := Ev.xbutton.x_root; DragStartY := Ev.xbutton.y_root;
                        DragOrigX := attr.x; DragOrigY := attr.y;
                      end;
                    end;
                  end
                  else
                  begin
                    DragMode := 1; DragIdx := idx;
                    DragStartX := Ev.xbutton.x_root; DragStartY := Ev.xbutton.y_root;
                    DragOrigX := attr.x; DragOrigY := attr.y;
                  end;
                end;
              end;
            end;
          end;
          end;
        MotionNotify:
          begin
            if SubMenuOpen and (Ev.xmotion.window = SubMenu.Win) then
            begin
              idx := (Ev.xmotion.y - 8) div SubMenu.RowH;
              if (idx < 0) or (idx > High(SubMenu.Items)) then idx := -1;
              if idx <> SubMenu.Hover then begin SubMenu.Hover := idx; RedrawPopup(SubMenu); end;
            end
            else if MenuOpen and (Ev.xmotion.window = MainMenu.Win) then
            begin
              idx := (Ev.xmotion.y - 8) div MainMenu.RowH;
              if (idx < 0) or (idx > High(MainMenu.Items)) then idx := -1;
              if idx <> MainMenu.Hover then
              begin
                MainMenu.Hover := idx;
                RedrawPopup(MainMenu);
                if (idx >= 0) and (MainMenu.Items[idx].Action = maSubmenu) then
                  OpenSubmenu(MainMenu.X + MainMenu.W - 8, MainMenu.Y + 8 + idx * MainMenu.RowH, MainMenu.Items[idx].SubIdx);
              end;
            end
            else if (DragMode > 0) and (DragIdx >= 0) and (DragIdx <= High(Frames)) then
            begin
              dx := Ev.xmotion.x_root - DragStartX;
              dy := Ev.xmotion.y_root - DragStartY;
              if DragMode = 1 then
              begin
                nx := ((DragOrigX + dx) div CharW) * CharW;
                ny := ((DragOrigY + dy) div CharH) * CharH;
                if ny < CharH then ny := CharH;
                XMoveWindow(Dpy, Frames[DragIdx].FrameWin, nx, ny);
                XMoveWindow(Dpy, Frames[DragIdx].ShadowWin, nx + CharW, ny + CharH);
                SendConfigureNotify(DragIdx);
              end
              else if DragMode = 2 then
              begin
                nw := ((DragOrigX + dx) div CharW) * CharW;
                nh := ((DragOrigY + dy) div CharH) * CharH;
                ResizeFrame(DragIdx, nw, nh);
              end;
            end;
          end;
        ButtonRelease:
          DragMode := 0;
        KeyPress:
          begin
            ks := XKeycodeToKeysym(Dpy, Ev.xkey.keycode, 0);
            if AboutOpen then
            begin
              if (ks = XK_Return) or (ks = XK_Escape) or (ks = XK_space) then
                CloseAbout;
            end
            else if (ks = XK_BackSpace) and ((Ev.xkey.state and (ControlMask or Mod1Mask)) = (ControlMask or Mod1Mask)) then
              ShutdownWM
            else if (ks = XK_Left) and ((Ev.xkey.state and (ControlMask or Mod1Mask)) = (ControlMask or Mod1Mask)) then
            begin
              if CurrentDesktop > 1 then SwitchDesktop(CurrentDesktop - 1)
              else SwitchDesktop(NumDesktops);
            end
            else if (ks = XK_Right) and ((Ev.xkey.state and (ControlMask or Mod1Mask)) = (ControlMask or Mod1Mask)) then
            begin
              if CurrentDesktop < NumDesktops then SwitchDesktop(CurrentDesktop + 1)
              else SwitchDesktop(1);
            end
            else if ks = XK_Escape then
            begin
              if MenuOpen or SubMenuOpen then CloseMenus;
            end
            else if (ks = XK_c) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              DoCascade
            else if (ks = XK_e) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              DoTile
            else if (ks = XK_l) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              LockScreen
            else if (ks = XK_d) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              LaunchWinD
            else if (ks >= XK_1) and (ks <= XK_9) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) then
            begin
              idx := 1 + (ks - XK_1);
              if idx <= NumDesktops then
                MoveFocusedToDesktop(idx);
            end
            else if (ks >= XK_1) and (ks <= XK_9) and ((Ev.xkey.state and Mod4Mask) <> 0) then
            begin
              idx := 1 + (ks - XK_1);
              if idx <= NumDesktops then
                SwitchDesktop(idx);
            end
            else if (ks = XK_Print) and ((Ev.xkey.state and (ShiftMask or Mod4Mask)) = ShiftMask) then
            begin
              // Shift+Print: Area selection directly to X11 clipboard (image/png) as in i3
              if FileExists('/usr/bin/pacalshot') then
                SpawnCmd('pacalshot --clip')
              else if FileExists(ExtractFilePath(ParamStr(0)) + 'pacalshot') then
                SpawnCmd(ExtractFilePath(ParamStr(0)) + 'pacalshot --clip')
              else
                SpawnCmd('maim -s | xclip -selection clipboard -target image/png');
            end
            else if (ks = XK_Print) and ((Ev.xkey.state and (ShiftMask or Mod4Mask)) = 0) then
            begin
              // Print: Fullscreen directly to X11 clipboard as in i3
              SpawnCmd('maim | xclip -selection clipboard -target image/png');
            end
            else if ((ks = XK_Print) and ((Ev.xkey.state and Mod4Mask) <> 0)) or
                    ((ks = XK_s) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask))) then
            begin
              // Win+Shift+S or Win+Print: Area screenshot to file in ~/Pictures/Screenshots and copy @[/path]
              if FileExists('/usr/bin/pacalshot') then
                SpawnCmd('pacalshot --file')
              else if FileExists(ExtractFilePath(ParamStr(0)) + 'pacalshot') then
                SpawnCmd(ExtractFilePath(ParamStr(0)) + 'pacalshot --file')
              else if FileExists(GetEnvironmentVariable('HOME') + '/scripts/screenshot-for-agy.sh') then
                SpawnCmd(GetEnvironmentVariable('HOME') + '/scripts/screenshot-for-agy.sh')
              else
                SpawnCmd('maim -s | xclip -selection clipboard -target image/png');
            end
            else if (ks = XK_Left) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndLeft)
            else if (ks = XK_Right) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndRight)
            else if (ks = XK_Up) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndUp)
            else if (ks = XK_Down) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndDown)
            else if (ks = XK_p) and ((Ev.xkey.state and Mod1Mask) <> 0) then
              OpenMainMenu(8, CharH)
            else if (ks = XK_w) and ((Ev.xkey.state and Mod1Mask) <> 0) then
              OpenWindowMenu(68, CharH)
            else if (ks = XK_h) and ((Ev.xkey.state and Mod1Mask) <> 0) then
              OpenHelpMenu(140, CharH)
            else if (ks = XK_Return) and ((Ev.xkey.state and Mod1Mask) <> 0) then
              SpawnCmd('alacritty')
            else if (ks = XK_F4) and ((Ev.xkey.state and Mod1Mask) <> 0) and (FocusedIdx >= 0) then
              CloseFrame(FocusedIdx)
            else if (ks = XK_q) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) and (FocusedIdx >= 0) then
              CloseFrame(FocusedIdx)
            else if (ks = XK_Tab) and ((Ev.xkey.state and Mod1Mask) <> 0) and (Length(Frames) > 0) then
            begin
              idx := (FocusedIdx + 1) mod Length(Frames);
              FocusFrame(idx);
            end;
          end;
      end;
    end;
    if (Now - LastTick) * 86400 >= 2.0 then
    begin
      RedrawTopBar;
      LastTick := Now;
    end;
    fpFD_ZERO(Fds);
    fpFD_SET(ConnectionNumber(Dpy), Fds);
    Tv.tv_sec := 1;
    Tv.tv_usec := 0;
    fpSelect(ConnectionNumber(Dpy) + 1, @Fds, nil, nil, @Tv);
  end;
end.
