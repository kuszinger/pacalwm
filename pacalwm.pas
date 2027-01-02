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

{$I inc/types.inc}
{$I inc/utils.inc}
{$I inc/config.inc}
{$I inc/drawing.inc}
{$I inc/tray.inc}
{$I inc/windows.inc}
{$I inc/menus.inc}

var
  FontInfo: PXFontStruct;
  Ev: TXEvent;
  Fds: TFDSet;
  Tv: TTimeVal;
  LastTick: TDateTime;
  cx, cy, idx, nx, ny, nw, nh, dx, dy, i: Integer;
  fw, fh, maxW, maxH, maxX, maxY: Integer;
  tIdx, halfW, halfH: Integer;
  tAttr: TXWindowAttributes;
  splitUsed: Boolean;
  pRoot, pChild: TWindow;
  pRx, pRy, pWx, pWy: cint;
  pMask: cuint;
  mIdx, topY: Integer;
  sizeHints: TXSizeHints;
  hintsSupplied: clong;
  hasSizeHint, isTiny, hasSibling, gotHints, hasFixedSize, anyUrgent: Boolean;
  minFW, minFH, minNW, minNH, availH, k: Integer;
  winPid: LongInt;
  ReloadRequested: Boolean = False;
  M: TMonitor;
  attr: TXWindowAttributes;
  ks: TKeySym;
  supportedAtoms: array[0..3] of TAtom;
  sa: SigActionRec;
  kc: TKeyCode;
  wmCheckAtom, wmNameAtom, utf8Atom: TAtom;
  wmNameStr: string;
  missingCharsets: PPChar;
  missingCount: cint;
  defStr: PChar;

function setlocale(category: cint; locale: PChar): PChar; cdecl; external 'c';

procedure HandleSIGUSR1(sig: cint); cdecl;
begin
  ReloadRequested := True;
end;

begin
  // Main entry point and event loop of PacalWM.
  // Connects to X11, configures error handling, grabs global hotkeys, creates the top status bar,
  // and manages window reparenting, dragging, resizing, and menu interaction.
  Randomize;
  SetLength(Frames, 0);
  LoadConfig;
  LoadTranslations;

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
  DetectMonitors;

  NetSupportedAtom := XInternAtom(Dpy, '_NET_SUPPORTED', False);
  NetWmStateAtom := XInternAtom(Dpy, '_NET_WM_STATE', False);
  NetWmStateFullscreenAtom := XInternAtom(Dpy, '_NET_WM_STATE_FULLSCREEN', False);
  NetActiveWindowAtom := XInternAtom(Dpy, '_NET_ACTIVE_WINDOW', False);
  NetWmStateDemandsAttentionAtom := XInternAtom(Dpy, '_NET_WM_STATE_DEMANDS_ATTENTION', False);
  supportedAtoms[0] := NetWmStateAtom;
  supportedAtoms[1] := NetWmStateFullscreenAtom;
  supportedAtoms[2] := NetActiveWindowAtom;
  supportedAtoms[3] := NetWmStateDemandsAttentionAtom;
  XChangeProperty(Dpy, Root, NetSupportedAtom, 4 {XA_ATOM}, 32,
    PropModeReplace, @supportedAtoms[0], 4);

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
  XSelectInput(Dpy, Root, SubstructureRedirectMask or SubstructureNotifyMask or StructureNotifyMask or ButtonPressMask or KeyPressMask);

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
  setlocale(6, ''); // LC_ALL = 6 on Linux
  XSetLocaleModifiers('');
  missingCharsets := nil;
  missingCount := 0;
  defStr := nil;
  FontSet := XCreateFontSet(Dpy, '-*-fixed-bold-r-*-*-18-*-*-*-*-*-*-*,-*-fixed-medium-r-*-*-20-*-*-*-*-*-*-*,-*-fixed-medium-r-*-*-18-*-*-*-*-*-*-*,-*-fixed-medium-r-*-*-16-*-*-*-*-*-*-*,*', @missingCharsets, @missingCount, @defStr);
  if missingCharsets <> nil then
    XFreeStringList(missingCharsets);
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
  ApplyDesktopBackground;

  // Win + Shift + Arrows: Swap window geometry in that direction
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Up), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Down), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Left), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Right), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Up), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Down), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Return shortcuts: Alt+Enter or Win+Enter (Launch terminal)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Return), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Return), Mod1Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Return), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Return), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_F4), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Tab), Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Tab), Mod1Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Tab), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_Tab), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_BackSpace), ControlMask or Mod1Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Win + P, W, H for top bar menus
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_p), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_p), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_w), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_w), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_h), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_h), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_v), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_v), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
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
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_g), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_g), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_z), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_z), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_z), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_z), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_y), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_y), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_y), Mod4Mask or ShiftMask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_y), Mod4Mask or ShiftMask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabButton(Dpy, Button1, Mod4Mask, Root, 1, ButtonPressMask or ButtonReleaseMask or PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None);
  XGrabButton(Dpy, Button1, Mod4Mask or Mod2Mask, Root, 1, ButtonPressMask or ButtonReleaseMask or PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None);

  // Win + L (Lock screen)
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_l), Mod4Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  XGrabKey(Dpy, XKeysymToKeycode(Dpy, XK_l), Mod4Mask or Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);

  // Hardware audio keys (XF86Audio*)
  kc := XKeysymToKeycode(Dpy, XF86XK_AudioRaiseVolume);
  if kc <> 0 then
  begin
    XGrabKey(Dpy, kc, 0, Root, 1, GrabModeAsync, GrabModeAsync);
    XGrabKey(Dpy, kc, Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  end;
  kc := XKeysymToKeycode(Dpy, XF86XK_AudioLowerVolume);
  if kc <> 0 then
  begin
    XGrabKey(Dpy, kc, 0, Root, 1, GrabModeAsync, GrabModeAsync);
    XGrabKey(Dpy, kc, Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  end;
  kc := XKeysymToKeycode(Dpy, XF86XK_AudioMute);
  if kc <> 0 then
  begin
    XGrabKey(Dpy, kc, 0, Root, 1, GrabModeAsync, GrabModeAsync);
    XGrabKey(Dpy, kc, Mod2Mask, Root, 1, GrabModeAsync, GrabModeAsync);
  end;

  TopBarWin := XCreateSimpleWindow(Dpy, Root,
    Monitors[GetBarMonIdx].X, Monitors[GetBarMonIdx].Y,
    Monitors[GetBarMonIdx].W, CharH, 0, 0, VGA_GRAY);
  XSelectInput(Dpy, TopBarWin, ExposureMask or ButtonPressMask or SubstructureNotifyMask);

  // Advertise EWMH WM identity so GTK3/Firefox trusts _NET_SUPPORTED
  wmCheckAtom := XInternAtom(Dpy, '_NET_SUPPORTING_WM_CHECK', False);
  wmNameAtom := XInternAtom(Dpy, '_NET_WM_NAME', False);
  utf8Atom := XInternAtom(Dpy, 'UTF8_STRING', False);
  XChangeProperty(Dpy, Root, wmCheckAtom, 33 {XA_WINDOW}, 32, PropModeReplace, @TopBarWin, 1);
  XChangeProperty(Dpy, TopBarWin, wmCheckAtom, 33 {XA_WINDOW}, 32, PropModeReplace, @TopBarWin, 1);
  wmNameStr := 'PacalWM';
  XChangeProperty(Dpy, TopBarWin, wmNameAtom, utf8Atom, 8, PropModeReplace, PByte(PChar(wmNameStr)), Length(wmNameStr));
  InitSystray;
  XMapWindow(Dpy, TopBarWin);
  RedrawTopBar;

  FillChar(sa, SizeOf(sa), 0);
  sa.sa_Handler := SigActionHandler(SIG_DFL);
  fpSigAction(SIGCHLD, @sa, nil);
  fpSignal(SIGUSR1, @HandleSIGUSR1);

  LastTick := Now;
  while True do
  begin
    if ReloadRequested then
    begin
      ReloadRequested := False;
      ReloadConfiguration;
    end;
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
              begin
                if (attr.override_redirect = 0) and (attr.x = 0) and (attr.y = 0) and (attr.width > 1) and (attr.height > 1) then
                begin
                  mIdx := GetActiveMonitor;
                  if Length(Monitors) > 0 then M := Monitors[mIdx]
                  else begin M.X := 0; M.Y := 0; M.W := ScrW; M.H := ScrH; end;
                  XMoveWindow(Dpy, Ev.xmaprequest.window, M.X + (M.W - attr.width) div 2, M.Y + (M.H - attr.height) div 2);
                end;
                XMapWindow(Dpy, Ev.xmaprequest.window);
              end
              else
              begin
                idx := Length(Frames);
                SetLength(Frames, idx + 1);
                Frames[idx].Client := Ev.xmaprequest.window;
                Frames[idx].Title := FetchTitle(Frames[idx].Client);
                if Frames[idx].AppName = '' then Frames[idx].AppName := FetchAppName(Frames[idx].Client);
                Frames[idx].Maximized := False;
                Frames[idx].Minimized := False;
                Frames[idx].SavedX := 0;
                Frames[idx].SavedY := 0;
                Frames[idx].SavedW := 0;
                Frames[idx].SavedH := 0;
                Frames[idx].Desktop := CurrentDesktop;
                Frames[idx].TileWin := 0;
                Frames[idx].Fullscreen := False;
                Frames[idx].AlwaysOnTop := IsPiPWindow(Frames[idx].Client);
                Frames[idx].Sticky := Frames[idx].AlwaysOnTop;
                if not TileRandom then
                  Frames[idx].TileBg := TileColor
                else
                  Frames[idx].TileBg := GetRandomTileBg;

                // Determine monitor under mouse pointer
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
                if mIdx = GetBarMonIdx then topY := M.Y + CharH else topY := M.Y;

                // Enforce minimum opening size only for first/main unhinted or tiny app windows
                // (at least 3/5 of monitor width and 3/4 of available height, char-aligned)
                nw := attr.width;
                nh := attr.height;
                gotHints := XGetWMNormalHints(Dpy, Ev.xmaprequest.window, @sizeHints, @hintsSupplied) <> 0;
                hasSizeHint := gotHints and ((sizeHints.flags and (PSize or USSize)) <> 0);
                hasFixedSize := gotHints and ((sizeHints.flags and PMinSize) <> 0) and
                                ((sizeHints.flags and PMaxSize) <> 0) and
                                (sizeHints.min_width = sizeHints.max_width) and
                                (sizeHints.min_height = sizeHints.max_height);
                isTiny := (nw < CharW * 20) or (nh < CharH * 10);
                hasSibling := False;
                winPid := GetWindowPID(Ev.xmaprequest.window);
                if winPid > 0 then
                  for k := 0 to idx - 1 do
                    if GetWindowPID(Frames[k].Client) = winPid then
                    begin
                      hasSibling := True;
                      Break;
                    end;
                if ((not hasSizeHint) or isTiny) and (not hasFixedSize) and (not hasSibling) and
                   (not IsDialogOrUtility(Ev.xmaprequest.window)) and
                   (Frames[idx].Title <> 'About Pacal WM') and
                   (Frames[idx].Title <> 'Pacal WM Shortcuts') then
                begin
                  availH := (M.Y + M.H) - topY;
                  minFW := ((M.W * 3 div 5) div CharW) * CharW;
                  minFH := ((availH * 3 div 4) div CharH) * CharH;
                  minNW := minFW - BORDER_SIDE * 2;
                  minNH := minFH - TitleH - BORDER_BOTTOM;
                  if nw < minNW then nw := minNW;
                  if nh < minNH then nh := minNH;
                end;

                // Clamp opening window size if it exceeds monitor dimensions
                maxW := M.W - BORDER_SIDE * 2;
                maxH := (M.Y + M.H) - topY - TitleH - BORDER_BOTTOM;
                if nw > maxW then nw := maxW;
                if nh > maxH then nh := maxH;

                fw := nw + BORDER_SIDE * 2;
                fh := nh + TitleH + BORDER_BOTTOM;

                splitUsed := False;
                if (PendingSplitMode <> psNone) and (Frames[idx].Title <> 'About Pacal WM') and
                   (Frames[idx].Title <> 'Pacal WM Shortcuts') and
                   (not Frames[idx].AlwaysOnTop) then
                begin
                  tIdx := FindByClient(PendingSplitClient);
                  if (tIdx >= 0) and (tIdx <> idx) and (not Frames[tIdx].Minimized) and
                     (Frames[tIdx].Desktop = CurrentDesktop) and
                     (XGetWindowAttributes(Dpy, Frames[tIdx].FrameWin, @tAttr) <> 0) then
                  begin
                    Frames[tIdx].Maximized := False;
                    if PendingSplitMode = psHoriz then
                    begin
                      halfW := tAttr.width div 2;
                      ResizeFrame(tIdx, halfW, tAttr.height);
                      nx := tAttr.x + halfW;
                      ny := tAttr.y;
                      fw := tAttr.width - halfW;
                      fh := tAttr.height;
                    end
                    else
                    begin
                      halfH := tAttr.height div 2;
                      ResizeFrame(tIdx, tAttr.width, halfH);
                      nx := tAttr.x;
                      ny := tAttr.y + halfH;
                      fw := tAttr.width;
                      fh := tAttr.height - halfH;
                    end;
                    nw := fw - BORDER_SIDE * 2;
                    nh := fh - TitleH - BORDER_BOTTOM;
                    if nw < 100 then nw := 100;
                    if nh < 60 then nh := 60;
                    splitUsed := True;
                    LastSplitClient := Frames[idx].Client;
                    LastSplitTime := Now;
                  end;
                  PendingSplitMode := psNone;
                  PendingSplitClient := 0;
                  RedrawTopBar;
                end;

                if not splitUsed then
                begin
                  // Random placement keeping LR corner within monitor boundaries
                  maxX := M.X + M.W - fw;
                  maxY := M.Y + M.H - fh;
                  if maxX < M.X + 20 then maxX := M.X + 20;
                  if maxY < topY + 6 then maxY := topY + 6;

                  if (Frames[idx].Title = 'About Pacal WM') or (Frames[idx].Title = 'Pacal WM Shortcuts') then
                  begin
                    nx := M.X + (M.W - fw) div 2;
                    ny := topY + ((M.Y + M.H - topY) - fh) div 2;
                  end
                  else if Frames[idx].AlwaysOnTop then
                  begin
                    nx := M.X + M.W - fw - CharW;
                    ny := M.Y + M.H - fh - CharH;
                  end
                  else
                  begin
                    nx := (M.X + 20) + Random(maxX - (M.X + 20) + 1);
                    ny := (topY + 6) + Random(maxY - (topY + 6) + 1);
                  end;
                  if nx + fw > M.X + M.W then nx := M.X + M.W - fw;
                  if ny + fh > M.Y + M.H then ny := M.Y + M.H - fh;
                  if nx < M.X then nx := M.X;
                  if ny < topY then ny := topY;
                  nx := M.X + ((nx - M.X) div CharW) * CharW;
                  ny := topY + ((ny - topY) div CharH) * CharH;
                  if nx < M.X then nx := M.X;
                  if ny < topY then ny := topY;
                end;

                Frames[idx].ShadowWin := XCreateSimpleWindow(
                  Dpy, Root, nx + CharW, ny + CharH,
                  fw, fh, 0, 0, VGA_DARK_GRAY);
                XSelectInput(Dpy, Frames[idx].ShadowWin, ExposureMask);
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
                ResetWinHistory(idx);
              end;
            end;
          end;
        ConfigureRequest:
          begin
            idx := FindByClient(Ev.xconfigurerequest.window);
            if idx >= 0 then
            begin
              if (Ev.xconfigurerequest.window = LastSplitClient) and
                 ((Now - LastSplitTime) * 86400 < 1.0) then
                SendConfigureNotify(idx)
              else
                ResizeFrame(idx, Ev.xconfigurerequest.width + BORDER_SIDE * 2,
                  Ev.xconfigurerequest.height + TitleH + BORDER_BOTTOM);
            end
            else
              XResizeWindow(Dpy, Ev.xconfigurerequest.window,
                Ev.xconfigurerequest.width, Ev.xconfigurerequest.height);
          end;
        ConfigureNotify:
          begin
            if Ev.xconfigure.window = Root then
            begin
              ScrW := Ev.xconfigure.width;
              ScrH := Ev.xconfigure.height;
              HandleDisplayChange;
            end;
          end;
        UnmapNotify, DestroyNotify:
          begin
            if Ev._type = UnmapNotify then
            begin
              UndockTrayIcon(Ev.xunmap.window);
              idx := FindByClient(Ev.xunmap.window);
              if (PendingSplitMode <> psNone) and (Ev.xunmap.window = PendingSplitClient) then
              begin
                PendingSplitMode := psNone;
                PendingSplitClient := 0;
                RedrawTopBar;
              end;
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
                for i := 0 to High(MRU) do
                begin
                  nx := FindByClient(MRU[i]);
                  if (nx >= 0) and (Frames[nx].Desktop = CurrentDesktop) and (not Frames[nx].Minimized) then
                  begin
                    FocusFrame(nx);
                    Break;
                  end;
                end;
                if FocusedIdx = -1 then
                begin
                  for i := High(Frames) downto 0 do
                    if (Frames[i].Desktop = CurrentDesktop) and (not Frames[i].Minimized) then
                    begin
                      FocusFrame(i);
                      Break;
                    end;
                end;
                if FocusedIdx = -1 then
                  XSetInputFocus(Dpy, Root, RevertToPointerRoot, CurrentTime);
              end
              else if FocusedIdx = Length(Frames) then
                FocusedIdx := idx;
              if ShuttingDown and (Length(Frames) = 0) then
              begin
                XSync(Dpy, False);
                Halt(0);
              end
              else if ShuttingDown and (ShutdownWin <> 0) then
                RedrawShutdownDialog;
            end;
          end;
        ClientMessage:
          begin
            if (Ev.xclient.message_type = TrayOpcodeAtom) and (Ev.xclient.window = TopBarWin) then
            begin
              if Ev.xclient.data.l[1] = 0 then // SYSTEM_TRAY_REQUEST_DOCK
                DockTrayIcon(TWindow(Ev.xclient.data.l[2]));
            end
            else if Ev.xclient.message_type = NetActiveWindowAtom then
            begin
              idx := FindByClient(Ev.xclient.window);
              if idx >= 0 then
              begin
                if Frames[idx].Desktop <> CurrentDesktop then
                begin
                  DesktopUrgent[Frames[idx].Desktop] := True;
                  UrgentBlinkOn := True;
                  RedrawTopBar;
                end
                else if not Frames[idx].Minimized then
                  FocusFrame(idx);
              end;
            end
            else if Ev.xclient.message_type = NetWmStateAtom then
            begin
              idx := FindByClient(Ev.xclient.window);
              if (idx >= 0) and
                 ((TAtom(Ev.xclient.data.l[1]) = NetWmStateFullscreenAtom) or
                  (TAtom(Ev.xclient.data.l[2]) = NetWmStateFullscreenAtom)) then
              begin
                case Ev.xclient.data.l[0] of
                  0: SetFullscreen(idx, False);
                  1: SetFullscreen(idx, True);
                  2: SetFullscreen(idx, not Frames[idx].Fullscreen);
                end;
              end
              else if (idx >= 0) and
                      ((TAtom(Ev.xclient.data.l[1]) = NetWmStateDemandsAttentionAtom) or
                       (TAtom(Ev.xclient.data.l[2]) = NetWmStateDemandsAttentionAtom)) then
              begin
                if ((Ev.xclient.data.l[0] = 1) or (Ev.xclient.data.l[0] = 2)) and
                   (Frames[idx].Desktop <> CurrentDesktop) then
                begin
                  DesktopUrgent[Frames[idx].Desktop] := True;
                  UrgentBlinkOn := True;
                  RedrawTopBar;
                end;
              end;
            end;
          end;
        Expose:
          if Ev.xexpose.count = 0 then
          begin
            if (ShutdownWin <> 0) and (Ev.xexpose.window = ShutdownWin) then RedrawShutdownDialog
            else if Ev.xexpose.window = TopBarWin then RedrawTopBar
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
                if Frames[idx].AppName = '' then Frames[idx].AppName := FetchAppName(Frames[idx].Client);
              RedrawFrame(idx);
              if Frames[idx].TileWin <> 0 then RedrawTile(idx);
            end;
          end;
        ButtonPress:
          begin
            begin
              idx := FindByClient(Ev.xbutton.window);
              if idx >= 0 then
              begin
                if MenuOpen or SubMenuOpen then
                  CloseMenus;
                if idx <> FocusedIdx then
                  FocusFrame(idx);
                XAllowEvents(Dpy, ReplayPointer, CurrentTime);
              end
              else if Ev.xbutton.window = TopBarWin then
              begin
                if (Ev.xbutton.x >= VolX) and (Ev.xbutton.x <= VolEnd) then
                begin
                  if Ev.xbutton.button = 1 then
                  begin
                    VolumeToggleMute;
                    RedrawTopBar;
                  end
                  else if Ev.xbutton.button = 3 then
                    VolumeOpenMixer
                  else if Ev.xbutton.button = 4 then
                  begin
                    VolumeStepUp;
                    RedrawTopBar;
                  end
                  else if Ev.xbutton.button = 5 then
                  begin
                    VolumeStepDown;
                    RedrawTopBar;
                  end;
                end
                else if Ev.xbutton.x < WinMenuX then OpenMainMenu(Monitors[GetBarMonIdx].X + 8, Monitors[GetBarMonIdx].Y + CharH)
                else if (Ev.xbutton.x >= WinMenuX) and (Ev.xbutton.x < WinMenuEnd) then OpenWindowMenu(Monitors[GetBarMonIdx].X + WinMenuX, Monitors[GetBarMonIdx].Y + CharH)
                else if (Ev.xbutton.x >= HelpMenuX) and (Ev.xbutton.x < HelpMenuEnd) then OpenHelpMenu(Monitors[GetBarMonIdx].X + HelpMenuX, Monitors[GetBarMonIdx].Y + CharH)
                else if (Ev.xbutton.x >= DskX) and (Ev.xbutton.x < DskEnd) then
                begin
                  for i := 1 to NumDesktops do
                    if (Ev.xbutton.x >= DskBtnX[i]) and (Ev.xbutton.x < DskBtnEnd[i]) then
                    begin
                      SwitchDesktop(i);
                      Break;
                    end;
                end
                else if (Ev.xbutton.x >= NetX) and (Ev.xbutton.x <= NetEnd) then OpenNetMenu;
              end
            else if SubMenuOpen and (Ev.xbutton.window = SubMenu.Win) then
              HandleMenuClick(SubMenu, Ev.xbutton.y)
            else if (ShutdownWin <> 0) and (Ev.xbutton.window = ShutdownWin) then
            begin
              if (Ev.xbutton.y >= ShutdownBtnY) and (Ev.xbutton.y <= ShutdownBtnY + 24) then
              begin
                if (Ev.xbutton.x >= ShutdownForceBtnX) and (Ev.xbutton.x <= ShutdownForceBtnX + ShutdownForceBtnW) then
                  ForceShutdownWM
                else if (Ev.xbutton.x >= ShutdownCancelBtnX) and (Ev.xbutton.x <= ShutdownCancelBtnX + ShutdownCancelBtnW) then
                begin
                  ShuttingDown := False;
                  CloseShutdownDialog;
                end;
              end
              else if (Ev.xbutton.y >= 42) and (Ev.xbutton.y < ShutdownBtnY) then
              begin
                i := (Ev.xbutton.y - 42) div 22;
                if (i >= 0) and (i <= High(Frames)) then
                begin
                  if Frames[i].Desktop <> CurrentDesktop then
                    SwitchDesktop(Frames[i].Desktop);
                  FocusFrame(i);
                  XRaiseWindow(Dpy, ShutdownWin);
                end;
              end;
            end
            else if (Ev.xbutton.window = Root) and ((Ev.xbutton.state and Mod4Mask) <> 0) and (Ev.xbutton.button = Button1) and
                    (Ev.xbutton.subwindow <> None) and (Ev.xbutton.subwindow <> TopBarWin) then
            begin
              idx := FindByFrame(Ev.xbutton.subwindow);
              if idx < 0 then idx := FindByClient(Ev.xbutton.subwindow);
              if idx >= 0 then
              begin
                FocusFrame(idx);
                if (not Frames[idx].Maximized) and (XGetWindowAttributes(Dpy, Frames[idx].FrameWin, @attr) <> 0) then
                begin
                  DragMode := 1;
                  DragIdx := idx;
                  DragUnmanagedWin := 0;
                  DragStartX := Ev.xbutton.x_root;
                  DragStartY := Ev.xbutton.y_root;
                  DragOrigX := attr.x;
                  DragOrigY := attr.y;
                end;
              end
              else if XGetWindowAttributes(Dpy, Ev.xbutton.subwindow, @attr) <> 0 then
              begin
                DragMode := 3;
                DragIdx := -1;
                DragUnmanagedWin := Ev.xbutton.subwindow;
                DragStartX := Ev.xbutton.x_root;
                DragStartY := Ev.xbutton.y_root;
                DragOrigX := attr.x;
                DragOrigY := attr.y;
              end;
            end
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
                        if DragMode <> 0 then
            begin
              if DragIdx >= 0 then RecordSingleSnap(DragIdx);
              DragMode := 0;
              DragUnmanagedWin := 0;
              RestackWindows;
            end;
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
            else if (DragMode = 3) and (DragUnmanagedWin <> 0) then
              XMoveWindow(Dpy, DragUnmanagedWin,
                DragOrigX + (Ev.xmotion.x_root - DragStartX),
                DragOrigY + (Ev.xmotion.y_root - DragStartY))
            else if (DragMode > 0) and (DragIdx >= 0) and (DragIdx <= High(Frames)) then
            begin
              dx := Ev.xmotion.x_root - DragStartX;
              dy := Ev.xmotion.y_root - DragStartY;
              if DragMode = 1 then
              begin
                if Frames[DragIdx].Maximized and ((dx <> 0) or (dy <> 0)) then
                begin
                  Frames[DragIdx].Maximized := False;
                  RedrawFrame(DragIdx);
                end;
                nx := ((DragOrigX + dx) div CharW) * CharW;
                ny := ((DragOrigY + dy) div CharH) * CharH;
                if ny < CharH then ny := CharH;
                XMoveWindow(Dpy, Frames[DragIdx].FrameWin, nx, ny);
                XMoveWindow(Dpy, Frames[DragIdx].ShadowWin, nx + CharW, ny + CharH);
                SendConfigureNotify(DragIdx);
              end
              else if DragMode = 2 then
              begin
                if Frames[DragIdx].Maximized and ((dx <> 0) or (dy <> 0)) then
                  Frames[DragIdx].Maximized := False;
                nw := ((DragOrigX + dx) div CharW) * CharW;
                nh := ((DragOrigY + dy) div CharH) * CharH;
                ResizeFrame(DragIdx, nw, nh);
              end;
            end;
          end;
        ButtonRelease:
          begin
            if (DragMode = 1) and (DragIdx >= 0) and (DragIdx <= High(Frames)) then
            begin
              // Force window below top bar if released overlapping it
              if XGetWindowAttributes(Dpy, Frames[DragIdx].FrameWin, @attr) <> 0 then
              begin
                if attr.y < CharH then
                begin
                  XMoveWindow(Dpy, Frames[DragIdx].FrameWin, attr.x, CharH);
                  XMoveWindow(Dpy, Frames[DragIdx].ShadowWin, attr.x + CharW, CharH + CharH);
                  SendConfigureNotify(DragIdx);
                end;
              end;
            end;
            if DragMode <> 0 then
            begin
              if DragIdx >= 0 then RecordSingleSnap(DragIdx);
              DragMode := 0;
              DragUnmanagedWin := 0;
              RestackWindows;
            end;
          end;
        KeyPress:
          begin
            ks := XKeycodeToKeysym(Dpy, Ev.xkey.keycode, 0);
            if SubMenuOpen then
            begin
              if ks = XK_Escape then
              begin
                CloseSubmenu;
                Continue;
              end
              else if HandleMenuKey(SubMenu, ks) then
                Continue;
            end
            else if MenuOpen then
            begin
              if ks = XK_Escape then
              begin
                CloseMenus;
                Continue;
              end
              else if HandleMenuKey(MainMenu, ks) then
                Continue;
            end;

            if (ks = XK_BackSpace) and ((Ev.xkey.state and (ControlMask or Mod1Mask)) = (ControlMask or Mod1Mask)) then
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
            else if (ks = XK_g) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              GrowFocusedWindow
            else if ((ks = XK_z) or (ks = XK_Z)) and ((Ev.xkey.state and Mod4Mask) <> 0) then
            begin
              if (Ev.xkey.state and ShiftMask) <> 0 then DoSingleUndo else DoGlobalUndo;
            end
            else if ((ks = XK_y) or (ks = XK_Y)) and ((Ev.xkey.state and Mod4Mask) <> 0) then
            begin
              if (Ev.xkey.state and ShiftMask) <> 0 then DoSingleRedo else DoGlobalRedo;
            end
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
            else if (ks = XK_Left) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) then
              SwapDirectionalWindow(ndLeft)
            else if (ks = XK_Right) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) then
              SwapDirectionalWindow(ndRight)
            else if (ks = XK_Up) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) then
              SwapDirectionalWindow(ndUp)
            else if (ks = XK_Down) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) then
              SwapDirectionalWindow(ndDown)
            else if (ks = XK_Left) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndLeft)
            else if (ks = XK_Right) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndRight)
            else if (ks = XK_Up) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndUp)
            else if (ks = XK_Down) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              NavigateFocus(ndDown)
            else if (ks = XK_p) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              OpenMainMenu(Monitors[GetBarMonIdx].X + 8, Monitors[GetBarMonIdx].Y + CharH)
            else if (ks = XK_w) and ((Ev.xkey.state and Mod4Mask) <> 0) then
              OpenWindowMenu(Monitors[GetBarMonIdx].X + 68, Monitors[GetBarMonIdx].Y + CharH)
            else if (ks = XK_h) and ((Ev.xkey.state and Mod4Mask) <> 0) then
            begin
              if (FocusedIdx >= 0) and (not Frames[FocusedIdx].Minimized) then
              begin
                if (PendingSplitMode = psHoriz) and (PendingSplitClient = Frames[FocusedIdx].Client) then
                begin
                  PendingSplitMode := psNone;
                  PendingSplitClient := 0;
                end
                else
                begin
                  PendingSplitMode := psHoriz;
                  PendingSplitClient := Frames[FocusedIdx].Client;
                end;
                RedrawTopBar;
              end;
            end
            else if (ks = XK_v) and ((Ev.xkey.state and Mod4Mask) <> 0) then
            begin
              if (FocusedIdx >= 0) and (not Frames[FocusedIdx].Minimized) then
              begin
                if (PendingSplitMode = psVert) and (PendingSplitClient = Frames[FocusedIdx].Client) then
                begin
                  PendingSplitMode := psNone;
                  PendingSplitClient := 0;
                end
                else
                begin
                  PendingSplitMode := psVert;
                  PendingSplitClient := Frames[FocusedIdx].Client;
                end;
                RedrawTopBar;
              end;
            end
            else if (ks = XK_Return) and (((Ev.xkey.state and Mod1Mask) <> 0) or ((Ev.xkey.state and Mod4Mask) <> 0)) then
              SpawnCmd('alacritty 2>/dev/null || uxterm 2>/dev/null || xterm')
            else if (ks = XK_F4) and ((Ev.xkey.state and Mod1Mask) <> 0) and (FocusedIdx >= 0) then
              CloseFrame(FocusedIdx)
            else if (ks = XK_q) and ((Ev.xkey.state and (Mod4Mask or ShiftMask)) = (Mod4Mask or ShiftMask)) and (FocusedIdx >= 0) then
              CloseFrame(FocusedIdx)
            else if (ks = XK_Tab) and (((Ev.xkey.state and Mod1Mask) <> 0) or ((Ev.xkey.state and Mod4Mask) <> 0)) then
              CycleFocus
            else if ks = XF86XK_AudioRaiseVolume then
            begin
              VolumeStepUp;
              RedrawTopBar;
            end
            else if ks = XF86XK_AudioLowerVolume then
            begin
              VolumeStepDown;
              RedrawTopBar;
            end
            else if ks = XF86XK_AudioMute then
            begin
              VolumeToggleMute;
              RedrawTopBar;
            end;
          end;
      end;
    end;
    anyUrgent := False;
    for i := 1 to NumDesktops do
      if DesktopUrgent[i] then begin anyUrgent := True; Break; end;
    if (anyUrgent and ((Now - LastTick) * 86400 >= 1.0)) or
       ((not anyUrgent) and ((Now - LastTick) * 86400 >= 2.0)) then
    begin
      UrgentBlinkOn := not UrgentBlinkOn;
      RedrawTopBar;
      LastTick := Now;
    end;
    if ShuttingDown then
    begin
      if Length(Frames) = 0 then
      begin
        XSync(Dpy, False);
        Halt(0);
      end
      else if (ShutdownWin = 0) and ((Now - ShutdownStartTime) * 86400 >= 2.0) then
        OpenShutdownDialog;
    end;
    fpFD_ZERO(Fds);
    fpFD_SET(ConnectionNumber(Dpy), Fds);
    Tv.tv_sec := 1;
    Tv.tv_usec := 0;
    fpSelect(ConnectionNumber(Dpy) + 1, @Fds, nil, nil, @Tv);
  end;
end.
