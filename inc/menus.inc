{
  PacalWM - Menus, XDG launcher generator, unique dynamic hotkeys, keyboard navigation
}

procedure SortMenuItems(var items: array of TMenuItem);
// Sorts menu items alphabetically by LabelStr in ascending ASCII order (bubble sort).
var
  i, j: Integer;
  temp: TMenuItem;
begin
  if Length(items) <= 1 then Exit;
  for i := 0 to High(items) - 1 do
    for j := i + 1 to High(items) do
      if items[i].LabelStr > items[j].LabelStr then
      begin
        temp := items[i];
        items[i] := items[j];
        items[j] := temp;
      end;
end;

procedure AssignUniqueHotkeys(var items: array of TMenuItem);
// Dynamically assigns unique single-character keyboard hotkeys (A..Z, 0..9) to items in a menu.
// For two or more word names (e.g. "LibreOffice Calc"), prioritizes the start of the 2nd word.
// If already taken or single-word, assigns sequentially from the first unused character.
var
  used: set of Char;
  i, j, p: Integer;
  c: Char;
  found: Boolean;
begin
  used := [];
  for i := 0 to High(items) do
  begin
    items[i].HotkeyPos := 0;
    if (items[i].LabelStr = '') or (Pos('---', items[i].LabelStr) > 0) then Continue;

    found := False;

    // Check if there is a 2nd word (space followed by non-space)
    p := Pos(' ', items[i].LabelStr);
    while (p > 0) and (p <= Length(items[i].LabelStr)) and (items[i].LabelStr[p] = ' ') do
      Inc(p);

    if (p > 0) and (p <= Length(items[i].LabelStr)) then
    begin
      for j := p to Length(items[i].LabelStr) do
      begin
        c := UpCase(items[i].LabelStr[j]);
        if (c in ['A'..'Z', '0'..'9']) and not (c in used) then
        begin
          used := used + [c];
          items[i].HotkeyPos := j;
          found := True;
          Break;
        end;
      end;
    end;

    // If 2nd word letter was not available or absent, find first available ASCII character
    if not found then
    begin
      for j := 1 to Length(items[i].LabelStr) do
      begin
        c := UpCase(items[i].LabelStr[j]);
        if (c in ['A'..'Z', '0'..'9']) and not (c in used) then
        begin
          used := used + [c];
          items[i].HotkeyPos := j;
          Break;
        end;
      end;
    end;
  end;
end;

procedure CloseSubmenu;
// Dismisses the active submenu window without closing the main menu.
begin
  if SubMenuOpen then
  begin
    XDestroyWindow(Dpy, SubMenu.Win);
    SubMenuOpen := False;
    if MenuOpen then
      XSetInputFocus(Dpy, MainMenu.Win, RevertToPointerRoot, CurrentTime);
  end;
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
  if (FocusedIdx >= 0) and (FocusedIdx <= High(Frames)) and not Frames[FocusedIdx].Minimized then
    XSetInputFocus(Dpy, Frames[FocusedIdx].Client, RevertToPointerRoot, CurrentTime)
  else
    XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
  RedrawTopBar;
end;

procedure RedrawPopup(var m: TPopupMenu);
// Renders popup menu windows with drop shadows, double borders, yellow hotkeys, cyan hover bars, and right-aligned shortcuts.
// Truncates long labels with an ellipsis (...) to prevent text from crossing the border.
var
  bw, bh, i, ry, hkP, hkX, hkW, sx, availW, maxChars: Integer;
  txtPre, txtHk, txtPost, itemLabel: string;
  fgCol, hkCol, scCol: culong;
  buf: TPixmap;
begin
  if m.Win = 0 then Exit;
  buf := XCreatePixmap(Dpy, m.Win, m.W, m.H, DefaultDepth(Dpy, ScreenNum));
  bw := m.W - 6;
  bh := m.H - 6;
  XSetForeground(Dpy, MenuGC, VGA_DARK_GRAY);
  XFillRectangle(Dpy, buf, MenuGC, 6, bh, bw, 6);
  XFillRectangle(Dpy, buf, MenuGC, bw, 6, 6, bh);

  XSetForeground(Dpy, MenuGC, VGA_BLUE);
  XFillRectangle(Dpy, buf, MenuGC, 0, 0, bw, bh);
  XSetForeground(Dpy, MenuGC, VGA_WHITE);
  XDrawRectangle(Dpy, buf, MenuGC, 2, 2, bw - 5, bh - 5);
  XDrawRectangle(Dpy, buf, MenuGC, 4, 4, bw - 9, bh - 9);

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
      XFillRectangle(Dpy, buf, MenuGC, 6, ry, bw - 12, m.RowH);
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
      DrawTextStr(buf, MenuGC, 10, ry + 16, txtPre);

      hkX := 10 + GetTextWidth(txtPre);
      hkW := GetTextWidth(txtHk);
      XSetForeground(Dpy, MenuGC, hkCol);
      DrawTextStr(buf, MenuGC, hkX, ry + 16, txtHk);
      DrawTextStr(buf, MenuGC, hkX + 1, ry + 16, txtHk);
      if hkW > 0 then
        XDrawLine(Dpy, buf, MenuGC, hkX, ry + 18, hkX + hkW - 1, ry + 18);

      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(buf, MenuGC, 10 + GetTextWidth(txtPre + txtHk), ry + 16, txtPost);
    end
    else
    begin
      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(buf, MenuGC, 10, ry + 16, '  ' + itemLabel);
    end;

    if m.Items[i].ShortcutStr <> '' then
    begin
      sx := bw - 14 - Length(m.Items[i].ShortcutStr) * CharW;
      XSetForeground(Dpy, MenuGC, scCol);
      DrawTextStr(buf, MenuGC, sx, ry + 16, m.Items[i].ShortcutStr);
    end;

    if m.Items[i].Action = maSubmenu then
    begin
      XSetForeground(Dpy, MenuGC, fgCol);
      DrawTextStr(buf, MenuGC, bw - 20, ry + 16, '>');
    end;
  end;
  XCopyArea(Dpy, buf, m.Win, MenuGC, 0, 0, m.W, m.H, 0, 0);
  XFreePixmap(Dpy, buf);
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
  for i := 0 to High(CatApps[subIdx]) do
    SubMenu.Items[i] := CatApps[subIdx][i];

  AssignUniqueHotkeys(SubMenu.Items);

  maxLen := 12;
  for i := 0 to High(SubMenu.Items) do
  begin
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
  XSelectInput(Dpy, SubMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask or KeyPressMask);
  XMapWindow(Dpy, SubMenu.Win);
  XRaiseWindow(Dpy, SubMenu.Win);
  XSetInputFocus(Dpy, SubMenu.Win, RevertToPointerRoot, CurrentTime);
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
              else if (ActiveLang <> 'en') and (Copy(line, 1, Length('Name[' + ActiveLang + ']=')) = 'Name[' + ActiveLang + ']=') then
              begin
                nm := Trim(Copy(line, Length('Name[' + ActiveLang + ']=') + 1, Length(line)));
                if FontSet = nil then nm := ToAsciiSafe(nm);
              end
              else if (Copy(line, 1, 5) = 'Name=') and (nm = '') then
              begin
                nm := Trim(Copy(line, 6, Length(line)));
                if FontSet = nil then nm := ToAsciiSafe(nm);
              end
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
                ex := 'alacritty -e ' + ex + ' 2>/dev/null || uxterm -e ' + ex + ' 2>/dev/null || xterm -e ' + ex;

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

  // Sort applications alphabetically in each category, then assign hotkeys
  for cIdx := 0 to High(CatApps) do
  begin
    SortMenuItems(CatApps[cIdx]);
    AssignUniqueHotkeys(CatApps[cIdx]);
  end;

  // Add Window submenu
  cIdx := GetCatIdx('Window');
  SetLength(CatApps[cIdx], 9);
  CatApps[cIdx][0].LabelStr := Tr('menu.win_tile', 'Tile');          CatApps[cIdx][0].ShortcutStr := 'Win+E';        CatApps[cIdx][0].Action := maTile; // Tile
  CatApps[cIdx][1].LabelStr := Tr('menu.win_cascade', 'Cascade');       CatApps[cIdx][1].ShortcutStr := 'Win+C';        CatApps[cIdx][1].Action := maCascade; // Cascade
  CatApps[cIdx][2].LabelStr := '------------';  CatApps[cIdx][2].Action := maSep;
  CatApps[cIdx][3].LabelStr := Tr('menu.win_min_all', 'Minimize All');  CatApps[cIdx][3].Action := maMinimizeAll; // Minimize All
  CatApps[cIdx][4].LabelStr := Tr('menu.win_restore_all', 'Restore All');   CatApps[cIdx][4].Action := maRestoreAll; // Restore All
  CatApps[cIdx][5].LabelStr := Tr('menu.win_move_bar', 'Move bar to next display'); CatApps[cIdx][5].Action := maMoveBar; // Move bar to next display
  CatApps[cIdx][6].LabelStr := '------------';  CatApps[cIdx][6].Action := maSep;
  CatApps[cIdx][7].LabelStr := Tr('menu.settings', 'Settings...');   CatApps[cIdx][7].Action := maSettings; // Settings...
  CatApps[cIdx][8].LabelStr := Tr('menu.win_reload', 'Reload config'); CatApps[cIdx][8].Action := maReloadConfig; // Reload config
  AssignUniqueHotkeys(CatApps[cIdx]);

  // Add Pacal submenu (with Twin/Turbo shortcuts)
  cIdx := GetCatIdx('Pacal');
  SetLength(CatApps[cIdx], 7);
  CatApps[cIdx][0].LabelStr := Tr('menu.pacal_term', 'Terminal');       CatApps[cIdx][0].ShortcutStr := 'Win/Alt+Enter';CatApps[cIdx][0].Action := maTerm; // Terminal
  CatApps[cIdx][1].LabelStr := Tr('menu.pacal_close', 'Close Window');   CatApps[cIdx][1].ShortcutStr := 'Win+Shift+Q';  CatApps[cIdx][1].Action := maCloseWin; // Close Window
  CatApps[cIdx][2].LabelStr := Tr('menu.win_next', 'Next Window');    CatApps[cIdx][2].ShortcutStr := 'Alt+Tab';      CatApps[cIdx][2].Action := maNextWin; // Next Window
  CatApps[cIdx][3].LabelStr := '------------';   CatApps[cIdx][3].Action := maSep;
  CatApps[cIdx][4].LabelStr := Tr('menu.pacal_lock', 'Lock screen');    CatApps[cIdx][4].ShortcutStr := 'Win+L';        CatApps[cIdx][4].Action := maLockScreen; // Lock screen
  CatApps[cIdx][5].LabelStr := '------------';   CatApps[cIdx][5].Action := maSep;
  CatApps[cIdx][6].LabelStr := Tr('menu.pacal_exit', 'Exit PacalWM');   CatApps[cIdx][6].ShortcutStr := 'Ctrl+Alt+BS';  CatApps[cIdx][6].Action := maExit; // Exit PacalWM
  AssignUniqueHotkeys(CatApps[cIdx]);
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

procedure LaunchWinD;
// Launches application selector: invokes rofi if configured and available,
// falling back to centered Pacal main menu on the monitor under the mouse pointer.
var
  pRoot, pChild: TWindow;
  pRx, pRy, pWx, pWy: cint;
  pMask: cuint;
  mIdx: Integer;
  M: TMonitor;
begin
  CloseMenus;
  if (WinDLaunch = 'rofi') and HasProgram('rofi') then
    SpawnCmd('rofi -show run -theme Indego')
  else
  begin
    if XQueryPointer(Dpy, Root, @pRoot, @pChild, @pRx, @pRy, @pWx, @pWy, @pMask) then
      mIdx := GetMonitorAt(pRx, pRy)
    else
      mIdx := 0;
    if (mIdx < 0) or (mIdx >= Length(Monitors)) then mIdx := 0;
    if Length(Monitors) > 0 then
      M := Monitors[mIdx]
    else
    begin
      M.X := 0; M.Y := 0; M.W := ScrW; M.H := ScrH;
    end;
    OpenMainMenu(M.X + (M.W - 320) div 2, M.Y + (M.H - 360) div 2);
  end;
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

  baseCount := 9;
  if winCount > 0 then
    SetLength(MainMenu.Items, baseCount + 1 + winCount)
  else
    SetLength(MainMenu.Items, baseCount);

  MainMenu.Items[0].LabelStr := Tr('menu.win_tile', 'Tile');          MainMenu.Items[0].ShortcutStr := 'Win+E';      MainMenu.Items[0].Action := maTile; // Tile
  MainMenu.Items[1].LabelStr := Tr('menu.win_cascade', 'Cascade');       MainMenu.Items[1].ShortcutStr := 'Win+C';      MainMenu.Items[1].Action := maCascade; // Cascade
  MainMenu.Items[2].LabelStr := '------------';  MainMenu.Items[2].Action := maSep;
  MainMenu.Items[3].LabelStr := Tr('menu.win_min_all', 'Minimize All');  MainMenu.Items[3].Action := maMinimizeAll; // Minimize All
  MainMenu.Items[4].LabelStr := Tr('menu.win_restore_all', 'Restore All');   MainMenu.Items[4].Action := maRestoreAll; // Restore All
  MainMenu.Items[5].LabelStr := Tr('menu.win_move_bar', 'Move bar to next display'); MainMenu.Items[5].Action := maMoveBar; // Move bar to next display
  MainMenu.Items[6].LabelStr := '------------';  MainMenu.Items[6].Action := maSep;
  MainMenu.Items[7].LabelStr := Tr('menu.settings', 'Settings...');   MainMenu.Items[7].Action := maSettings; // Settings...
  MainMenu.Items[8].LabelStr := Tr('menu.win_reload', 'Reload config'); MainMenu.Items[8].Action := maReloadConfig; // Reload config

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
      wTitle := Frames[i].Title;
      if Frames[i].AppName <> '' then
        wTitle := Frames[i].AppName + ': ' + wTitle;
      wTitle := TruncateUtf8Width(wTitle, 380);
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

  AssignUniqueHotkeys(MainMenu.Items);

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
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask or KeyPressMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  XSetInputFocus(Dpy, MainMenu.Win, RevertToPointerRoot, CurrentTime);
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

    MainMenu.Items[n - 1].LabelStr := Tr('bar.window', 'Window'); // Window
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

  AssignUniqueHotkeys(MainMenu.Items);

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
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask or KeyPressMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  XSetInputFocus(Dpy, MainMenu.Win, RevertToPointerRoot, CurrentTime);
  MenuOpen := True;
  RedrawTopBar;
  RedrawPopup(MainMenu);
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
  SetLength(MainMenu.Items, 4);
  MainMenu.Items[0].LabelStr := Tr('menu.help_help', 'Help...');               MainMenu.Items[0].ShortcutStr := ''; MainMenu.Items[0].Action := maHelpUrl; // Help...
  MainMenu.Items[1].LabelStr := Tr('menu.help_shortcuts', 'Keyboard shortcuts...'); MainMenu.Items[1].ShortcutStr := ''; MainMenu.Items[1].Action := maShortcuts; // Keyboard shortcuts...
  MainMenu.Items[2].LabelStr := '------------';                                                MainMenu.Items[2].Action := maSep;
  MainMenu.Items[3].LabelStr := Tr('menu.help_about', 'About...');              MainMenu.Items[3].ShortcutStr := ''; MainMenu.Items[3].Action := maAbout; // About...
  AssignUniqueHotkeys(MainMenu.Items);
  MainMenu.Items[1].HotkeyPos := 1; // [K]eyboard shortcuts...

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
  XSelectInput(Dpy, MainMenu.Win, ExposureMask or ButtonPressMask or PointerMotionMask or KeyPressMask);
  XMapWindow(Dpy, MainMenu.Win);
  XRaiseWindow(Dpy, MainMenu.Win);
  XSetInputFocus(Dpy, MainMenu.Win, RevertToPointerRoot, CurrentTime);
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
    SubMenu.Items[0].LabelStr := Tr('net.configure', 'Configure...'); // Configure...
    SubMenu.Items[0].CmdStr := 'alacritty -e nmtui 2>/dev/null || uxterm -e nmtui 2>/dev/null || xterm -e nmtui';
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
      if FontSet <> nil then
        SubMenu.Items[2 + i].LabelStr := sl[i]
      else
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

procedure ActivateMenuItem(var m: TPopupMenu; idx: Integer);
// Executes the action of the given menu item index.
var
  it: TMenuItem;
  fIdx: Integer;
begin
  if (idx < 0) or (idx > High(m.Items)) then Exit;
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
    maMoveBar:
      begin
        CloseMenus;
        MoveBarToNextDisplay;
      end;
    maTerm:
      begin
        CloseMenus;
        SpawnCmd('alacritty 2>/dev/null || uxterm 2>/dev/null || xterm');
      end;
    maCloseWin:
      begin
        CloseMenus;
        if FocusedIdx >= 0 then CloseFrame(FocusedIdx);
      end;
    maNextWin:
      begin
        CloseMenus;
        CycleFocus;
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
    maShortcuts:
      begin
        CloseMenus;
        ShowShortcutsDialog;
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
        fIdx := it.SubIdx;
        if (fIdx >= 0) and (fIdx <= High(Frames)) then
        begin
          if Frames[fIdx].Desktop <> CurrentDesktop then
            SwitchDesktop(Frames[fIdx].Desktop);
          if Frames[fIdx].Minimized then
            RestoreFrame(fIdx)
          else
            FocusFrame(fIdx);
        end;
      end;
    maExit: ShutdownWM;
  end;
end;

procedure SwitchTopMenu(dir, prevHover: Integer);
// Switches between top-level menus (1=Pacal, 2=Window, 3=Help) on Left/Right arrow navigation,
// preserving the approximate vertical item index.
var
  nextTag, idx, i: Integer;
begin
  if (ActiveMenuTag < 1) or (ActiveMenuTag > 3) then Exit;
  nextTag := ActiveMenuTag + dir;
  if nextTag < 1 then nextTag := 3;
  if nextTag > 3 then nextTag := 1;

  case nextTag of
    1: OpenMainMenu(8, CharH);
    2: OpenWindowMenu(WinMenuX, CharH);
    3: OpenHelpMenu(HelpMenuX, CharH);
  end;

  if Length(MainMenu.Items) > 0 then
  begin
    idx := prevHover;
    if idx < 0 then idx := 0;
    if idx > High(MainMenu.Items) then idx := High(MainMenu.Items);
    if (MainMenu.Items[idx].Action = maSep) or (MainMenu.Items[idx].Action = maNoop) then
    begin
      for i := idx + 1 to High(MainMenu.Items) do
        if (MainMenu.Items[i].Action <> maSep) and (MainMenu.Items[i].Action <> maNoop) then
        begin
          idx := i;
          Break;
        end;
      if (MainMenu.Items[idx].Action = maSep) or (MainMenu.Items[idx].Action = maNoop) then
        for i := idx - 1 downto 0 do
          if (MainMenu.Items[i].Action <> maSep) and (MainMenu.Items[i].Action <> maNoop) then
          begin
            idx := i;
            Break;
          end;
    end;
    MainMenu.Hover := idx;
    RedrawPopup(MainMenu);
  end;
end;

function HandleMenuKey(var m: TPopupMenu; ks: TKeySym): Boolean;
// Handles keyboard navigation (Arrows, Enter, Escape, Hotkey letters) within an active popup menu.
// Returns True if the key was consumed by the menu.
var
  i, cnt, nextIdx: Integer;
  c: Char;
begin
  Result := False;
  cnt := Length(m.Items);
  if cnt = 0 then Exit;

  if ks = XK_Down then
  begin
    for i := 1 to cnt do
    begin
      nextIdx := (m.Hover + i) mod cnt;
      if (m.Items[nextIdx].Action <> maSep) and (m.Items[nextIdx].Action <> maNoop) then
      begin
        m.Hover := nextIdx;
        RedrawPopup(m);
        Exit(True);
      end;
    end;
  end
  else if ks = XK_Up then
  begin
    for i := 1 to cnt do
    begin
      nextIdx := (m.Hover - i + cnt) mod cnt;
      if (m.Items[nextIdx].Action <> maSep) and (m.Items[nextIdx].Action <> maNoop) then
      begin
        m.Hover := nextIdx;
        RedrawPopup(m);
        Exit(True);
      end;
    end;
  end
  else if (ks = XK_Return) or (ks = XK_space) then
  begin
    if (m.Hover >= 0) and (m.Hover <= High(m.Items)) then
    begin
      ActivateMenuItem(m, m.Hover);
      Exit(True);
    end;
  end
  else if ks = XK_Right then
  begin
    if not m.IsSubmenu then
    begin
      if (m.Hover >= 0) and (m.Hover <= High(m.Items)) and (m.Items[m.Hover].Action = maSubmenu) then
      begin
        OpenSubmenu(m.X + m.W - 8, m.Y + 8 + m.Hover * m.RowH, m.Items[m.Hover].SubIdx);
        if SubMenuOpen and (Length(SubMenu.Items) > 0) then
        begin
          SubMenu.Hover := 0;
          RedrawPopup(SubMenu);
        end;
        Exit(True);
      end
      else
      begin
        SwitchTopMenu(1, m.Hover);
        Exit(True);
      end;
    end
    else
    begin
      SwitchTopMenu(1, MainMenu.Hover);
      Exit(True);
    end;
  end
  else if ks = XK_Left then
  begin
    if m.IsSubmenu then
      CloseSubmenu
    else
      SwitchTopMenu(-1, m.Hover);
    Exit(True);
  end
  else if (ks >= XK_a) and (ks <= XK_z) or (ks >= XK_A) and (ks <= XK_Z) or (ks >= XK_0) and (ks <= XK_9) then
  begin
    // Check for hotkey match
    c := UpCase(Chr(ks and $FF));
    for i := 0 to cnt - 1 do
    begin
      if (m.Items[i].HotkeyPos >= 1) and (m.Items[i].HotkeyPos <= Length(m.Items[i].LabelStr)) then
      begin
        if UpCase(m.Items[i].LabelStr[m.Items[i].HotkeyPos]) = c then
        begin
          m.Hover := i;
          RedrawPopup(m);
          ActivateMenuItem(m, i);
          if (m.Items[i].Action = maSubmenu) and SubMenuOpen and (Length(SubMenu.Items) > 0) then
          begin
            SubMenu.Hover := 0;
            RedrawPopup(SubMenu);
          end;
          Exit(True);
        end;
      end;
    end;
  end;
end;

procedure HandleMenuClick(var m: TPopupMenu; y: Integer);
// Processes mouse clicks within popup menus, executing commands, submenus, tiling, or shutdown actions.
// Automatically dismisses menus after selecting an executable action.
var
  idx: Integer;
begin
  idx := (y - 8) div m.RowH;
  if (idx < 0) or (idx > High(m.Items)) then
  begin
    CloseMenus;
    Exit;
  end;
  ActivateMenuItem(m, idx);
end;
