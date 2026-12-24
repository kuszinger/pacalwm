{
  PacalWM - Visual rendering and drawing (Frames, Tiles, TopBar, About dialog)
}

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

procedure RedrawTopBar;
// Draws the top status bar: Pacal and Window menus with red hotkeys, volume meter, network, memory, battery, clock, and system tray.
// Inverts the active menu button when open to reflect Turbo Vision menu bar styling.
var
  volOut, memOut, netStr, batStr, infoStr, volBar: string;
  pct, steps, i, textW, curTrayX, iconSz, trayTotalW, barW: Integer;
  sl: TStringList;
begin
  barW := ScrW;
  if Length(Monitors) > 0 then
    barW := Monitors[GetBarMonIdx].W;

  XSetForeground(Dpy, MenuGC, VGA_GRAY);
  XFillRectangle(Dpy, TopBarWin, MenuGC, 0, 0, barW, CharH);

  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XDrawLine(Dpy, TopBarWin, MenuGC, 0, CharH - 1, barW, CharH - 1);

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
  if Pos('yes', LowerCase(RunCapture('pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null'))) > 0 then
    volBar := 'VOL:[MUTE]'
  else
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
end;

procedure CloseAbout;
// Dismisses the About tribute dialog if currently displayed.
begin
  if AboutOpen then
  begin
    XDestroyWindow(Dpy, AboutWin);
    AboutOpen := False;
    if (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) and not Frames[FocusedIdx].Minimized then
      XSetInputFocus(Dpy, Frames[FocusedIdx].Client, RevertToPointerRoot, CurrentTime)
    else
      XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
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
  XSetInputFocus(Dpy, AboutWin, RevertToPointerRoot, CurrentTime);
  AboutOpen := True;
  RedrawAbout;
end;
