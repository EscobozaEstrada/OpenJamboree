/* SwitchRecomp - Copyright 2026 MZ Labs
   Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
   Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen. */
/* X11 + GLX 4.3 backend, the linux version of backend_win32.c (wayland desktops run it through XWayland).
   controllers come from SDL2, loaded at run time like XInput on windows. F1 help F3 screenshot F4 fps limit F5
   trace F7 full res screenshot F8 fast-forward F11/Alt+Enter fullscreen Esc quit. the Xvfb tests run on this too (screenshots,
   scripted input) */
#include "rt.h"
#include "settings_ui.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#include <dlfcn.h>
#include <time.h>

static Display* dpy; static Window win; static Atom wm_delete, a_state, a_fs; static Cursor g_blank;
static volatile int g_ww=1280, g_wh=720; static int g_fullscreen=0, g_want_fs=1;
static int g_seconds=0, g_maxframes=-1; static char g_shot[1024]; static u64 g_start; static u64 g_press=0, g_press_at=0, g_press_len=300;
static char g_script[8192]; static char g_title[256]; static volatile int g_shot_req;
static u64 keys_held;
static int g_pad_by_position;   /* pad_buttons=1: Switch physical positions; 0: Xbox labels + swapped icon diamonds */
extern int g_opt_fps;

void backend_ini(const char* k, const char* v){
  if(!strcmp(k,"fullscreen")) g_want_fs=atoi(v);
  else if(!strcmp(k,"pad_buttons")){ g_pad_by_position=atoi(v)==1; __atomic_store_n(&g_pad_icons_xbox,!g_pad_by_position,__ATOMIC_RELAXED); }
  else if(!strcmp(k,"seconds")) g_seconds=atoi(v);
  else if(!strcmp(k,"frames")) g_maxframes=atoi(v);
  else if(!strcmp(k,"shot")) strncpy(g_shot,v,1023);
  else if(!strcmp(k,"press")) g_press=strtoull(v,NULL,16);
  else if(!strcmp(k,"press_at")) g_press_at=strtoull(v,NULL,10);
  else if(!strcmp(k,"press_len")) g_press_len=strtoull(v,NULL,10);
  else if(!strcmp(k,"script")) strncpy(g_script,v,8191);
  else if(!strcmp(k,"renderer")){   /* opengl (default), vulkan (the NVN layer, runtime/nvn) or eden (edenvk.h) */
    int nv= !strcmp(v,"vulkan");
#ifdef SWR_HAVE_NVN
    if(nv && !getenv("SWR_GPU")){ setenv("SWR_GPU","nvn",1); if(!getenv("NXRT_GFX")) setenv("NXRT_GFX","vulkan",1); }
#else
    if(nv) v="eden";
#endif
    extern int g_edenvk_want; g_edenvk_want= !strcmp(v,"eden"); }
}

/* renderer=vulkan: what the Vulkan surface is made from (1 = Xlib) */
int backend_vk_window(void** display, void** surface, int* w, int* h){
  /* its own connection: the Vulkan driver's WSI and GLX on one Display from two threads ended in "XIO: fatal IO error 11" */
  static Display* vdpy; if(!vdpy) vdpy=XOpenDisplay(NULL); if(!vdpy) return 0;
  *display=vdpy; *surface=(void*)(uintptr_t)win; *w=g_ww; *h=g_wh; return 1; }

int video_has_gl(void){ return 1; }

/* ---------------------------------------------------------------- SDL2 game controllers, loaded dynamically */
typedef void SDLGC; typedef void SDLJoy;
static struct {
  int (*Init)(u32); int (*SetHint)(const char*, const char*); int (*NumJoysticks)(void); int (*IsGameController)(int);
  SDLGC* (*Open)(int); int (*Attached)(SDLGC*); void (*Close)(SDLGC*); void (*Update)(void);
  u8 (*Button)(SDLGC*, int); i16 (*Axis)(SDLGC*, int); const char* (*Name)(SDLGC*);
  SDLJoy* (*GetJoystick)(SDLGC*); i32 (*InstanceID)(SDLJoy*);
} sdl;

static SDLGC* g_pads[WIN_PAD_PLAYERS]; static i32 g_pad_inst[WIN_PAD_PLAYERS]; static u64 g_pad_scan;

static void sdl_load(void){
  void* h=dlopen("libSDL2-2.0.so.0",RTLD_NOW|RTLD_LOCAL); if(!h) h=dlopen("libSDL2.so",RTLD_NOW|RTLD_LOCAL);
  if(!h){ LOG("controllers: SDL2 not found (install libsdl2), keyboard only\n"); return; }
  void** f[]={(void**)&sdl.Init,(void**)&sdl.SetHint,(void**)&sdl.NumJoysticks,(void**)&sdl.IsGameController,(void**)&sdl.Open,(void**)&sdl.Attached,
              (void**)&sdl.Close,(void**)&sdl.Update,(void**)&sdl.Button,(void**)&sdl.Axis,(void**)&sdl.Name,
              (void**)&sdl.GetJoystick,(void**)&sdl.InstanceID};
  const char* n[]={"SDL_Init","SDL_SetHint","SDL_NumJoysticks","SDL_IsGameController","SDL_GameControllerOpen","SDL_GameControllerGetAttached",
                   "SDL_GameControllerClose","SDL_GameControllerUpdate","SDL_GameControllerGetButton","SDL_GameControllerGetAxis","SDL_GameControllerName",
                   "SDL_GameControllerGetJoystick","SDL_JoystickInstanceID"};
  for(int i=0;i<13;i++){ *f[i]=dlsym(h,n[i]); if(!*f[i]){ memset(&sdl,0,sizeof sdl); return; } }
  /* buttons by position like on windows, also for nintendo controllers that SDL would map by label */
  sdl.SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS","0");
  sdl.SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1");
  if(sdl.Init(0x2000 /* SDL_INIT_GAMECONTROLLER */)){ memset(&sdl,0,sizeof sdl); return; }
}

static i32 dz(i32 v){ return (v>-7000 && v<7000)? 0 : v; }

/* Local multiplayer: every connected SDL game controller drives one player. Slot 0 is player 1 (also the keyboard);
   slots 1..7 are players 2..8, filled into g_pad_player[] and announced through g_pad_players so svc_hid sets up
   npad No2..No8. A controller keeps its slot while connected; a new one takes the first free slot in connection
   order, mirroring the Windows backend's win_gamepads_poll. */
static void pads_scan(void){
  int n=sdl.NumJoysticks();
  for(int s=0;s<WIN_PAD_PLAYERS;s++){
    if(g_pads[s] && !sdl.Attached(g_pads[s])){
      LOG("controllers: player %d disconnected\n",s+1);
      sdl.Close(g_pads[s]); g_pads[s]=NULL; g_pad_inst[s]=-1;
    }
  }
  for(int i=0;i<n;i++){
    if(!sdl.IsGameController(i)) continue;
    SDLGC* gc=sdl.Open(i); if(!gc) continue;
    i32 inst=sdl.InstanceID(sdl.GetJoystick(gc));
    int slot=-1;
    for(int s=0;s<WIN_PAD_PLAYERS;s++) if(g_pads[s] && g_pad_inst[s]==inst){ slot=s; break; }
    if(slot>=0){ if(g_pads[slot]!=gc) sdl.Close(gc); continue; }   /* already tracked; drop the extra handle */
    int free=-1; for(int s=0;s<WIN_PAD_PLAYERS;s++) if(!g_pads[s]){ free=s; break; }
    if(free<0){ sdl.Close(gc); continue; }
    g_pads[free]=gc; g_pad_inst[free]=inst;
    LOG("controllers: player %d = %s\n",free+1,sdl.Name(gc)? sdl.Name(gc) : "?");
  }
}

/* one controller -> Switch HidNpadButton bits + sticks; SDL's Y axes point down, the Switch's up.
   HidNpadButton layout (matches pad_win32.c and keymap() below):
   A/B/X/Y = bits 0-3, StickL/StickR (L3/R3) = bits 4/5, L/R (LB/RB) = bits 6/7,
   ZL/ZR (LT/RT = SDL axes 4/5) = bits 8/9, Plus/Minus (Start/Back) = bits 10/11, D-pad = bits 12-15.
   The Xbox places: the shoulders are L/R (the movie skip and the menu pair), the triggers ZL/ZR.
   Face buttons: direct HidNpad order (A bit 0, B bit 1, X bit 2, Y bit 3), same as the Windows backend. The
   owner's kids reported B/X inverted on 2026-12-21; the game's diamond reads bit 1 as X and bit 2 as B in the
   party menus, so a swapped table (B→bit 2, X→bit 1) was tried first and the complaint persisted unchanged in
   the minigame, where bottom=A (jump) is confirmed correct. Kept direct: it matches Windows, and the remaining
   mismatch is the minigame's own diamond prompt art, not the bits (M22). */
static void pad_sample(SDLGC* g, u64* b, i32* lx, i32* ly, i32* rx, i32* ry){
  static const struct { int sdl, bit; } m[]={{0,0},{1,1},{2,2},{3,3},{7,4},{8,5},{9,6},{10,7},{6,10},{4,11},{13,12},{11,13},{14,14},{12,15}};
  u64 btn=0;
  for(unsigned i=0;i<sizeof m/sizeof m[0];i++) if(sdl.Button(g,m[i].sdl)) btn|=1ull<<m[i].bit;
  if(g_pad_by_position) btn=(btn&~15ull)|((btn&0xA)>>1)|((btn&5)<<1);   /* Switch positions: A<->B, X<->Y */
  if(sdl.Axis(g,4)>7700) btn|=1ull<<8;   /* LT = ZL */
  if(sdl.Axis(g,5)>7700) btn|=1ull<<9;   /* RT = ZR */
  *b|=btn;
  i32 x=sdl.Axis(g,0), y=-(i32)sdl.Axis(g,1), x2=sdl.Axis(g,2), y2=-(i32)sdl.Axis(g,3);
  if(y>32767) y=32767; if(y2>32767) y2=32767;
  *lx=dz(x); *ly=dz(y); *rx=dz(x2); *ry=dz(y2);
}

static void pad_poll(u64* b, i32* lx, i32* ly, i32* rx, i32* ry){
  __atomic_store_n(&g_pad_icons_xbox,!g_pad_by_position,__ATOMIC_RELAXED);
  if(!sdl.Init) return;
  sdl.Update();
  u64 now=plat_ns();
  if(now-g_pad_scan>=500000000ull){ g_pad_scan=now; pads_scan(); }
  if(g_pads[0]){   /* player 1: keyboard is already in b/lx/..; OR the pad in, sticks only where the keyboard is idle */
    u64 pb=0; i32 plx=0,ply=0,prx=0,pry=0;
    pad_sample(g_pads[0],&pb,&plx,&ply,&prx,&pry);
    *b|=pb;
    if(!*lx && !*ly){ *lx=plx; *ly=ply; } if(!*rx && !*ry){ *rx=prx; *ry=pry; }
  }
  u32 players=1;   /* bit 0: player 1 (keyboard), always present */
  static u64 last[WIN_PAD_PLAYERS]; static int init;
  for(int s=0;s<WIN_PAD_PLAYERS;s++) if(!init) last[s]=~0ull;
  init=1;
  for(int s=1;s<WIN_PAD_PLAYERS;s++){
    PadState* o=&g_pad_player[s];
    if(!g_pads[s]){ memset(o,0,sizeof *o); last[s]=~0ull; continue; }
    u64 sb=0; i32 slx=0,sly=0,srx=0,sry=0;
    pad_sample(g_pads[s],&sb,&slx,&sly,&srx,&sry);
    o->buttons=sb; o->lx=slx; o->ly=sly; o->rx=srx; o->ry=sry;
    if(sb!=last[s]){ last[s]=sb; LOG("input: p%d buttons %llx sticks %d,%d,%d,%d\n",s+1,(unsigned long long)sb,slx,sly,srx,sry); }
    players|=1u<<s;
  }
  g_pad_players=players;
}

/* ---------------------------------------------------------------- window */
static void set_fullscreen(int on){
  if(on==g_fullscreen) return;
  XEvent e; memset(&e,0,sizeof e); e.xclient.type=ClientMessage; e.xclient.window=win; e.xclient.message_type=a_state; e.xclient.format=32;
  e.xclient.data.l[0]=on? 1 : 0; e.xclient.data.l[1]=(long)a_fs; e.xclient.data.l[3]=1;
  XSendEvent(dpy,DefaultRootWindow(dpy),False,SubstructureRedirectMask|SubstructureNotifyMask,&e);
  if(on) XDefineCursor(dpy,win,g_blank); else XUndefineCursor(dpy,win);
  XFlush(dpy); g_fullscreen=on; }

static void set_title(const char* status){
  char speed[32]="", title[416];
  if(swr_speed_available()) snprintf(speed,sizeof speed,"  |  Speed: %dx",swr_speed());
  snprintf(title,sizeof title,"%s%s%s%s",g_title,speed,status? "  |  " : "",status? status : "");
  XStoreName(dpy,win,title);
  XFlush(dpy);
}

static const char* HELP=
  "SwitchRecomp - controls\n\n"
  "Controller: same as the Switch controller (buttons by position).\n\n"
  "Keyboard:\n"
  "  Arrows = D-Pad     W A S D = Left stick    I J K L = Right stick\n"
  "  X / Space = A    Z = B    C = X    V = Y\n"
  "  Q = L   E = R   1 = ZL   3 = ZR   Enter = +   Backspace = -\n\n"
  "F1 = settings (the Hotkeys tab changes the keys below)   F3 = screenshot   F4 = FPS limit 60 / unlimited\n"
  "F5 = diagnostic dump (trace)   F7 = instant full-resolution screenshot (PNG in the captures folder)\n"
  "F8 = fast-forward (OpenGL)   F10 = normal speed   F9 = one Joy-Con   F11 / Alt+Enter = fullscreen   Esc = quit";

void video_init(const char* title){
  snprintf(g_title,sizeof g_title,"%s - SwitchRecomp  (F1 help)",title);
  XInitThreads();
  /* let mesa run its own glthread so the driver work isn't on our GPU thread (deck, AMD/intel on linux) */
  if(!getenv("SWR_NO_GLTHREAD")) setenv("mesa_glthread","true",0);
  dpy=XOpenDisplay(NULL); if(!dpy) fatal("No X11 display (DISPLAY is not set). Start the game from a desktop session.");
  int scr=DefaultScreen(dpy);
  static int att[]={GLX_X_RENDERABLE,True,GLX_DRAWABLE_TYPE,GLX_WINDOW_BIT,GLX_RENDER_TYPE,GLX_RGBA_BIT,GLX_RED_SIZE,8,GLX_GREEN_SIZE,8,GLX_BLUE_SIZE,8,GLX_ALPHA_SIZE,8,GLX_DEPTH_SIZE,24,GLX_DOUBLEBUFFER,True,None};
  int n=0; GLXFBConfig* fc=glXChooseFBConfig(dpy,scr,att,&n); if(!fc||!n) fatal("Your graphics driver has no OpenGL support for this display (GLX).");
  XVisualInfo* vi=glXGetVisualFromFBConfig(dpy,fc[0]);
  XSetWindowAttributes swa; memset(&swa,0,sizeof swa); swa.colormap=XCreateColormap(dpy,RootWindow(dpy,vi->screen),vi->visual,AllocNone);
  swa.background_pixel=BlackPixel(dpy,scr);
  swa.event_mask=KeyPressMask|KeyReleaseMask|StructureNotifyMask|FocusChangeMask|ButtonPressMask|PointerMotionMask;
  win=XCreateWindow(dpy,RootWindow(dpy,vi->screen),0,0,g_ww,g_wh,0,vi->depth,InputOutput,vi->visual,CWColormap|CWEventMask|CWBackPixel,&swa);
  set_title(NULL);
  { XClassHint ch={(char*)"switchrecomp",(char*)"SwitchRecomp"}; XSetClassHint(dpy,win,&ch); }
  wm_delete=XInternAtom(dpy,"WM_DELETE_WINDOW",False); XSetWMProtocols(dpy,win,&wm_delete,1);
  a_state=XInternAtom(dpy,"_NET_WM_STATE",False); a_fs=XInternAtom(dpy,"_NET_WM_STATE_FULLSCREEN",False);
  { static char none[8]; XColor black; memset(&black,0,sizeof black);
    Pixmap p=XCreateBitmapFromData(dpy,win,none,8,8); g_blank=XCreatePixmapCursor(dpy,p,p,&black,&black,0,0); XFreePixmap(dpy,p); }
  /* without this X11 sends a release before every auto-repeated press */
  XkbSetDetectableAutoRepeat(dpy,True,NULL);
  /* start fullscreen: the window manager reads the state when the window is mapped */
  if(g_want_fs){ XChangeProperty(dpy,win,a_state,XA_ATOM,32,PropModeReplace,(unsigned char*)&a_fs,1); XDefineCursor(dpy,win,g_blank); g_fullscreen=1; }
  XMapWindow(dpy,win); XFlush(dpy);
  sdl_load();
  g_start=plat_ns();
  { extern int g_gpu_nvn; if(g_gpu_nvn) return; }   /* renderer=vulkan: the NVN layer draws on this window, no OpenGL */
  extern void gpu_gl_start(void); gpu_gl_start();
}

/* GPU thread */
static GLXContext ctx, wctxs[3]; static GLXFBConfig wfc; static volatile int g_wnext;

static int xerr_ignore(Display* d, XErrorEvent* e){ (void)d;(void)e; return 0; }

int backend_gl_create(void){
  int scr=DefaultScreen(dpy);
  static int att[]={GLX_X_RENDERABLE,True,GLX_DRAWABLE_TYPE,GLX_WINDOW_BIT,GLX_RENDER_TYPE,GLX_RGBA_BIT,GLX_RED_SIZE,8,GLX_GREEN_SIZE,8,GLX_BLUE_SIZE,8,GLX_ALPHA_SIZE,8,GLX_DOUBLEBUFFER,True,None};
  int n=0; GLXFBConfig* fc=glXChooseFBConfig(dpy,scr,att,&n); if(!fc||!n) return 0;
  typedef GLXContext (*CCA)(Display*,GLXFBConfig,GLXContext,Bool,const int*);
  CCA cca=(CCA)glXGetProcAddressARB((const GLubyte*)"glXCreateContextAttribsARB");
  static const int vers[4][2]={{4,6},{4,5},{4,4},{4,3}};
  int (*old)(Display*,XErrorEvent*)=XSetErrorHandler(xerr_ignore);
  for(int i=0;i<4 && !ctx && cca;i++){ int ca[]={0x2091,vers[i][0],0x2092,vers[i][1],0x9126,0x00000001,None}; ctx=cca(dpy,fc[0],NULL,True,ca); XSync(dpy,False);
    if(ctx){ for(int k=0;k<3;k++) wctxs[k]=cca(dpy,fc[0],ctx,True,ca); XSync(dpy,False); } }
  wfc=fc[0];
  XSetErrorHandler(old);
  if(!ctx){ fatal("Your graphics driver does not support OpenGL 4.3.\nPlease update Mesa or your GPU driver."); return 0; }
  glXMakeCurrent(dpy,win,ctx);
  extern int g_opt_vsync;
  typedef void (*SIE)(Display*,GLXDrawable,int); typedef int (*SIM)(unsigned);
  SIE sie=(SIE)glXGetProcAddressARB((const GLubyte*)"glXSwapIntervalEXT"); SIM sim=(SIM)glXGetProcAddressARB((const GLubyte*)"glXSwapIntervalMESA");
  if(sie) sie(dpy,win,g_opt_vsync? 1 : 0); else if(sim) sim(g_opt_vsync? 1 : 0);
  return 1; }

void* backend_gl_proc(const char* n){ return (void*)glXGetProcAddressARB((const GLubyte*)n); }

void backend_gl_swap(void){ glXSwapBuffers(dpy,win); }

/* each compile thread takes the next shared context */
int backend_gl_worker_current(void){
  int k=__atomic_fetch_add(&g_wnext,1,__ATOMIC_ACQ_REL); GLXContext wctx= k<3? wctxs[k] : NULL;
  if(!wctx) return 0; int pa[]={GLX_PBUFFER_WIDTH,4,GLX_PBUFFER_HEIGHT,4,None};
  int (*old)(Display*,XErrorEvent*)=XSetErrorHandler(xerr_ignore); GLXPbuffer pb=glXCreatePbuffer(dpy,wfc,pa); XSync(dpy,False); XSetErrorHandler(old);
  if(pb && glXMakeContextCurrent(dpy,pb,pb,wctx)) return 1;
  return glXMakeContextCurrent(dpy,None,None,wctx)? 1 : 0; }

void backend_window_size(int* w, int* h){ *w=g_ww; *h=g_wh; }

void video_present_rgba(const u32* px, int w, int h, int stride){ extern void gpu_gl_present_cpu(const u32*,int,int,int); gpu_gl_present_cpu(px,w,h,stride); }

/* keys -> HidNpadButton bits, the same layout as on Windows */
static u64 keymap(KeySym k){
  switch(k){ case XK_x: case XK_space: return 1ull<<0; /* A */ case XK_z: return 1ull<<1; /* B */ case XK_c: return 1ull<<2; /* X */ case XK_v: return 1ull<<3; /* Y */
    case XK_q: return 1ull<<6; /* L */ case XK_e: return 1ull<<7; /* R */ case XK_1: return 1ull<<8; /* ZL */ case XK_3: return 1ull<<9; /* ZR */
    case XK_Return: case XK_KP_Enter: return 1ull<<10; /* + */ case XK_BackSpace: return 1ull<<11; /* - */
    case XK_Left: return 1ull<<12; case XK_Up: return 1ull<<13; case XK_Right: return 1ull<<14; case XK_Down: return 1ull<<15;
    /* stick keys, turned into axes later */
    case XK_a: return 1ull<<40; case XK_w: return 1ull<<41; case XK_d: return 1ull<<42; case XK_s: return 1ull<<43;
    case XK_j: return 1ull<<44; case XK_i: return 1ull<<45; case XK_l: return 1ull<<46; case XK_k: return 1ull<<47; }
  return 0; }

/* one-shot keys act on the first press only, not on auto-repeat */
static int key_once(KeySym k, int down){
  static KeySym held[8]; int i;
  for(i=0;i<8;i++) if(held[i]==k) break;
  if(!down){ if(i<8) held[i]=0; return 0; }
  if(i<8) return 0;
  for(i=0;i<8;i++) if(!held[i]){ held[i]=k; break; }
  return 1; }

/* F1 settings panel (settings_ui.c, drawn by the renderer): its keys while it is open */
static int ui_key_xk(KeySym k){
  switch(k){ case XK_Escape: case XK_BackSpace: case XK_z: return UI_KEY_BACK;
    case XK_Up: case XK_w: return UI_KEY_UP; case XK_Down: case XK_s: return UI_KEY_DOWN;
    case XK_Left: case XK_a: return UI_KEY_LEFT; case XK_Right: case XK_d: return UI_KEY_RIGHT;
    case XK_Return: case XK_KP_Enter: case XK_space: case XK_x: return UI_KEY_OK;
    case XK_q: return UI_KEY_PREV_TAB; case XK_e: case XK_Tab: return UI_KEY_NEXT_TAB; }
  return 0; }
void backend_ui_changed(int open){ (void)open; keys_held=0; }
/* no platform options on the Controls tab here (the mouse only drives the right stick on Windows) */
int backend_opt_count(void){ return 0; }
const char* backend_opt_name(int i){ (void)i; return ""; }
const char* backend_opt_help(int i){ (void)i; return ""; }
void backend_opt_value(int i, char* o, size_t n){ (void)i; if(n) o[0]=0; }
void backend_opt_change(int i, int dir){ (void)i; (void)dir; }

/* the keys the hotkeys can use (settings_ui.h HK_*), 0 for the rest */
static int hk_from_xk(KeySym k){
  if(k>=XK_F1 && k<=XK_F12) return HK_F1+(int)(k-XK_F1);
  switch(k){ case XK_Insert: return HK_INSERT; case XK_Delete: return HK_DELETE; case XK_Home: return HK_HOME; case XK_End: return HK_END;
    case XK_Prior: return HK_PGUP; case XK_Next: return HK_PGDN; case XK_Pause: return HK_PAUSE; case XK_Scroll_Lock: return HK_SCROLL; }
  return 0; }

static void key_down(XKeyEvent* e){
  KeySym k=XLookupKeysym(e,0);
  int once=key_once(k,1), hk=hk_from_xk(k);
  if(ui_settings_binding()){ if(once) ui_settings_bind(k==XK_Escape? -1 : k==XK_BackSpace? -2 : hk); return; }   /* Hotkeys tab: a new key */
  if(ui_settings_open()){ int u=ui_key_xk(k); if(u){ ui_settings_key(u,!once); return; } if(!hk) return; }
  if(k==XK_Return && (e->state&Mod1Mask)){ if(once) set_fullscreen(!g_fullscreen); return; }
  if(k==XK_Escape){ g_quit=1; return; }
  if(hk==HK_F1){ if(once){ static int said; if(!said){ said=1; LOG("%s\n",HELP); } ui_settings_toggle(); } return; }
  switch(hk_action(hk)){   /* as set on the Hotkeys tab */
    case ACT_FULLSCREEN: if(once) set_fullscreen(!g_fullscreen); return;
    case ACT_SHOT: if(once) g_shot_req=1; return;
    case ACT_RECORD: if(once) LOG("video recording is only available on Windows\n"); return;
    case ACT_CAPTURE: if(once){ extern volatile int g_png_capture_req; g_png_capture_req=1; } return;
    case ACT_FASTFWD: if(once && swr_speed_cycle()) set_title(NULL); return;
    case ACT_SPEED1: if(once && swr_speed_normal()) set_title(NULL); return;
    case ACT_PAD: if(once){ extern int hid_get_single(void); extern void hid_set_single(int); extern void ini_set(const char*, const char*);
        int on=!hid_get_single(); hid_set_single(on); ini_set("single_joycon",on? "1" : "0");
        set_title(on? "Controller: one Joy-Con (motion: right stick tilts, O shakes)" : "Controller: Pro Controller"); } return;
    case ACT_TRACE: if(once){ extern void gpu_gl_dump_rts(void); extern void kernel_dump_threads(void); extern __thread FILE* g_log_redirect;
        plat_mkdir("captures"); FILE* f=fopen("captures/threads.txt","w");   /* written next to the trace */
        if(f){ g_log_redirect=f; kernel_dump_threads(); g_log_redirect=NULL; fclose(f); }
        kernel_dump_threads(); gpu_gl_dump_rts(); } return;
    case ACT_FPS: if(once){ g_opt_fps= g_opt_fps==0? 60 : 0; char t[300]; snprintf(t,sizeof t,"FPS limit: %s",g_opt_fps==0? "unlimited" : "60"); set_title(t);
        extern void ini_set(const char*, const char*); char v[8]; snprintf(v,sizeof v,"%d",g_opt_fps); ini_set("fps_limit",v); } return;
  }
  if(hk) return;
  keys_held|=keymap(k); }

static i32 axis(u64 b, int neg, int pos){ return ((b>>pos)&1? 32767:0) - ((b>>neg)&1? 32767:0); }

void video_poll(void){
  while(XPending(dpy)){ XEvent e; XNextEvent(dpy,&e);
    if(e.type==KeyPress) key_down(&e.xkey);
    else if(e.type==KeyRelease){
      KeySym k=XLookupKeysym(&e.xkey,0);
      if(hk_from_xk(k) && XEventsQueued(dpy,QueuedAfterReading)){
        /* Legacy X11 autorepeat synthesizes a release/press pair with the same timestamp. */
        XEvent next; XPeekEvent(dpy,&next);
        if(next.type==KeyPress && next.xkey.keycode==e.xkey.keycode && next.xkey.time==e.xkey.time) continue;
      }
      key_once(k,0); keys_held&=~keymap(k);
    }
    else if(e.type==FocusOut) keys_held=0;
    else if(e.type==MotionNotify) ui_settings_pointer(e.xmotion.x,e.xmotion.y,0);
    else if(e.type==ButtonPress && (e.xbutton.button==1 || e.xbutton.button==3)) ui_settings_pointer(e.xbutton.x,e.xbutton.y,e.xbutton.button==1? 1 : 2);
    else if(e.type==ConfigureNotify){ g_ww=e.xconfigure.width>0? e.xconfigure.width : 1; g_wh=e.xconfigure.height>0? e.xconfigure.height : 1; { extern void nvn_window_resized(int,int); nvn_window_resized(g_ww,g_wh); } }
    else if(e.type==ClientMessage && (Atom)e.xclient.data.l[0]==wm_delete){ LOG("window: closed by the user\n"); g_quit=1; } }
  u64 k=keys_held, b=k&0xFFFFull;
  i32 lx=axis(k,40,42), ly=axis(k,43,41), rx=axis(k,44,46), ry=axis(k,47,45);
  pad_poll(&b,&lx,&ly,&rx,&ry);
  if(ui_settings_open()){ ui_settings_pad(b,lx,ly); b=0; lx=ly=rx=ry=0; }   /* the settings panel has the controller */
  /* stick-as-button bits 16..23 */
  if(lx<-16000) b|=1ull<<16; if(ly>16000) b|=1ull<<17; if(lx>16000) b|=1ull<<18; if(ly<-16000) b|=1ull<<19;
  if(rx<-16000) b|=1ull<<20; if(ry>16000) b|=1ull<<21; if(rx>16000) b|=1ull<<22; if(ry<-16000) b|=1ull<<23;
  /* test input: --press=hex --press_at=ms, or --script=ms:hex,ms:hex,... */
  u64 el=(plat_ns()-g_start)/1000000ull;
  { static u64 at=~0ull; if(at==~0ull){ const char* e=getenv("SWR_TDUMP_AT"); at= e? strtoull(e,NULL,10)*1000ull : 0; }   /* tests: game thread dump at N s */
    if(at && el>=at){ static int n; const char* ev=getenv("SWR_TDUMP_EVERY"); at= ev && ++n<6? el+strtoull(ev,NULL,10)*1000ull : 0; extern void kernel_dump_threads(void); kernel_dump_threads(); } }
  if(g_press && el>=g_press_at && el<g_press_at+g_press_len) b|=g_press;
  if(g_script[0]){ const char* p=g_script; while(*p){ u64 t=strtoull(p,(char**)&p,10); if(*p!=':') break; p++; u64 m=strtoull(p,(char**)&p,16); if(el>=t && el<t+g_press_len) b|=m; if(*p==',') p++; } }
  g_pad.buttons=b; g_pad.lx=lx; g_pad.ly=ly; g_pad.rx=rx; g_pad.ry=ry;
  { static u64 last=~0ull; if(b!=last){ last=b; LOG("input: buttons %llx sticks %d,%d,%d,%d\n",(unsigned long long)b,lx,ly,rx,ry); } }
}

void frontend_frame(void){
  extern u64 gpu_gl_screenshot(const char* path);
  if(g_shot_req){ g_shot_req=0; char p[300]; time_t now=time(NULL); struct tm t; localtime_r(&now,&t); plat_mkdir("captures");
    snprintf(p,sizeof p,"captures/screenshot_%04d%02d%02d_%02d%02d%02d",t.tm_year+1900,t.tm_mon+1,t.tm_mday,t.tm_hour,t.tm_min,t.tm_sec); gpu_gl_screenshot(p); }
  u64 el=plat_ns()-g_start;
  if((g_maxframes>=0 && g_frames>=g_maxframes) || (g_seconds && el>=(u64)g_seconds*1000000000ull)){
    u64 h=gpu_gl_screenshot(g_shot[0]? g_shot : NULL);
    fprintf(stderr,"\nframes=%d hash=%016llx\n",g_frames,(unsigned long long)h);
    extern void save_hints(void); save_hints(); fflush(NULL); _exit(0); }
}

int backend_glq_ok(void){ return 1; }   /* GL calls go through glq */

int backend_pick_folder(const char* title, char* out, int n){ (void)title; (void)out; (void)n; return 0; }
