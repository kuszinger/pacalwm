{
  PacalWM - FreeDesktop System Tray implementation
}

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
      Exit;
    end;
  end;
end;
