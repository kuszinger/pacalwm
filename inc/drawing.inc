{
  PacalWM - Visual rendering and drawing (Frames, Tiles, TopBar, About dialog)
}

procedure RedrawFrame(idx: Integer);
// Renders the classic Turbo Vision double-line frame, title, close [■], minimize [v], and maximize [^] buttons.
// Top border lines align through the vertical center of the titlebar character cell, matching DOS text-mode frames.
var
  attr: TXWindowAttributes;
  fw, fh, minX, maxX, tx, textW, availW, topY1, topY2, rightBtnEnd: Integer;
  focused: Boolean;
  bg, fg, btnFg: culong;
  lbl, sym, titleStr: string;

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
  if Frames[idx].Minimized or (Frames[idx].Desktop <> CurrentDesktop) or Frames[idx].Fullscreen then Exit;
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

  availW := (minX - 16) - (38 + 16);
  if availW < 20 then availW := 20;
  titleStr := Frames[idx].Title;
  if (Frames[idx].AppName <> '') and (fw >= 480) and (Pos(LowerCase(Frames[idx].AppName), LowerCase(titleStr)) = 0) then
    titleStr := Frames[idx].AppName + ': ' + titleStr;
  lbl := ' ' + TruncateUtf8Width(titleStr, availW - GetTextWidth('  ')) + ' ';
  textW := GetTextWidth(lbl);
  tx := 38 + ((minX - 38) - textW) div 2;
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

  // Centered title (NC cyan inverse when focused)
  if focused then
  begin
    XSetForeground(Dpy, MainGC, VGA_CYAN);
    XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, tx, 0, textW, TitleH);
    XSetForeground(Dpy, MainGC, VGA_BLACK);
    DrawTextStr(Frames[idx].FrameWin, MainGC, tx, 15, lbl);
  end
  else
  begin
    XSetForeground(Dpy, MainGC, bg);
    XFillRectangle(Dpy, Frames[idx].FrameWin, MainGC, tx, 0, textW, TitleH);
    XSetForeground(Dpy, MainGC, fg);
    DrawTextStr(Frames[idx].FrameWin, MainGC, tx, 15, lbl);
  end;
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

procedure RedrawTopBar;
// Draws the top status bar: Pacal and Window menus with red hotkeys, volume meter, network, memory, battery, clock, and system tray.
// Inverts the active menu button when open to reflect Turbo Vision menu bar styling.
var
  memOut, netStr, batStr, infoStr, volBar: string;
  i, textW, curTrayX, iconSz, trayTotalW, barW, curX, btnW: Integer;
  lbl: string;
  buf: TPixmap;
begin
  barW := ScrW;
  if Length(Monitors) > 0 then
    barW := Monitors[GetBarMonIdx].W;

  buf := XCreatePixmap(Dpy, TopBarWin, barW, CharH, DefaultDepth(Dpy, ScreenNum));
  XSetForeground(Dpy, MenuGC, VGA_GRAY);
  XFillRectangle(Dpy, buf, MenuGC, 0, 0, barW, CharH);

  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XDrawLine(Dpy, TopBarWin, MenuGC, 0, CharH - 1, barW, CharH - 1);

  // PACAL menu trigger (Twin style: P in Red, acal in Black)
  if MenuOpen and (ActiveMenuTag = 1) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, buf, MenuGC, 6, 2, 58, CharH - 4);
    XSetForeground(Dpy, MenuGC, VGA_YELLOW);
    DrawTextStr(buf, MenuGC, 12, TextBaseY, 'P');
    XSetForeground(Dpy, MenuGC, VGA_WHITE);
    DrawTextStr(buf, MenuGC, 12 + FontW, TextBaseY, 'acal');
  end
  else
  begin
    XSetForeground(Dpy, MenuGC, VGA_RED);
    DrawTextStr(buf, MenuGC, 12, TextBaseY, 'P');
    XSetForeground(Dpy, MenuGC, VGA_BLACK);
    DrawTextStr(buf, MenuGC, 12 + FontW, TextBaseY, 'acal');
  end;

  // WINDOW menu trigger (dynamic width + optional red hotkey)
  lbl := Tr('bar.window', 'Window'); // Window
  WinMenuX := 66;
  btnW := Length(UTF8ToString(lbl)) * FontW + 12;
  WinMenuEnd := WinMenuX + btnW;
  if MenuOpen and (ActiveMenuTag = 2) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, buf, MenuGC, WinMenuX + 2, 2, btnW - 4, CharH - 4);
    if WinMenuHk <> #0 then
    begin
      XSetForeground(Dpy, MenuGC, VGA_YELLOW);
      DrawTextStr(buf, MenuGC, WinMenuX + 8, TextBaseY, Copy(lbl, 1, 1));
      XSetForeground(Dpy, MenuGC, VGA_WHITE);
      DrawTextStr(buf, MenuGC, WinMenuX + 8 + FontW, TextBaseY, Copy(lbl, 2, Length(lbl)));
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_WHITE);
      DrawTextStr(buf, MenuGC, WinMenuX + 8, TextBaseY, lbl);
    end;
  end
  else
  begin
    if WinMenuHk <> #0 then
    begin
      XSetForeground(Dpy, MenuGC, VGA_RED);
      DrawTextStr(buf, MenuGC, WinMenuX + 8, TextBaseY, Copy(lbl, 1, 1));
      XSetForeground(Dpy, MenuGC, VGA_BLACK);
      DrawTextStr(buf, MenuGC, WinMenuX + 8 + FontW, TextBaseY, Copy(lbl, 2, Length(lbl)));
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_BLACK);
      DrawTextStr(buf, MenuGC, WinMenuX + 8, TextBaseY, lbl);
    end;
  end;

  // HELP menu trigger (dynamic width + optional red hotkey)
  lbl := Tr('bar.help', 'Help'); // Help
  HelpMenuX := WinMenuEnd;
  btnW := Length(UTF8ToString(lbl)) * FontW + 12;
  HelpMenuEnd := HelpMenuX + btnW;
  if MenuOpen and (ActiveMenuTag = 3) then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLUE);
    XFillRectangle(Dpy, buf, MenuGC, HelpMenuX + 2, 2, btnW - 4, CharH - 4);
    if HelpMenuHk <> #0 then
    begin
      XSetForeground(Dpy, MenuGC, VGA_YELLOW);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8, TextBaseY, Copy(lbl, 1, 1));
      XSetForeground(Dpy, MenuGC, VGA_WHITE);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8 + FontW, TextBaseY, Copy(lbl, 2, Length(lbl)));
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_WHITE);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8, TextBaseY, lbl);
    end;
  end
  else
  begin
    if HelpMenuHk <> #0 then
    begin
      XSetForeground(Dpy, MenuGC, VGA_RED);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8, TextBaseY, Copy(lbl, 1, 1));
      XSetForeground(Dpy, MenuGC, VGA_BLACK);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8 + FontW, TextBaseY, Copy(lbl, 2, Length(lbl)));
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_BLACK);
      DrawTextStr(buf, MenuGC, HelpMenuX + 8, TextBaseY, lbl);
    end;
  end;
  DskX := HelpMenuEnd + 6;

  // Volume
  volBar := GetVolumeBar;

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

  TrayX := barW - trayTotalW;
  curTrayX := TrayX;
  for i := 0 to High(TrayIcons) do
  begin
    XMoveResizeWindow(Dpy, TrayIcons[i], curTrayX, 2, iconSz, iconSz);
    XMapWindow(Dpy, TrayIcons[i]);
    curTrayX := curTrayX + iconSz + 4;
  end;

  // System stats placed immediately to the left of the systray
  InfoX := barW - trayTotalW - textW - 8;
  if InfoX < 340 then InfoX := 340;
  VolX := InfoX;
  VolEnd := InfoX + 10 * FontW;
  NetX := VolEnd + 18;
  NetEnd := NetX + 80;

  // Workspace buttons [1] [2] ... (dynamic width when desktop names are set)
  DskX := 202;
  curX := DskX;
  for i := 1 to NumDesktops do
  begin
    if DesktopNames[i] <> '' then
      lbl := IntToStr(i) + ':' + DesktopNames[i]
    else
      lbl := IntToStr(i);
    btnW := (Length(lbl) + 2) * FontW + 4;
    DskBtnX[i] := curX;
    DskBtnEnd[i] := curX + btnW;
    if i = CurrentDesktop then
    begin
      XSetForeground(Dpy, MenuGC, VGA_BLUE);
      XFillRectangle(Dpy, buf, MenuGC, curX, 2, btnW, CharH - 4);
      XSetForeground(Dpy, MenuGC, VGA_YELLOW);
      DrawTextStr(buf, MenuGC, curX + 2, TextBaseY, '[' + lbl + ']');
    end
    else if DesktopUrgent[i] then
    begin
      if UrgentBlinkOn then
      begin
        XSetForeground(Dpy, MenuGC, VGA_RED);
        XFillRectangle(Dpy, buf, MenuGC, curX, 2, btnW, CharH - 4);
        XSetForeground(Dpy, MenuGC, VGA_YELLOW);
        DrawTextStr(buf, MenuGC, curX + 2, TextBaseY, '[' + lbl + ']');
      end
      else
      begin
        XSetForeground(Dpy, MenuGC, VGA_RED);
        DrawTextStr(buf, MenuGC, curX + 2, TextBaseY, ' ' + lbl + ' ');
      end;
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
      DrawTextStr(buf, MenuGC, curX + 2, TextBaseY, ' ' + lbl + ' ');
    end;
    curX := curX + btnW + 4;
  end;
  DskEnd := curX;
  if InfoX < DskEnd + 8 then InfoX := DskEnd + 8;

  // Inverted [H] / [V] badge when a split is armed
  if PendingSplitMode <> psNone then
  begin
    XSetForeground(Dpy, MenuGC, VGA_BLACK);
    XFillRectangle(Dpy, buf, MenuGC, DskEnd + 8, 2, 3 * FontW + 4, CharH - 4);
    XSetForeground(Dpy, MenuGC, VGA_YELLOW);
    if PendingSplitMode = psHoriz then
      DrawTextStr(buf, MenuGC, DskEnd + 10, TextBaseY, '[H]')
    else
      DrawTextStr(buf, MenuGC, DskEnd + 10, TextBaseY, '[V]');
  end;

  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  DrawTextStr(buf, MenuGC, InfoX, TextBaseY, infoStr);
  XCopyArea(Dpy, buf, TopBarWin, MenuGC, 0, 0, barW, CharH, 0, 0);
  XFreePixmap(Dpy, buf);
end;

procedure ShowAboutDialog;
// Launches the scrollable About & Helper Status viewer (pacalabout) inside a 92x34 terminal.
var
  aboutBin: string;
begin
  if FileExists('/usr/bin/pacalabout') then
    aboutBin := '/usr/bin/pacalabout'
  else if FileExists(ExtractFilePath(ParamStr(0)) + 'pacalabout') then
    aboutBin := ExtractFilePath(ParamStr(0)) + 'pacalabout'
  else
    aboutBin := 'pacalabout';

  SpawnCmd('alacritty --title "About Pacal WM" -o window.dimensions.columns=92 -o window.dimensions.lines=34 -e "' + aboutBin + '" 2>/dev/null || ' +
           'uxterm -geometry 92x34 -title "About Pacal WM" -e "' + aboutBin + '" 2>/dev/null || ' +
           'xterm -geometry 92x34 -title "About Pacal WM" -e "' + aboutBin + '"');
end;

procedure ShowShortcutsDialog;
// Launches pacalabout --shortcuts inside a 92x34 terminal to display grouped keyboard shortcuts.
var
  aboutBin: string;
begin
  if FileExists('/usr/bin/pacalabout') then
    aboutBin := '/usr/bin/pacalabout'
  else if FileExists(ExtractFilePath(ParamStr(0)) + 'pacalabout') then
    aboutBin := ExtractFilePath(ParamStr(0)) + 'pacalabout'
  else
    aboutBin := 'pacalabout';

  SpawnCmd('alacritty --title "Pacal WM Shortcuts" -o window.dimensions.columns=92 -o window.dimensions.lines=34 -e "' + aboutBin + ' --shortcuts" 2>/dev/null || ' +
           'uxterm -geometry 92x34 -title "Pacal WM Shortcuts" -e "' + aboutBin + ' --shortcuts" 2>/dev/null || ' +
           'xterm -geometry 92x34 -title "Pacal WM Shortcuts" -e "' + aboutBin + ' --shortcuts"');
end;

function Ansi16ToVga(idx: Integer): culong;
begin
  case idx of
    0: Result := VGA_BLACK;
    1: Result := VGA_RED;
    2: Result := VGA_GREEN;
    3: Result := $AA5500; // VGA_BROWN
    4: Result := VGA_BLUE;
    5: Result := $AA00AA; // VGA_MAGENTA
    6: Result := VGA_CYAN;
    7: Result := VGA_GRAY;
    8: Result := VGA_DARK_GRAY;
    9: Result := $FF5555; // VGA_LIGHT_RED
    10: Result := $55FF55; // VGA_LIGHT_GREEN
    11: Result := VGA_YELLOW;
    12: Result := $5555FF; // VGA_LIGHT_BLUE
    13: Result := $FF55FF; // VGA_LIGHT_MAGENTA
    14: Result := $55FFFF; // VGA_LIGHT_CYAN
    15: Result := VGA_WHITE;
  else
    Result := VGA_GRAY;
  end;
end;

function Ansi256ToRgb(n: Integer): culong;
var
  r, g, b, v: Integer;
begin
  if (n >= 0) and (n <= 15) then
    Exit(Ansi16ToVga(n));
  if (n >= 16) and (n <= 231) then
  begin
    n := n - 16;
    r := (n div 36) * 51;
    g := ((n div 6) mod 6) * 51;
    b := (n mod 6) * 51;
    Exit((culong(r) shl 16) or (culong(g) shl 8) or culong(b));
  end;
  if (n >= 232) and (n <= 255) then
  begin
    v := 8 + (n - 232) * 10;
    Exit((culong(v) shl 16) or (culong(v) shl 8) or culong(v));
  end;
  Result := VGA_GRAY;
end;

procedure RunSyncCmd(const cmd: string);
// Runs a shell command synchronously without spinning on ECHILD if SIGCHLD/SA_NOCLDWAIT is set.
var
  pid, res: TPid;
  status: cint;
begin
  pid := fpFork;
  if pid = 0 then
  begin
    fpExecl('/bin/sh', ['-c', cmd]);
    fpExit(127);
  end
  else if pid > 0 then
  begin
    repeat
      res := fpWaitPid(pid, @status, 0);
    until (res <> -1) or (fpGetErrno <> ESysEINTR);
  end;
end;

procedure ApplyDesktopBackground;
var
  cx, cy, mIdx, cols, rows, row, i, p, len: Integer;
  cacheDir, metaFile, metaStr, oldMeta, outFile, cmd, sizeStr: string;
  SL: TStringList;
  line, seq, run: string;
  fg, bg: culong;
  bold: Boolean;
  col, runStartCol: Integer;
  params: array[0..15] of Integer;
  pCount, num, k, r, g, b: Integer;
  ch: Char;
begin
  // Always update default stipple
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

  cacheDir := GetEnvironmentVariable('HOME') + '/.config/pacalwm';
  if (BgArtPath = '') or (not FileExists(BgArtPath)) then
  begin
    RunSyncCmd('rm -f "' + cacheDir + '/bg_"*.ans "' + cacheDir + '/bg_meta.txt" 2>/dev/null');
    if BgArtPixmap <> 0 then
    begin
      XFreePixmap(Dpy, BgArtPixmap);
      BgArtPixmap := 0;
    end;
    XSetWindowBackgroundPixmap(Dpy, Root, Stipple);
    XClearWindow(Dpy, Root);
    Exit;
  end;

  ForceDirectories(cacheDir);
  metaFile := cacheDir + '/bg_meta.txt';
  metaStr := BgArtPath + '|' + BgArtMode + '|' + IntToStr(CharW) + 'x' + IntToStr(CharH) + '|' + IntToStr(Length(Monitors)) + '|stretch2';
  oldMeta := '';
  if FileExists(metaFile) then
  begin
    SL := TStringList.Create;
    try
      SL.LoadFromFile(metaFile);
      if SL.Count > 0 then oldMeta := Trim(SL[0]);
    finally
      SL.Free;
    end;
  end;

  if oldMeta <> metaStr then
  begin
    RunSyncCmd('rm -f "' + cacheDir + '/bg_"*.ans 2>/dev/null');
    SL := TStringList.Create;
    try
      SL.Add(metaStr);
      SL.SaveToFile(metaFile);
    finally
      SL.Free;
    end;
  end;

  for mIdx := 0 to High(Monitors) do
  begin
    cols := (Monitors[mIdx].W + CharW - 1) div CharW;
    rows := (Monitors[mIdx].H + CharH - 1) div CharH;
    if cols < 10 then cols := 10;
    if rows < 5 then rows := 5;
    outFile := cacheDir + '/bg_' + IntToStr(mIdx) + '.ans';
    if not FileExists(outFile) then
    begin
      sizeStr := IntToStr(cols) + 'x' + IntToStr(rows);
      if BgArtMode = 'mono' then
        cmd := 'if command -v chafa >/dev/null 2>&1; then chafa --stretch --symbols ascii --colors none --size ' + sizeStr + ' "' + BgArtPath + '" > "' + outFile + '" 2>/dev/null; ' +
               'elif command -v img2txt >/dev/null 2>&1; then ' +
                 'SRC="' + BgArtPath + '"; TMP=""; ' +
                 'if command -v magick >/dev/null 2>&1; then TMP="' + cacheDir + '/bg_tmp_' + IntToStr(mIdx) + '.png"; magick "' + BgArtPath + '" -resize ' + IntToStr(Monitors[mIdx].W) + 'x' + IntToStr(Monitors[mIdx].H) + '! "$TMP" 2>/dev/null && SRC="$TMP"; ' +
                 'elif command -v convert >/dev/null 2>&1; then TMP="' + cacheDir + '/bg_tmp_' + IntToStr(mIdx) + '.png"; convert "' + BgArtPath + '" -resize ' + IntToStr(Monitors[mIdx].W) + 'x' + IntToStr(Monitors[mIdx].H) + '! "$TMP" 2>/dev/null && SRC="$TMP"; fi; ' +
                 'img2txt -W ' + IntToStr(cols) + ' -H ' + IntToStr(rows) + ' -x ' + IntToStr(CharW) + ' -y ' + IntToStr(CharH) + ' -f utf8 "$SRC" > "' + outFile + '" 2>/dev/null; ' +
                 '[ -n "$TMP" ] && rm -f "$TMP"; ' +
               'elif command -v jp2a >/dev/null 2>&1; then jp2a --width=' + IntToStr(cols) + ' --height=' + IntToStr(rows) + ' "' + BgArtPath + '" > "' + outFile + '" 2>/dev/null; fi'
      else
      begin
        if BgArtMode = 'vga' then sizeStr := sizeStr + ' --colors 16'
        else sizeStr := sizeStr + ' --colors full';
        cmd := 'if command -v chafa >/dev/null 2>&1; then chafa --stretch --size ' + sizeStr + ' "' + BgArtPath + '" > "' + outFile + '" 2>/dev/null; ' +
               'elif command -v img2txt >/dev/null 2>&1; then ' +
                 'SRC="' + BgArtPath + '"; TMP=""; ' +
                 'if command -v magick >/dev/null 2>&1; then TMP="' + cacheDir + '/bg_tmp_' + IntToStr(mIdx) + '.png"; magick "' + BgArtPath + '" -resize ' + IntToStr(Monitors[mIdx].W) + 'x' + IntToStr(Monitors[mIdx].H) + '! "$TMP" 2>/dev/null && SRC="$TMP"; ' +
                 'elif command -v convert >/dev/null 2>&1; then TMP="' + cacheDir + '/bg_tmp_' + IntToStr(mIdx) + '.png"; convert "' + BgArtPath + '" -resize ' + IntToStr(Monitors[mIdx].W) + 'x' + IntToStr(Monitors[mIdx].H) + '! "$TMP" 2>/dev/null && SRC="$TMP"; fi; ' +
                 'img2txt -W ' + IntToStr(cols) + ' -H ' + IntToStr(rows) + ' -x ' + IntToStr(CharW) + ' -y ' + IntToStr(CharH) + ' -f ansi "$SRC" > "' + outFile + '" 2>/dev/null; ' +
                 '[ -n "$TMP" ] && rm -f "$TMP"; ' +
               'elif command -v jp2a >/dev/null 2>&1; then jp2a --colors --width=' + IntToStr(cols) + ' --height=' + IntToStr(rows) + ' "' + BgArtPath + '" > "' + outFile + '" 2>/dev/null; fi';
      end;
      RunSyncCmd(cmd);
    end;
  end;

  if BgArtPixmap <> 0 then
    XFreePixmap(Dpy, BgArtPixmap);
  BgArtPixmap := XCreatePixmap(Dpy, Root, ScrW, ScrH, DefaultDepth(Dpy, ScreenNum));
  if BgArtMode = 'mono' then
    XSetForeground(Dpy, MainGC, BgColor)
  else
    XSetForeground(Dpy, MainGC, VGA_BLACK);
  XFillRectangle(Dpy, BgArtPixmap, MainGC, 0, 0, ScrW, ScrH);

  for mIdx := 0 to High(Monitors) do
  begin
    outFile := cacheDir + '/bg_' + IntToStr(mIdx) + '.ans';
    if not FileExists(outFile) then Continue;
    cols := (Monitors[mIdx].W + CharW - 1) div CharW;
    rows := (Monitors[mIdx].H + CharH - 1) div CharH;
    SL := TStringList.Create;
    try
      SL.LoadFromFile(outFile);
      for row := 0 to rows - 1 do
      begin
        if row >= SL.Count then Break;
        line := SL[row];
        len := Length(line);
        i := 1;
        col := 0;
        if BgArtMode = 'mono' then
        begin
          fg := FrameColor;
          bg := BgColor;
        end
        else
        begin
          fg := VGA_GRAY;
          bg := VGA_BLACK;
        end;
        bold := False;
        run := '';
        runStartCol := 0;

        while (i <= len) and (col < cols) do
        begin
          if (line[i] = #27) and (i < len) and (line[i + 1] = '[') then
          begin
            if run <> '' then
            begin
              XSetForeground(Dpy, MainGC, bg);
              XFillRectangle(Dpy, BgArtPixmap, MainGC,
                Monitors[mIdx].X + runStartCol * CharW,
                Monitors[mIdx].Y + row * CharH,
                Length(run) * CharW, CharH - 1);
              XSetForeground(Dpy, MainGC, fg);
              XDrawString(Dpy, BgArtPixmap, MainGC,
                Monitors[mIdx].X + runStartCol * CharW,
                Monitors[mIdx].Y + row * CharH + FontAscent,
                PChar(run), Length(run));
              run := '';
            end;
            Inc(i, 2);
            seq := '';
            while (i <= len) and not (line[i] in ['A'..'Z', 'a'..'z']) do
            begin
              seq := seq + line[i];
              Inc(i);
            end;
            if (i <= len) and (line[i] = 'm') and (BgArtMode <> 'mono') then
            begin
              if seq = '' then seq := '0';
              pCount := 0;
              num := 0;
              for p := 1 to Length(seq) do
              begin
                if seq[p] = ';' then
                begin
                  if pCount < 16 then begin params[pCount] := num; Inc(pCount); end;
                  num := 0;
                end
                else if (seq[p] >= '0') and (seq[p] <= '9') then
                  num := num * 10 + (Ord(seq[p]) - Ord('0'));
              end;
              if pCount < 16 then begin params[pCount] := num; Inc(pCount); end;

              k := 0;
              while k < pCount do
              begin
                case params[k] of
                  0: begin fg := VGA_GRAY; bg := VGA_BLACK; bold := False; end;
                  1: bold := True;
                  30..37:
                    if bold then fg := Ansi16ToVga((params[k] - 30) + 8)
                    else fg := Ansi16ToVga(params[k] - 30);
                  90..97: fg := Ansi16ToVga((params[k] - 90) + 8);
                  40..47: bg := Ansi16ToVga(params[k] - 40);
                  100..107: bg := Ansi16ToVga((params[k] - 100) + 8);
                  38:
                    if (k + 4 < pCount) and (params[k + 1] = 2) then
                    begin
                      r := params[k + 2]; g := params[k + 3]; b := params[k + 4];
                      fg := (culong(r and $FF) shl 16) or (culong(g and $FF) shl 8) or culong(b and $FF);
                      Inc(k, 4);
                    end
                    else if (k + 2 < pCount) and (params[k + 1] = 5) then
                    begin
                      fg := Ansi256ToRgb(params[k + 2]);
                      Inc(k, 2);
                    end;
                  48:
                    if (k + 4 < pCount) and (params[k + 1] = 2) then
                    begin
                      r := params[k + 2]; g := params[k + 3]; b := params[k + 4];
                      bg := (culong(r and $FF) shl 16) or (culong(g and $FF) shl 8) or culong(b and $FF);
                      Inc(k, 4);
                    end
                    else if (k + 2 < pCount) and (params[k + 1] = 5) then
                    begin
                      bg := Ansi256ToRgb(params[k + 2]);
                      Inc(k, 2);
                    end;
                end;
                Inc(k);
              end;
            end;
            Inc(i);
          end
          else
          begin
            ch := line[i];
            if Ord(ch) < 32 then ch := ' '
            else if Ord(ch) >= 128 then ch := '#';
            if run = '' then runStartCol := col;
            run := run + ch;
            Inc(col);
            Inc(i);
          end;
        end;
        if run <> '' then
        begin
          XSetForeground(Dpy, MainGC, bg);
          XFillRectangle(Dpy, BgArtPixmap, MainGC,
            Monitors[mIdx].X + runStartCol * CharW,
            Monitors[mIdx].Y + row * CharH,
            Length(run) * CharW, CharH - 1);
          XSetForeground(Dpy, MainGC, fg);
          XDrawString(Dpy, BgArtPixmap, MainGC,
            Monitors[mIdx].X + runStartCol * CharW,
            Monitors[mIdx].Y + row * CharH + FontAscent,
            PChar(run), Length(run));
        end;
      end;
    finally
      SL.Free;
    end;
  end;

  XSetWindowBackgroundPixmap(Dpy, Root, BgArtPixmap);
  XClearWindow(Dpy, Root);
end;

procedure CloseShutdownDialog;
begin
  if ShutdownWin <> 0 then
  begin
    XDestroyWindow(Dpy, ShutdownWin);
    ShutdownWin := 0;
  end;
end;

procedure ForceShutdownWM;
var
  i: Integer;
begin
  CloseShutdownDialog;
  for i := 0 to High(Frames) do
    XKillClient(Dpy, Frames[i].Client);
  XSync(Dpy, False);
  Halt(0);
end;

procedure OpenShutdownDialog;
var
  mIdx, sx, sy, nRows: Integer;
  M: TMonitor;
  attrs: TXSetWindowAttributes;
begin
  if ShutdownWin <> 0 then Exit;
  mIdx := GetActiveMonitor;
  if Length(Monitors) > 0 then M := Monitors[mIdx]
  else begin M.X := 0; M.Y := 0; M.W := ScrW; M.H := ScrH; end;
  nRows := Length(Frames);
  if nRows > 8 then nRows := 8;
  if nRows < 1 then nRows := 1;
  ShutdownWinW := 540;
  ShutdownWinH := 110 + nRows * 22;
  sx := M.X + (M.W - ShutdownWinW) div 2;
  sy := M.Y + (M.H - ShutdownWinH) div 2;
  attrs.override_redirect := 1;
  attrs.background_pixel := VGA_BLUE;
  ShutdownWin := XCreateWindow(Dpy, Root, sx, sy, ShutdownWinW, ShutdownWinH, 0,
    CopyFromParent, InputOutput, nil, CWOverrideRedirect or CWBackPixel, @attrs);
  XSelectInput(Dpy, ShutdownWin, ExposureMask or ButtonPressMask);
  XMapWindow(Dpy, ShutdownWin);
  XRaiseWindow(Dpy, ShutdownWin);
  RedrawShutdownDialog;
end;

procedure RedrawShutdownDialog;
var
  bw, bh, i, nShow, ry, tx, tw: Integer;
  buf: TPixmap;
  ttl, hdr, rowStr, fLbl, cLbl: string;
begin
  if ShutdownWin = 0 then Exit;
  bw := ShutdownWinW - 6;
  bh := ShutdownWinH - 6;
  buf := XCreatePixmap(Dpy, ShutdownWin, ShutdownWinW, ShutdownWinH, DefaultDepth(Dpy, ScreenNum));
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XFillRectangle(Dpy, buf, MenuGC, 6, bh, bw, 6);
  XFillRectangle(Dpy, buf, MenuGC, bw, 6, 6, bh);
  XSetForeground(Dpy, MenuGC, VGA_BLUE);
  XFillRectangle(Dpy, buf, MenuGC, 0, 0, bw, bh);
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  XDrawRectangle(Dpy, buf, MenuGC, 4, 6, bw - 9, bh - 11);
  XDrawRectangle(Dpy, buf, MenuGC, 6, 8, bw - 13, bh - 15);

  ttl := ' ' + Tr('shutdown.title', 'Closing Pacal WM') + ' '; // Closing Pacal WM
  tw := GetTextWidth(ttl);
  tx := (bw - tw) div 2;
  XSetForeground(Dpy, MenuGC, VGA_CYAN);
  XFillRectangle(Dpy, buf, MenuGC, tx, 0, tw, 18);
  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  DrawTextStr(buf, MenuGC, tx, 14, ttl);

  hdr := Tr('shutdown.waiting', 'Waiting for applications to close:'); // Waiting for applications to close:
  XSetForeground(Dpy, MenuGC, VGA_YELLOW);
  DrawTextStr(buf, MenuGC, 18, 36, hdr);

  nShow := Length(Frames);
  if nShow > 8 then nShow := 8;
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  for i := 0 to nShow - 1 do
  begin
    ry := 58 + i * 22;
    rowStr := '[' + IntToStr(Frames[i].Desktop) + '] ';
    if Frames[i].AppName <> '' then rowStr := rowStr + Frames[i].AppName + ': ';
    rowStr := rowStr + Frames[i].Title;
    rowStr := TruncateUtf8Width(rowStr, bw - 36);
    DrawTextStr(buf, MenuGC, 22, ry, rowStr);
  end;

  ShutdownBtnY := bh - 34;
  fLbl := ' [ ' + Tr('shutdown.force', 'Force Close') + ' ] '; // Force Close
  cLbl := ' [ ' + Tr('shutdown.cancel', 'Cancel') + ' ] '; // Cancel
  ShutdownForceBtnW := GetTextWidth(fLbl) + 8;
  ShutdownCancelBtnW := GetTextWidth(cLbl) + 8;
  ShutdownForceBtnX := (bw - (ShutdownForceBtnW + 16 + ShutdownCancelBtnW)) div 2;
  ShutdownCancelBtnX := ShutdownForceBtnX + ShutdownForceBtnW + 16;

  XSetForeground(Dpy, MenuGC, VGA_RED);
  XFillRectangle(Dpy, buf, MenuGC, ShutdownForceBtnX, ShutdownBtnY, ShutdownForceBtnW, 24);
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  DrawTextStr(buf, MenuGC, ShutdownForceBtnX + 4, ShutdownBtnY + 17, fLbl);

  XSetForeground(Dpy, MenuGC, VGA_GRAY);
  XFillRectangle(Dpy, buf, MenuGC, ShutdownCancelBtnX, ShutdownBtnY, ShutdownCancelBtnW, 24);
  XSetForeground(Dpy, MenuGC, VGA_BLACK);
  DrawTextStr(buf, MenuGC, ShutdownCancelBtnX + 4, ShutdownBtnY + 17, cLbl);

  XCopyArea(Dpy, buf, ShutdownWin, MenuGC, 0, 0, ShutdownWinW, ShutdownWinH, 0, 0);
  XFreePixmap(Dpy, buf);
end;
