{
  PacalWM - Common utilities, string converters, and process launchers
}

function XErrorHandler(d: PDisplay; ev: PXErrorEvent): LongInt; cdecl;
// Suppresses asynchronous X11 protocol errors such as BadWindow and BadDrawable.
// These errors occur naturally when clients close their windows while WM requests are in flight.
begin
  Result := 0;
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

procedure SpawnCmd(const cmd: string);
// Forks and executes an external shell command in a detached session.
// Prevents child processes from blocking the window manager or creating zombie processes.
var
  pid: TPid;
begin
  pid := fpFork;
  if pid = 0 then
  begin
    if fpFork = 0 then
    begin
      fpSetSid;
      fpExecl('/bin/sh', ['-c', cmd]);
      fpExit(127);
    end;
    fpExit(0);
  end
  else if pid > 0 then
    fpWaitPid(pid, nil, 0);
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
// Renders text using Xutf8DrawString (when FontSet is loaded) or XDrawString after validating that the string is non-empty.
// Avoids unnecessary X11 protocol requests for blank strings.
begin
  if s <> '' then
  begin
    if FontSet <> nil then
      Xutf8DrawString(Dpy, win, FontSet, gc, x, y, PChar(s), Length(s))
    else
      XDrawString(Dpy, win, gc, x, y, PChar(s), Length(s));
  end;
end;

function GetTextWidth(const s: string): Integer;
begin
  if s = '' then Exit(0);
  if FontSet <> nil then
    Result := Xutf8TextEscapement(FontSet, PChar(s), Length(s))
  else
    Result := Length(s) * CharW;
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
  netWmType, netTypeCombo, netTypeDMenu, netTypePMenu, netTypeTooltip, netTypeNotif, netTypeSplash, netTypeMenu, netTypeDock: TAtom;
  motifAtom: TAtom;
  mHints: Pculong;
  wmHints: PXWMHints;
  wa: TXWindowAttributes;
  i: culong;
begin
  Result := False;
  netWmType := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE', False);
  netTypeCombo := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_COMBO', False);
  netTypeDMenu := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_DROPDOWN_MENU', False);
  netTypePMenu := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_POPUP_MENU', False);
  netTypeTooltip := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_TOOLTIP', False);
  netTypeNotif := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_NOTIFICATION', False);
  netTypeSplash := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_SPLASH', False);
  netTypeMenu := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_MENU', False);
  netTypeDock := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_DOCK', False);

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
           (atomVal^ = netTypeNotif) or (atomVal^ = netTypeSplash) or
           (atomVal^ = netTypeMenu) or (atomVal^ = netTypeDock) then
        begin
          Result := True;
          Break;
        end;
        Inc(atomVal);
      end;
      XFree(prop);
    end;
  end;
  if Result then Exit;

  // Non-focusable popup hints (WM_HINTS InputHint = False)
  wmHints := XGetWMHints(Dpy, w);
  if wmHints <> nil then
  begin
    if ((wmHints^.flags and InputHint) <> 0) and (wmHints^.input = 0) then
      Result := True;
    XFree(wmHints);
    if Result then Exit;
  end;

  // Small frameless popups (_MOTIF_WM_HINTS decorations = 0, e.g. Lazarus/Qt6 THintWindow)
  motifAtom := XInternAtom(Dpy, '_MOTIF_WM_HINTS', False);
  prop := nil;
  if XGetWindowProperty(Dpy, w, motifAtom, 0, 5, False, AnyPropertyType,
    @actualType, @actualFormat, @nItems, @bytesAfter, @prop) = 0 then
  begin
    if (prop <> nil) and (nItems >= 3) then
    begin
      mHints := Pculong(prop);
      if ((mHints[0] and 2) <> 0) and (mHints[2] = 0) and
         (XGetWindowAttributes(Dpy, w, @wa) <> 0) and
         (wa.width < 500) and (wa.height < 200) then
        Result := True;
    end;
    if prop <> nil then XFree(prop);
  end;
end;

function IsDialogOrUtility(w: TWindow): Boolean;
// Returns True for dialogs, utility windows, or transient popups that should keep their natural size.
var
  transFor: TWindow;
  actualType: TAtom;
  actualFormat: cint;
  nItems, bytesAfter: culong;
  prop: PByte;
  atomVal: PAtom;
  netWmType, netTypeDialog, netTypeUtility: TAtom;
  i: culong;
begin
  Result := False;
  transFor := 0;
  if (XGetTransientForHint(Dpy, w, @transFor) <> 0) and (transFor <> 0) then
    Exit(True);

  netWmType := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE', False);
  netTypeDialog := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_DIALOG', False);
  netTypeUtility := XInternAtom(Dpy, '_NET_WM_WINDOW_TYPE_UTILITY', False);
  prop := nil;
  if XGetWindowProperty(Dpy, w, netWmType, 0, 8, False, 4 {XA_ATOM},
    @actualType, @actualFormat, @nItems, @bytesAfter, @prop) = 0 then
  begin
    if (prop <> nil) and (nItems > 0) then
    begin
      atomVal := PAtom(prop);
      for i := 0 to nItems - 1 do
      begin
        if (atomVal^ = netTypeDialog) or (atomVal^ = netTypeUtility) then
        begin
          Result := True;
          Break;
        end;
        Inc(atomVal);
      end;
    end;
    if prop <> nil then XFree(prop);
  end;
end;

function IsPiPWindow(w: TWindow): Boolean;
// Returns True if the client window has WM_WINDOW_ROLE = "PictureInPicture" (e.g. Firefox PiP).
var
  roleAtom, actualType: TAtom;
  actualFormat: cint;
  nItems, bytesAfter: culong;
  prop: PChar;
begin
  Result := False;
  roleAtom := XInternAtom(Dpy, 'WM_WINDOW_ROLE', False);
  prop := nil;
  if (XGetWindowProperty(Dpy, w, roleAtom, 0, 64, False, 31 {XA_STRING},
        @actualType, @actualFormat, @nItems, @bytesAfter, @prop) = Success) and (prop <> nil) then
  begin
    if nItems > 0 then
      Result := LowerCase(Trim(StrPas(prop))) = 'pictureinpicture';
    XFree(prop);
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
    if nitems > 0 then
    begin
      if FontSet <> nil then Result := StrPas(prop)
      else Result := ToAsciiSafe(StrPas(prop));
    end;
    XFree(prop);
    if Result <> '' then Exit;
  end;
  wmName := nil;
  if (XFetchName(Dpy, client, @wmName) <> 0) and (wmName <> nil) then
  begin
    if FontSet <> nil then Result := StrPas(wmName)
    else Result := ToAsciiSafe(StrPas(wmName));
    XFree(wmName);
  end;
  if Result = '' then Result := 'Untitled';
end;

function FetchAppName(client: TWindow): string;
var
  ch: TXClassHint;
begin
  Result := '';
  ch.res_name := nil;
  ch.res_class := nil;
  if XGetClassHint(Dpy, client, @ch) <> 0 then
  begin
    if ch.res_class <> nil then Result := Trim(StrPas(ch.res_class))
    else if ch.res_name <> nil then Result := Trim(StrPas(ch.res_name));
    if ch.res_name <> nil then XFree(ch.res_name);
    if ch.res_class <> nil then XFree(ch.res_class);
  end;
  if (Length(Result) > 0) and (Result[1] in ['a'..'z']) then
    Result[1] := UpCase(Result[1]);
end;

function TruncateUtf8Width(const s: string; maxW: Integer): string;
var
  n: Integer;
begin
  if (s = '') or (maxW <= 0) or (GetTextWidth(s) <= maxW) then
  begin
    Result := s;
    Exit;
  end;
  Result := s;
  n := Length(Result);
  while n > 0 do
  begin
    Dec(n);
    while (n > 0) and ((Ord(Result[n + 1]) and $C0) = $80) do
      Dec(n);
    if n = 0 then Break;
    if GetTextWidth(Copy(Result, 1, n) + '...') <= maxW then
    begin
      Result := Copy(Result, 1, n) + '...';
      Exit;
    end;
  end;
  Result := '...';
end;

procedure VolumeStepUp;
// Increases default sink volume by 5% (capped at 150%) using pactl -> wpctl -> amixer fallback.
begin
  RunCapture('if command -v pactl >/dev/null 2>&1; then v=$(pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null | grep -oE "[0-9]+%" | head -n1 | tr -d "%"); n=$(( ${v:-0} + 5 )); [ "$n" -gt 150 ] && n=150; pactl set-sink-volume @DEFAULT_SINK@ "${n}%" 2>/dev/null; elif command -v wpctl >/dev/null 2>&1; then wpctl set-volume -l 1.5 @DEFAULT_AUDIO_SINK@ 5%+ 2>/dev/null; elif command -v amixer >/dev/null 2>&1; then amixer -q set Master 5%+ 2>/dev/null; fi');
end;

procedure VolumeStepDown;
// Decreases default sink volume by 5% using pactl -> wpctl -> amixer fallback.
begin
  RunCapture('if command -v pactl >/dev/null 2>&1; then pactl set-sink-volume @DEFAULT_SINK@ -5% 2>/dev/null; elif command -v wpctl >/dev/null 2>&1; then wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%- 2>/dev/null; elif command -v amixer >/dev/null 2>&1; then amixer -q set Master 5%- 2>/dev/null; fi');
end;

procedure VolumeToggleMute;
// Toggles mute on the default audio sink using pactl -> wpctl -> amixer fallback.
begin
  RunCapture('if command -v pactl >/dev/null 2>&1; then pactl set-sink-mute @DEFAULT_SINK@ toggle 2>/dev/null; elif command -v wpctl >/dev/null 2>&1; then wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle 2>/dev/null; elif command -v amixer >/dev/null 2>&1; then amixer -q set Master toggle 2>/dev/null; fi');
end;

procedure VolumeOpenMixer;
// Launches pavucontrol (or alsamixer in a terminal) on right-clicking VOL:[...].
begin
  SpawnCmd('if command -v pavucontrol >/dev/null 2>&1; then pavucontrol; elif command -v alsamixer >/dev/null 2>&1; then alacritty --title "Mixer" -e alsamixer 2>/dev/null || uxterm -title "Mixer" -e alsamixer 2>/dev/null || xterm -title "Mixer" -e alsamixer; fi');
end;

function GetVolumeBar: string;
// Queries current volume/mute state (pactl -> wpctl -> amixer) and formats VOL:[##..] / VOL:[MUTE].
var
  outStr: string;
  pct, steps: Integer;
begin
  outStr := Trim(RunCapture(
    'if command -v pactl >/dev/null 2>&1; then ' +
      'm=$(pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null); ' +
      'if echo "$m" | grep -qi yes; then echo MUTE; ' +
      'else pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null | grep -oE "[0-9]+%" | head -n1 | tr -d "%"; fi; ' +
    'elif command -v wpctl >/dev/null 2>&1; then ' +
      'w=$(wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null); ' +
      'if echo "$w" | grep -qi MUTED; then echo MUTE; ' +
      'else echo "$w" | awk "{printf \"%d\", \$2*100+0.5}"; fi; ' +
    'elif command -v amixer >/dev/null 2>&1; then ' +
      'a=$(amixer get Master 2>/dev/null); ' +
      'if echo "$a" | grep -q "\[off\]"; then echo MUTE; ' +
      'else echo "$a" | grep -oE "\[[0-9]+%\]" | head -n1 | tr -d "[]%"; fi; ' +
    'fi'));
  if outStr = '' then
    Exit('VOL:[----]');
  if outStr = 'MUTE' then
    Exit('VOL:[MUTE]');
  pct := StrToIntDef(outStr, 0);
  if pct > 100 then
    Exit('VOL:[' + IntToStr(pct) + '%]');
  steps := (pct + 24) div 25;
  if steps > 4 then steps := 4;
  if steps < 0 then steps := 0;
  Result := 'VOL:[' + StringOfChar('#', steps) + StringOfChar('.', 4 - steps) + ']';
end;
