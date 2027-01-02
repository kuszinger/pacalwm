{
  PacalWM - Configuration loader and VGA color mapping
}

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

procedure LoadConfig;
// Parses ~/.pacal.conf for appearance options (colors, character cell dimensions).
// Automatically creates a well-commented default configuration file if none is found.
var
  Path, Line, K, V, RawV: string;
  SL: TStringList;
  i, p, cw, ch: Integer;
begin
  Path := GetEnvironmentVariable('HOME') + '/.pacal.conf';
  for i := 1 to 9 do DesktopNames[i] := '';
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
      if (Trim(RunCapture('command -v chafa 2>/dev/null')) <> '') and
         FileExists('/usr/share/backgrounds/pacalwmbg/pacalwm_bg_dark-mountain-range-silhouette-2.jpg') then
      begin
        SL.Add('bgmode=truecolor');
        SL.Add('bgart=/usr/share/backgrounds/pacalwmbg/pacalwm_bg_dark-mountain-range-silhouette-2.jpg');
      end
      else
      begin
        SL.Add('bgmode=vga');
        SL.Add('bgart=none');
      end;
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
      RawV := Trim(Copy(Line, p + 1, Length(Line)));
      V := LowerCase(RawV);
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
        if NumDesktops > 9 then NumDesktops := 9;
      end
      else if K = 'windlaunch' then
      begin
        if (V = 'pacal') or (V = 'rofi') then
          WinDLaunch := V;
      end
      else if K = 'bardisplay' then
      begin
        BarDisplay := StrToIntDef(V, 0);
        if BarDisplay < 0 then BarDisplay := 0;
      end
      else if K = 'bgart' then
      begin
        if LowerCase(RawV) = 'none' then BgArtPath := ''
        else BgArtPath := RawV;
      end
      else if K = 'bgmode' then
      begin
        if (V = 'mono') or (V = 'vga') or (V = 'truecolor') then
          BgArtMode := V;
      end
      else if K = 'lang' then
      begin
        if V <> '' then LangSetting := V else LangSetting := 'auto';
      end
      else if (Length(K) = 8) and (Copy(K, 1, 7) = 'desktop') and (K[8] in ['1'..'9']) then
        DesktopNames[Ord(K[8]) - Ord('0')] := Copy(RawV, 1, 12);
    end;
  finally
    SL.Free;
  end;
end;

function Tr(const key, defVal: string): string;
var
  i: Integer;
begin
  for i := 0 to High(TrKeys) do
    if TrKeys[i] = key then
    begin
      Result := TrVals[i];
      Exit;
    end;
  Result := defVal;
end;

procedure LoadLangFile(const path: string);
var
  SL: TStringList;
  i, p: Integer;
  line, k, v: string;
  found: Boolean;
  j: Integer;
begin
  if not FileExists(path) then Exit;
  SL := TStringList.Create;
  try
    SL.LoadFromFile(path);
    for i := 0 to SL.Count - 1 do
    begin
      line := SL[i];
      if (Trim(line) = '') or (Trim(line)[1] = '#') then Continue;
      p := Pos('=', line);
      if p <= 1 then Continue;
      k := Trim(Copy(line, 1, p - 1));
      v := Copy(line, p + 1, Length(line));
      found := False;
      for j := 0 to High(TrKeys) do
        if TrKeys[j] = k then
        begin
          TrVals[j] := v;
          found := True;
          Break;
        end;
      if not found then
      begin
        SetLength(TrKeys, Length(TrKeys) + 1);
        SetLength(TrVals, Length(TrVals) + 1);
        TrKeys[High(TrKeys)] := k;
        TrVals[High(TrVals)] := v;
      end;
    end;
  finally
    SL.Free;
  end;
end;

function IsReservedWinKey(c: Char): Boolean;
begin
  Result := UpCase(c) in ['P', 'D', 'C', 'E', 'G', 'H', 'V', 'L', 'Q', 'S', 'Z', 'Y', '0'..'9'];
end;

function PickTopMenuHk(const lbl: string; otherHk: Char): Char;
var
  c: Char;
begin
  Result := #0;
  if Length(lbl) = 0 then Exit;
  c := UpCase(lbl[1]);
  if (c in ['A'..'Z']) and (not IsReservedWinKey(c)) and (c <> otherHk) then
    Result := c;
end;

procedure LoadTranslations;
var
  loc, baseDir, langDir: string;
begin
  SetLength(TrKeys, 0);
  SetLength(TrVals, 0);

  if (LangSetting = '') or (LangSetting = 'auto') then
  begin
    loc := GetEnvironmentVariable('LC_ALL');
    if loc = '' then loc := GetEnvironmentVariable('LC_MESSAGES');
    if loc = '' then loc := GetEnvironmentVariable('LANG');
    if Length(loc) >= 2 then
      ActiveLang := LowerCase(Copy(loc, 1, 2))
    else
      ActiveLang := 'en';
  end
  else
    ActiveLang := LowerCase(LangSetting);

  langDir := '/usr/share/pacalwm/translations';
  if not DirectoryExists(langDir) then
  begin
    baseDir := ExtractFilePath(ParamStr(0)) + 'translations';
    if DirectoryExists(baseDir) then langDir := baseDir;
  end;

  LoadLangFile(langDir + '/en.lang');
  if ActiveLang <> 'en' then
  begin
    if FileExists(langDir + '/' + ActiveLang + '.lang') then
      LoadLangFile(langDir + '/' + ActiveLang + '.lang')
    else
      ActiveLang := 'en';
  end;

  WinMenuHk := PickTopMenuHk(Tr('bar.window', 'Window'), #0); // Window
  HelpMenuHk := PickTopMenuHk(Tr('bar.help', 'Help'), WinMenuHk); // Help
end;

procedure SaveBarDisplayConfig;
// Persists BarDisplay into ~/.pacal.conf so the top bar returns to the user's chosen display.
var
  Path, Line: string;
  SL: TStringList;
  i, p: Integer;
  found: Boolean;
begin
  Path := GetEnvironmentVariable('HOME') + '/.pacal.conf';
  for i := 1 to 9 do DesktopNames[i] := '';
  SL := TStringList.Create;
  try
    if FileExists(Path) then
      SL.LoadFromFile(Path);
    found := False;
    for i := 0 to SL.Count - 1 do
    begin
      Line := Trim(SL[i]);
      if (Line = '') or (Line[1] = '#') then Continue;
      p := Pos('=', Line);
      if (p > 0) and (LowerCase(Trim(Copy(Line, 1, p - 1))) = 'bardisplay') then
      begin
        SL[i] := 'bardisplay=' + IntToStr(BarDisplay);
        found := True;
        Break;
      end;
    end;
    if not found then
      SL.Add('bardisplay=' + IntToStr(BarDisplay));
    SL.SaveToFile(Path);
  finally
    SL.Free;
  end;
end;
