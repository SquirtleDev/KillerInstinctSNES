#include "ki_features.h"
#include "desktop/sdl_compat.h"
#include "common_rtl.h"
#include "snes/ppu.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Killer Instinct title features.
 * Presentation contract: the SNES shell fills the whole drawable edge to
 * edge (no black borders/inset); gameplay stays exact 4:3 in the center
 * (299x224 logical) and is never covered or stretched. Sidebar width
 * absorbs any extra screen width; controls stay smooth SNES shapes. */
#define FW 486
#define FH 224
#define CX 94
#define CW 299
#define RX 393
enum { B_B=1<<0,B_Y=1<<1,B_SELECT=1<<2,B_START=1<<3,B_UP=1<<4,B_DOWN=1<<5,
       B_LEFT=1<<6,B_RIGHT=1<<7,B_A=1<<8,B_X=1<<9,B_L=1<<10,B_R=1<<11 };
enum { MODE_CONTROLS=0,MODE_CHEATS=1,MODE_SETTINGS=2,MODE_EDIT=3 };
enum { STYLE_WHITE=0,STYLE_DARK=1,STYLE_NONE=2 };
enum { PAD_US=0,PAD_PAL=1 }; /* US purple vs PAL/Japan colorful */
/* draggable control groups */
enum { G_CHEAT,G_SET,G_L,G_R,G_DPAD,G_SELECT,G_START,G_TOUCH,G_FACE,NGROUPS };
static SDL_Window *g_window;
static int g_mode, g_touch_seat;
static uint16_t g_touch_bits[2];
static struct { int64_t id; uint16_t bit; int seat; } g_pointers[16];
static struct { int crt,hitboxes,dummy,infinite_health,button_haptics,hit_haptics,style,opacity,pad,swipe; } g_set={0,0,0,0,1,1,STYLE_WHITE,100,PAD_US,1}; /* swipe between buttons ON by default */
static int g_pos[NGROUPS][2]; /* per-group x/y offsets, clamped to sidebar */
static struct { int64_t id; int group,dx,dy; } g_drag={-2,-1,0,0};
static int64_t g_slider_id=-2;
static int g_cheat_on[24];
static struct { uint16_t mask; int frames; } g_macro[24];
static int g_macro_len,g_macro_pos,g_macro_left, g_stage_index;
static uint32_t g_prev_inputs;
static int g_flash_action,g_flash_frames; /* func-button press animation */
static int g_flash_menu_mode=-1,g_flash_menu_idx=-1,g_flash_menu_frames;
static uint8_t g_prev_health[2]={0xff,0xff};

__attribute__((weak)) void KiHaptic(int strength){(void)strength;}

bool KiSidebarEnabled(void){
#if defined(__APPLE__) && defined(__IPHONE_OS_VERSION_MIN_REQUIRED)
  return true;
#else
  const char *e=getenv("KI_SIDEBAR");
  return e && e[0] && strcmp(e,"0");
#endif
}
static const char *settings_path(void){
  static char path[1024];
  if(!path[0]){ char *p=SDL_GetPrefPath("KillerInstinct","SNESRecomp");
    if(p){snprintf(path,sizeof path,"%ski_settings.ini",p);SDL_free(p);}
    else snprintf(path,sizeof path,"ki_settings.ini"); }
  return path;
}
static void save_settings(void){ FILE *f=fopen(settings_path(),"w"); if(!f)return;
  fprintf(f,"crt=%d\nhitboxes=%d\ndummy=%d\ninfinite_health=%d\nbutton_haptics=%d\nhit_haptics=%d\nsidebar_style=%d\nbutton_opacity=%d\npad_style=%d\nswipe=%d\ntouch_seat=%d\n",
    g_set.crt,g_set.hitboxes,g_set.dummy,g_set.infinite_health,g_set.button_haptics,g_set.hit_haptics,g_set.style,g_set.opacity,g_set.pad,g_set.swipe,g_touch_seat);
  for(int i=0;i<NGROUPS;i++)fprintf(f,"pos%d_x=%d\npos%d_y=%d\n",i,g_pos[i][0],i,g_pos[i][1]);
  fclose(f); }
static void env_overrides(void){
  const char *m=getenv("KI_MENU");
  if(m&&!strcmp(m,"cheats"))g_mode=MODE_CHEATS;
  if(m&&!strcmp(m,"settings"))g_mode=MODE_SETTINGS;
  if(m&&!strcmp(m,"edit"))g_mode=MODE_EDIT;
  if(getenv("KI_CRT"))g_set.crt=1;
  if(getenv("KI_SWIPE_OFF"))g_set.swipe=0;
  if(getenv("KI_HITBOXES"))g_set.hitboxes=1;
  const char *st=getenv("KI_STYLE");
  if(st){ if(!strcmp(st,"dark"))g_set.style=STYLE_DARK;
    else if(!strcmp(st,"none"))g_set.style=STYLE_NONE;
    else if(!strcmp(st,"white"))g_set.style=STYLE_WHITE; }
  else if(getenv("KI_DARK"))g_set.style=STYLE_DARK;
  const char *pad=getenv("KI_PAD");
  if(pad)g_set.pad=!strcmp(pad,"pal")?PAD_PAL:PAD_US;
  const char *op=getenv("KI_OPACITY");
  if(op){int v=atoi(op); if(v<20)v=20; if(v>100)v=100; g_set.opacity=v;}
  if(getenv("KI_DEMO_POS")){ /* capture/demo offsets only */
    g_pos[G_DPAD][0]=-4;g_pos[G_DPAD][1]=10;g_pos[G_FACE][0]=0;g_pos[G_FACE][1]=12;
    g_pos[G_L][1]=6;g_pos[G_R][1]=6;g_pos[G_SELECT][1]=-8;g_pos[G_START][1]=-8; }
}
void KiFeaturesInit(void){
  for(int i=0;i<16;i++)g_pointers[i].id=-2;
  FILE *f=fopen(settings_path(),"r");
  if(f){ char line[128];
    while(fgets(line,sizeof line,f)){ char *e=strchr(line,'='); if(!e)continue; *e=0; int v=atoi(e+1);
      if(!strcmp(line,"crt"))g_set.crt=v; else if(!strcmp(line,"hitboxes"))g_set.hitboxes=v;
      else if(!strcmp(line,"dummy"))g_set.dummy=v; else if(!strcmp(line,"infinite_health"))g_set.infinite_health=v;
      else if(!strcmp(line,"button_haptics"))g_set.button_haptics=v;
      else if(!strcmp(line,"hit_haptics"))g_set.hit_haptics=v;
      else if(!strcmp(line,"dark_mode"))g_set.style=v?STYLE_DARK:STYLE_WHITE; /* migrate */
      else if(!strcmp(line,"sidebar_style"))g_set.style=v<0?0:(v>2?2:v);
      else if(!strcmp(line,"button_opacity"))g_set.opacity=v<20?20:(v>100?100:v);
      else if(!strcmp(line,"pad_style"))g_set.pad=v?PAD_PAL:PAD_US;
      else if(!strcmp(line,"swipe"))g_set.swipe=v?1:0;
      else if(!strcmp(line,"touch_seat"))g_touch_seat=v?1:0;
      else if(!strncmp(line,"pos",3)){ int gi=line[3]-'0';
        if(gi>=0&&gi<NGROUPS){ if(line[4]=='_'&&line[5]=='x')g_pos[gi][0]=v;
          else if(line[4]=='_'&&line[5]=='y')g_pos[gi][1]=v; } } }
    fclose(f);
  }
  env_overrides();
}
void KiPrepareFrame(int dw,int dh,int *fw,int *fh){(void)dw;(void)dh;
  /* Design frame stays 486x224 so host window sizing keeps the sidebar
   * aspect; KiPresentFrame adapts the surface to the real drawable. */
  if(KiSidebarEnabled()){*fw=FW;*fh=FH;}}
void KiComputeViewport(int fw,int fh,int dw,int dh,SnesDisplayViewport *v){
  (void)fw;(void)fh;
  if(!KiSidebarEnabled()||dw<=0||dh<=0)return;
  /* Full-bleed: shell reaches every screen edge, no black borders. The
   * present surface already matches the drawable aspect and keeps the
   * center gameplay exact 4:3, so filling the viewport stretches nothing. */
  v->x=0; v->y=0; v->width=dw; v->height=dh;
}
void KiAttachWindow(SDL_Window *w){g_window=w;}
int KiWindowBaseWidth(int frame_w){(void)frame_w;return KiSidebarEnabled()?FW:320;}
int KiWindowBaseHeight(void){return KiSidebarEnabled()?FH:240;}

/* Button lettering: Noto Sans Display ExtraBold (user-picked font 4),
 * embedded alpha atlas, no runtime font dependency. */
#include "ki_font.h"

/* ---- Smooth vector canvas ----
 * Logical layout stays 486x224 (94 + 299 center + 93), but shapes are
 * rasterized from signed-distance fields at the present surface's integer
 * scale (up to 4x) with analytic edge coverage. Buttons are actual smooth
 * SNES shapes, not enlarged logical pixels. Center gameplay is composed
 * separately, nearest-neighbor, and never written by sidebar drawing. */
static struct { uint8_t *d; size_t pitch; int w,h,s; double alpha;
  double lw,lcx,lrx,loff,lscale,roff,rscale; } CV;
/* Design coords stay 486x224; actual logical width lw follows the screen
 * aspect. Center maps 1:1 (exact 4:3 gameplay); each sidebar's controls
 * center in whatever width the screen gives them (scaled down only if a
 * narrow screen leaves less than the design width), shell fills the rest. */
static void layout_for(double lw,double *lcx,double *lrx,double *loff,
                       double *lscale,double *roff,double *rscale){
  *lcx=(lw-CW)/2; if(*lcx<0)*lcx=0; *lrx=*lcx+CW;
  double rw=lw-*lrx; if(rw<0)rw=0;
  *lscale=*lcx<CX?(*lcx>0?*lcx/CX:0.01):1;
  *loff=(*lcx-CX**lscale)/2;
  *rscale=rw<(FW-RX)?(rw>0?rw/(FW-RX):0.01):1;
  *roff=*lrx+(rw-(FW-RX)**rscale)/2;
}
static double design_to_actual(double x){
  if(x<CX)return CV.loff+x*CV.lscale;
  if(x<RX)return CV.lcx+(x-CX);
  return CV.roff+(x-RX)*CV.rscale;
}
static double actual_to_design(double ax){
  if(ax<CV.lcx)return (ax-CV.loff)/CV.lscale;
  if(ax<CV.lrx)return CX+(ax-CV.lcx);
  return RX+(ax-CV.roff)/CV.rscale;
}
static double design_x(int i){return actual_to_design((i+0.5)/CV.s);}
static uint32_t mixc(uint32_t a,uint32_t b,int t){
  if(t<0)t=0; if(t>255)t=255;
  unsigned r=((a>>16)&255)+(((int)((b>>16)&255)-(int)((a>>16)&255))*t/255);
  unsigned g=((a>>8)&255)+(((int)((b>>8)&255)-(int)((a>>8)&255))*t/255);
  unsigned bl=(a&255)+(((int)(b&255)-(int)(a&255))*t/255);
  return 0xff000000|(r<<16)|(g<<8)|bl; }
static double clamp01(double v){return v<0?0:v>1?1:v;}
static void blend_px(int x,int y,uint32_t c,double a){
  a*=CV.alpha>0?CV.alpha:1;
  if(x<0||x>=CV.w||y<0||y>=CV.h||a<=0)return;
  uint32_t *dst=&((uint32_t*)(CV.d+(size_t)y*CV.pitch))[x];
  if(a>=1){*dst=c;return;}
  *dst=mixc(*dst,c,(int)(a*255+0.5)); }
static double coverage(double dist){ /* dist in logical units, <0 inside */
  return clamp01(0.5-dist*CV.s); }
static void bbox(double x,double y,double w,double h,int *x0,int *y0,int *x1,int *y1){
  *x0=(int)floor((design_to_actual(x)-1)*CV.s); *y0=(int)floor((y-1)*CV.s);
  *x1=(int)ceil((design_to_actual(x+w)+1)*CV.s); *y1=(int)ceil((y+h+1)*CV.s);
  if(*x0<0)*x0=0; if(*y0<0)*y0=0;
  if(*x1>CV.w)*x1=CV.w; if(*y1>CV.h)*y1=CV.h; }
static double sdf_rrect(double px,double py,double x,double y,double w,double h,double r){
  double cx=x+w/2, cy=y+h/2;
  double qx=fabs(px-cx)-(w/2-r), qy=fabs(py-cy)-(h/2-r);
  double ax=qx>0?qx:0, ay=qy>0?qy:0;
  return sqrt(ax*ax+ay*ay)+(qx>qy?qx:qy>0?qy:0)-r; }
static void fill_rrect(double x,double y,double w,double h,double r,
                       uint32_t top,uint32_t bot,int pressed,int shadow){
  int x0,y0,x1,y1; bbox(x,y-1,w,h+2,&x0,&y0,&x1,&y1);
  for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    if(shadow){ double sd=sdf_rrect(px,py,x,y+1.1,w,h,r);
      blend_px(i,j,0xff3f3f46,coverage(sd)*0.35); }
    double dist=sdf_rrect(px,py,x,y,w,h,r);
    double a=coverage(dist); if(a<=0)continue;
    double t=clamp01((py-y)/h);
    uint32_t c=mixc(top,bot,(int)((pressed?1-t:t)*255));
    /* Bevel: light catches the upper/left inner edge, shade lower/right. */
    if(dist>-1.4){
      double band=clamp01(1+dist/1.4);
      double lx=clamp01(1-fabs(px-(x+w/2))/(w/2));
      double topness=clamp01(1-(py-y)/fmin(h,10));
      double botness=clamp01(1-(y+h-py)/fmin(h,10));
      if(pressed){ c=mixc(c,0xff000000,(int)(band*topness*70));
                   c=mixc(c,0xffffffff,(int)(band*botness*45)); }
      else { c=mixc(c,0xffffffff,(int)(band*topness*(40+50*lx)));
             c=mixc(c,0xff000000,(int)(band*botness*65)); }
    }
    blend_px(i,j,c,a);
  }
}
static void fill_circle(double cx,double cy,double r,uint32_t top,uint32_t bot){
  int x0,y0,x1,y1; bbox(cx-r,cy-r,2*r,2*r,&x0,&y0,&x1,&y1);
  for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    double dx=px-cx, dy=py-cy;
    double dist=sqrt(dx*dx+dy*dy)-r;
    double a=coverage(dist); if(a<=0)continue;
    blend_px(i,j,mixc(top,bot,(int)(clamp01((dy/r+1)/2)*255)),a);
  }
}
static double sdf_segment(double px,double py,double x1,double y1,double x2,double y2){
  double vx=x2-x1, vy=y2-y1, wx=px-x1, wy=py-y1;
  double len2=vx*vx+vy*vy;
  double t=len2>0?(wx*vx+wy*vy)/len2:0; t=clamp01(t);
  double dx=wx-vx*t, dy=wy-vy*t;
  return sqrt(dx*dx+dy*dy); }
static void stroke_segment(double x1,double y1,double x2,double y2,double width,uint32_t c){
  double r=width/2;
  int bx0,by0,bx1,by1;
  bbox(fmin(x1,x2)-r,fmin(y1,y2)-r,fabs(x2-x1)+width,fabs(y2-y1)+width,&bx0,&by0,&bx1,&by1);
  for(int j=by0;j<by1;j++)for(int i=bx0;i<bx1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    blend_px(i,j,c,coverage(sdf_segment(px,py,x1,y1,x2,y2)-r));
  }
}
static const KiGlyph *ki_glyph(char c){
  c=(char)toupper((unsigned char)c);
  for(size_t i=0;i<sizeof kKiGlyphs/sizeof kKiGlyphs[0];i++)
    if(kKiGlyphs[i].c==c)return &kKiGlyphs[i];
  return &kKiGlyphs[36]; /* space */
}
/* scale: legacy unit where cap height = 5*scale design units. */
static double text_em(double scale){return 5.0*scale*KI_FONT_EM/KI_FONT_CAP;}
static double text_w(const char *s,double scale){
  double em=text_em(scale),w=0;
  for(;*s;s++)w+=ki_glyph(*s)->adv/4.0/KI_FONT_EM*em;
  return w;
}
static double glyph_alpha(const KiGlyph *g,double u,double v){
  /* bilinear sample of the 4-bit packed alpha, u/v in glyph pixels */
  if(u<-0.5||v<-0.5||u>g->w-0.5||v>g->h-0.5)return 0;
  double x0=floor(u),y0=floor(v),fx=u-x0,fy=v-y0,sum=0;
  for(int j=0;j<2;j++)for(int i=0;i<2;i++){
    int gx=(int)x0+i,gy=(int)y0+j;
    if(gx<0||gy<0||gx>=g->w||gy>=g->h)continue;
    int idx=gy*g->w+gx;
    unsigned char byte=kKiFontData[g->off+idx/2];
    double a=((idx&1)?(byte&15):(byte>>4))/15.0;
    sum+=a*(i?fx:1-fx)*(j?fy:1-fy);
  }
  return sum;
}
/* Draw with pen at (x, baseline). Real ExtraBold letterforms, smooth at
 * present scale, exactly centered by text_c/text_cc via true advances. */
static void text(double x,double baseline,const char *s,double scale,uint32_t c){
  double em=text_em(scale),k=em/KI_FONT_EM; /* design units per atlas px */
  for(;*s;s++){
    const KiGlyph *g=ki_glyph(*s);
    if(g->w&&g->h){
      double gx=x+g->bx*k, gy=baseline-g->by*k;
      int bx0,by0,bx1,by1; bbox(gx,gy,g->w*k,g->h*k,&bx0,&by0,&bx1,&by1);
      for(int j=by0;j<by1;j++)for(int i=bx0;i<bx1;i++){
        double px=design_x(i),py=(j+0.5)/CV.s;
        double a=glyph_alpha(g,(px-gx)/k-0.5,(py-gy)/k-0.5);
        if(a>0)blend_px(i,j,c,a);
      }
    }
    x+=g->adv/4.0*k;
  }
}
static void text_c(double cx,double baseline,const char *s,double scale,uint32_t c){
  text(cx-text_w(s,scale)/2.0,baseline,s,scale,c); }
/* Centered on both axes: cap-height center sits exactly on cy. */
static void text_cc(double cx,double cy,const char *s,double scale,uint32_t c){
  text_c(cx,cy+2.5*scale,s,scale,c); }
/* Centered, shrinking only if the label would overflow max_w. */
static void text_cc_fit(double cx,double cy,const char *s,double scale,
                        double max_w,uint32_t c){
  double w=text_w(s,scale);
  if(w>max_w)scale*=max_w/w;
  text_cc(cx,cy,s,scale,c);
}

typedef struct{int x,y,w,h;uint16_t bit;const char *label;int action;} Btn;
/* action: 1 cheats 2 settings 3 close 4 seat toggle */
static const Btn kBtns[]={
 {4,4,85,18,0,"CHEAT",1},{397,4,85,18,0,"SET",2},
 {8,34,77,20,B_L,"L",0},{401,34,77,20,B_R,"R",0},
 {35,72,22,24,B_UP,"",0},{35,118,22,24,B_DOWN,"",0},
 {11,95,24,24,B_LEFT,"",0},{57,95,24,24,B_RIGHT,"",0},
 {18,166,56,16,B_SELECT,"SELECT",0},{411,166,56,16,B_START,"START",0},
 {411,196,56,16,0,"P1/P2",4},
};
static const struct{int x,y;uint16_t bit;const char *label;} kFace[]={
 {439,72,B_X,"X"},{414,98,B_Y,"Y"},{464,98,B_A,"A"},{439,124,B_B,"B"}};
static int in_rect(int x,int y,int rx,int ry,int w,int h){return x>=rx&&x<rx+w&&y>=ry&&y<ry+h;}
/* Group bounding boxes (design coords, before offset) for drag/clamp. */
static const struct{int x,y,w,h,left;} kGroups[NGROUPS]={
 {4,4,85,18,1},{397,4,85,18,0},{8,34,77,20,1},{401,34,77,20,0},
 {8,69,76,76,1},{18,158,56,24,1},{411,158,56,24,0},{411,196,56,16,0},
 {395,54,88,88,0}};
static void clamp_pos(int g){
  int lo_x=kGroups[g].left?0:RX, hi_x=kGroups[g].left?CX:FW;
  int minx=lo_x-kGroups[g].x, maxx=hi_x-(kGroups[g].x+kGroups[g].w);
  int miny=-kGroups[g].y, maxy=FH-(kGroups[g].y+kGroups[g].h);
  if(g_pos[g][0]<minx)g_pos[g][0]=minx; if(g_pos[g][0]>maxx)g_pos[g][0]=maxx;
  if(g_pos[g][1]<miny)g_pos[g][1]=miny; if(g_pos[g][1]>maxy)g_pos[g][1]=maxy;
}
static int btn_group(const Btn *b){
  if(b->action==1)return G_CHEAT; if(b->action==2)return G_SET;
  if(b->action==4)return G_TOUCH;
  if(b->bit==B_L)return G_L; if(b->bit==B_R)return G_R;
  if(b->bit==B_SELECT)return G_SELECT; if(b->bit==B_START)return G_START;
  return G_DPAD; }
static Btn adj_btn(const Btn *b){ Btn r=*b; int g=btn_group(b);
  clamp_pos(g); r.x+=g_pos[g][0]; r.y+=g_pos[g][1]; return r; }

/* Cheat list: macros auto-input the built-in code; toggles write PAR/Game
 * Genie RAM addresses every frame (7E:xxxx). Press at the screen the code
 * belongs to (VS / character select), same as entering it by hand. */
static const char *kCheats[]={
 "EYEDOL","EASY BREAK","NO BREAK","SPEED SLOW","SPEED FAST","SPEED FASTER",
 "SPEED FASTEST","RANDOM CHAR","COSTUME","STAGE NEXT",
 "INF HEALTH","INF HEALTH P2","MAX SCORE","DANGER MODE","DIM BG",
 "MID AIR","MAX JUMP P1","MAX JUMP P2"};
#define NCHEATS 18
static const char *kSettings[]={"CRT FILTER","HITBOXES","DUMMY P2","INF HEALTH",
 "BTN HAPTIC","HIT HAPTIC","SIDEBAR","PAD STYLE","OPACITY","SWIPE BTNS",
 "EDIT LAYOUT","TOUCH P1/P2","LOCAL 2P ON"};
#define NSETTINGS 13
#define SET_SIDEBAR 6
#define SET_PAD 7
#define SET_OPACITY 8
#define SET_SWIPE 9
#define SET_EDIT 10
#define SET_SEAT 11
#define SET_LOCAL2P 12
static int *setting_ptr(int i){
  switch(i){case 0:return &g_set.crt;case 1:return &g_set.hitboxes;
  case 2:return &g_set.dummy;case 3:return &g_set.infinite_health;
  case 4:return &g_set.button_haptics;case 5:return &g_set.hit_haptics;
  case SET_SWIPE:return &g_set.swipe;
  default:return NULL;}}
static void macro_set(const uint16_t *masks,const int *frames,int n){
  g_macro_len=n>24?24:n;g_macro_pos=0;g_macro_left=0;
  for(int i=0;i<g_macro_len;i++){g_macro[i].mask=masks[i];g_macro[i].frames=frames[i];}}
static void cheat_press(int i){
  if(g_set.button_haptics)KiHaptic(1);
  switch(i){
  case 0:{ /* Cinder selected, VS screen: hold Right, L R X B Y A */
    uint16_t m[]={B_RIGHT,B_RIGHT|B_L,B_RIGHT,B_RIGHT|B_R,B_RIGHT,B_RIGHT|B_X,
      B_RIGHT,B_RIGHT|B_B,B_RIGHT,B_RIGHT|B_Y,B_RIGHT,B_RIGHT|B_A,B_RIGHT};
    int f[]={10,8,6,8,6,8,6,8,6,8,6,8,30};macro_set(m,f,13);break;}
  case 1:{uint16_t m[]={B_DOWN|B_START,0};int f[]={20,5};macro_set(m,f,2);break;}
  case 2:{uint16_t m[]={B_LEFT,B_LEFT|B_B,B_LEFT,B_LEFT|B_A,B_LEFT,B_LEFT|B_B,
      B_LEFT,B_LEFT|B_A};int f[]={15,8,6,8,6,8,6,8};macro_set(m,f,8);break;}
  case 3:{uint16_t m[]={B_LEFT|B_R|B_A|B_B};int f[]={240};macro_set(m,f,1);break;}
  case 4:{uint16_t m[]={B_RIGHT|B_L|B_X|B_Y};int f[]={240};macro_set(m,f,1);break;}
  case 5:{uint16_t m[]={B_RIGHT|B_R|B_A|B_B};int f[]={240};macro_set(m,f,1);break;}
  case 6:{uint16_t m[]={B_LEFT|B_L|B_X|B_Y};int f[]={240};macro_set(m,f,1);break;}
  case 7:{uint16_t m[]={B_UP|B_START,0};int f[]={20,5};macro_set(m,f,2);break;}
  case 8:{uint16_t m[]={B_UP,0};int f[]={10,5};macro_set(m,f,2);break;}
  case 9:{ /* stage/music select combos, character select screen */
    static const uint16_t stages[]={B_DOWN|B_Y,B_DOWN|B_L,B_UP|B_R,B_UP|B_B,
      B_DOWN|B_B,B_UP|B_Y,B_DOWN|B_X,B_UP|B_X,B_DOWN|B_A,B_UP|B_A};
    uint16_t m[]={stages[g_stage_index++%10]};int f[]={60};macro_set(m,f,1);break;}
  default: g_cheat_on[i]=!g_cheat_on[i]; break;
  }
}
static void menu_press(int mode,int idx){
  if(mode==MODE_CHEATS && idx<NCHEATS)cheat_press(idx);
  else if(mode==MODE_SETTINGS && idx<NSETTINGS){
    int *p=setting_ptr(idx);
    if(p)*p=!*p;
    else if(idx==SET_SIDEBAR)g_set.style=(g_set.style+1)%3; /* White>Dark>None */
    else if(idx==SET_PAD)g_set.pad=!g_set.pad;
    else if(idx==SET_EDIT){g_mode=MODE_EDIT;return;}
    else if(idx==SET_SEAT)g_touch_seat=!g_touch_seat;
    /* SET_OPACITY handled by slider drag in press_at/motion */
    /* LOCAL 2P ON is informational: both seats are always live
     * (controllers/keyboard/touch-seat), nothing to toggle. */
    if(g_set.button_haptics)KiHaptic(1);
    save_settings();
  }
}
/* Menu item geometry, shared by draw + hit test. Items split across both
 * sidebars so the center is never covered. */
static int menu_item_at(int x,int y,int count){
  int half=(count+1)/2;
  for(int i=0;i<count;i++){
    int rx=i<half?4:RX+4, ry=30+(i%half)*20;
    if(in_rect(x,y,rx+2,ry-1,81,19))return i;
  } return -1;
}
static int group_at(int x,int y){
  for(int g=NGROUPS-1;g>=0;g--){ clamp_pos(g);
    if(in_rect(x,y,kGroups[g].x+g_pos[g][0],kGroups[g].y+g_pos[g][1],
               kGroups[g].w,kGroups[g].h))return g; }
  return -1;
}
static void opacity_from_x(int x){
  /* slider track inside the OPACITY settings item (right sidebar) */
  int half=(NSETTINGS+1)/2, i=SET_OPACITY;
  int rx=(i<half?4:RX+4)+8, rw=61;
  double t=(double)(x-rx)/rw; if(t<0)t=0; if(t>1)t=1;
  g_set.opacity=20+(int)lround(t*80);
}
static void recompute_bits(void){
  g_touch_bits[0]=g_touch_bits[1]=0;
  for(int j=0;j<16;j++)if(g_pointers[j].id!=-2)
    g_touch_bits[g_pointers[j].seat]|=g_pointers[j].bit;
}
/* Shared hit test for press + swipe. Returns 1 and sets *mask for a game
 * button, or *action for CHEAT/SET/seat. Nearest-center wins where hit
 * areas overlap (face diamond, D-pad arms) instead of first-in-list. */
static int control_at(int x,int y,uint16_t *mask,int *action){
  *mask=0;*action=0;
  if(x>=CX&&x<RX)return 0;
  for(size_t i=0;i<sizeof kBtns/sizeof kBtns[0];i++){Btn b=adj_btn(&kBtns[i]);
    if(b.bit&(B_UP|B_DOWN|B_LEFT|B_RIGHT))continue; /* dpad handled below */
    int pad=(b.bit==B_SELECT||b.bit==B_START)?5:2;
    if(in_rect(x,y,b.x-pad,b.y-pad,b.w+2*pad,b.h+2*pad)){
      if(b.action)*action=b.action; else *mask=b.bit;
      return 1;
    }
  }
  clamp_pos(G_FACE);
  int best=-1; long bestd=19L*19L;
  for(size_t i=0;i<4;i++){long dx=x-(kFace[i].x+g_pos[G_FACE][0]),
      dy=y-(kFace[i].y+g_pos[G_FACE][1]),d=dx*dx+dy*dy;
    if(d<bestd){bestd=d;best=(int)i;}}
  if(best>=0){*mask=kFace[best].bit;return 1;}
  clamp_pos(G_DPAD);
  int dx=x-(46+g_pos[G_DPAD][0]), dy=y-(107+g_pos[G_DPAD][1]);
  if(dx>=-34&&dx<=34&&dy>=-34&&dy<=34){
    uint16_t m=0;
    if(dy<-8)m|=B_UP; else if(dy>8)m|=B_DOWN;
    if(dx<-8)m|=B_LEFT; else if(dx>8)m|=B_RIGHT;
    if(m&&((dx>=-13&&dx<=13)||(dy>=-13&&dy<=13)||
           (dx*dx+dy*dy<=34*34))){*mask=m;return 1;}
  }
  return 0;
}
static void press_at(int64_t id,int x,int y){
  if(x>=CX&&x<RX)return; /* gameplay: never a control */
  for(int j=0;j<16;j++)if(g_pointers[j].id==id)return; /* duplicate event */
  if(g_mode==MODE_EDIT){
    if(in_rect(x,y,4,2,85,24)){g_mode=MODE_SETTINGS;save_settings();return;}
    if(in_rect(x,y,397,2,85,24)){memset(g_pos,0,sizeof g_pos);save_settings();
      if(g_set.button_haptics)KiHaptic(1);return;}
    int g=group_at(x,y);
    if(g>=0){g_drag.id=id;g_drag.group=g;
      g_drag.dx=x-g_pos[g][0];g_drag.dy=y-g_pos[g][1];
      if(g_set.button_haptics)KiHaptic(1);}
    return;
  }
  if(g_mode!=MODE_CONTROLS){
    /* BACK hit area matches the drawn button on each sidebar. Tapping it
     * closes to controls only; the CHEAT/SET button underneath must not
     * re-fire from the same tap (synthetic mouse events are filtered in
     * KiHandleEvent, which was the double-fire root cause). */
    if(in_rect(x,y,4,2,85,24)||in_rect(x,y,397,2,85,24)){
      g_mode=MODE_CONTROLS;
      if(g_set.button_haptics)KiHaptic(1);
      return;}
    int idx=menu_item_at(x,y,g_mode==MODE_CHEATS?NCHEATS:NSETTINGS);
    if(g_mode==MODE_SETTINGS&&idx==SET_OPACITY){
      g_slider_id=id;opacity_from_x(x);save_settings();return;}
    if(idx>=0){g_flash_menu_mode=g_mode;g_flash_menu_idx=idx;
      g_flash_menu_frames=8;menu_press(g_mode,idx);}
    return;
  }
  uint16_t mask;int action;
  if(!control_at(x,y,&mask,&action))return;
  if(action==1){g_flash_action=1;g_flash_frames=8;g_mode=MODE_CHEATS;
    if(g_set.button_haptics)KiHaptic(1);return;}
  if(action==2){g_flash_action=2;g_flash_frames=8;g_mode=MODE_SETTINGS;
    if(g_set.button_haptics)KiHaptic(1);return;}
  if(action==4){g_flash_action=4;g_flash_frames=8;
    g_touch_seat=!g_touch_seat;save_settings();
    if(g_set.button_haptics)KiHaptic(1);return;}
  for(int j=0;j<16;j++)if(g_pointers[j].id==-2){
    g_pointers[j].id=id;g_pointers[j].bit=mask;
    g_pointers[j].seat=g_touch_seat;break;}
  recompute_bits();
  if(g_set.button_haptics)KiHaptic(1);
}
static void motion_at(int64_t id,int x,int y){
  if(g_slider_id==id&&g_mode==MODE_SETTINGS){opacity_from_x(x);return;}
  if(g_mode==MODE_EDIT){
    if(g_drag.id!=id)return;
    int g=g_drag.group;
    g_pos[g][0]=x-g_drag.dx; g_pos[g][1]=y-g_drag.dy; clamp_pos(g);
    return;
  }
  if(g_mode!=MODE_CONTROLS||!g_set.swipe)return; /* swipe setting, default on */
  for(int j=0;j<16;j++)if(g_pointers[j].id==id){
    uint16_t mask;int action;
    if(control_at(x,y,&mask,&action)&&mask&&mask!=g_pointers[j].bit){
      g_pointers[j].bit=mask;recompute_bits();
      if(g_set.button_haptics)KiHaptic(1);
    }
    return;
  }
}
static void release_id(int64_t id){
  if(g_drag.id==id){g_drag.id=-2;g_drag.group=-1;save_settings();}
  if(g_slider_id==id){g_slider_id=-2;save_settings();}
  for(int j=0;j<16;j++)if(g_pointers[j].id==id)g_pointers[j].id=-2;
  recompute_bits();
}
static void to_frame(double nx,double ny,int *x,int *y){
  /* tfinger coords are normalized to the window; the present surface
   * fills the whole drawable (KiComputeViewport), so window aspect is
   * the only transform. Use pixel size when available (same aspect,
   * immune to point/pixel confusion), clamp to the window. */
  int ww=FW,wh=FH;
  if(g_window){
#if SNESRECOMP_SDL3
    if(!SDL_GetWindowSizeInPixels(g_window,&ww,&wh)||ww<=0||wh<=0)
      SDL_GetWindowSize(g_window,&ww,&wh);
#else
    SDL_GetWindowSize(g_window,&ww,&wh);
#endif
  }
  if(ww<=0||wh<=0){ww=FW;wh=FH;}
  if(nx<0)nx=0; if(nx>1)nx=1; if(ny<0)ny=0; if(ny>1)ny=1;
  double lw=(double)FH*ww/wh, lcx,lrx,loff,lscale,roff,rscale;
  layout_for(lw,&lcx,&lrx,&loff,&lscale,&roff,&rscale);
  double ax=nx*lw;
  double dx=ax<lcx?(ax-loff)/lscale:(ax<lrx?CX+(ax-lcx):RX+(ax-roff)/rscale);
  *x=(int)floor(dx); *y=(int)floor(ny*FH);
}
int KiHandleEvent(const SDL_Event *e){
  if(!KiSidebarEnabled())return 0;
  int x,y;
  switch(e->type){
  case SDL_FINGERDOWN: to_frame(e->tfinger.x,e->tfinger.y,&x,&y);
    press_at((int64_t)e->tfinger.fingerID+1000,x,y); return 1;
  case SDL_FINGERUP: release_id((int64_t)e->tfinger.fingerID+1000); return 1;
  case SDL_FINGERMOTION: to_frame(e->tfinger.x,e->tfinger.y,&x,&y);
    motion_at((int64_t)e->tfinger.fingerID+1000,x,y); return 1;
  /* SDL synthesizes mouse events from touch by default. Handling both
   * double-fired every tap: SET opened then the synthetic click hit
   * BACK and closed it, BACK reopened CHEAT/SET underneath, menu
   * toggles flipped twice. Real mouse only below. */
  case SDL_MOUSEBUTTONDOWN:
    if(e->button.which==SDL_TOUCH_MOUSEID)return 1;
    if(e->button.button==SDL_BUTTON_LEFT){
      int ww=FW,wh=FH; if(g_window)SDL_GetWindowSize(g_window,&ww,&wh);
      if(ww<=0||wh<=0){ww=FW;wh=FH;}
      to_frame((double)e->button.x/ww,(double)e->button.y/wh,&x,&y);
      if(x<CX||x>=RX){press_at(-1,x,y);return 1;} } return 0;
  case SDL_MOUSEBUTTONUP:
    if(e->button.which==SDL_TOUCH_MOUSEID)return 1;
    release_id(-1); return 0;
  case SDL_MOUSEMOTION:
    if(e->motion.which==SDL_TOUCH_MOUSEID)return 1;
    if(e->motion.state&SDL_BUTTON_LMASK){
      int ww=FW,wh=FH; if(g_window)SDL_GetWindowSize(g_window,&ww,&wh);
      if(ww<=0||wh<=0){ww=FW;wh=FH;}
      to_frame((double)e->motion.x/ww,(double)e->motion.y/wh,&x,&y);
      motion_at(-1,x,y); return 1; } return 0;
  default: return 0;
  }
}
bool KiFrameBegin(uint32_t *inputs){
  if(g_flash_frames>0)g_flash_frames--;
  if(g_flash_menu_frames>0)g_flash_menu_frames--;
  if(!KiSidebarEnabled())return true;
  uint32_t in=*inputs;
  in|=(uint32_t)g_touch_bits[0]|((uint32_t)g_touch_bits[1]<<12);
  if(g_macro_pos<g_macro_len){
    if(g_macro_left<=0)g_macro_left=g_macro[g_macro_pos].frames;
    uint16_t m=g_macro[g_macro_pos].mask;
    in&=(uint32_t)~(0xfffu<<(g_touch_seat*12));
    in|=(uint32_t)m<<(g_touch_seat*12);
    if(--g_macro_left<=0)g_macro_pos++;
  }
  if(g_set.dummy)in&=~(0xfffu<<12); /* training dummy: P2 stands still */
  if(g_set.button_haptics && (in&0xffffffu) && !(g_prev_inputs&0xffffffu))KiHaptic(1);
  g_prev_inputs=in;
  *inputs=in;
  return true;
}
static void poke(int addr,uint8_t v){ if(addr>=0&&addr<0x20000)g_ram[addr]=v; }
void KiFrameEnd(void){
  if(!KiSidebarEnabled())return;
  if(g_set.infinite_health||g_cheat_on[10]){poke(0x0d24,0x78);poke(0x0d26,0x78);}
  if(g_cheat_on[11]){poke(0x0d28,0x78);poke(0x0d2a,0x78);}
  if(g_cheat_on[12]){poke(0x0ec3,0x3f);poke(0x0ec4,0x42);poke(0x0ec5,0x0f);poke(0x0ec6,0x00);}
  if(g_cheat_on[13])poke(0x15b4,0x80);
  if(g_cheat_on[14])poke(0x15cf,0x01);
  if(g_cheat_on[15]){poke(0x0534,0x9a);poke(0x0538,0x9a);}
  if(g_cheat_on[16])poke(0x08f3,0xf8);
  if(g_cheat_on[17])poke(0x08f7,0xf8);
  /* Hit haptics: health byte dropping = somebody got hit. */
  uint8_t h[2]={g_ram[0x0d24],g_ram[0x0d28]};
  for(int i=0;i<2;i++){
    if(g_set.hit_haptics&&h[i]<g_prev_health[i]&&g_prev_health[i]!=0xff&&h[i]>0)KiHaptic(2);
    g_prev_health[i]=h[i];
  }
}
/* ---- SNES controller plastic rendering (sidebars only, smooth SDF) ---- */
/* Shell palette: light SNES white-grey, or dark grey in dark mode. */
static int darkish(void){return g_set.style!=STYLE_WHITE;} /* dark shell or none/black */
static uint32_t shell_top(void){return g_set.style==STYLE_NONE?0xff000000:(darkish()?0xff4b4b54:0xffdcdce0);}
static uint32_t shell_bot(void){return g_set.style==STYLE_NONE?0xff000000:(darkish()?0xff2e2e35:0xffa9a9b0);}
static uint32_t label_col(void){return darkish()?0xffd8d8de:0xff3c3c44;}
/* Full-bleed shell: fills its whole sidebar rect edge to edge (screen
 * edge, top, bottom, and flush against the gameplay) — no black border,
 * no inset, no rounded outer corners. Drawn in actual logical coords. */
static void shell_actual(double x0,double x1){
  int px0=(int)floor(x0*CV.s), px1=(int)ceil(x1*CV.s);
  if(px0<0)px0=0; if(px1>CV.w)px1=CV.w;
  for(int j=0;j<CV.h;j++){
    double t=CV.h>1?(double)j/(CV.h-1):0;
    uint32_t c=mixc(shell_top(),shell_bot(),(int)(t*255));
    uint32_t *row=(uint32_t*)(CV.d+(size_t)j*CV.pitch);
    for(int i=px0;i<px1;i++)row[i]=c;
  }
  /* molded seam flush against gameplay + case screws near outer corners */
  double seam=(x0<=0)?x1-0.8:x0+0.8;
  int sx=(int)lround(seam*CV.s);
  if(sx>=0&&sx<CV.w)for(int j=0;j<CV.h;j++)
    blend_px(sx,j,darkish()?0xff17171c:0xff7c7c84,0.55);
  double cx=(x0<=0)?x0+10:x1-10;
  const double cys[1]={FH-12};
  for(int k=0;k<1;k++){
    int bx0=(int)floor((cx-5)*CV.s),bx1=(int)ceil((cx+5)*CV.s);
    int by0=(int)floor((cys[k]-5)*CV.s),by1=(int)ceil((cys[k]+5)*CV.s);
    for(int j=by0;j<by1;j++)for(int i=bx0;i<bx1;i++){
      double dx=(i+0.5)/CV.s-cx, dy=(j+0.5)/CV.s-cys[k];
      double rr=sqrt(dx*dx+dy*dy);
      blend_px(i,j,darkish()?0xff26262d:0xff8f8f97,coverage(rr-4.2));
      blend_px(i,j,darkish()?0xff3d3d46:0xffc2c2c8,coverage(rr-3.2));
    }
    /* cross slot, actual coords */
    for(int j=by0;j<by1;j++)for(int i=bx0;i<bx1;i++){
      double dx=fabs((i+0.5)/CV.s-cx), dy=fabs((j+0.5)/CV.s-cys[k]);
      if((dx<2&&dy<0.55)||(dy<2&&dx<0.55))
        blend_px(i,j,darkish()?0xff141419:0xff66666e,0.9);
    }
  }
}
static void shells(void){ if(g_set.style==STYLE_NONE)return; /* black bars, buttons only */
  shell_actual(0,CV.lcx); shell_actual(CV.lrx,CV.lw); }
static void func_button(const Btn *b,const char *label){
  int pressed=g_flash_frames>0&&g_flash_action==b->action;
  double y=b->y+1+(pressed?1.5:0);
  fill_rrect(b->x+5,y,b->w-10,b->h-2,7,
             pressed?0xff8657c2:0xff55555f,pressed?0xff4e2b7e:0xff2b2b32,
             pressed,!pressed);
  text_cc_fit(b->x+b->w/2.0,y+(b->h-2)/2.0,label,1.5,b->w-16,0xffffffff);
}
static void shoulder(const Btn *b,int held){
  double y=b->y+(held?2:0);
  uint32_t stop=darkish()?(held?0xff3a3a42:0xff55555f):(held?0xffa8a8af:0xffd2d2d7);
  uint32_t sbot=darkish()?(held?0xff26262d:0xff38383f):(held?0xff82828a:0xffa2a2a9);
  fill_rrect(b->x+2,y,b->w-4,b->h-2,7,stop,sbot,held,!held);
  stroke_segment(b->x+9,y+b->h-5,b->x+b->w-9,y+b->h-5,1,
                 darkish()?0xff1d1d23:0xff7c7c84);
  text_cc(b->x+b->w/2.0,y+(b->h-2)/2.0,b->label,2,label_col());
}
static double sdf_cross(double px,double py,double cx,double cy,double hw,double ext,double r){
  double v=sdf_rrect(px,py,cx-hw,cy-ext,2*hw,2*ext,r);
  double h=sdf_rrect(px,py,cx-ext,cy-hw,2*ext,2*hw,r);
  return v<h?v:h; }
static double edge_dist(double px,double py,double x1,double y1,double x2,double y2){
  double vx=x2-x1,vy=y2-y1,len=sqrt(vx*vx+vy*vy);
  return len>0?((px-x1)*vy-(py-y1)*vx)/len:0; }
static void fill_triangle(double x1,double y1,double x2,double y2,
                          double x3,double y3,uint32_t c){
  double mnx=fmin(x1,fmin(x2,x3)),mxx=fmax(x1,fmax(x2,x3));
  double mny=fmin(y1,fmin(y2,y3)),mxy=fmax(y1,fmax(y2,y3));
  int bx0,by0,bx1,by1; bbox(mnx,mny,mxx-mnx,mxy-mny,&bx0,&by0,&bx1,&by1);
  double area=edge_dist(x3,y3,x1,y1,x2,y2);
  for(int j=by0;j<by1;j++)for(int i=bx0;i<bx1;i++){
    double px=design_x(i),py=(j+0.5)/CV.s;
    double d1=edge_dist(px,py,x1,y1,x2,y2);
    double d2=edge_dist(px,py,x2,y2,x3,y3);
    double d3=edge_dist(px,py,x3,y3,x1,y1);
    double dist=area<0?fmax(d1,fmax(d2,d3)):-fmin(d1,fmin(d2,d3));
    blend_px(i,j,c,coverage(dist));
  }
}
static void dpad(void){
  clamp_pos(G_DPAD);
  const double cx=46+g_pos[G_DPAD][0],cy=107+g_pos[G_DPAD][1];
  int x0,y0,x1,y1;
  if(g_set.style!=STYLE_NONE){
  /* circular recess dish */
  bbox(cx-38,cy-38,76,76,&x0,&y0,&x1,&y1);
  for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    double dx=px-cx, dy=py-cy, rr=sqrt(dx*dx+dy*dy);
    double a=coverage(rr-37); if(a<=0)continue;
    uint32_t c=darkish()?mixc(0xff33333b,0xff45454e,(int)(clamp01((dy/37+1)/2)*255)):mixc(0xff9d9da4,0xffc8c8ce,(int)(clamp01((dy/37+1)/2)*255));
    if(rr>33) c=mixc(c,dy<0?0xff5f5f68:0xffffffff,(int)(clamp01((rr-33)/4)*80));
    blend_px(i,j,c,a);
  }
  } /* end dish (skipped in None style: floating cross only) */
  /* Tilt, don't highlight: the whole cross pivots toward the pressed
   * direction — pressed arm sinks into the dish (darker, shadow closes
   * on that side), opposite arm lifts (lighter, shadow opens). */
  uint16_t bits=g_touch_bits[g_touch_seat];
  double tx=((bits&B_RIGHT)?1:0)-((bits&B_LEFT)?1:0);
  double ty=((bits&B_DOWN)?1:0)-((bits&B_UP)?1:0);
  double tl=sqrt(tx*tx+ty*ty); if(tl>0){tx/=tl;ty/=tl;}
  const double kx=cx+tx*1.8, ky=cy+ty*1.8; /* pivot shift */
  for(int pass=0;pass<2;pass++){
    double ox=pass?0:-tx*1.5, oy=pass?0:2-ty*1.5;
    bbox(kx-34+ox,ky-34+oy,68,68,&x0,&y0,&x1,&y1);
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
      double px=design_x(i), py=(j+0.5)/CV.s;
      double dist=sdf_cross(px-ox,py-oy,kx,ky,11,31,3);
      double a=coverage(dist); if(a<=0)continue;
      if(!pass){ blend_px(i,j,0xff55555e,a*0.45); continue; }
      /* height shading along tilt axis: sunk side dark, lifted side light */
      double along=((px-cx)*tx+(py-cy)*ty)/31.0; /* -1..1 toward press */
      uint32_t c=mixc(0xff484850,0xff222228,
                      (int)(clamp01((py-(cy-31))/62)*255));
      if(tl>0){
        c=mixc(c,0xff000000,(int)(clamp01(along)*95));
        c=mixc(c,0xffffffff,(int)(clamp01(-along)*55));
      }
      if(dist>-1.6){ /* bevel light upper-left, shade lower-right */
        double e=1e-3;
        double gx=sdf_cross(px+e,py,kx,ky,11,31,3)-sdf_cross(px-e,py,kx,ky,11,31,3);
        double gy=sdf_cross(px,py+e,kx,ky,11,31,3)-sdf_cross(px,py-e,kx,ky,11,31,3);
        double gl=sqrt(gx*gx+gy*gy); if(gl>0){gx/=gl;gy/=gl;}
        double light=clamp01((-gx-gy)*0.5+0.5);
        double band=clamp01(1+dist/1.6);
        c=mixc(c,0xffffffff,(int)(band*light*85));
        c=mixc(c,0xff000000,(int)(band*(1-light)*80));
      }
      blend_px(i,j,c,a);
    }
  }
  /* pivot dimple + arrow markers ride the tilt */
  fill_circle(kx,ky,6,0xff2b2b33,0xff3d3d46);
  fill_circle(kx,ky-0.7,4,0xff22222a,0xff33333c);
  fill_triangle(kx,ky-27,kx-5,ky-18,kx+5,ky-18,0xff17171d);
  fill_triangle(kx,ky+27,kx-5,ky+18,kx+5,ky+18,0xff17171d);
  fill_triangle(kx-27,ky,kx-18,ky-5,kx-18,ky+5,0xff17171d);
  fill_triangle(kx+27,ky,kx+18,ky-5,kx+18,ky+5,0xff17171d);
}
/* Face button: concave lavender dish (X/Y), convex purple dome (A/B). */
/* Same smooth shapes in both pad styles; only colors change.
 * US: concave lavender X/Y, convex purple A/B.
 * PAL/Japan: X blue, A red, Y green, B yellow. */
static void face_button(double cx,double cy,int concave,int held,const char *label){
  fill_circle(cx,cy+2,17.5,0xff1d1d23,0xff1d1d23);
  fill_circle(cx,cy,17.5,0xff34343e,0xff23232b);
  double by=cy+(held?2.2:0);
  int x0,y0,x1,y1; bbox(cx-16,by-16,32,32,&x0,&y0,&x1,&y1);
  for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    double dx=px-cx, dy=py-by, rr=sqrt(dx*dx+dy*dy);
    double a=coverage(rr-15); if(a<=0)continue;
    uint32_t c,top,bot,deep,hi;
    if(g_set.pad==PAD_PAL){
      switch(label[0]){
      case 'X': top=0xff5b8fe0;bot=0xff2b56b0;deep=0xff17336e;hi=0xffbcd4f7;break;
      case 'A': top=0xffe05b5b;bot=0xffb02b2b;deep=0xff6e1717;hi=0xfff7bcbc;break;
      case 'Y': top=0xff4fbf6a;bot=0xff228544;deep=0xff14532a;hi=0xffbce8c6;break;
      default:  top=0xfff7cf4a;bot=0xffd99e16;deep=0xff8a5f08;hi=0xfffbe9a8;break; /* B yellow */
      }
    } else if(concave){ top=0xffd3c6ec;bot=0xffa58fd0;deep=0xff7e63b4;hi=0xffffffff; }
    else { top=0xff8657c2;bot=0xff4e2b7e;deep=0xff2a1548;hi=0xffc4a6ea; }
    if(concave){
      c=mixc(top,bot,(int)(clamp01((dy/15+1)/2)*255));
      double dish=clamp01(1-rr/11);
      c=mixc(c,deep,(int)(dish*dish*120));
      double cres=clamp01(1-fabs(rr-10.5)/3)*clamp01((dy-2)/8);
      c=mixc(c,0xffffffff,(int)(cres*75));
      if(dy<-9)c=mixc(c,0xffffffff,(int)(clamp01((-dy-9)/6)*55));
    } else {
      c=mixc(top,bot,(int)(clamp01((dy/15+1)/2)*255));
      double hx=dx+5, hy=dy+6, hd=sqrt(hx*hx+hy*hy);
      c=mixc(c,hi,(int)(clamp01(1-hd/11)*150));
      if(dy>9)c=mixc(c,deep,(int)(clamp01((dy-9)/6)*85));
    }
    if(rr>13.6)c=mixc(c,0xff000000,(int)(clamp01((rr-13.6)/1.4)*75));
    if(held)c=mixc(c,0xff000000,85);
    blend_px(i,j,c,a);
  }
  text_cc(cx,by,label,2,
    g_set.pad==PAD_PAL?(label[0]=='B'?0xff5c3d05:0xffffffff)
                      :(concave?0xff4a3570:0xffe9defc));
}
/* Angled dark-rubber capsule pill (Select/Start), label above on shell. */
static void pill(const Btn *b,int held){
  const double cx=b->x+b->w/2.0, cy=b->y+b->h/2.0+3;
  text_cc(cx,b->y-4,b->label,1.2,label_col());
  int x0,y0,x1,y1; bbox(cx-29,cy-15,58,30,&x0,&y0,&x1,&y1);
  for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
    double px=design_x(i), py=(j+0.5)/CV.s;
    double dx=px-cx, dy=py-cy-(held?1.6:0);
    double u=dx*0.951-dy*0.309, v=dx*0.309+dy*0.951;
    double ex=u>14?u-14:(u<-14?u+14:0);
    double dist=sqrt(ex*ex+v*v)-6.5;
    double a=coverage(dist); if(a<=0)continue;
    uint32_t c=mixc(0xff52525c,0xff24242c,(int)(clamp01((v/6.5+1)/2)*255));
    if(v<-3)c=mixc(c,0xffffffff,(int)(clamp01((-v-3)/3.5)*75));
    if(v>3)c=mixc(c,0xff000000,(int)(clamp01((v-3)/3.5)*75));
    if(held)c=mixc(c,0xff000000,85);
    blend_px(i,j,c,a);
  }
}
static void back_button(double rx){
  /* Visible BACK / Cancel, both sidebars, closes cheats/settings. */
  fill_rrect(rx+5,4,77,20,8,0xff55555f,0xff2b2b32,0,1);
  text_cc(rx+43.5,14,"BACK",1.7,0xffffffff);
}
static void draw_menu(int mode){
  const char **items=mode==MODE_CHEATS?kCheats:kSettings;
  int count=mode==MODE_CHEATS?NCHEATS:NSETTINGS, half=(count+1)/2;
  shells();
  CV.alpha=g_set.opacity/100.0;
  back_button(2); back_button(RX+2);
  for(int i=0;i<count;i++){
    int rx=i<half?4:RX+4, ry=30+(i%half)*20;
    int on=mode==MODE_CHEATS?(i>=10&&g_cheat_on[i]):
      (setting_ptr(i)?*setting_ptr(i):(i==SET_SEAT?g_touch_seat:(i==SET_LOCAL2P?1:0)));
    int flash=g_flash_menu_frames>0&&g_flash_menu_mode==mode&&
              g_flash_menu_idx==i;
    double iy=ry+(flash?1.5:0);
    if(on)fill_rrect(rx+4,iy,77,17,7,0xff8657c2,0xff4e2b7e,flash,!flash);
    else if(darkish())fill_rrect(rx+4,iy,77,17,7,0xff55555f,0xff38383f,flash,!flash);
    else fill_rrect(rx+4,iy,77,17,7,0xffe2e2e6,0xffb2b2b9,flash,!flash);
    char label[32];
    if(mode==MODE_SETTINGS&&i==SET_SIDEBAR)
      snprintf(label,sizeof label,"SIDE:%s",
        g_set.style==STYLE_WHITE?"WHITE":g_set.style==STYLE_DARK?"DARK":"NONE");
    else if(mode==MODE_SETTINGS&&i==SET_PAD)
      snprintf(label,sizeof label,"PAD:%s",g_set.pad==PAD_PAL?"PAL":"US");
    else if(mode==MODE_SETTINGS&&i==SET_OPACITY)
      snprintf(label,sizeof label,"OPACITY %d",g_set.opacity);
    else snprintf(label,sizeof label,"%s",items[i]);
    text_cc_fit(rx+42.5,iy+(mode==MODE_SETTINGS&&i==SET_OPACITY?5.5:8.5),
            label,1.25,71,on?0xffffffff:(darkish()?0xffe2e2e8:0xff33333b));
    if(mode==MODE_SETTINGS&&i==SET_OPACITY){ /* slider track + knob */
      double tx=rx+8, tw=61, ty=iy+12.5;
      stroke_segment(tx,ty,tx+tw,ty,2.2,darkish()?0xff2b2b32:0xff8f8f97);
      double t=(g_set.opacity-20)/80.0;
      stroke_segment(tx,ty,tx+tw*t,ty,2.2,0xffa58fd0);
      fill_circle(tx+tw*t,ty,3.6,0xffd3c6ec,0xff8657c2);
    }
  }
  CV.alpha=1;
}
static void draw_edit_bar(void){
  /* DONE / RESET fixed top buttons while dragging controls */
  CV.alpha=g_set.opacity/100.0;
  fill_rrect(9,4,77,20,8,0xff8657c2,0xff4e2b7e,0,1);
  text_cc(47.5,14,"DONE",1.7,0xffffffff);
  fill_rrect(402,4,77,20,8,0xff55555f,0xff2b2b32,0,1);
  text_cc(RX+43.5,14,"RESET",1.7,0xffffffff);
  /* dashed-ish outline around each draggable group */
  for(int g=0;g<NGROUPS;g++){ clamp_pos(g);
    double x=kGroups[g].x+g_pos[g][0], y=kGroups[g].y+g_pos[g][1];
    double w=kGroups[g].w, h=kGroups[g].h;
    for(double t=0;t<w;t+=6){
      stroke_segment(x+t,y,x+fmin(t+3,w),y,1,0xff00ff66);
      stroke_segment(x+t,y+h,x+fmin(t+3,w),y+h,1,0xff00ff66); }
    for(double t=0;t<h;t+=6){
      stroke_segment(x,y+t,x,y+fmin(t+3,h),1,0xff00ff66);
      stroke_segment(x+w,y+t,x+w,y+fmin(t+3,h),1,0xff00ff66); }
  }
  CV.alpha=1;
}
static void compose(uint8_t *dst,size_t pitch,const uint8_t *field,int scale,int width){
  CV.d=dst; CV.pitch=pitch; CV.s=scale; CV.w=width; CV.h=FH*scale; CV.alpha=1;
  CV.lw=(double)width/scale;
  layout_for(CV.lw,&CV.lcx,&CV.lrx,&CV.loff,&CV.lscale,&CV.roff,&CV.rscale);
  /* Whole surface starts as shell (white / dark grey), never black. */
  for(int y=0;y<CV.h;y++){
    uint32_t c=mixc(shell_top(),shell_bot(),
                    (int)((CV.h>1?(double)y/(CV.h-1):0)*255));
    uint32_t *row=(uint32_t*)(dst+(size_t)y*pitch);
    for(int x=0;x<CV.w;x++)row[x]=c;
  }
  /* Center gameplay: 256x224 -> 299x224 logical (exact 4:3), nearest
   * neighbor at present scale. Sidebar drawing never writes this rect. */
  for(int y=0;y<CV.h;y++){
    int ly=y/scale;
    const uint32_t *src=(const uint32_t*)(field+(size_t)ly*256*4);
    uint32_t *row=(uint32_t*)(dst+(size_t)y*pitch);
    for(int x=0;x<CW*scale;x++){
      int lx=x/scale;
      uint32_t c=src[lx*256/CW];
      if(g_set.crt){
        unsigned r=(c>>16)&255,g=(c>>8)&255,b=c&255;
        if(ly%2){r=r*3/4;g=g*3/4;b=b*3/4;}
        if(lx%3==0)r=r*7/8; else if(lx%3==1)g=g*7/8; else b=b*7/8;
        c=0xff000000|(r<<16)|(g<<8)|b;
      }
      row[(int)lround(CV.lcx*scale)+x]=c;
    }
  }
  if(g_set.hitboxes&&g_ppu){
    for(int i=0;i<128;i++){
      uint16_t w=g_ppu->oam[i*2]; int sx=w&255, sy=(w>>8)&255;
      int hi=(g_ppu->highOam[i/4]>>((i%4)*2))&3;
      if(hi&1)sx-=256;
      if(sy>=224||sx<-32||sx>=256)continue;
      int sz=(hi&2)?32:16; if(sz<32)continue;
      double x=CX+sx*(double)CW/256, y=sy, w2=sz*(double)CW/256;
      if(x<CX){w2-=CX-x;x=CX;} if(x+w2>RX)w2=RX-x;
      if(w2<=2)continue;
      int x0,y0,x1,y1; bbox(x,y,w2,sz,&x0,&y0,&x1,&y1);
      for(int j=y0;j<y1;j++)for(int i2=x0;i2<x1;i2++){
        double px=design_x(i2), py=(j+0.5)/CV.s;
        if(px<CX||px>=RX)continue;
        double dist=fabs(sdf_rrect(px,py,x,y,w2,sz,1));
        blend_px(i2,j,0xff00ff66,coverage(dist-0.6));
      }
    }
  }
  if(g_mode==MODE_CHEATS||g_mode==MODE_SETTINGS){draw_menu(g_mode);return;}
  shells();
  CV.alpha=g_set.opacity/100.0; /* customizable button opacity */
  if(g_set.style!=STYLE_NONE)
    for(int i=0;i<3;i++)
      stroke_segment(18,193+i*6,74,193+i*6,2,darkish()?0xff26262d:0xff9a9aa1);
  for(size_t i=0;i<sizeof kBtns/sizeof kBtns[0];i++){Btn ab=adj_btn(&kBtns[i]);const Btn *b=&ab;
    int held=b->bit&&(g_touch_bits[g_touch_seat]&b->bit);
    if(b->action==1||b->action==2)func_button(b,b->label);
    else if(b->action==4)func_button(b,g_touch_seat?"TOUCH P2":"TOUCH P1");
    else if(b->bit==B_L||b->bit==B_R)shoulder(b,held);
    else if(b->bit==B_SELECT||b->bit==B_START)pill(b,held);
  }
  dpad();
  clamp_pos(G_FACE);
  double fcx=439+g_pos[G_FACE][0], fcy=98+g_pos[G_FACE][1];
  /* dark circular disc behind face buttons, like the real pad
   * (skipped in None style: floating buttons only) */
  if(g_set.style!=STYLE_NONE){
    int x0,y0,x1,y1; bbox(fcx-44,fcy-44,88,88,&x0,&y0,&x1,&y1);
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){
      double px=design_x(i), py=(j+0.5)/CV.s;
      double dx=px-fcx, dy=py-fcy, rr=sqrt(dx*dx+dy*dy);
      double a=coverage(rr-43); if(a<=0)continue;
      uint32_t c=mixc(0xff5c5c66,0xff3a3a43,(int)(clamp01((dy/43+1)/2)*255));
      if(rr>40)c=mixc(c,dy<0?0xffffffff:0xff000000,(int)(clamp01((rr-40)/3)*55));
      blend_px(i,j,c,a);
    }
  }
  for(size_t i=0;i<4;i++){
    int held=g_touch_bits[g_touch_seat]&kFace[i].bit;
    face_button(kFace[i].x+g_pos[G_FACE][0],kFace[i].y+g_pos[G_FACE][1],
                i<2,held,kFace[i].label);
  }
  CV.alpha=1;
  if(g_mode==MODE_EDIT)draw_edit_bar();
}
int KiDrawFrame(uint8_t *dst,size_t pitch,const uint8_t *field,int fw,int fh,double alpha){
  (void)alpha;
  if(!KiSidebarEnabled()||fh!=FH||fw<CW+40)return 0;
  compose(dst,pitch,field,1,fw);
  return 1;
}
/* High-resolution full-bleed presentation: surface matches the drawable
 * aspect (shell fills every edge, no black borders), sidebar shapes
 * rasterize smooth at up to 4x, center stays exact 4:3 gameplay. */
int KiPresentFrame(const uint8_t *field,int field_w,int field_h,
                   int drawable_w,int drawable_h,SnesDesktopPresentSurface *out_surface){
  (void)field_w;(void)field_h;
  if(!KiSidebarEnabled()||!field||!out_surface)return 0;
  int scale=3, w=FW*scale;
  if(drawable_w>0&&drawable_h>0){
    scale=(int)lround((double)drawable_h/FH);
    if(scale<1)scale=1; if(scale>4)scale=4;
    w=(int)lround((double)drawable_w*FH*scale/drawable_h);
    if(w<CW*scale+40*scale)w=CW*scale+40*scale;
  }
  static uint8_t *buf; static size_t cap;
  int h=FH*scale;
  size_t need=(size_t)w*h*4;
  if(need>cap){ uint8_t *nb=realloc(buf,need); if(!nb)return 0; buf=nb; cap=need; }
  compose(buf,(size_t)w*4,field,scale,w);
  out_surface->pixels=(const uint32_t*)buf;
  out_surface->width=w; out_surface->height=h; out_surface->pitch=(size_t)w*4;
  return 1;
}
