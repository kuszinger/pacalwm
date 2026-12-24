{
  PacalWM - Window management, navigation, MRU, tiling, cascade, swapping, workspace switching
}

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
    if Frames[idx].Fullscreen then
      XRaiseWindow(Dpy, Frames[idx].FrameWin)
    else
    begin
      wins[0] := TopBarWin;
      wins[1] := Frames[idx].FrameWin;
      wins[2] := Frames[idx].ShadowWin;
      XRestackWindows(Dpy, @wins[0], 3);
    end;
    XSetInputFocus(Dpy, Frames[idx].Client, RevertToPointerRoot, CurrentTime);
    RedrawFrame(idx);
    UpdateMRU(Frames[idx].Client);
    if (Frames[idx].Desktop >= 1) and (Frames[idx].Desktop <= 8) then
      DesktopLastFocused[Frames[idx].Desktop] := Frames[idx].Client;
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

  RedrawTopBar;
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

procedure SetFullscreen(idx: Integer; enable: Boolean);
// Toggles EWMH _NET_WM_STATE_FULLSCREEN for a client window, covering the entire screen including TopBarWin.
var
  attr: TXWindowAttributes;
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
    end
    else
    begin
      Frames[idx].FsSavedX := 20;
      Frames[idx].FsSavedY := CharH + 10;
      Frames[idx].FsSavedW := 640;
      Frames[idx].FsSavedH := 480;
    end;
    Frames[idx].Fullscreen := True;
    XUnmapWindow(Dpy, Frames[idx].ShadowWin);
    XMoveResizeWindow(Dpy, Frames[idx].FrameWin, 0, 0, ScrW, ScrH);
    XMoveResizeWindow(Dpy, Frames[idx].Client, 0, 0, ScrW, ScrH);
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

  // Switch to destination desktop (which maps and focuses windows on that desktop)
  SwitchDesktop(dest);

  // Ensure moved window is focused on the new desktop
  FocusFrame(idx);
end;

procedure DoCascade;
// Cascades all non-minimized windows with stepped offsets, matching classic Borland Turbo Pascal.
// Toggles between cascaded positions and restored original geometry when invoked consecutively.
var
  openIdx: array of Integer;
  i, k, count, stepX, stepY, maxStep, w, h, x, y: Integer;
  allRestorable: Boolean;
  attr: TXWindowAttributes;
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

  // Check if all currently open windows already have saved positions to restore
  allRestorable := True;
  for k := 0 to count - 1 do
  begin
    if not Frames[openIdx[k]].RestoreSaved then
    begin
      allRestorable := False;
      Break;
    end;
  end;

  if allRestorable then
  begin
    // Undo cascade: restore previous geometry without disturbing Z-order/focus
    for k := 0 to count - 1 do
    begin
      i := openIdx[k];
      Frames[i].RestoreSaved := False;
      XMoveWindow(Dpy, Frames[i].FrameWin, Frames[i].TileSavedX, Frames[i].TileSavedY);
      XMoveWindow(Dpy, Frames[i].ShadowWin, Frames[i].TileSavedX + CharW, Frames[i].TileSavedY + CharH);
      ResizeFrame(i, Frames[i].TileSavedW, Frames[i].TileSavedH);
    end;
    Exit;
  end;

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
  FocusFrame(openIdx[count - 1]);
end;

procedure DoTile;
// Tiles up to the 4 most recently used windows (1=maximize, 2=split, 3=2 up 1 below, 4=2x2 grid).
// Toggles between tiled layout and restored original geometry when invoked consecutively.
var
  targets: array of Integer;
  i, j, count, topY, availH, halfW, halfH: Integer;
  found, allRestorable: Boolean;
  attr: TXWindowAttributes;
begin
  SetLength(targets, 0);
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

  allRestorable := True;
  for i := 0 to count - 1 do
  begin
    if not Frames[targets[i]].RestoreSaved then
    begin
      allRestorable := False;
      Break;
    end;
  end;

  if allRestorable then
  begin
    for i := 0 to count - 1 do
    begin
      j := targets[i];
      Frames[j].RestoreSaved := False;
      Frames[j].Maximized := False;
      XMoveWindow(Dpy, Frames[j].FrameWin, Frames[j].TileSavedX, Frames[j].TileSavedY);
      XMoveWindow(Dpy, Frames[j].ShadowWin, Frames[j].TileSavedX + CharW, Frames[j].TileSavedY + CharH);
      ResizeFrame(j, Frames[j].TileSavedW, Frames[j].TileSavedH);
    end;
    Exit;
  end;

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

  topY := CharH;
  availH := ScrH - topY;
  halfW := ScrW div 2;
  halfH := availH div 2;

  case count of
    1:
      begin
        Frames[targets[0]].SavedX := Frames[targets[0]].TileSavedX;
        Frames[targets[0]].SavedY := Frames[targets[0]].TileSavedY;
        Frames[targets[0]].SavedW := Frames[targets[0]].TileSavedW;
        Frames[targets[0]].SavedH := Frames[targets[0]].TileSavedH;
        Frames[targets[0]].Maximized := True;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], ScrW, availH);
        FocusFrame(targets[0]);
      end;
    2:
      begin
        for i := 0 to 1 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, availH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, availH);
        FocusFrame(targets[0]);
      end;
    3:
      begin
        for i := 0 to 2 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, 0, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], ScrW, availH - halfH);
        FocusFrame(targets[0]);
      end;
    4:
      begin
        for i := 0 to 3 do Frames[targets[i]].Maximized := False;
        XMoveWindow(Dpy, Frames[targets[0]].FrameWin, 0, topY);
        XMoveWindow(Dpy, Frames[targets[0]].ShadowWin, CharW, topY + CharH);
        ResizeFrame(targets[0], halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[1]].FrameWin, halfW, topY);
        XMoveWindow(Dpy, Frames[targets[1]].ShadowWin, halfW + CharW, topY + CharH);
        ResizeFrame(targets[1], ScrW - halfW, halfH);
        XMoveWindow(Dpy, Frames[targets[2]].FrameWin, 0, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[2]].ShadowWin, CharW, topY + halfH + CharH);
        ResizeFrame(targets[2], halfW, availH - halfH);
        XMoveWindow(Dpy, Frames[targets[3]].FrameWin, halfW, topY + halfH);
        XMoveWindow(Dpy, Frames[targets[3]].ShadowWin, halfW + CharW, topY + halfH + CharH);
        ResizeFrame(targets[3], ScrW - halfW, availH - halfH);
        FocusFrame(targets[0]);
      end;
  end;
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
  for i := 0 to High(Frames) do
    CloseFrame(i);
  XFlush(Dpy);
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
  SpawnCmd('alacritty --title "PacalWM Settings" -o window.dimensions.columns=90 -o window.dimensions.lines=28 -e "' + cfgBin + '" 2>/dev/null || xterm -geometry 90x28 -title "PacalWM Settings" -e "' + cfgBin + '"');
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
