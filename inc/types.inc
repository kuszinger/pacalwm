{
  PacalWM - Types, Constants and Global Variables
}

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

  // Frame geometry & desktop tile constants
  BORDER_SIDE    = 6;
  BORDER_BOTTOM  = 8;
  TILE_W         = 88;
  TILE_H         = 116;
  TILE_GAP       = 6;

  // Multimedia volume keysyms
  XF86XK_AudioLowerVolume = $1008FF11;
  XF86XK_AudioMute        = $1008FF12;
  XF86XK_AudioRaiseVolume = $1008FF13;

  // Random dark VGA palette used for minimized desktop tiles when tilecolor=random
  DARK_NORMAL_VGA: array[0..5] of culong = (
    $000000, // Black
    $0000AA, // Dark Blue
    $00AA00, // Dark Green
    $AA0000, // Red
    $AA00AA, // Magenta
    $AA5500  // Brown
  );

type
  TPendingSplit = (psNone, psHoriz, psVert); // Armed Win+H / Win+V split for next mapped window
  TNavDirection = (ndLeft, ndRight, ndUp, ndDown);

  TMonitor = record // Active XRandR display rectangle
    X, Y, W, H: Integer;
    Name: string;
  end;

  TMenuAction = (maExec, maSubmenu, maTile, maCascade, maMinimizeAll, maRestoreAll, maMoveBar, maTerm, maCloseWin, maNextWin, maSettings, maReloadConfig, maHelpUrl, maShortcuts, maAbout, maExit, maFocusWin, maLockScreen, maSep, maNoop);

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

  TGeomSnap = record
    Seq: Int64;
    X, Y, W, H: Integer;
    Minimized, Maximized: Boolean;
  end;

  TZOrderSnap = record
    Seq: Int64;
    Desktop: Integer;
    Order: array of TWindow;
  end;

  TFrame = record // Tracked client window, its Pacal WM frame, drop shadow, and minimized tile
    Client: TWindow;
    FrameWin: TWindow;
    ShadowWin: TWindow;
    TileWin: TWindow;
    Title: string;
    AppName: string;
    Hist: array of TGeomSnap;
    HistPos: Integer;
    Maximized: Boolean;
    Minimized: Boolean;
    SavedX, SavedY, SavedW, SavedH: Integer;
    TileBg: culong;
    Desktop: Integer;
    RestoreSaved: Boolean;
    TileSavedX, TileSavedY, TileSavedW, TileSavedH: Integer;
    Fullscreen: Boolean;
    FsSavedX, FsSavedY, FsSavedW, FsSavedH: Integer;
    AlwaysOnTop: Boolean;
    Sticky: Boolean;
  end;

var
  Dpy: PDisplay;
  ScreenNum: cint;
  Root: TWindow;
  ScrW, ScrH: Integer;
  MainGC, MenuGC, SGC: TGC;
  Stipple: TPixmap;

  // Character-cell grid dimensions (loaded from ~/.pacal.conf)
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

  // Hit-test X ranges on TopBarWin for desktops, volume, net, and systray
  NumDesktops: Integer = 4;
  CurrentDesktop: Integer = 1;
  DskX: Integer = 202;
  DskEnd: Integer = 314;
  TrayIcons: array of TWindow;
  TrayAtom, TrayOpcodeAtom, ManagerAtom: TAtom;
  NetSupportedAtom, NetWmStateAtom, NetWmStateFullscreenAtom: TAtom;
  NetActiveWindowAtom, NetWmStateDemandsAttentionAtom: TAtom;
  TrayX: Integer = 400;
  InfoX: Integer = 100;
  VolX: Integer = 100;
  VolEnd: Integer = 190;
  NetX: Integer = 208;
  NetEnd: Integer = 288;

  // Managed windows, focus state, and pending split state
  Frames: array of TFrame;
  FocusedIdx: Integer = -1;
  PendingSplitMode: TPendingSplit = psNone;
  PendingSplitClient: TWindow = 0;
  LastSplitClient: TWindow = 0;
  LastSplitTime: TDateTime = 0;
  LastMinAll: array of TWindow;
  DesktopLastFocused: array[1..9] of TWindow;
  DesktopUrgent: array[1..9] of Boolean;
  UrgentBlinkOn: Boolean = True;
  DesktopNames: array[1..9] of string;
  DskBtnX: array[1..9] of Integer;
  DskBtnEnd: array[1..9] of Integer;

  DragMode: Integer = 0; // 0=none, 1=move, 2=resize
  DragIdx: Integer = -1;
  DragUnmanagedWin: TWindow = 0;
  DragStartX, DragStartY, DragOrigX, DragOrigY: Integer;

  Monitors: array of TMonitor;
  BarDisplay: Integer = 0;
  BgArtPath: string = '';
  BgArtMode: string = 'vga';
  BgArtPixmap: TPixmap = 0;

  FontSet: PXOC = nil;
  UndoSeq: Int64 = 0;
  InUndoRedo: Boolean = False;
  ZOrderHist: array of TZOrderSnap;
  LangSetting: string = 'auto';
  ActiveLang: string = 'en';
  TrKeys: array of string;
  TrVals: array of string;
  WinMenuX: Integer = 66; WinMenuEnd: Integer = 138;
  HelpMenuX: Integer = 138; HelpMenuEnd: Integer = 196;
  WinMenuHk: Char = 'W'; HelpMenuHk: Char = 'H';

  MainMenu, SubMenu: TPopupMenu;
  MenuOpen: Boolean = False;
  SubMenuOpen: Boolean = False;

  CatNames: array of string;
  CatApps: array of array of TMenuItem;
  MRU: array of TWindow;

  LastClickTime: culong = 0;
  LastClickWin: TWindow = 0;
  ShuttingDown: Boolean = False;
  ShutdownStartTime: TDateTime = 0;
  ShutdownWin: TWindow = 0;
  ShutdownWinW: Integer = 520;
  ShutdownWinH: Integer = 240;
  ShutdownForceBtnX, ShutdownForceBtnW, ShutdownCancelBtnX, ShutdownCancelBtnW, ShutdownBtnY: Integer;

// Forward declarations
procedure CloseMenus; forward;
procedure CloseSubmenu; forward;
procedure RedrawTopBar; forward;
procedure LoadTranslations; forward;
function Tr(const key, defVal: string): string; forward;
function GetTextWidth(const s: string): Integer; forward;
function FetchAppName(client: TWindow): string; forward;
function TruncateUtf8Width(const s: string; maxW: Integer): string; forward;
procedure ResetWinHistory(idx: Integer); forward;
procedure RecordWinSnap(idx: Integer; seq: Int64); forward;
procedure RecordSingleSnap(idx: Integer); forward;
procedure DoSingleUndo; forward;
procedure DoSingleRedo; forward;
procedure DoGlobalUndo; forward;
procedure DoGlobalRedo; forward;
procedure OpenShutdownDialog; forward;
procedure RedrawShutdownDialog; forward;
procedure CloseShutdownDialog; forward;
procedure ForceShutdownWM; forward;
procedure RedrawPopup(var m: TPopupMenu); forward;
procedure SpawnCmd(const cmd: string); forward;
procedure OpenMainMenu(x, y: Integer); forward;
procedure OpenWindowMenu(x, y: Integer); forward;
procedure OpenHelpMenu(x, y: Integer); forward;
procedure OpenSubmenu(x, y: Integer; subIdx: Integer); forward;
procedure BuildXdgMenu; forward;
procedure FocusFrame(idx: Integer); forward;
procedure RaiseAlwaysOnTop; forward;
procedure RestackWindows; forward;
procedure ResizeFrame(idx, fw, fh: Integer); forward;
procedure RestoreFrame(idx: Integer); forward;
procedure ToggleMaximize(idx: Integer); forward;
procedure CloseFrame(idx: Integer); forward;
procedure SwitchDesktop(dest: Integer); forward;
procedure CycleFocus; forward;
procedure LayoutTiles; forward;
procedure RedrawFrame(idx: Integer); forward;
procedure RedrawTile(idx: Integer); forward;
procedure SendConfigureNotify(idx: Integer); forward;
procedure DoCascade; forward;
procedure DoTile; forward;
procedure LockScreen; forward;
procedure ShutdownWM; forward;
procedure ShowAboutDialog; forward;
procedure ShowShortcutsDialog; forward;

procedure SetFullscreen(idx: Integer; enable: Boolean); forward;
procedure DetectMonitors; forward;
function GetBarMonIdx: Integer; forward;
function GetMonitorAt(x, y: Integer): Integer; forward;
function GetActiveMonitor: Integer; forward;
procedure PositionTopBar; forward;
procedure MoveBarToNextDisplay; forward;
procedure SaveBarDisplayConfig; forward;
procedure ApplyDesktopBackground; forward;
procedure RescueOffscreenWindows; forward;
procedure HandleDisplayChange; forward;
