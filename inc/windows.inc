{
  PacalWM - Window management, navigation, MRU, tiling, cascade, swapping, workspace switching
}

procedure DetectMonitors;
// Queries connected monitors via xrandr --listmonitors and populates the Monitors array.
// Falls back to a single monitor covering ScrW x ScrH if xrandr is unavailable.
var
  outStr, line, geom, wStr, hStr, xStr, yStr, mName: string;
  sl, tok: TStringList;
  i, px, pSlash, pPlus1, pPlus2, mw, mh, mx, my, idx: Integer;
begin
  SetLength(Monitors, 0);
  outStr := RunCapture('xrandr --listmonitors 2>/dev/null');
  sl := TStringList.Create;
  tok := TStringList.Create;
  try
    sl.Text := outStr;
    for i := 0 to sl.Count - 1 do
    begin
      line := Trim(sl[i]);
      if (line = '') or (Pos('Monitors:', line) = 1) then Continue;
      tok.Clear;
      tok.Delimiter := ' ';
      tok.StrictDelimiter := False;
      tok.DelimitedText := line;
      if tok.Count >= 4 then
      begin
        geom := tok[2];
        mName := tok[tok.Count - 1];
        px := Pos('x', geom);
        pPlus1 := Pos('+', geom);
        if (px > 1) and (pPlus1 > px) then
        begin
          wStr := Copy(geom, 1, px - 1);
          pSlash := Pos('/', wStr);
          if pSlash > 0 then wStr := Copy(wStr, 1, pSlash - 1);

          hStr := Copy(geom, px + 1, pPlus1 - px - 1);
          pSlash := Pos('/', hStr);
          if pSlash > 0 then hStr := Copy(hStr, 1, pSlash - 1);

          geom := Copy(geom, pPlus1 + 1, Length(geom));
          pPlus2 := Pos('+', geom);
          if pPlus2 > 1 then
          begin
            xStr := Copy(geom, 1, pPlus2 - 1);
            yStr := Copy(geom, pPlus2 + 1, Length(geom));
            mw := StrToIntDef(wStr, 0);
            mh := StrToIntDef(hStr, 0);
            mx := StrToIntDef(xStr, 0);
            my := StrToIntDef(yStr, 0);
            if (mw > 0) and (mh > 0) then
            begin
              idx := Length(Monitors);
              SetLength(Monitors, idx + 1);
              Monitors[idx].X := mx;
              Monitors[idx].Y := my;
              Monitors[idx].W := mw;
              Monitors[idx].H := mh;
              Monitors[idx].Name := mName;
            end;
          end;
        end;
      end;
    end;
  finally
    tok.Free;
    sl.Free;
  end;

  if Length(Monitors) = 0 then
  begin
    SetLength(Monitors, 1);
    Monitors[0].X := 0;
    Monitors[0].Y := 0;
    Monitors[0].W := ScrW;
    Monitors[0].H := ScrH;
    Monitors[0].Name := 'default';
  end;
end;

function GetBarMonIdx: Integer;
begin
  if (BarDisplay >= 0) and (BarDisplay <= High(Monitors)) then
    Result := BarDisplay
  else
    Result := 0;
end;

function GetMonitorAt(x, y: Integer): Integer;
var
  i: Integer;
begin
  for i := 0 to High(Monitors) do
    if (x >= Monitors[i].X) and (x < Monitors[i].X + Monitors[i].W) and
       (y >= Monitors[i].Y) and (y < Monitors[i].Y + Monitors[i].H) then
      Exit(i);
  Result := 0;
end;

function GetActiveMonitor: Integer;
var
  attr: TXWindowAttributes;
  rootRet, childRet: TWindow;
  rx, ry, wx, wy: cint;
  maskRet: cuint;
begin
  if (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) and
     (not Frames[FocusedIdx].Minimized) and (Frames[FocusedIdx].Desktop = CurrentDesktop) then
  begin
    if XGetWindowAttributes(Dpy, Frames[FocusedIdx].FrameWin, @attr) <> 0 then
      Exit(GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2));
  end;
  if XQueryPointer(Dpy, Root, @rootRet, @childRet, @rx, @ry, @wx, @wy, @maskRet) then
    Exit(GetMonitorAt(rx, ry));
  Result := 0;
end;

procedure PositionTopBar;
var
  m: TMonitor;
begin
  if Length(Monitors) = 0 then Exit;
  m := Monitors[GetBarMonIdx];
  XMoveResizeWindow(Dpy, TopBarWin, m.X, m.Y, m.W, CharH);
  XRaiseWindow(Dpy, TopBarWin);
  RedrawTopBar;
  XFlush(Dpy);
end;

procedure MoveBarToNextDisplay;
begin
  DetectMonitors;
  if Length(Monitors) <= 1 then Exit;
  BarDisplay := (BarDisplay + 1) mod Length(Monitors);
  PositionTopBar;
  SaveBarDisplayConfig;
end;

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

procedure RaiseAlwaysOnTop;
// Keeps AlwaysOnTop windows (e.g. Picture-in-Picture) above normal windows, while keeping
// TopBarWin and open menus above everything.
var
  i: Integer;
begin
  for i := 0 to High(Frames) do
  begin
    if Frames[i].AlwaysOnTop and (not Frames[i].Minimized) and
       ((Frames[i].Desktop = CurrentDesktop) or Frames[i].Sticky) then
    begin
      if Frames[i].ShadowWin <> 0 then XRaiseWindow(Dpy, Frames[i].ShadowWin);
      if Frames[i].FrameWin <> 0 then XRaiseWindow(Dpy, Frames[i].FrameWin);
    end;
  end;
  if TopBarWin <> 0 then XRaiseWindow(Dpy, TopBarWin);
  if MenuOpen and (MainMenu.Win <> 0) then XRaiseWindow(Dpy, MainMenu.Win);
  if SubMenuOpen and (SubMenu.Win <> 0) then XRaiseWindow(Dpy, SubMenu.Win);
end;

procedure RestackWindows;
// Atomically restacks all visible windows on CurrentDesktop (top-to-bottom):
//   1) Open menus & TopBarWin
//   2) AlwaysOnTop (PiP) frames + shadows
//   3) Normal frames in MRU order: if a frame strictly overlaps a lower frame, its shadow
//      stays right below it (floating/cascade shadow); otherwise its shadow is deferred below
//      all frames so touching/tiled neighbors' borders and title bars are never covered.
type
  TRectItem = record
    Idx: Integer;
    X, Y, W, H: Integer;
  end;
var
  stack: array of TWindow;
  normList: array of TRectItem;
  used: array of Boolean;
  i, j, k, n, mIdx, tolX, tolY, dx, dy: Integer;
  attr: TXWindowAttributes;
  touchesRight, touchesBottom: Boolean;

  procedure PushWin(var arr: array of TWindow; var len: Integer; w: TWindow);
  begin
    // Unused helper placeholder; use SetLength directly below
  end;

  procedure AddStack(w: TWindow);
  var L: Integer;
  begin
    if w = 0 then Exit;
    L := Length(stack);
    SetLength(stack, L + 1);
    stack[L] := w;
  end;

  procedure TryAddNorm(idx: Integer);
  var L: Integer;
  begin
    if (idx < 0) or (idx > High(Frames)) then Exit;
    if used[idx] then Exit;
    if Frames[idx].Minimized or Frames[idx].AlwaysOnTop or Frames[idx].Sticky then Exit;
    if Frames[idx].Desktop <> CurrentDesktop then Exit;
    if XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr) = 0 then Exit;
    used[idx] := True;
    L := Length(normList);
    SetLength(normList, L + 1);
    normList[L].Idx := idx;
    normList[L].X := attr.x;
    normList[L].Y := attr.y;
    normList[L].W := attr.width;
    normList[L].H := attr.height;
  end;
begin
  SetLength(stack, 0);
  SetLength(normList, 0);
  SetLength(used, Length(Frames));
  for i := 0 to High(used) do used[i] := False;

  if SubMenuOpen then AddStack(SubMenu.Win);
  if MenuOpen then AddStack(MainMenu.Win);
  AddStack(TopBarWin);

  // AlwaysOnTop / Sticky (PiP) windows
  for i := 0 to High(Frames) do
    if Frames[i].AlwaysOnTop and (not Frames[i].Minimized) and
       ((Frames[i].Desktop = CurrentDesktop) or Frames[i].Sticky) then
    begin
      AddStack(Frames[i].FrameWin);
      AddStack(Frames[i].ShadowWin);
    end;

  // Normal windows in MRU order (FocusedIdx first)
  if (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) then
    TryAddNorm(FocusedIdx);
  for i := 0 to High(MRU) do
  begin
    mIdx := FindByClient(MRU[i]);
    if mIdx >= 0 then TryAddNorm(mIdx);
  end;
  for i := 0 to High(Frames) do
    TryAddNorm(i);

  tolX := CharW div 2;
  tolY := CharH div 2;
  n := Length(normList);
  for i := 0 to n - 1 do
  begin
    j := normList[i].Idx;
    touchesRight := False;
    touchesBottom := False;
    for k := 0 to n - 1 do
    begin
      if k = i then Continue;
      if (Abs(normList[k].X - (normList[i].X + normList[i].W)) <= tolX) and
         (normList[k].Y < normList[i].Y + normList[i].H - tolY) and
         (normList[k].Y + normList[k].H > normList[i].Y + tolY) then
        touchesRight := True;
      if (Abs(normList[k].Y - (normList[i].Y + normList[i].H)) <= tolY) and
         (normList[k].X < normList[i].X + normList[i].W - tolX) and
         (normList[k].X + normList[k].W > normList[i].X + tolX) then
        touchesBottom := True;
    end;
    if touchesRight then dx := 0 else dx := CharW;
    if touchesBottom then dy := 0 else dy := CharH;
    if Frames[j].ShadowWin <> 0 then
      XMoveWindow(Dpy, Frames[j].ShadowWin, normList[i].X + dx, normList[i].Y + dy);
    AddStack(Frames[j].FrameWin);
    AddStack(Frames[j].ShadowWin);
  end;

  // Keep minimized desktop tiles below all frames and shadows
  for i := 0 to High(Frames) do
    if Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and (Frames[i].TileWin <> 0) then
      AddStack(Frames[i].TileWin);

  if Length(stack) > 0 then
  begin
    XRaiseWindow(Dpy, stack[0]);
    XRestackWindows(Dpy, @stack[0], Length(stack));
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
    XSetInputFocus(Dpy, Frames[idx].Client, RevertToPointerRoot, CurrentTime);
    RedrawFrame(idx);
    UpdateMRU(Frames[idx].Client);
    if (Frames[idx].Desktop >= 1) and (Frames[idx].Desktop <= 9) then
      DesktopLastFocused[Frames[idx].Desktop] := Frames[idx].Client;
    if not Frames[idx].Fullscreen then
      RestackWindows;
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
  DesktopUrgent[dest] := False;

  CloseMenus;

  // Unmap windows and tiles from the old desktop (keep Sticky windows visible)
  for i := 0 to High(Frames) do
  begin
    if Frames[i].Sticky then
      Frames[i].Desktop := dest
    else if Frames[i].Desktop = oldDesk then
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

  // Focus the window that was last focused on the target desktop, falling back to MRU
  targetFocus := -1;
  if (CurrentDesktop >= 1) and (CurrentDesktop <= 8) and (DesktopLastFocused[CurrentDesktop] <> 0) then
  begin
    idx := FindByClient(DesktopLastFocused[CurrentDesktop]);
    if (idx >= 0) and (Frames[idx].Desktop = CurrentDesktop) and not Frames[idx].Minimized then
      targetFocus := idx;
  end;

  if targetFocus < 0 then
  begin
    for i := 0 to High(MRU) do
    begin
      idx := FindByClient(MRU[i]);
      if (idx >= 0) and (Frames[idx].Desktop = CurrentDesktop) and not Frames[idx].Minimized then
      begin
        targetFocus := idx;
        Break;
      end;
    end;
  end;

  if targetFocus >= 0 then
    FocusFrame(targetFocus)
  else
  begin
    FocusedIdx := -1;
    XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
  end;

  DetectMonitors;
  PositionTopBar;
end;


procedure CycleFocus;
// Cycles window focus forward (Alt+Tab) across non-minimized windows on the current desktop only.
var
  i, nextIdx: Integer;
begin
  if Length(Frames) = 0 then Exit;
  for i := 1 to Length(Frames) do
  begin
    nextIdx := (FocusedIdx + i) mod Length(Frames);
    if (nextIdx >= 0) and (nextIdx <= High(Frames)) and
       (Frames[nextIdx].Desktop = CurrentDesktop) and
       (not Frames[nextIdx].Minimized) then
    begin
      FocusFrame(nextIdx);
      Exit;
    end;
  end;
end;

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
      if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and
       (not Frames[i].AlwaysOnTop) and (not Frames[i].Sticky) then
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
    if (i = FocusedIdx) or Frames[i].Minimized or (Frames[i].Desktop <> CurrentDesktop) or
       Frames[i].AlwaysOnTop or Frames[i].Sticky then Continue;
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
  if Frames[idx].Fullscreen then
  begin
    rx := 0;
    ry := 0;
  end
  else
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

procedure SwapWindowGeometry(idx1, idx2: Integer);
// Swaps the position and size of two windows on the screen while keeping idx1 focused.
var
  attr1, attr2: TXWindowAttributes;
begin
  if (idx1 < 0) or (idx1 > High(Frames)) or (idx2 < 0) or (idx2 > High(Frames)) or (idx1 = idx2) then Exit;
  if XGetWindowAttributes(Dpy, Frames[idx1].FrameWin, @attr1) = 0 then Exit;
  if XGetWindowAttributes(Dpy, Frames[idx2].FrameWin, @attr2) = 0 then Exit;

  // Move and resize frame 1 to position/size 2
  XMoveWindow(Dpy, Frames[idx1].FrameWin, attr2.x, attr2.y);
  XMoveWindow(Dpy, Frames[idx1].ShadowWin, attr2.x + CharW, attr2.y + CharH);
  ResizeFrame(idx1, attr2.width, attr2.height);

  // Move and resize frame 2 to position/size 1
  XMoveWindow(Dpy, Frames[idx2].FrameWin, attr1.x, attr1.y);
  XMoveWindow(Dpy, Frames[idx2].ShadowWin, attr1.x + CharW, attr1.y + CharH);
  ResizeFrame(idx2, attr1.width, attr1.height);

  // Keep focus and restack properly on idx1
  FocusFrame(idx1);
end;

procedure SwapDirectionalWindow(dir: TNavDirection);
// Swaps positions with the closest window in the given direction (Win+Shift+Arrow).
// Uses directional corner proximity and swaps positions while keeping the focused window focused.
var
  curX, curY, i, bestIdx: Integer;
  targetX, targetY, dx, dy: Integer;
  distSq, bestDist: Int64;
  attr: TXWindowAttributes;
  eligible: Boolean;
begin
  if (FocusedIdx < 0) or (FocusedIdx > High(Frames)) or Frames[FocusedIdx].Minimized or (Frames[FocusedIdx].Desktop <> CurrentDesktop) then Exit;
  if XGetWindowAttributes(Dpy, Frames[FocusedIdx].FrameWin, @attr) = 0 then Exit;
  curX := attr.x;
  curY := attr.y;

  bestIdx := -1;
  bestDist := High(Int64);

  for i := 0 to High(Frames) do
  begin
    if (i = FocusedIdx) or Frames[i].Minimized or (Frames[i].Desktop <> CurrentDesktop) or
       Frames[i].AlwaysOnTop or Frames[i].Sticky then Continue;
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
    SwapWindowGeometry(FocusedIdx, bestIdx);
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
  RecordSingleSnap(idx);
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
  RecordSingleSnap(idx);
end;

procedure ToggleMaximize(idx: Integer);
// Toggles a window between its user-set floating geometry and maximized full-workspace dimensions on its monitor.
// Preserves saved position and size so they can be accurately restored.
var
  attr: TXWindowAttributes;
  mIdx, topY: Integer;
  M: TMonitor;
begin
  if not Frames[idx].Maximized then
  begin
    XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr);
    Frames[idx].SavedX := attr.x;
    Frames[idx].SavedY := attr.y;
    Frames[idx].SavedW := attr.width;
    Frames[idx].SavedH := attr.height;
    mIdx := GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2);
    M := Monitors[mIdx];
    topY := M.Y;
    if mIdx = GetBarMonIdx then topY := M.Y + CharH;
    XMoveWindow(Dpy, Frames[idx].FrameWin, M.X, topY);
    XMoveWindow(Dpy, Frames[idx].ShadowWin, M.X + CharW, topY + CharH);
    ResizeFrame(idx, M.W, M.Y + M.H - topY);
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
  RecordSingleSnap(idx);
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

procedure SetFullscreen(idx: Integer; enable: Boolean);
// Toggles EWMH _NET_WM_STATE_FULLSCREEN for a client window, covering its monitor including TopBarWin.
var
  attr: TXWindowAttributes;
  mIdx: Integer;
  M: TMonitor;
begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  if enable and (not Frames[idx].Fullscreen) then
  begin
    if XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr) <> 0 then
    begin
      Frames[idx].FsSavedX := attr.x;
      Frames[idx].FsSavedY := attr.y;
      Frames[idx].FsSavedW := attr.width;
      Frames[idx].FsSavedH := attr.height;
      mIdx := GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2);
    end
    else
    begin
      Frames[idx].FsSavedX := 20;
      Frames[idx].FsSavedY := CharH + 10;
      Frames[idx].FsSavedW := 640;
      Frames[idx].FsSavedH := 480;
      mIdx := 0;
    end;
    M := Monitors[mIdx];
    Frames[idx].Fullscreen := True;
    XUnmapWindow(Dpy, Frames[idx].ShadowWin);
    XMoveResizeWindow(Dpy, Frames[idx].FrameWin, M.X, M.Y, M.W, M.H);
    XMoveResizeWindow(Dpy, Frames[idx].Client, 0, 0, M.W, M.H);
    XRaiseWindow(Dpy, Frames[idx].FrameWin);
    XChangeProperty(Dpy, Frames[idx].Client, NetWmStateAtom, 4 {XA_ATOM}, 32,
      PropModeReplace, @NetWmStateFullscreenAtom, 1);
    SendConfigureNotify(idx);
  end
  else if (not enable) and Frames[idx].Fullscreen then
  begin
    Frames[idx].Fullscreen := False;
    XMoveWindow(Dpy, Frames[idx].Client, BORDER_SIDE, TitleH);
    XMoveWindow(Dpy, Frames[idx].FrameWin, Frames[idx].FsSavedX, Frames[idx].FsSavedY);
    XMoveWindow(Dpy, Frames[idx].ShadowWin, Frames[idx].FsSavedX + CharW, Frames[idx].FsSavedY + CharH);
    XMapWindow(Dpy, Frames[idx].ShadowWin);
    ResizeFrame(idx, Frames[idx].FsSavedW, Frames[idx].FsSavedH);
    XDeleteProperty(Dpy, Frames[idx].Client, NetWmStateAtom);
    FocusFrame(idx);
  end;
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
  ResetWinHistory(idx);

  // Switch to destination desktop (which maps and focuses windows on that desktop)
  SwitchDesktop(dest);

  // Ensure moved window is focused on the new desktop
  FocusFrame(idx);
end;

procedure DoCascade;
// Cascades all non-minimized windows on the active monitor with stepped offsets, matching classic Borland Turbo Pascal.
// Toggles between cascaded positions and restored original geometry when invoked consecutively.
var
  openIdx: array of Integer;
  i, k, count, stepX, stepY, maxStep, w, h, x, y, mIdx, topY, availH: Integer;
  attr: TXWindowAttributes;
  M: TMonitor;
begin
  mIdx := GetActiveMonitor;
  M := Monitors[mIdx];
  topY := M.Y;
  if mIdx = GetBarMonIdx then topY := M.Y + CharH;
  availH := (M.Y + M.H) - topY;

  SetLength(openIdx, 0);
  for i := 0 to High(Frames) do
    if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and
       (not Frames[i].AlwaysOnTop) and (not Frames[i].Sticky) then
    begin
      if (XGetWindowAttributes(Dpy, Frames[i].FrameWin, @attr) <> 0) and
         (GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2) = mIdx) then
      begin
        SetLength(openIdx, Length(openIdx) + 1);
        openIdx[High(openIdx)] := i;
      end;
    end;

  count := Length(openIdx);
  if count = 0 then Exit;

  // Save current geometry before cascading
  for k := 0 to count - 1 do
  begin
    i := openIdx[k];
    if XGetWindowAttributes(Dpy, Frames[i].FrameWin, @attr) <> 0 then
    begin
      Frames[i].TileSavedX := attr.x;
      Frames[i].TileSavedY := attr.y;
      Frames[i].TileSavedW := attr.width;
      Frames[i].TileSavedH := attr.height;
      Frames[i].RestoreSaved := True;
    end;
  end;

  stepX := CharW * 3;
  stepY := CharH + 2;
  if stepX < 24 then stepX := 24;
  if stepY < 22 then stepY := 22;

  maxStep := count - 1;
  if maxStep > 8 then maxStep := 8;

  w := M.W - maxStep * stepX;
  h := availH - maxStep * stepY;
  if w < 240 then w := 240;
  if h < 160 then h := 160;

  for k := 0 to count - 1 do
  begin
    i := openIdx[k];
    Frames[i].Maximized := False;
    x := M.X + (k mod 9) * stepX;
    y := topY + (k mod 9) * stepY;
    if x + w > M.X + M.W then x := M.X + M.W - w;
    if y + h > M.Y + M.H then y := M.Y + M.H - h;
    if x < M.X then x := M.X;
    if y < topY then y := topY;

    XMoveWindow(Dpy, Frames[i].FrameWin, x, y);
    XMoveWindow(Dpy, Frames[i].ShadowWin, x + CharW, y + CharH);
    ResizeFrame(i, w, h);
    XRaiseWindow(Dpy, Frames[i].ShadowWin);
    XRaiseWindow(Dpy, Frames[i].FrameWin);
  end;
  FocusFrame(openIdx[count - 1]);
  Inc(UndoSeq);
  for i := 0 to High(Frames) do
    if Frames[i].Desktop = CurrentDesktop then
      RecordWinSnap(i, UndoSeq);
end;

procedure DoTile;
// Tiles up to the 4 most recently used windows on the active monitor (1=maximize, 2=split, 3=2 up 1 below, 4=2x2 grid).
// Toggles between tiled layout and restored original geometry when invoked consecutively.
var
  targets: array of Integer;
  i, j, count, topY, availH, halfW, halfH, thirdW, quarterW, mIdx: Integer;
  found: Boolean;
  attr: TXWindowAttributes;
  M: TMonitor;
begin
  mIdx := GetActiveMonitor;
  M := Monitors[mIdx];
  topY := M.Y;
  if mIdx = GetBarMonIdx then topY := M.Y + CharH;
  availH := (M.Y + M.H) - topY;

  SetLength(targets, 0);
  for i := 0 to High(MRU) do
  begin
    j := FindByClient(MRU[i]);
    if (j >= 0) and not Frames[j].Minimized and (Frames[j].Desktop = CurrentDesktop) and
       (not Frames[j].AlwaysOnTop) and (not Frames[j].Sticky) and
       (XGetWindowAttributes(Dpy, Frames[j].FrameWin, @attr) <> 0) and
       (GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2) = mIdx) then
    begin
      found := False;
      for count := 0 to High(targets) do
        if targets[count] = j then begin found := True; Break; end;
      if not found then
      begin
        SetLength(targets, Length(targets) + 1);
        targets[High(targets)] := j;
        if Length(targets) = 8 then Break;
      end;
    end;
  end;
  if Length(targets) < 8 then
  begin
    for i := High(Frames) downto 0 do
    begin
      if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and
         (not Frames[i].AlwaysOnTop) and (not Frames[i].Sticky) and
         (XGetWindowAttributes(Dpy, Frames[i].FrameWin, @attr) <> 0) and
         (GetMonitorAt(attr.x + attr.width div 2, attr.y + attr.height div 2) = mIdx) then
      begin
        found := False;
        for count := 0 to High(targets) do
          if targets[count] = i then begin found := True; Break; end;
        if not found then
        begin
          SetLength(targets, Length(targets) + 1);
          targets[High(targets)] := i;
          if Length(targets) = 8 then Break;
        end;
      end;
    end;
  end;

  count := Length(targets);
  if count = 0 then Exit;

  for i := 0 to count - 1 do
  begin
    j := targets[i];
    if XGetWindowAttributes(Dpy, Frames[j].FrameWin, @attr) <> 0 then
    begin
      Frames[j].TileSavedX := attr.x;
      Frames[j].TileSavedY := attr.y;
      Frames[j].TileSavedW := attr.width;
      Frames[j].TileSavedH := attr.height;
      Frames[j].RestoreSaved := True;
    end;
  end;

  halfW := ((M.W div 2) div CharW) * CharW;
  halfH := ((availH div 2) div CharH) * CharH;
  thirdW := ((M.W div 3) div CharW) * CharW;
  quarterW := ((M.W div 4) div CharW) * CharW;

  case count of
    1:
      begin
        Frames[targets[0]].SavedX := Frames[targets[0]].TileSavedX;
        Frames[targets[0]].SavedY := Frames[targets[0]].TileSavedY;
        Frames[targets[0]].SavedW := Frames[targets[0]].TileSavedW;
        Frames[targets[0]].SavedH := Frames[targets[0]].TileSavedH;
        Frames[targets[0]].Maximized := True;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], M.W, availH);
        FocusFrame(targets[0]);
      end;
    2:
      begin
        for i := 0 to 1 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, availH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], M.W - halfW, availH);
        FocusFrame(targets[0]);
      end;
    3:
      begin
        for i := 0 to 2 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], M.W - halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], M.W, availH - halfH);
        FocusFrame(targets[0]);
      end;
    4:
      begin
        for i := 0 to 3 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], M.W - halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], halfW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, M.X + halfW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, M.X + halfW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[3], M.W - halfW, availH - halfH);
        FocusFrame(targets[0]);
      end;
    5:
      begin
        for i := 0 to 4 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], thirdW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + thirdW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + thirdW + CharW, topY + CharH);
        ResizeFrame(targets[1], thirdW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X + thirdW * 2, topY);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + thirdW * 2 + CharW, topY + CharH);
        ResizeFrame(targets[2], M.W - thirdW * 2, halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[3], halfW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[4]].FrameWin, M.X + halfW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[4]].ShadowWin, M.X + halfW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[4], M.W - halfW, availH - halfH);
        FocusFrame(targets[0]);
      end;
    6:
      begin
        for i := 0 to 5 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], thirdW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + thirdW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + thirdW + CharW, topY + CharH);
        ResizeFrame(targets[1], thirdW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X + thirdW * 2, topY);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + thirdW * 2 + CharW, topY + CharH);
        ResizeFrame(targets[2], M.W - thirdW * 2, halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[3], thirdW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[4]].FrameWin, M.X + thirdW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[4]].ShadowWin, M.X + thirdW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[4], thirdW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[5]].FrameWin, M.X + thirdW * 2, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[5]].ShadowWin, M.X + thirdW * 2 + CharW, topY + halfH + CharH);
        ResizeFrame(targets[5], M.W - thirdW * 2, availH - halfH);
        FocusFrame(targets[0]);
      end;
    7:
      begin
        for i := 0 to 6 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + quarterW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + quarterW + CharW, topY + CharH);
        ResizeFrame(targets[1], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X + quarterW * 2, topY);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + quarterW * 2 + CharW, topY + CharH);
        ResizeFrame(targets[2], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, M.X + quarterW * 3, topY);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, M.X + quarterW * 3 + CharW, topY + CharH);
        ResizeFrame(targets[3], M.W - quarterW * 3, halfH);
        XMoveWindow(Dpy, Frames[targets[4]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[4]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[4], thirdW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[5]].FrameWin, M.X + thirdW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[5]].ShadowWin, M.X + thirdW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[5], thirdW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[6]].FrameWin, M.X + thirdW * 2, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[6]].ShadowWin, M.X + thirdW * 2 + CharW, topY + halfH + CharH);
        ResizeFrame(targets[6], M.W - thirdW * 2, availH - halfH);
        FocusFrame(targets[0]);
      end;
    8:
      begin
        for i := 0 to 7 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, M.X, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, M.X + CharW, topY + CharH);
        ResizeFrame(targets[0], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, M.X + quarterW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, M.X + quarterW + CharW, topY + CharH);
        ResizeFrame(targets[1], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, M.X + quarterW * 2, topY);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, M.X + quarterW * 2 + CharW, topY + CharH);
        ResizeFrame(targets[2], quarterW, halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, M.X + quarterW * 3, topY);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, M.X + quarterW * 3 + CharW, topY + CharH);
        ResizeFrame(targets[3], M.W - quarterW * 3, halfH);
        XMoveWindow(Dpy, Frames[targets[4]].FrameWin, M.X, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[4]].ShadowWin, M.X + CharW, topY + halfH + CharH);
        ResizeFrame(targets[4], quarterW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[5]].FrameWin, M.X + quarterW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[5]].ShadowWin, M.X + quarterW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[5], quarterW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[6]].FrameWin, M.X + quarterW * 2, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[6]].ShadowWin, M.X + quarterW * 2 + CharW, topY + halfH + CharH);
        ResizeFrame(targets[6], quarterW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[7]].FrameWin, M.X + quarterW * 3, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[7]].ShadowWin, M.X + quarterW * 3 + CharW, topY + halfH + CharH);
        ResizeFrame(targets[7], M.W - quarterW * 3, availH - halfH);
        FocusFrame(targets[0]);
      end;
  end;
  Inc(UndoSeq);
  for i := 0 to High(Frames) do
    if Frames[i].Desktop = CurrentDesktop then
      RecordWinSnap(i, UndoSeq);
end;

procedure GrowFocusedWindow;
// Expands the focused window in all available directions until hitting monitor edges
// or neighboring window frames (useful for filling holes after closing a tiled window).
var
  fa, oa: TXWindowAttributes;
  mIdx, topY, i: Integer;
  M: TMonitor;
  newL, newR, newT, newB, newW, newH: Integer;
begin
  if (FocusedIdx < 0) or (FocusedIdx > High(Frames)) then Exit;
  if Frames[FocusedIdx].Minimized or Frames[FocusedIdx].Fullscreen or
     Frames[FocusedIdx].AlwaysOnTop or Frames[FocusedIdx].Sticky then Exit;
  if XGetWindowAttributes(Dpy, Frames[FocusedIdx].FrameWin, @fa) = 0 then Exit;

  mIdx := GetMonitorAt(fa.x + fa.width div 2, fa.y + fa.height div 2);
  if (mIdx < 0) or (mIdx >= Length(Monitors)) then mIdx := 0;
  if Length(Monitors) > 0 then
    M := Monitors[mIdx]
  else
  begin
    M.X := 0; M.Y := 0; M.W := ScrW; M.H := ScrH;
  end;
  if mIdx = GetBarMonIdx then topY := M.Y + CharH else topY := M.Y;

  newL := M.X;
  newR := M.X + M.W;
  newT := topY;
  newB := M.Y + M.H;

  // Pass 1: expand horizontally against vertically-overlapping neighbors
  for i := 0 to High(Frames) do
  begin
    if (i = FocusedIdx) or Frames[i].Minimized or (Frames[i].Desktop <> CurrentDesktop) or
       Frames[i].AlwaysOnTop or Frames[i].Sticky then Continue;
    if XGetWindowAttributes(Dpy, Frames[i].FrameWin, @oa) = 0 then Continue;
    if (oa.y < fa.y + fa.height) and (oa.y + oa.height > fa.y) then
    begin
      if (oa.x + oa.width <= fa.x) and (oa.x + oa.width > newL) then
        newL := oa.x + oa.width;
      if (oa.x >= fa.x + fa.width) and (oa.x < newR) then
        newR := oa.x;
    end;
  end;

  // Pass 2: expand vertically against neighbors overlapping the new horizontal span
  for i := 0 to High(Frames) do
  begin
    if (i = FocusedIdx) or Frames[i].Minimized or (Frames[i].Desktop <> CurrentDesktop) or
       Frames[i].AlwaysOnTop or Frames[i].Sticky then Continue;
    if XGetWindowAttributes(Dpy, Frames[i].FrameWin, @oa) = 0 then Continue;
    if (oa.x < newR) and (oa.x + oa.width > newL) then
    begin
      if (oa.y + oa.height <= fa.y) and (oa.y + oa.height > newT) then
        newT := oa.y + oa.height;
      if (oa.y >= fa.y + fa.height) and (oa.y < newB) then
        newB := oa.y;
    end;
  end;

  // Touch neighboring frames and monitor edges with 0 px gap
  newW := newR - newL;
  newH := newB - newT;
  if newW < 120 then newW := 120;
  if newH < 80 then newH := 80;

  Frames[FocusedIdx].Maximized := False;
  XMoveResizeWindow(Dpy, Frames[FocusedIdx].ShadowWin, newL + CharW, newT + CharH, newW, newH);
  XMoveResizeWindow(Dpy, Frames[FocusedIdx].FrameWin, newL, newT, newW, newH);
  XResizeWindow(Dpy, Frames[FocusedIdx].Client, newW - BORDER_SIDE * 2, newH - TitleH - BORDER_BOTTOM);
  RedrawFrame(FocusedIdx);
  SendConfigureNotify(FocusedIdx);
  RestackWindows;
end;

function GetWindowPID(win: TWindow): LongInt;
var
  pidAtom, actualType: TAtom;
  actualFormat: cint;
  nItems, bytesAfter: culong;
  prop: PByte;
begin
  Result := 0;
  pidAtom := XInternAtom(Dpy, '_NET_WM_PID', False);
  if pidAtom = None then Exit;
  prop := nil;
  if (XGetWindowProperty(Dpy, win, pidAtom, 0, 1, False, AnyPropertyType,
      @actualType, @actualFormat, @nItems, @bytesAfter, @prop) = Success) and
     (nItems > 0) and (prop <> nil) then
  begin
    Result := LongInt(Pculong(prop)^);
    XFree(prop);
  end;
end;

procedure TerminateSystrayApps;
var
  i: Integer;
  pid: LongInt;
  xPids, wmPid, cmd: string;
begin
  xPids := '';
  for i := 0 to High(TrayIcons) do
  begin
    pid := GetWindowPID(TrayIcons[i]);
    if pid > 0 then
    begin
      if xPids <> '' then xPids := xPids + ' ';
      xPids := xPids + IntToStr(pid);
    end;
  end;
  wmPid := IntToStr(fpGetPid);
  cmd :=
    'PIDS="' + xPids + '"; ' +
    'if command -v dbus-send >/dev/null 2>&1; then ' +
      'for bus in $(dbus-send --session --print-reply=literal ' +
        '--dest=org.kde.StatusNotifierWatcher /StatusNotifierWatcher ' +
        'org.freedesktop.DBus.Properties.Get ' +
        'string:org.kde.StatusNotifierWatcher string:RegisteredStatusNotifierItems 2>/dev/null ' +
        '| tr " \t\r\n" "\n" | sed -n "s|^\([^/][^/]*\)/.*|\1|p" | sort -u); do ' +
        'p=$(dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus ' +
          '/org/freedesktop/DBus org.freedesktop.DBus.GetConnectionUnixProcessID ' +
          'string:"$bus" 2>/dev/null | awk "{print \$NF}"); ' +
        '[ -n "$p" ] && PIDS="$PIDS $p"; ' +
      'done; ' +
    'fi; ' +
    'ROOTS=""; ' +
    'for p in $(printf "%s\n" $PIDS | sort -u); do ' +
      '[ -z "$p" ] && continue; ' +
      'cur="$p"; ' +
      'while [ "$cur" -gt 1 ] 2>/dev/null; do ' +
        'pp=$(ps -o ppid= -p "$cur" 2>/dev/null | tr -d " "); ' +
        '[ -z "$pp" ] || [ "$pp" -le 1 ] || [ "$pp" = "' + wmPid + '" ] && break; ' +
        'comm=$(ps -o comm= -p "$pp" 2>/dev/null | tr -d " "); ' +
        'case "$comm" in ' +
          'systemd|init|pacalwm|sddm-helper|lightdm|gdm-session-worker|xinit|startx|dbus-daemon|sh|bash|zsh|fish|dash|tmux|screen|snixembed) break ;; ' +
        'esac; ' +
        'cur="$pp"; ' +
      'done; ' +
      'ccomm=$(ps -o comm= -p "$cur" 2>/dev/null | tr -d " "); ' +
      'if [ -n "$cur" ] && [ "$cur" -gt 1 ] && [ "$cur" != "' + wmPid + '" ] && [ "$ccomm" != "snixembed" ]; then ' +
        'ROOTS="$ROOTS $cur"; ' +
      'fi; ' +
    'done; ' +
    'for rp in $(printf "%s\n" $ROOTS | sort -u); do ' +
      'kill -TERM "$rp" 2>/dev/null; ' +
    'done';
  SpawnCmd(cmd);
end;

procedure ShutdownWM;
// Initiates graceful shutdown: sends WM_DELETE_WINDOW to all open windows so they can prompt to save changes.
// Exits immediately if no windows are open; otherwise the main event loop waits up to 30s before force-killing stuck clients.
var
  i: Integer;
begin
  if Length(Frames) = 0 then
  begin
    XSync(Dpy, False);
    Halt(0);
  end;
  if ShuttingDown then Exit;
  ShuttingDown := True;
  ShutdownStartTime := Now;
  TerminateSystrayApps;
  for i := 0 to High(Frames) do
    CloseFrame(i);
  XFlush(Dpy);
end;

function MakeGeomSnap(idx: Integer; seq: Int64): TGeomSnap;
var
  attr: TXWindowAttributes;
begin
  Result.Seq := seq;
  Result.Minimized := Frames[idx].Minimized;
  Result.Maximized := Frames[idx].Maximized;
  if Frames[idx].Minimized then
  begin
    Result.X := Frames[idx].SavedX;
    Result.Y := Frames[idx].SavedY;
    Result.W := Frames[idx].SavedW;
    Result.H := Frames[idx].SavedH;
  end
  else if XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr) <> 0 then
  begin
    Result.X := attr.x;
    Result.Y := attr.y;
    Result.W := attr.width;
    Result.H := attr.height;
  end
  else
  begin
    Result.X := Frames[idx].SavedX;
    Result.Y := Frames[idx].SavedY;
    Result.W := Frames[idx].SavedW;
    Result.H := Frames[idx].SavedH;
  end;
end;

procedure SaveZOrderSnap(seq: Int64; desk: Integer);
var
  i, idx, len: Integer;
begin
  idx := -1;
  for i := 0 to High(ZOrderHist) do
    if (ZOrderHist[i].Seq = seq) and (ZOrderHist[i].Desktop = desk) then
    begin
      idx := i;
      Break;
    end;
  if idx < 0 then
  begin
    len := Length(ZOrderHist);
    if len >= 100 then
    begin
      for i := 0 to len - 2 do
        ZOrderHist[i] := ZOrderHist[i + 1];
      idx := len - 1;
    end
    else
    begin
      SetLength(ZOrderHist, len + 1);
      idx := len;
    end;
  end;
  ZOrderHist[idx].Seq := seq;
  ZOrderHist[idx].Desktop := desk;
  SetLength(ZOrderHist[idx].Order, Length(MRU));
  for i := 0 to High(MRU) do
    ZOrderHist[idx].Order[i] := MRU[i];
end;

procedure RestoreZOrderSnap(seq: Int64; desk: Integer);
var
  i, j, bestIdx, fIdx: Integer;
  bestSeq: Int64;
  newMRU: array of TWindow;
  seen: Boolean;
begin
  bestIdx := -1;
  bestSeq := -1;
  for i := 0 to High(ZOrderHist) do
    if (ZOrderHist[i].Desktop = desk) and (ZOrderHist[i].Seq <= seq) and (ZOrderHist[i].Seq >= bestSeq) then
    begin
      bestSeq := ZOrderHist[i].Seq;
      bestIdx := i;
    end;
  if bestIdx < 0 then Exit;

  SetLength(newMRU, 0);
  for i := 0 to High(ZOrderHist[bestIdx].Order) do
  begin
    fIdx := FindByClient(ZOrderHist[bestIdx].Order[i]);
    if fIdx >= 0 then
    begin
      SetLength(newMRU, Length(newMRU) + 1);
      newMRU[High(newMRU)] := ZOrderHist[bestIdx].Order[i];
    end;
  end;
  for i := 0 to High(MRU) do
  begin
    if FindByClient(MRU[i]) < 0 then Continue;
    seen := False;
    for j := 0 to High(newMRU) do
      if newMRU[j] = MRU[i] then begin seen := True; Break; end;
    if not seen then
    begin
      SetLength(newMRU, Length(newMRU) + 1);
      newMRU[High(newMRU)] := MRU[i];
    end;
  end;
  MRU := newMRU;

  for i := 0 to High(MRU) do
  begin
    fIdx := FindByClient(MRU[i]);
    if (fIdx >= 0) and (Frames[fIdx].Desktop = CurrentDesktop) and (not Frames[fIdx].Minimized) then
    begin
      FocusedIdx := fIdx;
      Break;
    end;
  end;
  if (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) then
    XSetInputFocus(Dpy, Frames[FocusedIdx].Client, RevertToPointerRoot, CurrentTime);
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (not Frames[i].Minimized) then
      RedrawFrame(i);
end;

procedure ResetWinHistory(idx: Integer);
begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  SetLength(Frames[idx].Hist, 1);
  Frames[idx].Hist[0] := MakeGeomSnap(idx, 0);
  Frames[idx].HistPos := 0;
  SaveZOrderSnap(0, CurrentDesktop);
end;

procedure RecordWinSnap(idx: Integer; seq: Int64);
var
  s, cur: TGeomSnap;
  i, len: Integer;
begin
  if InUndoRedo or (idx < 0) or (idx > High(Frames)) then Exit;
  if Length(Frames[idx].Hist) = 0 then
  begin
    ResetWinHistory(idx);
    Exit;
  end;
  s := MakeGeomSnap(idx, seq);
  cur := Frames[idx].Hist[Frames[idx].HistPos];
  if (s.X = cur.X) and (s.Y = cur.Y) and (s.W = cur.W) and (s.H = cur.H) and
     (s.Minimized = cur.Minimized) and (s.Maximized = cur.Maximized) then
    Exit;
  SetLength(Frames[idx].Hist, Frames[idx].HistPos + 2);
  Frames[idx].Hist[Frames[idx].HistPos + 1] := s;
  len := Length(Frames[idx].Hist);
  if len > 100 then
  begin
    for i := 0 to len - 2 do
      Frames[idx].Hist[i] := Frames[idx].Hist[i + 1];
    SetLength(Frames[idx].Hist, 100);
  end;
  Frames[idx].HistPos := High(Frames[idx].Hist);
  SaveZOrderSnap(seq, CurrentDesktop);
end;

procedure RecordSingleSnap(idx: Integer);
begin
  if InUndoRedo then Exit;
  Inc(UndoSeq);
  RecordWinSnap(idx, UndoSeq);
end;

procedure ApplyGeomSnap(idx: Integer; const s: TGeomSnap);
begin
  if (idx < 0) or (idx > High(Frames)) then Exit;
  InUndoRedo := True;
  try
    if s.Minimized and (not Frames[idx].Minimized) then
      MinimizeFrame(idx)
    else if (not s.Minimized) and Frames[idx].Minimized then
      RestoreFrame(idx);

    Frames[idx].Maximized := s.Maximized;
    if not Frames[idx].Minimized then
    begin
      if (s.W < 40) or (s.H < 40) then Exit;
      XMoveResizeWindow(Dpy, Frames[idx].FrameWin, s.X, s.Y, s.W, s.H);
      XMoveResizeWindow(Dpy, Frames[idx].ShadowWin, s.X + CharW, s.Y + CharH, s.W, s.H);
      ResizeFrame(idx, s.W, s.H);
      RedrawFrame(idx);
    end;
  finally
    InUndoRedo := False;
  end;
end;

procedure DoSingleUndo;
begin
  if (FocusedIdx < 0) or (FocusedIdx > High(Frames)) then Exit;
  if Frames[FocusedIdx].HistPos <= 0 then Exit;
  Dec(Frames[FocusedIdx].HistPos);
  ApplyGeomSnap(FocusedIdx, Frames[FocusedIdx].Hist[Frames[FocusedIdx].HistPos]);
  RestackWindows;
end;

procedure DoSingleRedo;
begin
  if (FocusedIdx < 0) or (FocusedIdx > High(Frames)) then Exit;
  if Frames[FocusedIdx].HistPos >= High(Frames[FocusedIdx].Hist) then Exit;
  Inc(Frames[FocusedIdx].HistPos);
  ApplyGeomSnap(FocusedIdx, Frames[FocusedIdx].Hist[Frames[FocusedIdx].HistPos]);
  RestackWindows;
end;

procedure DoGlobalUndo;
var
  i: Integer;
  maxSeq, targetSeq: Int64;
begin
  maxSeq := -1;
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (Frames[i].HistPos > 0) then
      if Frames[i].Hist[Frames[i].HistPos].Seq > maxSeq then
        maxSeq := Frames[i].Hist[Frames[i].HistPos].Seq;
  if maxSeq < 0 then Exit;
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (Frames[i].HistPos > 0) and
       (Frames[i].Hist[Frames[i].HistPos].Seq = maxSeq) then
    begin
      Dec(Frames[i].HistPos);
      ApplyGeomSnap(i, Frames[i].Hist[Frames[i].HistPos]);
    end;
  targetSeq := 0;
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (Frames[i].HistPos >= 0) and
       (Frames[i].Hist[Frames[i].HistPos].Seq > targetSeq) then
      targetSeq := Frames[i].Hist[Frames[i].HistPos].Seq;
  RestoreZOrderSnap(targetSeq, CurrentDesktop);
  LayoutTiles;
  RestackWindows;
end;

procedure DoGlobalRedo;
var
  i: Integer;
  minSeq: Int64;
begin
  minSeq := High(Int64);
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (Frames[i].HistPos < High(Frames[i].Hist)) then
      if Frames[i].Hist[Frames[i].HistPos + 1].Seq < minSeq then
        minSeq := Frames[i].Hist[Frames[i].HistPos + 1].Seq;
  if minSeq = High(Int64) then Exit;
  for i := 0 to High(Frames) do
    if (Frames[i].Desktop = CurrentDesktop) and (Frames[i].HistPos < High(Frames[i].Hist)) and
       (Frames[i].Hist[Frames[i].HistPos + 1].Seq = minSeq) then
    begin
      Inc(Frames[i].HistPos);
      ApplyGeomSnap(i, Frames[i].Hist[Frames[i].HistPos]);
    end;
  RestoreZOrderSnap(minSeq, CurrentDesktop);
  LayoutTiles;
  RestackWindows;
end;

procedure DoMinimizeAll;
// Minimizes all active windows on current desktop to bottom tiles, recording their client IDs for quick restoration.
var
  i: Integer;
begin
  SetLength(LastMinAll, 0);
  for i := 0 to High(Frames) do
    if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and
       (not Frames[i].AlwaysOnTop) and (not Frames[i].Sticky) then
    begin
      SetLength(LastMinAll, Length(LastMinAll) + 1);
      LastMinAll[High(LastMinAll)] := Frames[i].Client;
    end;
  InUndoRedo := True;
  try
    for i := 0 to High(Frames) do
      if not Frames[i].Minimized and (Frames[i].Desktop = CurrentDesktop) and
         (not Frames[i].AlwaysOnTop) and (not Frames[i].Sticky) then
        MinimizeFrame(i);
  finally
    InUndoRedo := False;
  end;
  Inc(UndoSeq);
  for i := 0 to High(Frames) do
    if Frames[i].Desktop = CurrentDesktop then
      RecordWinSnap(i, UndoSeq);
end;

procedure DoRestoreAll;
// Restores all windows recorded by the last DoMinimizeAll call, or all minimized windows on current desktop if none recorded.
var
  i, j: Integer;
  restoredAny: Boolean;
begin
  restoredAny := False;
  InUndoRedo := True;
  try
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
  finally
    InUndoRedo := False;
  end;
  Inc(UndoSeq);
  for i := 0 to High(Frames) do
    if Frames[i].Desktop = CurrentDesktop then
      RecordWinSnap(i, UndoSeq);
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
  SpawnCmd('"' + cfgBin + '"');
end;

procedure ReloadConfiguration;
// Re-reads ~/.pacal.conf, re-renders the root background stipple, and repaints all active windows and tiles.
// Allows settings changes to take effect immediately without restarting the window manager.
var
  i: Integer;
begin
  LoadConfig;
  LoadTranslations;
  DetectMonitors;
  ApplyDesktopBackground;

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
  DetectMonitors;
  PositionTopBar;
  RescueOffscreenWindows;
end;

function IsPointOnAnyMonitor(px, py: Integer): Boolean;
var
  m: Integer;
begin
  Result := False;
  for m := 0 to High(Monitors) do
    if (px >= Monitors[m].X) and (px < Monitors[m].X + Monitors[m].W) and
       (py >= Monitors[m].Y) and (py < Monitors[m].Y + Monitors[m].H) then
    begin
      Result := True;
      Exit;
    end;
end;

procedure RescueOffscreenWindows;
var
  i, topY, availH, nx, ny, nw, nh: Integer;
  M: TMonitor;
  attr: TXWindowAttributes;
  rescued: Boolean;
  wins: array[0..2] of TWindow;
begin
  if Length(Monitors) = 0 then Exit;
  M := Monitors[0];
  if GetBarMonIdx = 0 then topY := M.Y + CharH else topY := M.Y;
  availH := (M.Y + M.H) - topY;
  rescued := False;

  for i := 0 to High(Frames) do
  begin
    // Update saved restore coordinates if offscreen (e.g., hidden/minimized/maximized)
    if (Frames[i].SavedW > 0) and
       (not IsPointOnAnyMonitor(Frames[i].SavedX + Frames[i].SavedW div 2, Frames[i].SavedY + 10)) then
    begin
      if Frames[i].SavedW > M.W then Frames[i].SavedW := M.W;
      if Frames[i].SavedH > availH then Frames[i].SavedH := availH;
      Frames[i].SavedX := M.X + ((Frames[i].SavedX mod M.W + M.W) mod M.W);
      if Frames[i].SavedX + Frames[i].SavedW > M.X + M.W then Frames[i].SavedX := M.X + M.W - Frames[i].SavedW;
      if Frames[i].SavedX < M.X then Frames[i].SavedX := M.X;
      if Frames[i].SavedY + Frames[i].SavedH > M.Y + M.H then Frames[i].SavedY := M.Y + M.H - Frames[i].SavedH;
      if Frames[i].SavedY < topY then Frames[i].SavedY := topY;
      Frames[i].SavedX := M.X + ((Frames[i].SavedX - M.X) div CharW) * CharW;
      Frames[i].SavedY := topY + ((Frames[i].SavedY - topY) div CharH) * CharH;
    end;

    if Frames[i].RestoreSaved and
       (not IsPointOnAnyMonitor(Frames[i].TileSavedX + Frames[i].TileSavedW div 2, Frames[i].TileSavedY + 10)) then
    begin
      if Frames[i].TileSavedW > M.W then Frames[i].TileSavedW := M.W;
      if Frames[i].TileSavedH > availH then Frames[i].TileSavedH := availH;
      Frames[i].TileSavedX := M.X + ((Frames[i].TileSavedX mod M.W + M.W) mod M.W);
      if Frames[i].TileSavedX + Frames[i].TileSavedW > M.X + M.W then Frames[i].TileSavedX := M.X + M.W - Frames[i].TileSavedW;
      if Frames[i].TileSavedX < M.X then Frames[i].TileSavedX := M.X;
      if Frames[i].TileSavedY + Frames[i].TileSavedH > M.Y + M.H then Frames[i].TileSavedY := M.Y + M.H - Frames[i].TileSavedH;
      if Frames[i].TileSavedY < topY then Frames[i].TileSavedY := topY;
      Frames[i].TileSavedX := M.X + ((Frames[i].TileSavedX - M.X) div CharW) * CharW;
      Frames[i].TileSavedY := topY + ((Frames[i].TileSavedY - topY) div CharH) * CharH;
    end;

    // Move frame back to home monitor if currently offscreen (without unhiding or stealing focus)
    if XGetWindowAttributes(Dpy, Frames[i].FrameWin, @attr) <> 0 then
    begin
      if not IsPointOnAnyMonitor(attr.x + attr.width div 2, attr.y + 10) then
      begin
        nw := attr.width;
        nh := attr.height;
        if nw > M.W then nw := M.W;
        if nh > availH then nh := availH;

        nx := M.X + ((attr.x mod M.W + M.W) mod M.W);
        ny := attr.y;
        if nx + nw > M.X + M.W then nx := M.X + M.W - nw;
        if ny + nh > M.Y + M.H then ny := M.Y + M.H - nh;
        if nx < M.X then nx := M.X;
        if ny < topY then ny := topY;
        nx := M.X + ((nx - M.X) div CharW) * CharW;
        ny := topY + ((ny - topY) div CharH) * CharH;
        if nx < M.X then nx := M.X;
        if ny < topY then ny := topY;

        XMoveWindow(Dpy, Frames[i].FrameWin, nx, ny);
        XMoveWindow(Dpy, Frames[i].ShadowWin, nx + CharW, ny + CharH);
        if (nw <> attr.width) or (nh <> attr.height) then
          ResizeFrame(i, nw, nh)
        else
          SendConfigureNotify(i);

        if (not Frames[i].Minimized) and (Frames[i].Desktop = CurrentDesktop) and (i <> FocusedIdx) then
        begin
          XLowerWindow(Dpy, Frames[i].FrameWin);
          XLowerWindow(Dpy, Frames[i].ShadowWin);
        end;
        rescued := True;
      end;
    end;
  end;

  if rescued and (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) and
     (not Frames[FocusedIdx].Minimized) and (Frames[FocusedIdx].Desktop = CurrentDesktop) then
  begin
    if Frames[FocusedIdx].Fullscreen then
      XRaiseWindow(Dpy, Frames[FocusedIdx].FrameWin)
    else
    begin
      XRaiseWindow(Dpy, TopBarWin);
      wins[0] := TopBarWin;
      wins[1] := Frames[FocusedIdx].FrameWin;
      wins[2] := Frames[FocusedIdx].ShadowWin;
      XRestackWindows(Dpy, @wins[0], 3);
    end;
  end;
end;

procedure HandleDisplayChange;
begin
  DetectMonitors;
  PositionTopBar;
  RescueOffscreenWindows;
  ApplyDesktopBackground;
  XFlush(Dpy);
end;
