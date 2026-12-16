/* SwitchRecomp - Copyright 2026 MZ Labs
   Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
   Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen. */
/* win32 backend: window, WGL, keyboard, XInput.
   F1 settings  F3 screenshot  F4 fps limit  F11 fullscreen  hold Esc quit */
#include "rt.h"
#include "audio.h"
#include "settings_ui.h"
#include <windows.h>
#include <math.h>
#include <mmsystem.h>  /* timeBeginPeriod (windows.h leaves it out with WIN32_LEAN_AND_MEAN) */

static HWND g_hwnd; static HDC g_hdc; static HGLRC g_ctx, g_wctx[10]; static volatile int g_wnext;
static volatile int g_ww=1280, g_wh=720; static u64 keys_held; static int g_fullscreen=0, g_want_fs=1;
static WINDOWPLACEMENT g_wp={sizeof(WINDOWPLACEMENT)};

static int g_seconds=0; static char g_shot[1024]; static u64 g_start; static volatile int g_shot_req;
static char g_script[8192];
static HANDLE g_ready;
static volatile LONG g_mouse_mode, g_mouse_invert, g_mouse_dx, g_mouse_dy;
static int g_pad_by_position;   /* pad_buttons=1: Switch positions (xbox B = A); 0: by label (xbox A = A) */
static int g_pad_multi=1;       /* multi_controller=1: one controller per player; 0: every controller is player 1 */
static volatile LONG g_mouse_sensitivity=100; /* F1 scale, curved: 10% = 5x, 500% = 1250x */
int g_background;   /* SWR_BACKGROUND=1: tests run off-screen without taking focus (win_thread); audio.c mutes */
static u64 g_mouse_time;
static i32 g_mouse_rx, g_mouse_ry;
static void mouse_capture(void){
  int active=g_mouse_mode && !ui_settings_open() && GetForegroundWindow()==g_hwnd && !IsIconic(g_hwnd);
  if(active){ RECT r; GetClientRect(g_hwnd,&r); MapWindowPoints(g_hwnd,NULL,(POINT*)&r,2); ClipCursor(&r); }
  else ClipCursor(NULL);
  InterlockedExchange(&g_mouse_dx,0); InterlockedExchange(&g_mouse_dy,0);
}

extern int g_opt_fps;

static int g_ls_mode=0; static char g_ls_path[1024];

void backend_ini(const char* k, const char* v){
  if(!strcmp(k,"fullscreen")) g_want_fs=atoi(v);
  else if(!strcmp(k,"lossless_scaling")) g_ls_mode=atoi(v);
  else if(!strcmp(k,"lossless_path")) strncpy(g_ls_path,v,1023);
  else if(!strcmp(k,"seconds")) g_seconds=atoi(v);
  else if(!strcmp(k,"shot")) strncpy(g_shot,v,1023);
  else if(!strcmp(k,"audio_slowdown")) g_opt_audio_slowdown=atoi(v)!=0;
  else if(!strcmp(k,"mouse_right_stick")) g_mouse_mode=atoi(v)!=0;
  else if(!strcmp(k,"mouse_sensitivity")){
    double n=atof(v); if(!(n>0)) n=1; if(n<.1) n=.1; if(n>5) n=5; g_mouse_sensitivity=(LONG)(n*100+.5);
  }
  else if(!strcmp(k,"mouse_invert")) g_mouse_invert=atoi(v)&3;
  else if(!strcmp(k,"pad_buttons")) g_pad_by_position=atoi(v)==1;
  else if(!strcmp(k,"multi_controller")) g_pad_multi=atoi(v)!=0;
  else if(!strcmp(k,"single_joycon")){ extern void hid_set_single(int); hid_set_single(atoi(v)==1); }
  else if(!strcmp(k,"script")) strncpy(g_script,v,8191);
  else if(!strcmp(k,"renderer")){   /* opengl (default), vulkan (the NVN layer, runtime/nvn) or eden (edenvk.h) */
    { static int set_nvn; int nv= !strcmp(v,"vulkan");
#ifdef SWR_HAVE_NVN
      if(nv && !getenv("SWR_GPU")){ _putenv("SWR_GPU=nvn"); if(!getenv("NXRT_GFX")) _putenv("NXRT_GFX=vulkan"); set_nvn=1; }
      else if(!nv && set_nvn){ _putenv("SWR_GPU="); set_nvn=0; }
#else
      if(nv) v="eden";   /* built without the NVN layer: Eden's renderer */
#endif
    }
    extern int g_edenvk_want; static int set_ww; g_edenvk_want= !strcmp(v,"eden");
    /* Vulkan needs to know which guest pages the CPU wrote: guest memory gets reserved with write tracking (read before
       mem_init); a later renderer line that isn't vulkan takes it back */
    if(g_edenvk_want){ if(!getenv("SWR_WW")){ _putenv("SWR_WW=1"); set_ww=1; } }
    else if(set_ww){ _putenv("SWR_WW="); set_ww=0; } }
}

/* renderer=vulkan: the window the Vulkan surface is made on (2 = Win32) */
int backend_vk_window(void** display, void** surface, int* w, int* h){ *display=NULL; *surface=(void*)g_hwnd; *w=g_ww; *h=g_wh; return g_hwnd? 2 : 0; }

int video_has_gl(void){ return 1; }

void win_fatal_box(const char* msg){
  const char* background=getenv("SWR_BACKGROUND");
  if(!background || *background!='1') MessageBoxA(g_hwnd,msg,"SwitchRecomp",MB_OK|MB_ICONERROR);
}

/* asks for the user's dump folder (first start, nothing linked yet). 1 = picked */
#include <shlobj.h>
int backend_pick_folder(const char* title, char* out, int n){
  CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
  BROWSEINFOA bi; memset(&bi,0,sizeof bi); bi.lpszTitle=title; bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
  PIDLIST_ABSOLUTE id=SHBrowseForFolderA(&bi); if(!id) return 0;
  char p[MAX_PATH]; int ok=SHGetPathFromIDListA(id,p); CoTaskMemFree(id); if(!ok) return 0;
  snprintf(out,n,"%s",p); return 1; }

/* ---------------------------------------------------------------- XInput, loaded dynamically */
typedef struct { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; } XGP;

typedef struct { DWORD dwPacketNumber; XGP Gamepad; } XST;

typedef DWORD (WINAPI *XGetState)(DWORD, XST*);
static XGetState xget;
void win_gamepads_init(void);
u32 win_gamepads_poll(int by_position, int multi, PadState out[WIN_PAD_PLAYERS], int* xbox_layout);

static void xinput_load(void){
  const char* dl[]={"xinput1_4.dll","xinput1_3.dll","xinput9_1_0.dll"};
  for(int i=0;i<3 && !xget;i++){ HMODULE h=LoadLibraryA(dl[i]); if(h) xget=(XGetState)GetProcAddress(h,"XInputGetState"); }
}

static void set_fullscreen(int on){
  DWORD st=GetWindowLong(g_hwnd,GWL_STYLE);
  if(on && !g_fullscreen){
    MONITORINFO mi={sizeof mi};
    if(GetWindowPlacement(g_hwnd,&g_wp) && GetMonitorInfo(MonitorFromWindow(g_hwnd,MONITOR_DEFAULTTOPRIMARY),&mi)){
      SetWindowLong(g_hwnd,GWL_STYLE,st&~WS_OVERLAPPEDWINDOW);
      SetWindowPos(g_hwnd,HWND_TOP,mi.rcMonitor.left,mi.rcMonitor.top,mi.rcMonitor.right-mi.rcMonitor.left,mi.rcMonitor.bottom-mi.rcMonitor.top,SWP_NOOWNERZORDER|SWP_FRAMECHANGED); }
    ShowCursor(FALSE); g_fullscreen=1;
  } else if(!on && g_fullscreen){
    SetWindowLong(g_hwnd,GWL_STYLE,st|WS_OVERLAPPEDWINDOW); SetWindowPlacement(g_hwnd,&g_wp);
    SetWindowPos(g_hwnd,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_FRAMECHANGED);
    ShowCursor(TRUE); g_fullscreen=0; }
}

/* optional: launch the lossless scaling app next to the game (lossless_scaling=1). this path doesn't touch its
   dll, the app just captures our window */
static int file_exists_(const char* p){ DWORD a=GetFileAttributesA(p); return a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_DIRECTORY); }

static int ls_find(char* out){
  if(g_ls_path[0] && file_exists_(g_ls_path)){ strcpy(out,g_ls_path); return 1; }
  static char libs[10][600]; int nl=0;
  typedef LONG (WINAPI*RGV)(HKEY,LPCSTR,LPCSTR,DWORD,LPDWORD,PVOID,LPDWORD);
  HMODULE a=LoadLibraryA("advapi32.dll"); RGV rgv= a? (RGV)GetProcAddress(a,"RegGetValueA") : NULL;
  char sp[600]; DWORD sz=sizeof sp;
  if(rgv && rgv(HKEY_CURRENT_USER,"Software\\Valve\\Steam","SteamPath",0x0000ffff,NULL,sp,&sz)==0 && sp[0]){ strncpy(libs[nl],sp,599); libs[nl][599]=0; nl++; }
  strcpy(libs[nl++],"C:\\Program Files (x86)\\Steam"); strcpy(libs[nl++],"C:\\Program Files\\Steam");
  { char vdf[700]; snprintf(vdf,sizeof vdf,"%s\\steamapps\\libraryfolders.vdf",libs[0]); FILE* f=fopen(vdf,"r");
    if(f){ char ln[800]; while(fgets(ln,sizeof ln,f) && nl<10){ char* p=strstr(ln,"\"path\""); if(!p) continue; p=strchr(p+6,'"'); if(!p) continue; p++; char* e=strchr(p,'"'); if(!e) continue; *e=0;
        int k=0; for(char* q=p;*q && k<599;q++){ if(q[0]=='\\' && q[1]=='\\') q++; libs[nl][k++]=*q; } libs[nl][k]=0; nl++; }
      fclose(f); } }
  for(int i=0;i<nl;i++){ char c[800]; snprintf(c,sizeof c,"%s\\steamapps\\common\\Lossless Scaling\\LosslessScaling.exe",libs[i]); for(char* q=c;*q;q++) if(*q=='/') *q='\\';
    if(file_exists_(c)){ strcpy(out,c); return 1; } }
  return 0; }

static void ls_launch(void){
  if(!g_ls_mode) return;
  if(FindWindowA(NULL,"Lossless Scaling")){ LOG("lossless scaling: already running\n"); return; }
  char p[1024]; if(!ls_find(p)){ LOG("lossless scaling: not found (install it from Steam, or set lossless_path=C:\\...\\LosslessScaling.exe in the .ini)\n"); return; }
  char dir[1024]; strcpy(dir,p); char* sl=strrchr(dir,'\\'); if(sl) *sl=0;
  STARTUPINFOA si; memset(&si,0,sizeof si); si.cb=sizeof si; si.dwFlags=STARTF_USESHOWWINDOW; si.wShowWindow=SW_SHOWMINNOACTIVE; PROCESS_INFORMATION pi;
  if(CreateProcessA(p,NULL,NULL,NULL,FALSE,0,NULL,dir,&si,&pi)){ CloseHandle(pi.hThread); CloseHandle(pi.hProcess); LOG("lossless scaling: started (%s)\n",p); }
  else LOG("lossless scaling: could not open %s (error %lu)\n",p,(unsigned long)GetLastError());
  SetForegroundWindow(g_hwnd); }

/* window title update for lsfg on/off, posted from the GPU thread */
static char g_title[256];

static void set_game_title(HWND h, const char* status){
  char speed[32]="", title[416];
  if(swr_speed_available()) snprintf(speed,sizeof speed,"  |  Speed: %dx",swr_speed());
  snprintf(title,sizeof title,"%s%s%s%s",g_title,speed,status? "  |  " : "",status? status : "");
  SetWindowTextA(h,title);
}

void backend_lsfg_state(int on, int mult){ if(g_hwnd) PostMessageA(g_hwnd,WM_APP+7,(WPARAM)on,(LPARAM)mult); }

/* F6 recording state in the title bar */
volatile int g_rec_toggle;

void backend_rec_state(int on){ if(g_hwnd) PostMessageA(g_hwnd,WM_APP+8,(WPARAM)on,0); }

/* F1 Controls tab (settings_ui.c): the mouse options are Windows only, so they live here */
static const char* inversion_names[]={"Normal", "Left / right inverted", "Up / down inverted", "Both inverted"};
static const char* const bo_names[3]={"Right stick","Mouse direction","Mouse sensitivity"};
static const char* const bo_help[3]={
  "Mouse moves the right stick (the camera) while the game window has the focus. The I J K L keys work either way.",
  "Turns the mouse direction around on the right stick.",
  "How fast the mouse moves the right stick. 100% is the default."};
int backend_opt_count(void){ return 3; }
const char* backend_opt_name(int i){ return bo_names[i]; }
const char* backend_opt_help(int i){ return bo_help[i]; }
void backend_opt_value(int i, char* o, size_t n){
  if(i==0) snprintf(o,n,"%s",g_mouse_mode? "Mouse" : "I J K L keys");
  else if(i==1) snprintf(o,n,"%s",inversion_names[g_mouse_invert&3]);
  else snprintf(o,n,"%ld%%",g_mouse_sensitivity); }
void backend_opt_change(int i, int dir){
  extern void ini_set(const char*,const char*); char value[16];
  if(i==0){ g_mouse_mode=!g_mouse_mode; snprintf(value,sizeof value,"%ld",g_mouse_mode); ini_set("mouse_right_stick",value); }
  else if(i==1){ g_mouse_invert=(g_mouse_invert+(dir<0?3:1))&3; snprintf(value,sizeof value,"%ld",g_mouse_invert); ini_set("mouse_invert",value); }
  else { LONG n=g_mouse_sensitivity+dir*10; if(n<10) n=10; if(n>500) n=500; g_mouse_sensitivity=n;
    snprintf(value,sizeof value,"%.2f",n/100.0); ini_set("mouse_sensitivity",value); } }
/* F1: the settings panel (settings_ui.c) is drawn by the renderer inside the game window. Here it gets the keys,
   the mouse and the controller while it is open, and the cursor shows over it in fullscreen */
static int ui_key_vk(WPARAM k){
  switch(k){ case VK_ESCAPE: case VK_BACK: case 'Z': return UI_KEY_BACK;
    case VK_UP: case 'W': return UI_KEY_UP; case VK_DOWN: case 'S': return UI_KEY_DOWN;
    case VK_LEFT: case 'A': return UI_KEY_LEFT; case VK_RIGHT: case 'D': return UI_KEY_RIGHT;
    case VK_RETURN: case VK_SPACE: case 'X': return UI_KEY_OK;
    case 'Q': return UI_KEY_PREV_TAB; case 'E': case VK_TAB: return UI_KEY_NEXT_TAB; }
  return 0; }
void backend_ui_changed(int open){ keys_held=0; if(g_hwnd) PostMessageA(g_hwnd,WM_APP+9,(WPARAM)open,0); }

static u64 keymap(WPARAM k){
  switch(k){ case 'X': case VK_SPACE: return 1ull<<0; case 'Z': return 1ull<<1; case 'C': return 1ull<<2; case 'V': return 1ull<<3;
    case 'Q': return 1ull<<6; case 'E': return 1ull<<7; case '1': return 1ull<<8; case '3': return 1ull<<9;
    case VK_RETURN: return 1ull<<10; case VK_BACK: return 1ull<<11;
    case VK_LEFT: return 1ull<<12; case VK_UP: return 1ull<<13; case VK_RIGHT: return 1ull<<14; case VK_DOWN: return 1ull<<15;
    /* stick keys, turned into axes later */
    case 'A': return 1ull<<40; case 'W': return 1ull<<41; case 'D': return 1ull<<42; case 'S': return 1ull<<43;
    case 'J': return 1ull<<44; case 'I': return 1ull<<45; case 'L': return 1ull<<46; case 'K': return 1ull<<47;
    case 'U': return 1ull<<4; case 'O': return 1ull<<5; }   /* stick buttons (L3 / R3; R3 also shakes a single Joy-Con) */
  return 0; }

static u64 g_esc_t0;   /* when Esc went down (0 = up): held 1.5 s quits */
/* the keys the hotkeys can use (settings_ui.h HK_*), 0 for the rest */
static int hk_from_vk(WPARAM w){
  if(w>=VK_F1 && w<=VK_F12) return HK_F1+(int)(w-VK_F1);
  switch(w){ case VK_INSERT: return HK_INSERT; case VK_DELETE: return HK_DELETE; case VK_HOME: return HK_HOME; case VK_END: return HK_END;
    case VK_PRIOR: return HK_PGUP; case VK_NEXT: return HK_PGDN; case VK_PAUSE: return HK_PAUSE; case VK_SCROLL: return HK_SCROLL; }
  return 0; }
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l){
  switch(m){
  case WM_CLOSE: LOG("window: closed by the user or the system\n"); g_quit=1; return 0;
  case WM_QUERYENDSESSION: LOG("window: Windows is logging off / shutting down\n"); break;
  case WM_POWERBROADCAST: if(w==PBT_APMSUSPEND) LOG("window: the PC is going to sleep\n"); else if(w==PBT_APMRESUMEAUTOMATIC) LOG("window: the PC resumed from sleep\n"); break;
  case WM_MOVE: mouse_capture(); break;
  case WM_SETFOCUS: mouse_capture(); return 0;
  case WM_SIZE: mouse_capture(); g_ww=LOWORD(l); g_wh=HIWORD(l); if(g_ww<1) g_ww=1; if(g_wh<1) g_wh=1; { extern void nvn_window_resized(int,int); nvn_window_resized(g_ww,g_wh); } return 0;
  case WM_SYSKEYDOWN: if(w==VK_RETURN){ if(!(l&(1<<30))) set_fullscreen(!g_fullscreen); return 0; } if(w==VK_F4) break; /* let Alt+F4 through */
  /* fallthrough */
  case WM_KEYDOWN: {
    /* a held key auto repeats (bit 30), the one shot actions below only fire on the first press or holding the
       record key would start and stop the recording every frame */
    int hk=hk_from_vk(w), rep=(l&(1<<30))!=0;
    if(ui_settings_binding()){ if(!rep) ui_settings_bind(w==VK_ESCAPE? -1 : w==VK_BACK? -2 : hk); return 0; }   /* Hotkeys tab: a new key */
    if(ui_settings_open()){   /* settings panel open: the keys are for it, the hotkeys keep working */
      int u=ui_key_vk(w); if(u){ ui_settings_key(u,rep); return 0; }
      if(!hk) return 0; }
    /* Esc quits only when held (1.5 s): a stray press used to close the game. the title shows the countdown */
    if(w==VK_ESCAPE){
      if(!(l&(1<<30)) || !g_esc_t0){ g_esc_t0=plat_ns(); set_game_title(h,"Hold Esc to quit"); return 0; }
      if(plat_ns()-g_esc_t0>=1500000000ull){ LOG("window: Esc held, quitting\n"); g_quit=1; }
      return 0; }
    if(hk && rep) return 0;
    if(hk==HK_F1){ ui_settings_toggle(); return 0; }
    int act=hk_action(hk);   /* F keys and the others, as set on the Hotkeys tab */
    if(act==ACT_FULLSCREEN){ set_fullscreen(!g_fullscreen); return 0; }
    if(act==ACT_SHOT){ g_shot_req=1; return 0; }
    if(act==ACT_RECORD){ g_rec_toggle=1; return 0; }
    if(act==ACT_FASTFWD){ if(swr_speed_cycle()) set_game_title(h,NULL); return 0; }
    if(act==ACT_SPEED1){ if(swr_speed_normal()) set_game_title(h,NULL); return 0; }
    if(act==ACT_CAPTURE){
      extern int g_gpu_nvn;
      if(g_gpu_nvn){
        extern void nvn_request_capture(const char*);
        static unsigned seq; SYSTEMTIME t; char p[MAX_PATH];
        GetLocalTime(&t); CreateDirectoryA("captures",NULL);
        snprintf(p,sizeof p,"captures/F7_%04d%02d%02d_%02d%02d%02d_%u.png",
                 t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,++seq);
        nvn_request_capture(p);
      } else { extern volatile int g_png_capture_req; g_png_capture_req=1; }
      return 0; }
    if(act==ACT_TRACE){ extern void gpu_gl_dump_rts(void); extern void kernel_dump_threads(void); extern __thread FILE* g_log_redirect;
      CreateDirectoryA("captures",NULL); FILE* f=fopen("captures/threads.txt","w");   /* written next to the trace */
      if(f){ g_log_redirect=f; kernel_dump_threads(); g_log_redirect=NULL; fclose(f); }
      kernel_dump_threads(); gpu_gl_dump_rts(); return 0; }
    if(act==ACT_PAD){ /* controller 1: Pro Controller or one Joy-Con held on its own. Motion minigames ask for one Joy-Con
                     ("Use one Joy-Con to play motion minigames"): switch here, then answer Yes */
      extern int hid_get_single(void); extern void hid_set_single(int); extern void ini_set(const char*, const char*);
      int on=!hid_get_single(); hid_set_single(on); ini_set("single_joycon",on? "1" : "0");
      set_game_title(h,on? "Controller: one Joy-Con (motion: right stick tilts, O shakes)" : "Controller: Pro Controller"); return 0; }
    if(act==ACT_FPS){ g_opt_fps= g_opt_fps==0? 60 : 0; char t[64]; snprintf(t,sizeof t,"FPS limit: %s",g_opt_fps==0? "unlimited" : "60"); set_game_title(h,t); { extern void ini_set(const char*, const char*); char v[8]; snprintf(v,sizeof v,"%d",g_opt_fps); ini_set("fps_limit",v); } return 0; }
    if(hk) return 0;
    keys_held|=keymap(w); return 0; }
  case WM_SYSKEYUP: case WM_KEYUP: if(w==VK_ESCAPE){ g_esc_t0=0; set_game_title(h,NULL); } keys_held&=~keymap(w); return 0;
  case WM_KILLFOCUS: keys_held=0; ClipCursor(NULL); InterlockedExchange(&g_mouse_dx,0); InterlockedExchange(&g_mouse_dy,0); return 0;
  case WM_INPUT: {
    RAWINPUT raw; UINT size=sizeof raw;
    if(g_mouse_mode && !ui_settings_open() && GetForegroundWindow()==h && GetRawInputData((HRAWINPUT)l,RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER))==sizeof raw && raw.header.dwType==RIM_TYPEMOUSE && !(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
      InterlockedExchangeAdd(&g_mouse_dx,raw.data.mouse.lLastX); InterlockedExchangeAdd(&g_mouse_dy,raw.data.mouse.lLastY);
    }break;
  }
  case WM_APP+8: { char t[64]; snprintf(t,sizeof t,"RECORDING (%s to stop)",hk_name(hk_key(ACT_RECORD)));
    set_game_title(h,w? t : "Video saved in the recordings folder"); return 0; }
  case WM_APP+7: { char t[64]; if(w) snprintf(t,sizeof t,"LSFG ON x%d (frame generation)",(int)l); else snprintf(t,sizeof t,"LSFG standby"); set_game_title(h,t); return 0; }
  case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
    if(ui_settings_open()){ ui_settings_pointer((short)LOWORD(l),(short)HIWORD(l),m==WM_LBUTTONDOWN? 1 : m==WM_RBUTTONDOWN? 2 : 0); return 0; }
    break;
  case WM_APP+9:   /* the settings panel opened or closed: show the cursor over it, give the mouse back to the game after */
    if(w){ if(g_fullscreen) while(ShowCursor(TRUE)<0){} } else if(g_fullscreen) while(ShowCursor(FALSE)>=0){}
    keys_held=0; mouse_capture(); return 0;
  case WM_SETCURSOR: if(ui_settings_open() && LOWORD(l)==HTCLIENT){ SetCursor(LoadCursor(NULL,IDC_ARROW)); return TRUE; }
    if((g_fullscreen || (g_mouse_mode && GetForegroundWindow()==h)) && LOWORD(l)==HTCLIENT){ SetCursor(NULL); return TRUE; } break;
  }
  return DefWindowProcA(h,m,w,l);
}

static char g_title[256];

/* window + message pump on their own thread so nothing stalls them */
static void win_thread(void* arg){ (void)arg;
  HINSTANCE hi=GetModuleHandle(NULL);
  WNDCLASSA wc={0}; wc.style=CS_OWNDC; wc.lpfnWndProc=wndproc; wc.hInstance=hi; wc.hCursor=LoadCursor(NULL,IDC_ARROW);
  wc.hIcon=LoadIcon(hi,MAKEINTRESOURCE(1)); if(!wc.hIcon) wc.hIcon=LoadIcon(NULL,IDI_APPLICATION);
  wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH); wc.lpszClassName="SwitchRecompWnd";
  RegisterClassA(&wc);
  RECT r={0,0,1280,720}; AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
  if(g_background){
    /* SWR_BACKGROUND=1 (automated tests): a shown window placed past the right edge of all monitors, never
       activated, no taskbar or Alt+Tab entry. it still renders and takes posted keys, and F7 captures read the
       game's own image, so tests work while someone uses the PC */
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN)+GetSystemMetrics(SM_CXVIRTUALSCREEN)+200, y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_hwnd=CreateWindowExA(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,"SwitchRecompWnd",g_title,WS_OVERLAPPEDWINDOW,x,y,r.right-r.left,r.bottom-r.top,NULL,NULL,hi,NULL);
    ShowWindow(g_hwnd,SW_SHOWNOACTIVATE); ShowWindow(g_hwnd,SW_SHOWNOACTIVATE);   /* the first call can be swallowed by the launcher's show mode */
    SetWindowPos(g_hwnd,HWND_BOTTOM,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
    LOG("window: background mode (off-screen at %d,%d, no focus, no sound, pad and keyboard ignored)\n",x,y); }
  else g_hwnd=CreateWindowA("SwitchRecompWnd",g_title,WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,hi,NULL);
  set_game_title(g_hwnd,NULL);
  RAWINPUTDEVICE rid={1,2,0,g_hwnd}; RegisterRawInputDevices(&rid,1,sizeof rid);
  g_hdc=GetDC(g_hwnd);
  PIXELFORMATDESCRIPTOR pfd={sizeof pfd,1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};
  pfd.cDepthBits=24; pfd.cStencilBits=8; pfd.iLayerType=PFD_MAIN_PLANE;
  SetPixelFormat(g_hdc,ChoosePixelFormat(g_hdc,&pfd),&pfd);
  if(!g_background){ if(g_want_fs) set_fullscreen(1); ls_launch(); mouse_capture(); }
  SetEvent(g_ready);
  MSG msg; while(GetMessageA(&msg,NULL,0,0)>0){ TranslateMessage(&msg); DispatchMessageA(&msg); }
  g_quit=1;
}

void video_init(const char* title){
  snprintf(g_title,sizeof g_title,"%s - SwitchRecomp  (F1 settings)",title);
  { const char* e=getenv("SWR_BACKGROUND"); g_background= e && *e=='1'; }
  xinput_load();
  if(!g_background) win_gamepads_init();
  timeBeginPeriod(1);
  g_ready=CreateEventA(NULL,TRUE,FALSE,NULL);
  _beginthread(win_thread,1<<20,NULL);
  WaitForSingleObject(g_ready,INFINITE);
  g_start=plat_ns(); if(getenv("SWR_REC")) g_rec_toggle=1;
  { /* under proton the driver is mesa, glthread has to be turned on from the steam launch options */
    HMODULE nt=GetModuleHandleA("ntdll.dll"); if(nt && GetProcAddress(nt,"wine_get_version"))
      LOG("Proton/Wine detected: for more FPS put   mesa_glthread=true %%command%%   in the game's Steam launch options (moves the OpenGL driver work to another core)\n"); }
  { extern int g_gpu_nvn; extern void nvn_window_set(void*); if(g_gpu_nvn){ nvn_window_set(g_hwnd); return; } }   /* renderer=vulkan: the NVN layer draws on this window, no OpenGL */
  extern void gpu_gl_start(void); gpu_gl_start();
}

/* ---------------------------------------------------------------- GL, GPU thread */
typedef HGLRC (WINAPI *CCA)(HDC,HGLRC,const int*);
typedef BOOL (WINAPI *SWI)(int);

int backend_gl_create(void){
  HGLRC tmp=wglCreateContext(g_hdc); if(!tmp) return 0;
  wglMakeCurrent(g_hdc,tmp);
  CCA cca=(CCA)wglGetProcAddress("wglCreateContextAttribsARB");
  static const int vers[4][2]={{4,6},{4,5},{4,4},{4,3}};
  for(int i=0;i<4 && !g_ctx && cca;i++){ int ca[]={0x2091,vers[i][0],0x2092,vers[i][1],0x9126,0x00000001,0}; g_ctx=cca(g_hdc,NULL,ca);
    if(g_ctx){ /* shared contexts for the shader compile threads: three, up to nine on NVIDIA, where extra threads feed helper processes */
      typedef const unsigned char* (WINAPI *GS)(unsigned); GS gs=(GS)GetProcAddress(GetModuleHandleA("opengl32.dll"),"glGetString");
      const char* vn= gs? (const char*)gs(0x1F00) : NULL; int nw= vn && strstr(vn,"NVIDIA")? 10 : 3;
      for(int k=0;k<nw;k++) g_wctx[k]=cca(g_hdc,g_ctx,ca); } }
  wglMakeCurrent(NULL,NULL); wglDeleteContext(tmp);
  if(!g_ctx){ fatal("Your graphics card does not support OpenGL 4.3.\nPlease update your GPU driver."); return 0; }
  wglMakeCurrent(g_hdc,g_ctx);
  SWI si=(SWI)wglGetProcAddress("wglSwapIntervalEXT"); extern int g_opt_vsync; if(si) si(g_opt_vsync?1:0);
  return 1; }

void* backend_gl_proc(const char* n){
  void* p=(void*)wglGetProcAddress(n);
  if(!p || p==(void*)1 || p==(void*)2 || p==(void*)3 || p==(void*)-1){ static HMODULE gl; if(!gl) gl=LoadLibraryA("opengl32.dll"); p=(void*)GetProcAddress(gl,n); }
  return p; }

void backend_gl_swap(void){
  extern void host_present_trace(const char*);
  if(SwapBuffers(g_hdc)) host_present_trace("opengl");
}

/* each compile thread takes the next shared context */
int backend_gl_worker_current(void){ int k=__atomic_fetch_add(&g_wnext,1,__ATOMIC_ACQ_REL); return k<10 && g_wctx[k] && wglMakeCurrent(g_hdc,g_wctx[k]); }

void backend_window_size(int* w, int* h){ *w=g_ww; *h=g_wh; }

void video_present_rgba(const u32* px, int w, int h, int stride){ extern void gpu_gl_present_cpu(const u32*,int,int,int); gpu_gl_present_cpu(px,w,h,stride); }

static i32 axis(u64 b, int neg, int pos){ return ((b>>pos)&1? 32767:0) - ((b>>neg)&1? 32767:0); }

static i32 dz(i32 v){ return (v>-7000 && v<7000)? 0 : v; }

void video_poll(void){
  int focused=GetForegroundWindow()==g_hwnd;
  /* SWR_INPUT_UNFOCUSED=1 (automated tests): keys posted to the window count even when it isn't in front, since
     Windows won't let a background script bring it forward while someone uses another window */
  static int unfocused_input=-1; if(unfocused_input<0){ const char* e=getenv("SWR_INPUT_UNFOCUSED"); unfocused_input= (e && *e=='1') || g_background; }
  if(g_background) focused=0;   /* the real pad and mouse belong to whoever is using the PC; only posted keys count */
  u64 k=(focused || unfocused_input)?keys_held:0, b=k&0xFFFFull;
  i32 lx=axis(k,40,42), ly=axis(k,43,41), rx=axis(k,44,46), ry=axis(k,47,45);
  if(g_mouse_mode){
    u64 now=plat_ns(); u64 elapsed=now-g_mouse_time;
    if(!focused){ g_mouse_rx=g_mouse_ry=0; g_mouse_time=now; }
    else if(elapsed>=8000000ull){
      LONG dx=InterlockedExchange(&g_mouse_dx,0),dy=InterlockedExchange(&g_mouse_dy,0);
      double sensitivity=5.0*pow(250.0,(g_mouse_sensitivity-10)/490.0);   /* 10% = 5x, 100% ~ 14x, 500% = 1250x */
      double scale=32767.0*500000.0*sensitivity/(double)elapsed;
      double x=dx*scale,y=-dy*scale;
      g_mouse_rx=(i32)(x>32767?32767:x< -32767?-32767:x);
      g_mouse_ry=(i32)(y>32767?32767:y< -32767?-32767:y); g_mouse_time=now;
    }
    rx=(g_mouse_invert&1)?-g_mouse_rx:g_mouse_rx; ry=(g_mouse_invert&2)?-g_mouse_ry:g_mouse_ry;
  }
  static int xbox_layout=1;
  if(focused || g_background) xbox_layout=!g_pad_by_position;
  PadState pads[WIN_PAD_PLAYERS]; memset(pads,0,sizeof pads);
  u32 players=0;
  if(focused) players=win_gamepads_poll(g_pad_by_position,g_pad_multi,pads,&xbox_layout);
  if(!players && xget && focused){
    /* no SDL3: XInput user index i is player i+1 (multi_controller=0: the first connected pad is player 1) */
    for(DWORD i=0;i<4;i++){ XST s; if(xget(i,&s)) continue; XGP* g=&s.Gamepad; WORD x=g->wButtons;
      int p= g_pad_multi? (int)i : 0; PadState* o=&pads[p]; u64 xb=0;
      /* by label (default): xbox A = A (confirm), B = B, X = X, Y = Y. pad_buttons=1 maps by position like a Switch
         pad instead: A right (xbox B), B bottom (xbox A), X top (xbox Y), Y left (xbox X) */
      if(g_pad_by_position){ if(x&0x2000) xb|=1<<0; if(x&0x1000) xb|=1<<1; if(x&0x8000) xb|=1<<2; if(x&0x4000) xb|=1<<3; }
      else { if(x&0x1000) xb|=1<<0; if(x&0x2000) xb|=1<<1; if(x&0x4000) xb|=1<<2; if(x&0x8000) xb|=1<<3; }
      if(x&0x0040) xb|=1<<4; if(x&0x0080) xb|=1<<5; if(x&0x0100) xb|=1<<6; if(x&0x0200) xb|=1<<7;
      if(g->bLeftTrigger>60) xb|=1<<8; if(g->bRightTrigger>60) xb|=1<<9;
      if(x&0x0010) xb|=1<<10; if(x&0x0020) xb|=1<<11;
      if(x&0x0004) xb|=1<<12; if(x&0x0001) xb|=1<<13; if(x&0x0008) xb|=1<<14; if(x&0x0002) xb|=1<<15;
      o->buttons=xb; o->lx=g->sThumbLX; o->ly=g->sThumbLY; o->rx=g->sThumbRX; o->ry=g->sThumbRY;
      players|=1u<<p;
      if(!g_pad_multi) break; }
  }
  { /* out of focus the controllers stay connected (players keep their places) and press nothing */
    static u32 last; if(focused) last=players; else players=last; }
  { /* SWR_VIRTUAL_PADS=N (tests): players 2..N+1 have a controller that presses nothing, also in background mode */
    static int virt=-1; if(virt<0){ const char* e=getenv("SWR_VIRTUAL_PADS"); virt= e? atoi(e) : 0; if(virt>WIN_PAD_PLAYERS-1) virt=WIN_PAD_PLAYERS-1; if(virt<0) virt=0; }
    for(int p=1;p<=virt;p++) players|=1u<<p; }
  if(players&1 && focused){
    b|=pads[0].buttons;
    if(!lx&&!ly){ lx=dz(pads[0].lx); ly=dz(pads[0].ly); }
    if(!rx&&!ry){ rx=dz(pads[0].rx); ry=dz(pads[0].ry); }
  }
  for(int p=1;p<WIN_PAD_PLAYERS;p++){
    PadState* o=&g_pad_player[p]; memset(o,0,sizeof *o);
    if(!(players>>p&1) || ui_settings_open()) continue;   /* the settings panel holds every player's input */
    o->buttons=pads[p].buttons; o->lx=dz(pads[p].lx); o->ly=dz(pads[p].ly); o->rx=dz(pads[p].rx); o->ry=dz(pads[p].ry);
  }
  { static u32 said=1; u32 now_players=players|1u; if(now_players!=said){ said=now_players; LOG("input: players with a controller %x\n",now_players); } }
  g_pad_players=players|1u;
  __atomic_store_n(&g_pad_icons_xbox,xbox_layout,__ATOMIC_RELAXED);
  if(ui_settings_open()){ ui_settings_pad(b,lx,ly); b=0; lx=ly=rx=ry=0; }   /* the settings panel has the controller */
  /* stick-as-button bits 16..23 */
  if(lx<-16000) b|=1ull<<16; if(ly>16000) b|=1ull<<17; if(lx>16000) b|=1ull<<18; if(ly<-16000) b|=1ull<<19;
  if(rx<-16000) b|=1ull<<20; if(ry>16000) b|=1ull<<21; if(rx>16000) b|=1ull<<22; if(ry<-16000) b|=1ull<<23;
  if(g_script[0]){ /* test input like the X11 backend: "ms:hex,ms:hex,..." holds those buttons for 300 ms */
    u64 el=(plat_ns()-g_start)/1000000ull; const char* p=g_script;
    while(*p){ u64 t=strtoull(p,(char**)&p,10); if(*p!=':') break; p++; u64 m=strtoull(p,(char**)&p,16); if(el>=t && el<t+300) b|=m; if(*p==',') p++; } }
  g_pad.buttons=b; g_pad.lx=lx; g_pad.ly=ly; g_pad.rx=rx; g_pad.ry=ry;
}

extern volatile u64 g_trace_at_ns;   /* SWR_TRACE_ON_FILE (svc_fs.c): when to take an F5 trace */
void frontend_frame(void){
  /* Esc held: checked every frame too, key repeat can be off */
  if(g_esc_t0 && plat_ns()-g_esc_t0>=1500000000ull && (GetAsyncKeyState(VK_ESCAPE)&0x8000)){ g_esc_t0=0; LOG("window: Esc held, quitting\n"); g_quit=1; }
  if(g_trace_at_ns && plat_ns()>=g_trace_at_ns){ g_trace_at_ns=0; extern void gpu_gl_dump_rts(void); gpu_gl_dump_rts(); }
  extern u64 gpu_gl_screenshot(const char* path);
  if(g_shot_req){ g_shot_req=0; char p[MAX_PATH]; SYSTEMTIME t; GetLocalTime(&t); CreateDirectoryA("captures",NULL);
    snprintf(p,sizeof p,"captures/screenshot_%04d%02d%02d_%02d%02d%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond); gpu_gl_screenshot(p); }
  if(g_seconds && plat_ns()-g_start>=(u64)g_seconds*1000000000ull){
    u64 h=gpu_gl_screenshot(g_shot[0]? g_shot : NULL); fprintf(stderr,"\nframes=%d hash=%016llx\n",g_frames,(unsigned long long)h);
    extern void save_hints(void); save_hints(); { extern void gpu_gl_rec_finish(void); gpu_gl_rec_finish(); } fflush(NULL); ExitProcess(0); }
}

int backend_glq_ok(void){ return 1; }   /* GL calls go through glq */
