#include <fenv.h>
#include <math.h>
#include "windows.h"
#include "msi95.h"
int g_clientW=640, g_clientH=480, g_msgShown=0; char g_lastMsg[1024];
int g_statsPresent=0, g_nDrains=0; const char *g_options=NULL;
static int g_asShipped=0;   /* 1: leave the DLL's own lighting detail, front-to-back order and 8-bit textures on */
static int g_nobufferPresent=1;   /* most tests check MSI calls as they happen: unbuffered (the DLL itself always buffers) */
int g_nSent=0, g_nDefProc=0, g_nSentActivate=0; unsigned g_lastSentMsg=0; uintptr_t g_lastSentWp=0; HWND g_lastSentTo=0; HWND g_activeWnd=0; unsigned g_tick=0;
static WNDPROC g_lastProc=0;
static T_msiInfo g_info; static int g_initFail=0; static int g_initW, g_initH, g_initCalls; static DWORD g_lastDbg; static int g_lastZ;
typedef struct { float x[3],y[3],z[3],iw[3],r[3]; int opacity, modulate; float mr,mg,mb; } rec_tri_t;
static int g_curModulate; static T_msiParameters g_lastP; static WORD g_lastLut[256]; static BYTE g_lastTexels[64*64*2]; static int g_nLut; static T_msiVertex g_v0[60000][3]; static long g_triOff[60000];
static rec_tri_t g_tris[60000]; static int g_nTris;
static int g_nStart, g_lastClearRGB, g_lastClearZ; static float g_lastClearZval;
static int g_nSetParams, g_nTrio, g_nClearZ; static float g_lastMidClearZ;
static int g_lastTexEnable; static long g_lastCacheOffset; static int g_lastParamsHadPMem;
T_msiInfo* msiInit(LONG w, LONG h, LONG p, BOOL z, BOOL d, WNDPROC wp){ (void)p;(void)z;(void)d;g_lastProc=wp;
  g_initCalls++; g_initW=w; g_initH=h; g_lastDbg=d; g_lastZ=z;
  if (g_initFail==1) return NULL; if (g_initFail==2 && !(w==640&&h==480)) return NULL;
  memset(&g_info,0,sizeof g_info); g_info.msiTexture.MemSize=2*1024*1024;
  g_info.msiColor.rDepth=5; g_info.msiColor.gDepth=6; g_info.msiColor.bDepth=5;
  g_info.msiColor.rBitShift=11; g_info.msiColor.gBitShift=5; g_info.msiColor.bBitShift=0; return &g_info; }
BOOL msiExit(void){ return 1; }
int g_cursor=0; static int g_cursorAtSplash=99;
static int g_nSplash=0, g_splashResult=1, g_splashAfterInit=0, g_splashStarts=0;
BOOL msiSplashScreen(void){ g_nSplash++; g_cursorAtSplash=g_cursor; g_splashAfterInit=g_initCalls; g_splashStarts=g_nStart+g_nSetParams; return g_splashResult; }
BOOL msiStartFrame(BOOL c, float r, float g, float b, BOOL cz, float z){ (void)r;(void)g;(void)b;
  g_nStart++; g_lastClearRGB=c; g_lastClearZ=cz; g_lastClearZval=z; return 1; }
BOOL msiEndFrame(BOOL d, LONG f, BOOL w){ (void)d;(void)f;(void)w; return 1; }
BOOL msiClearBack(float r,float g,float b){ (void)r;(void)g;(void)b; return 1; }
BOOL msiClearZ(float z){ g_nClearZ++; g_lastMidClearZ=z; return 1; }
BOOL msiSetParameters(T_msiParameters *p){ if(p==NULL||p==(T_msiParameters*)-1){ if(p==NULL) g_nDrains++; return 1; } g_nSetParams++; g_lastP=*p; if(p->msiTexture.Planes==8&&p->msiTexture.msiLUT.pMem){ g_nLut++; memcpy(g_lastLut,p->msiTexture.msiLUT.pMem,512); } if(p->msiTexture.Enable&&p->msiTexture.pMem&&p->msiTexture.Width*p->msiTexture.Height<=4096) memcpy(g_lastTexels,p->msiTexture.pMem,p->msiTexture.Width*p->msiTexture.Height*(p->msiTexture.Planes==8?1:2)); g_curModulate=p->msiTexture.Modulate; g_lastTexEnable=p->msiTexture.Enable;
  g_lastCacheOffset=p->msiTexture.CacheOffset; g_lastParamsHadPMem=(p->msiTexture.pMem!=NULL); return 1; }
BOOL msiSetTextureOffset(DWORD o){ (void)o; g_nTrio++; return 1; }   /* MSI's cheap texture switch: must never be used */
BOOL msiSetTexturePlanes(LONG p){ (void)p; return 1; }
BOOL msiSetTextureSize(LONG w, LONG h){ (void)w;(void)h; return 1; }
BOOL msiRenderTriangle(T_msiVertex*a,T_msiVertex*b,T_msiVertex*c,BYTE o){ rec_tri_t *t; g_v0[g_nTris][0]=*a; g_v0[g_nTris][1]=*b; g_v0[g_nTris][2]=*c; g_triOff[g_nTris]=g_lastP.msiTexture.CacheOffset; t=&g_tris[g_nTris++];
  t->x[0]=a->x;t->y[0]=a->y;t->z[0]=a->z;t->iw[0]=a->invW; t->x[1]=b->x;t->y[1]=b->y;t->z[1]=b->z;t->iw[1]=b->invW;
  t->x[2]=c->x;t->y[2]=c->y;t->z[2]=c->z;t->iw[2]=c->invW; t->r[0]=a->r;t->r[1]=b->r;t->r[2]=c->r; t->modulate=g_curModulate; t->opacity=o; t->mr=a->mr; t->mg=a->mg; t->mb=a->mb; return 1; }
BOOL msiDrawSingleLine(DWORD c,DWORD s,DWORD e,DWORD l){ (void)c;(void)s;(void)e;(void)l; return 1; }

#include "minimsi.c"
static DWORD g_fakeCy=0; static DWORD fake_cycles(void){ g_fakeCy+=1000; return g_fakeCy; }

/* GLQuake's V_CalcBlend (view.c), for the underwater tests: layers in order contents, damage, bonus, powerup;
   each {r,g,b (0-255), percent}. */
static void calc_blend(int n, float sh[][4], float *out){ float r=0,g=0,b=0,a=0,a2; int j;
  for(j=0;j<n;j++){ a2=sh[j][3]/255.0f; if(!a2) continue; a=a+a2*(1-a); a2=a2/a;
    r=r*(1-a2)+sh[j][0]*a2; g=g*(1-a2)+sh[j][1]*a2; b=b*(1-a2)+sh[j][2]*a2; }
  out[0]=r/255.0f; out[1]=g/255.0f; out[2]=b/255.0f; out[3]=a>1?1:a; }
static void tint_of(const float *bl, float *f, int *water){ DWORD w0=G.stTintsWater; G.buffered=TRUE; G.tintPending=FALSE;
  G.curR=bl[0]; G.curG=bl[1]; G.curB=bl[2]; G.curA=bl[3]; RecordTint(); f[0]=G.tintR; f[1]=G.tintG; f[2]=G.tintB; *water=(int)(G.stTintsWater-w0); CmdDiscard(); }
static float urand(unsigned *seed){ *seed=*seed*1103515245u+12345u; return (float)((*seed>>8)&0xFFFF)/65535.0f; }
static int fails=0, checks=0;
#define CHECK(cond, ...) do{ checks++; if(!(cond)){ fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } }while(0)
static void reset_capture(void){ g_nTris=0; g_nStart=0; g_nSetParams=0; g_nTrio=0; g_nClearZ=0; }
static void new_context(int cw,int ch){ memset(&G,0,sizeof G); g_clientW=cw; g_clientH=ch; g_initFail=0; g_initCalls=0; g_msgShown=0;
  reset_capture(); HGLRC r=wglCreateContext((HDC)1); if(!r) printf("  (context creation failed)\n"); G.buffered=!g_nobufferPresent; if(!g_asShipped) { G.lightDetail=0; G.sortWorld=FALSE; G.tex8=FALSE; }   /* most tests check the light at the corners, GLQuake's own order and 16-bit texels */
  glMatrixMode(GL_PROJECTION); glLoadIdentity();
  { double n=4, x=n*1.0, y=x*(double)ch/(double)cw; glFrustum(-x,x,-y,y,n,4096.0); }
  glMatrixMode(GL_MODELVIEW); glLoadIdentity(); }
static void tri(float x0,float y0,float z0,float x1,float y1,float z1,float x2,float y2,float z2){
  glBegin(GL_TRIANGLES); glColor4f(1,1,1,1); glVertex3f(x0,y0,z0); glVertex3f(x1,y1,z1); glVertex3f(x2,y2,z2); glEnd(); }
static void bounds(float *minx,float *maxx,float *miny,float *maxy){ int i,k; *minx=*miny=1e9f; *maxx=*maxy=-1e9f;
  for(i=0;i<g_nTris;i++) for(k=0;k<3;k++){ if(g_tris[i].x[k]<*minx)*minx=g_tris[i].x[k]; if(g_tris[i].x[k]>*maxx)*maxx=g_tris[i].x[k];
    if(g_tris[i].y[k]<*miny)*miny=g_tris[i].y[k]; if(g_tris[i].y[k]>*maxy)*maxy=g_tris[i].y[k]; } }
static double total_area(void){ double a=0; int i; for(i=0;i<g_nTris;i++){ rec_tri_t*t=&g_tris[i];
  a+=fabs((t->x[1]-t->x[0])*(t->y[2]-t->y[0])-(t->x[2]-t->x[0])*(t->y[1]-t->y[0]))/2.0; } return a; }

int main(void){
  float mnx,mxx,mny,mxy; int i,k;
  printf("TEST 1: video mode selection\n");
  { struct {int gw,gh,ew,eh;} t[]={{640,480,640,480},{512,384,512,384},{640,400,640,400},{320,240,512,384},{400,300,512,384},{800,600,640,480},{1024,768,640,480},{320,200,512,384}};
    for(i=0;i<8;i++){ int mw,mh; ChooseMsiMode(t[i].gw,t[i].gh,&mw,&mh);
      CHECK(mw==t[i].ew&&mh==t[i].eh,"%dx%d -> %dx%d (wanted %dx%d)",t[i].gw,t[i].gh,mw,mh,t[i].ew,t[i].eh); } }
  printf("TEST 2: unsupported GLQuake mode no longer fails msiInit\n");
  new_context(320,240); CHECK(g_initW==512&&g_initH==384,"320x240 should init 512x384, got %dx%d",g_initW,g_initH);
  CHECK(fabs(G.scaleX-1.6f)<1e-4 && fabs(G.scaleY-1.6f)<1e-4,"scale %f %f",G.scaleX,G.scaleY);
  new_context(800,600); CHECK(g_initW==640&&g_initH==480,"800x600 should init 640x480");
  printf("TEST 3: msiInit failure reports clearly, shows MSI95's own log, returns NULL\n");
  remove("msidebug.log");
  memset(&G,0,sizeof G); g_clientW=640; g_clientH=480; g_initFail=1; g_msgShown=0;
  CHECK(wglCreateContext((HDC)1)==NULL,"should return NULL"); CHECK(g_msgShown==1,"message box shown"); CHECK(strstr(g_lastMsg,"640x480")!=NULL,"msg mentions size");
  CHECK(strstr(g_lastMsg,"msidebug.log")!=NULL,"msg uses the real log filename");
  CHECK(strstr(g_lastMsg,"MSIDBUG")==NULL,"msg must not use the wrong (header-comment) spelling");
  CHECK(strstr(g_lastMsg,"no msidebug.log was written")!=NULL,"missing log is reported as such");
  { FILE *f=fopen("msidebug.log","wb"); fputs("msiInit: Using DIRECT ACCESS\nmsiInit: Can't create the Z buffer surface: out of video memory\n",f); fclose(f); }
  memset(&G,0,sizeof G); g_clientW=640; g_clientH=480; g_initFail=1; g_msgShown=0;
  CHECK(wglCreateContext((HDC)1)==NULL,"should return NULL (2)");
  CHECK(strstr(g_lastMsg,"Can't create the Z buffer surface")!=NULL,"real MSI95 failure reason is shown in the message");
  { char big[2000]; int q; FILE *f=fopen("msidebug.log","wb"); for(q=0;q<1999;q++) big[q]=(q%50==49)?'\n':'x'; big[1999]=0; fputs(big,f); fputs("\nLAST LINE MARKER\n",f); fclose(f); }
  memset(&G,0,sizeof G); g_clientW=640; g_clientH=480; g_initFail=1; g_msgShown=0; wglCreateContext((HDC)1);
  CHECK(strstr(g_lastMsg,"LAST LINE MARKER")!=NULL,"only the END of a long log is shown, and it includes the last line");
  CHECK(strlen(g_lastMsg)<1500,"message stays a sane size (%d)",(int)strlen(g_lastMsg));
  remove("msidebug.log");
  memset(&G,0,sizeof G); g_clientW=320; g_clientH=240; g_initFail=2; g_initCalls=0;
  CHECK(wglCreateContext((HDC)1)!=NULL,"should fall back to 640x480"); CHECK(g_initCalls==2,"two init attempts, got %d",g_initCalls);
  printf("TEST 3b: MSI95's own log is off in normal use; a failed start retries once with it on\n");
  new_context(640,480); CHECK(g_lastDbg==msiDBG_Release && g_initCalls==1,"one start, logging off (dbg %u, %d calls)",(unsigned)g_lastDbg,g_initCalls);
  CHECK(g_lastZ==1,"always with a Z-buffer");
  remove("msidebug.log"); memset(&G,0,sizeof G); g_clientW=640; g_clientH=480; g_initFail=1; g_initCalls=0; g_msgShown=0; wglCreateContext((HDC)1);
  CHECK(g_initCalls==2 && g_lastDbg==msiDBG_DumpToFile,"failure: one more try with the log on (%d calls, dbg %u)",g_initCalls,(unsigned)g_lastDbg);
  CHECK(strstr(g_lastMsg,"Z-buffer")!=NULL,"failure message still names the mode tried");
  printf("TEST 4: viewport Y flip with a status-bar sized viewport\n");
  new_context(640,480); glViewport(0,48,640,432);
  tri(-7.9f,-5.9f,-8, 7.9f,-5.9f,-8, 0,5.9f,-8); bounds(&mnx,&mxx,&mny,&mxy);
  CHECK(g_nTris==1,"one triangle emitted, got %d",g_nTris);
  CHECK(mny>=0.0f && mny<8.0f,"top of view should map near y=0, got min y %.2f (old code gave ~48+)",mny);
  CHECK(mxy>400.0f && mxy<=432.5f,"bottom should be ~432 (not 480), got %.2f",mxy);
  printf("TEST 5: clipping a huge triangle to the screen\n");
  new_context(640,480); tri(-100,-100,-8, 100,-100,-8, 0,100,-8); bounds(&mnx,&mxx,&mny,&mxy);
  CHECK(g_nTris>0,"something drawn");
  CHECK(mnx>=0&&mny>=0&&mxx<=640&&mxy<=480,"all inside screen: x[%.2f,%.2f] y[%.2f,%.2f]",mnx,mxx,mny,mxy);
  CHECK(fabs(total_area()-640.0*480.0)<640.0*480.0*0.01,"covers whole screen, area %.0f",total_area());
  printf("TEST 6: vertex behind the eye is clipped, not dropped\n");
  new_context(640,480); tri(-1,-1,-8, 1,-1,-8, 0,0,50);
  CHECK(g_nTris>0,"triangle with a vertex behind the camera still drawn (old code dropped it)");
  for(i=0;i<g_nTris;i++) for(k=0;k<3;k++){ CHECK(g_tris[i].iw[k]>0&&g_tris[i].iw[k]<32768,"invW in range: %f",g_tris[i].iw[k]);
    CHECK(g_tris[i].z[k]>=0&&g_tris[i].z[k]<=1,"z in range %f",g_tris[i].z[k]);
    CHECK(g_tris[i].x[k]>=0&&g_tris[i].x[k]<=640&&g_tris[i].y[k]>=0&&g_tris[i].y[k]<=480,"coords on screen (%f,%f)",g_tris[i].x[k],g_tris[i].y[k]); }
  printf("TEST 7: wholly off-screen triangle draws nothing\n");
  new_context(640,480); tri(500,0,-8, 520,0,-8, 510,10,-8); CHECK(g_nTris==0,"expected 0, got %d",g_nTris);
  printf("TEST 8: GL_POLYGON clipped as a whole, convex result\n");
  new_context(640,480); glBegin(GL_POLYGON); glColor4f(1,1,1,1);
  glVertex3f(-50,-50,-8); glVertex3f(50,-50,-8); glVertex3f(50,50,-8); glVertex3f(-50,50,-8); glEnd();
  bounds(&mnx,&mxx,&mny,&mxy); CHECK(g_nTris>=2,"quad -> >=2 tris"); CHECK(fabs(total_area()-640.0*480.0)<640.0*480.0*0.01,"full coverage, area %.0f",total_area());
  CHECK(mnx>=0&&mxx<=640&&mny>=0&&mxy<=480,"inside screen");
  printf("TEST 9: big particle-style batch not truncated (old cap was 64 vertices)\n");
  new_context(640,480); glBegin(GL_TRIANGLES); glColor4f(1,1,1,1);
  for(i=0;i<2000;i++){ float ox=-6+(i%40)*0.3f, oy=-4+(i/40)*0.15f; glVertex3f(ox,oy,-8); glVertex3f(ox+0.1f,oy,-8); glVertex3f(ox,oy+0.1f,-8); }
  glEnd(); CHECK(g_nTris==2000,"expected 2000 triangles, got %d",g_nTris);
  printf("TEST 10: gl_ztrick frame sequence - Z clear must match the depth function\n");
  new_context(640,480); glClearColor(1,0,0,0);
  glDepthRange(0.0,0.49999); glDepthFunc(GL_LEQUAL); glEnable(GL_DEPTH_TEST);
  tri(-1,-1,-8, 1,-1,-8, 0,1,-8);
  CHECK(g_nStart==1,"frame opened once"); CHECK(g_lastClearZ==1,"Z cleared"); CHECK(fabs(g_lastClearZval-1.0f)<1e-6,"LEQUAL frame clears Z to 1.0, got %f (old code: 0.0 => nothing passes => red frame)",g_lastClearZval);
  CHECK(g_lastClearRGB==0,"colour NOT cleared when GLQuake didn't ask (old code cleared to red every frame)");
  wglSwapBuffers((HDC)1);
  glDepthRange(1.0,0.5); glDepthFunc(GL_GEQUAL);
  tri(-1,-1,-8, 1,-1,-8, 0,1,-8);
  CHECK(g_nStart==2,"second frame opened"); CHECK(fabs(g_lastClearZval-0.0f)<1e-6,"GEQUAL frame clears Z to 0.0, got %f",g_lastClearZval);
  wglSwapBuffers((HDC)1);
  glClear(GL_COLOR_BUFFER_BIT); glDepthFunc(GL_LEQUAL); glDepthRange(0,0.49999);
  tri(-1,-1,-8, 1,-1,-8, 0,1,-8);
  CHECK(g_lastClearRGB==1,"explicit glClear(COLOR) honoured"); CHECK(fabs(g_lastClearZval-1.0f)<1e-6,"function set AFTER glClear still decides Z clear (got %f)",g_lastClearZval);
  g_nClearZ=0; glDepthFunc(GL_GEQUAL); CHECK(g_nClearZ==1&&g_lastMidClearZ==0.0f,"Z re-cleared when depth function flips direction mid-frame");
  wglSwapBuffers((HDC)1);
  printf("TEST 11: hardware-state mirror (the 'white after an untextured draw' bug)\n");
  new_context(640,480); glEnable(GL_DEPTH_TEST); glEnable(GL_TEXTURE_2D);
  { static unsigned char rgba16[16*16*4], rgba32[32*32*4]; memset(rgba16,200,sizeof rgba16); memset(rgba32,100,sizeof rgba32); { int q; for(q=3;q<(int)sizeof rgba16;q+=4) rgba16[q]=255; for(q=3;q<(int)sizeof rgba32;q+=4) rgba32[q]=255; }
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba16);
    glBindTexture(GL_TEXTURE_2D,6); glTexImage2D(GL_TEXTURE_2D,0,4,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba32); }
  reset_capture();
  glBindTexture(GL_TEXTURE_2D,5); tri(-1,-1,-8,1,-1,-8,0,1,-8);
  glBindTexture(GL_TEXTURE_2D,6); tri(-1,-1,-8,1,-1,-8,0,1,-8);
  { int p0=g_nSetParams, t0=g_nTrio;
    glBindTexture(GL_TEXTURE_2D,5); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_nSetParams==p0+1 && g_nTrio==t0,"switching resident textures: one full state send, never the cheap calls"); CHECK(g_lastParamsHadPMem==0,"and no pixel copy"); }
  glDisable(GL_TEXTURE_2D); { int p0=g_nSetParams; tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==p0+1&&g_lastTexEnable==0,"untextured draw sends texturing OFF"); }
  glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,5);
  { int p0=g_nSetParams, t0=g_nTrio; tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_nSetParams==p0+1,"after an untextured draw the next textured draw MUST resend full params (got %d extra)",g_nSetParams-p0);
    CHECK(g_nTrio==t0,"not via the fast path"); CHECK(g_lastTexEnable==1,"texturing re-enabled (old bug: stayed OFF => flat white)");
    CHECK(g_lastParamsHadPMem==0,"resident texture re-selected without recopying pixel data"); }
  { static unsigned char keyed[16*16*4]; int q; memset(keyed,100,sizeof keyed);   /* alpha 100 => colour-keyed transparent texels */
    glBindTexture(GL_TEXTURE_2D,7); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,keyed); (void)q;
    glBindTexture(GL_TEXTURE_2D,5); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    { int p0=g_nSetParams; glBindTexture(GL_TEXTURE_2D,7); tri(-1,-1,-8,1,-1,-8,0,1,-8);
      CHECK(g_nSetParams==p0+1,"upload of keyed texture sends full params"); }
    { int p0=g_nSetParams, t0=g_nTrio; glBindTexture(GL_TEXTURE_2D,5); tri(-1,-1,-8,1,-1,-8,0,1,-8);
      CHECK(g_nSetParams==p0+1 && g_nTrio==t0,"keyed -> opaque switch resends full params (transparency state changed), not the fast path"); } }
  wglSwapBuffers((HDC)1); reset_capture(); glBindTexture(GL_TEXTURE_2D,5); tri(-1,-1,-8,1,-1,-8,0,1,-8);
  CHECK(g_nSetParams==1,"new frame starts with a full parameter send, got %d",g_nSetParams);
  printf("TEST 12: lightmap pass still skipped\n");
  new_context(640,480); glEnable(GL_TEXTURE_2D);
  { static unsigned char lum[16*16]; memset(lum,128,sizeof lum); glBindTexture(GL_TEXTURE_2D,9);
    glTexImage2D(GL_TEXTURE_2D,0,1,16,16,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lum); }
  glEnable(GL_BLEND); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==0,"lightmap+blend draw skipped");
  glDisable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,0);
  printf("TEST 13: blend modes - GLQuake's additive dynamic-light glow must not draw as a solid disc\n");
  new_context(640,480); glEnable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D);
  /* exactly what R_RenderDlights/R_RenderDlight do (gl_rlight.c) */
  glEnable(GL_BLEND); glBlendFunc(GL_ONE,GL_ONE); reset_capture();
  glBegin(GL_TRIANGLE_FAN); glColor3f(0.2f,0.1f,0.0f); glVertex3f(0,0,-8); glColor3f(0,0,0);
  for(i=16;i>=0;i--){ float a=i/16.0f*6.2831853f; glVertex3f(2.0f*cosf(a),2.0f*sinf(a),-8); } glEnd();
  CHECK(g_nTris==0,"additive (ONE,ONE) glow fan skipped, got %d triangles (old code: solid dark disc)",g_nTris);
  glDisable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glColor3f(1,1,1);
  reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==1,"normal draw after the glow pass works again");
  glEnable(GL_BLEND); reset_capture();
  glBegin(GL_TRIANGLES); glColor4f(1,1,1,0.5f); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(0,1,-8); glEnd();
  CHECK(g_nTris==1 && g_tris[0].opacity==50,"default alpha blend still draws, with opacity from alpha (got %d tris, opacity %d)",g_nTris,g_nTris?g_tris[0].opacity:-1);
  glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==0,"multiplicative blend skipped");
  glBlendFunc(GL_SRC_ALPHA,GL_ONE); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==0,"additive (SRC_ALPHA,ONE) skipped");
  glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glDisable(GL_BLEND);
  /* additive func left set but blending disabled must still draw */
  glBlendFunc(GL_ONE,GL_ONE); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==1,"blend func alone (blending disabled) does not suppress drawing");

  printf("TEST 14: the pickup / fire / damage flash (R_PolyBlend) is not drawn\n");
  new_context(640,480);
  { /* exactly what R_PolyBlend does (gl_rmain.c), after R_SetupGL's perspective projection */
    glDisable(GL_ALPHA_TEST); glEnable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glLoadIdentity(); glRotatef(-90,1,0,0); glRotatef(90,0,0,1); reset_capture();
    glColor4f(0.9f,0.8f,0.2f,0.35f);
    glBegin(GL_QUADS); glVertex3f(10,100,100); glVertex3f(10,-100,100); glVertex3f(10,-100,-100); glVertex3f(10,100,-100);
    CHECK(G.skipPrim==1,"flash quad flagged as skipped at glBegin time"); CHECK(G.vertCount==0,"skipped primitive collects no vertices (got %d)",G.vertCount);
    glEnd();
    CHECK(g_nTris==0,"flash quad draws nothing (old code: pale mesh, %d tris)",g_nTris); CHECK(g_nStart==0,"and does not even open a frame"); }
  /* with frame buffering (as in the DLL) the same quad is recognised as the flash and becomes a tint, still drawing nothing itself */
  G.buffered=TRUE; G.stTints=0; reset_capture();
  glBegin(GL_QUADS); glVertex3f(10,100,100); glVertex3f(10,-100,100); glVertex3f(10,-100,-100); glVertex3f(10,100,-100); glEnd();
  CHECK(G.stTints==1 && G.tintPending,"recognised as the screen flash and recorded as a tint");
  wglSwapBuffers((HDC)1); CHECK(g_nTris==0,"no flash layer drawn (%d tris)",g_nTris);
  G.flashOn=FALSE; G.stTints=0;
  glBegin(GL_QUADS); glVertex3f(10,100,100); glVertex3f(10,-100,100); glVertex3f(10,-100,-100); glVertex3f(10,100,-100); glEnd();
  CHECK(G.stTints==0 && !G.tintPending,"flash switched off (F12): no tint either");
  wglSwapBuffers((HDC)1); G.flashOn=TRUE; G.buffered=FALSE;
  /* the 2D menu fade (Draw_FadeScreen) is drawn under glOrtho and must survive */
  glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,640,480,0,-99999,99999); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
  glEnable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D); reset_capture(); glColor4f(0,0,0,0.8f);
  glBegin(GL_QUADS); glVertex2f(0,0); glVertex2f(640,0); glVertex2f(640,480); glVertex2f(0,480); glEnd();
  CHECK(g_nTris==2,"2D menu fade quad (ortho projection) still drawn, got %d",g_nTris);
  glMatrixMode(GL_PROJECTION); glLoadIdentity(); { double n=4,x=n,y=x*480.0/640.0; glFrustum(-x,x,-y,y,n,4096.0); } glMatrixMode(GL_MODELVIEW); glLoadIdentity();
  glRotatef(-90,1,0,0); glRotatef(90,0,0,1); reset_capture();
  glBegin(GL_QUADS); glVertex3f(10,100,100); glVertex3f(10,-100,100); glVertex3f(10,-100,-100); glVertex3f(10,100,-100); glEnd();
  CHECK(g_nTris==0,"back in 3D the flash is skipped again");
  /* an untextured, blended 3D quad WITH depth testing (not the flash) is untouched */
  glEnable(GL_DEPTH_TEST); glLoadIdentity(); reset_capture(); glColor4f(1,1,1,0.5f);
  glBegin(GL_QUADS); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(1,1,-8); glVertex3f(-1,1,-8); glEnd();
  CHECK(g_nTris==2,"blended untextured quad with depth test on is still drawn, got %d",g_nTris);

  printf("TEST 15: lightmaps cost no conversion work and are still never drawn\n");
  new_context(640,480); glEnable(GL_TEXTURE_2D);
  { static unsigned char lum[128*128]; memset(lum,90,sizeof lum); glBindTexture(GL_TEXTURE_2D,11);
    glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lum);
    CHECK(G.textures[11].isLightmap && G.textures[11].pixels565==NULL,"lightmap flagged, no 565 copy allocated");
    glTexSubImage2D(GL_TEXTURE_2D,0,0,10,128,4,GL_LUMINANCE,GL_UNSIGNED_BYTE,lum);
    CHECK(G.textures[11].pixels565==NULL && !G.textures[11].resident,"dynamic-light sub-image update is a no-op for lightmaps"); }
  G.lightEnabled=FALSE;   /* with lighting off (MINIMSI.NOLIGHT) the lightmap pass is skipped outright */
  glEnable(GL_BLEND); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); reset_capture();
  glBegin(GL_POLYGON); glColor3f(1,1,1); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(1,1,-8); glVertex3f(-1,1,-8);
  CHECK(G.vertCount==0,"lightmap-pass polygon collects no vertices"); glEnd();
  CHECK(g_nTris==0,"lightmap pass still draws nothing"); G.lightEnabled=TRUE;
  glDisable(GL_BLEND); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==1,"a lightmap bound with blending off does not crash (drawn flat), got %d",g_nTris);
  { static unsigned char rgba[16*16*4]; int q; memset(rgba,150,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    glBindTexture(GL_TEXTURE_2D,12); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    CHECK(G.textures[12].pixels565!=NULL && !G.textures[12].isLightmap,"ordinary RGBA textures still converted");
    glBindTexture(GL_TEXTURE_2D,12); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nTris==1&&g_lastTexEnable==1,"and still drawn textured"); }

  printf("TEST 16: keyboard / mouse input reaches GLQuake's window; Alt-F4 cannot destroy MSI's\n");
  new_context(640,480);
  CHECK(g_lastProc!=NULL,"msiInit is given a window procedure (it was NULL: no input forwarding)");
  { WNDPROC p=g_lastProc; HWND msiw=(HWND)7; int before; LRESULT r;
    p(msiw,0x0081,0,0);                     /* first message: MiniMSI learns MSI's window */
    CHECK(G.msiWnd==msiw,"MSI window handle learned from its first message");
    g_nSent=g_nDefProc=0; r=p(msiw,WM_KEYDOWN,0x41,0x1E0001);
    CHECK(g_nSent==1 && g_lastSentMsg==WM_KEYDOWN && g_lastSentWp==0x41 && g_lastSentTo==G.hwnd,"WM_KEYDOWN forwarded to GLQuake's window");
    CHECK(r==0 && g_nDefProc==0,"forwarded keys are consumed, not passed to DefWindowProc");
    g_nSent=0; p(msiw,WM_KEYUP,0x41,0xC01E0001); CHECK(g_nSent==1&&g_lastSentMsg==WM_KEYUP,"WM_KEYUP forwarded");
    { BOOL was=G.lightEnabled; g_nSent=0;
      p(msiw,WM_KEYDOWN,0x7A,0x00570001); CHECK(G.lightEnabled==!was && g_nSent==0,"F11 toggles lighting and is not forwarded to the game");
      p(msiw,WM_KEYDOWN,0x7A,0x40570001); CHECK(G.lightEnabled==!was,"auto-repeat does not toggle again");
      p(msiw,WM_KEYUP,0x7A,0xC0570001);  CHECK(G.lightEnabled==!was && g_nSent==0,"key release swallowed too");
      p(msiw,WM_KEYDOWN,0x7A,0x00570001); CHECK(G.lightEnabled==was,"second press switches it back");
      g_nSent=0; p(msiw,WM_KEYDOWN,0x91,0x00460001); CHECK(G.lightEnabled==was && g_nSent==1,"Scroll Lock is an ordinary key again (passed to the game)"); }
    { BOOL was=G.flashOn; g_nSent=0;
      CHECK(was,"screen flash (tint) on by default");
      p(msiw,WM_KEYDOWN,0x7B,0x00580001); CHECK(G.flashOn==!was && g_nSent==0,"F12 switches the flash, and is not forwarded");
      p(msiw,WM_KEYDOWN,0x7B,0x40580001); CHECK(G.flashOn==!was,"auto-repeat ignored");
      p(msiw,WM_KEYUP,0x7B,0xC0580001);  CHECK(g_nSent==0,"release swallowed");
      p(msiw,WM_KEYDOWN,0x7B,0x00580001); CHECK(G.flashOn==was,"second press switches it back"); }
    g_nSent=g_nDefProc=0; r=p(msiw,WM_SYSKEYDOWN,0x73,0x203E0001);  /* Alt-F4 */
    CHECK(g_nSent==1&&g_lastSentMsg==WM_SYSKEYDOWN&&g_nDefProc==0,"Alt-F4 key is forwarded and NOT given to DefWindowProc (which would close MSI's window)");
    g_nDefProc=0; r=p(msiw,WM_SYSCOMMAND,SC_CLOSE+2,0); CHECK(r==0&&g_nDefProc==0,"SC_CLOSE (incl. low bits) swallowed");
    g_nDefProc=0; r=p(msiw,WM_CLOSE,0,0); CHECK(r==0&&g_nDefProc==0,"WM_CLOSE swallowed");
    g_nDefProc=0; p(msiw,WM_SYSCOMMAND,SC_KEYMENU,0); CHECK(g_nDefProc==0,"lone-Alt menu activation swallowed");
    g_nSent=0; p(msiw,WM_MOUSEMOVE,0,0x00500060); p(msiw,WM_LBUTTONDOWN,1,0); p(msiw,WM_RBUTTONUP,0,0); p(msiw,WM_MOUSEWHEEL,0x00780000,0);
    CHECK(g_nSent==4,"mouse move / buttons / wheel forwarded (%d of 4)",g_nSent);
    g_nSent=0; p(msiw,0xC0A1,1,0); CHECK(g_nSent==1,"Win95 registered wheel message forwarded");
    g_nSent=g_nDefProc=0; p(msiw,0x000F /*WM_PAINT*/,0,0); CHECK(g_nSent==0&&g_nDefProc==1,"other messages go to DefWindowProc");
    /* activation: not forwarded during start-up, sent once at the first swap, then tracked */
    g_nSent=g_nSentActivate=0; p(msiw,WM_ACTIVATE,WA_ACTIVE,0); CHECK(g_nSentActivate==0,"activation during start-up not forwarded");
    g_activeWnd=msiw; reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1);
    CHECK(g_nSentActivate==1&&g_lastSentWp==WA_ACTIVE,"first swap tells GLQuake it is active (sent %d)",g_nSentActivate);
    wglSwapBuffers((HDC)1); CHECK(g_nSentActivate==1,"but only once");
    g_nSentActivate=0; p(msiw,WM_ACTIVATE,0,0); CHECK(g_nSentActivate==1&&g_lastSentWp==0,"later focus loss forwarded as WA_INACTIVE");
    p(msiw,WM_ACTIVATE,WA_ACTIVE,0); CHECK(g_nSentActivate==2&&g_lastSentWp==WA_ACTIVE,"and focus regain");
    /* foreign window handles are not forwarded (MSI may create helper windows) */
    g_nSent=0; p((HWND)99,WM_KEYDOWN,0x41,0); CHECK(g_nSent==0,"messages for some other window not forwarded");
    /* Alt-Tab: minimise / restore */
    { static unsigned char rgba[16*16*4]; int q; memset(rgba,150,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
      glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,21); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
      reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(G.textures[21].resident,"texture resident before the task switch");
      p(msiw,WM_SIZE,SIZE_MINIMIZED,0); reset_capture(); before=g_nTris;
      tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1);
      CHECK(g_nTris==before && g_nStart==0 && g_nSetParams==0,"while minimised nothing is sent to MSI (tris %d, frames %d, params %d)",g_nTris,g_nStart,g_nSetParams);
      p(msiw,WM_SIZE,SIZE_MAXIMIZED,0); CHECK(!G.textures[21].resident && !G.hw.valid && G.texHeapCursor==0,"on restore the lost texture cache is forgotten");
      reset_capture(); glBindTexture(GL_TEXTURE_2D,21); tri(-1,-1,-8,1,-1,-8,0,1,-8);
      CHECK(g_nTris==1&&g_nStart==1&&g_lastParamsHadPMem==1,"after restore: new frame, texture re-uploaded and drawn"); } }

  printf("TEST 17: MINIMSI.STATS writes a readable line every %d frames\n",STATS_FRAMES);
  remove("minimsi_stats.txt"); g_statsPresent=1; new_context(640,480); CHECK(G.statsOn,"stats enabled by MINIMSI.STATS");
  for(i=0;i<2*STATS_FRAMES+5;i++){ tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1); }
  { FILE *f=fopen("minimsi_stats.txt","rb"); char buf[512]={0}; CHECK(f!=NULL,"stats file written"); if(f){ fread(buf,1,511,f); fclose(f);
      CHECK(strstr(buf,"fps")!=NULL&&strstr(buf,"1 tris drawn")!=NULL,"line has fps and per-frame counts: %s",buf); } }
  g_statsPresent=0; remove("minimsi_stats.txt");
  new_context(640,480); CHECK(!G.statsOn,"stats off by default");

  printf("TEST 18: per-vertex lightmap lighting (held-back base pass + lightmap pass)\n");
  { static unsigned char rgba[16*16*4], lm[128*128]; int q;
    memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    for(q=0;q<128*128;q++) lm[q]=(unsigned char)(255-2*(q%128));   /* stored inverted: brightness 2*x */
    new_context(640,480);
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
    CHECK(G.textures[9].lum!=NULL,"lightmap bytes kept");
    glColor3f(1,1,1); reset_capture();
    /* base pass (DrawGLPoly) */
    glBindTexture(GL_TEXTURE_2D,5);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-2,-1.5f,-8); glTexCoord2f(1,0); glVertex3f(2,-1.5f,-8);
    glTexCoord2f(1,1); glVertex3f(2,1.5f,-8); glTexCoord2f(0,1); glVertex3f(-2,1.5f,-8); glEnd();
    /* a second polygon that will have NO lightmap twin (sky/water-like) */
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-9); glTexCoord2f(1,0); glVertex3f(1,-1,-9);
    glTexCoord2f(1,1); glVertex3f(1,1,-9); glEnd();
    CHECK(g_nTris==0 && g_nStart==0,"base pass is held back, nothing sent yet (tris %d)",g_nTris);
    CHECK(G.defPolys==2,"two polygons held (%d)",G.defPolys);
    /* lightmap pass (R_BlendLightmaps) */
    glDepthMask(0); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glEnable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,9);
    glBegin(GL_POLYGON);
    glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,-1.5f,-8); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,-1.5f,-8);
    glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,1.5f,-8); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,1.5f,-8); glEnd();
    glDisable(GL_BLEND); glDepthMask(1);
    CHECK(g_nTris==0,"lightmap pass draws nothing itself"); CHECK(G.stLit==1,"one polygon lit, got %d",(int)G.stLit);
    /* the next draw of another kind flushes in order */
    glDisable(GL_TEXTURE_2D); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_nTris==2+1+1,"quad(2)+unmatched triangle-poly(1)+the new triangle(1), got %d",g_nTris);
    CHECK(g_tris[0].modulate==1 && g_tris[1].modulate==1,"lit polygon drawn with MODULATE (GLQuake itself used REPLACE)");
    CHECK(fabs(g_tris[0].r[0]-20)<1.5 && fabs(g_tris[0].r[1]-200)<1.5 && fabs(g_tris[0].r[2]-200)<1.5,"tri0 vertex brightness 20/200/200, got %.1f/%.1f/%.1f",g_tris[0].r[0],g_tris[0].r[1],g_tris[0].r[2]);
    CHECK(fabs(g_tris[1].r[0]-20)<1.5 && fabs(g_tris[1].r[1]-200)<1.5 && fabs(g_tris[1].r[2]-20)<1.5,"tri1 vertex brightness 20/200/20, got %.1f/%.1f/%.1f",g_tris[1].r[0],g_tris[1].r[1],g_tris[1].r[2]);
    CHECK(g_tris[2].modulate==0 && fabs(g_tris[2].r[0]-255)<0.5,"unmatched polygon still drawn, fullbright, REPLACE (modulate %d, r %.1f)",g_tris[2].modulate,g_tris[2].r[0]);
    CHECK(G.defPolys==0,"held-back list emptied after the flush");

    /* dynamic light update: rows patched through glTexSubImage2D change the result */
    { static unsigned char patch[128*2]; for(q=0;q<128*2;q++) patch[q]=(unsigned char)(255-100);
      glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,9);
      glTexSubImage2D(GL_TEXTURE_2D,0,0,20,128,2,GL_LUMINANCE,GL_UNSIGNED_BYTE,patch);
      glBindTexture(GL_TEXTURE_2D,5); reset_capture();
      glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-2,-1.5f,-8); glTexCoord2f(1,0); glVertex3f(2,-1.5f,-8); glTexCoord2f(1,1); glVertex3f(2,1.5f,-8); glEnd();
      glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glEnable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,9);
      glBegin(GL_POLYGON); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,-1.5f,-8); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,-1.5f,-8); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(2,1.5f,-8); glEnd();
      glDisable(GL_BLEND); wglSwapBuffers((HDC)1);
      CHECK(g_nTris==1 && fabs(g_tris[0].r[0]-100)<1.5 && fabs(g_tris[0].r[1]-100)<1.5,"updated lightmap rows (dynamic light) are used: %.1f %.1f",g_tris[0].r[0],g_tris[0].r[1]); } }

  printf("TEST 19: held-back polygons are flushed when the state they depend on changes\n");
  { static unsigned char rgba[16*16*4]; int q; memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
#define HOLD() do{ reset_capture(); glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd(); CHECK(g_nTris==0,"held"); }while(0)
    HOLD(); glViewport(0,0,640,480); CHECK(g_nTris==1,"glViewport flushes (old viewport applies)");
    HOLD(); glDepthRange(0,0.5); CHECK(g_nTris==1,"glDepthRange flushes");
    HOLD(); glClear(GL_DEPTH_BUFFER_BIT); CHECK(g_nTris==1,"glClear flushes");
    HOLD(); wglSwapBuffers((HDC)1); CHECK(g_nTris==1,"swap flushes");
    HOLD(); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glColor4f(1,1,1,0.5f);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();
    CHECK(g_nTris==0,"a translucent polygon is held back too (so the sky's blended layer cannot force an early flush)");
    glDisable(GL_BLEND); wglSwapBuffers((HDC)1);
    CHECK(g_nTris==2 && g_tris[0].opacity==100 && g_tris[1].opacity==50,"flush draws the opaque one first, then the translucent one (order kept): %d tris, opacity %d",g_nTris,g_nTris>1?g_tris[1].opacity:-1);
    glDisable(GL_BLEND); wglSwapBuffers((HDC)1);
    /* matrix changes between held-back polygons (brush entities): each keeps its own transform */
    glColor3f(1,1,1); reset_capture(); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();
    glPushMatrix(); glTranslatef(3,0,0);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();
    glPopMatrix(); wglSwapBuffers((HDC)1);
    CHECK(g_nTris==2 && fabs(g_tris[1].x[0]-g_tris[0].x[0])>50,"same polygon drawn with two different matrices stays where each was submitted (dx %.1f px)",g_nTris>1?g_tris[1].x[0]-g_tris[0].x[0]:0);
    /* identical polygon positions submitted twice (a brush model used by two entities): each lightmap poly lights one */
    { static unsigned char lm[128*128]; memset(lm,255-128,sizeof lm); glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm); }
    glBindTexture(GL_TEXTURE_2D,5); reset_capture();
    for(k=0;k<2;k++){ glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd(); }
    glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glEnable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,9);
    for(k=0;k<2;k++){ glBegin(GL_POLYGON); glTexCoord2f(.5f,.5f); glVertex3f(-1,-1,-8); glTexCoord2f(.5f,.5f); glVertex3f(1,-1,-8); glTexCoord2f(.5f,.5f); glVertex3f(0,1,-8); glEnd(); }
    glDisable(GL_BLEND); wglSwapBuffers((HDC)1);
    CHECK(g_nTris==2 && g_tris[0].modulate && g_tris[1].modulate && fabs(g_tris[0].r[0]-128)<1.5 && fabs(g_tris[1].r[0]-128)<1.5,"both copies of an identical polygon got lit (%.1f, %.1f)",g_tris[0].r[0],g_tris[1].r[0]); }

  printf("TEST 20: many polygons (hash table / capacity) and lighting off\n");
  { static unsigned char rgba[16*16*4], lm[128*128]; int q, N=3000; memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255; memset(lm,255-64,sizeof lm);
    new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glColor3f(1,1,1);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
    reset_capture(); glBindTexture(GL_TEXTURE_2D,5);
    for(q=0;q<N;q++){ float ox=-6+(q%60)*0.2f, oy=-4+(q/60)*0.15f; glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(ox,oy,-8); glTexCoord2f(1,0); glVertex3f(ox+.1f,oy,-8); glTexCoord2f(1,1); glVertex3f(ox,oy+.1f,-8); glEnd(); }
    CHECK(g_nTris==0 && G.defPolys==N,"%d polygons held (%d)",N,G.defPolys);
    glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glEnable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,9);
    for(q=N-1;q>=0;q--){ float ox=-6+(q%60)*0.2f, oy=-4+(q/60)*0.15f; glBegin(GL_POLYGON); glTexCoord2f(.3f,.3f); glVertex3f(ox,oy,-8); glTexCoord2f(.3f,.3f); glVertex3f(ox+.1f,oy,-8); glTexCoord2f(.3f,.3f); glVertex3f(ox,oy+.1f,-8); glEnd(); }
    glDisable(GL_BLEND); CHECK((int)G.stLit==N,"all %d matched in reverse order, lit %d",N,(int)G.stLit);
    wglSwapBuffers((HDC)1); CHECK(g_nTris==N,"all drawn at swap (%d)",g_nTris);
    { int bad=0; for(q=0;q<g_nTris;q++) if(fabs(g_tris[q].r[0]-64)>1.5) bad++; CHECK(bad==0,"every polygon lit to 64 (%d wrong)",bad); }
    /* buffer overflow flushes early instead of losing polygons */
    reset_capture(); glBindTexture(GL_TEXTURE_2D,5);
    for(q=0;q<DEF_MAX_POLYS+10;q++){ glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd(); }
    wglSwapBuffers((HDC)1); CHECK(g_nTris==DEF_MAX_POLYS+10,"capacity overflow loses nothing (%d of %d)",g_nTris,DEF_MAX_POLYS+10);
    /* lighting off */
    new_context(640,480); CHECK(G.lightEnabled,"lighting on by default"); G.lightEnabled=FALSE;
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    reset_capture(); glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();
    CHECK(g_nTris==1 && g_tris[0].modulate==0,"with lighting off polygons draw immediately, fullbright"); }

  printf("TEST 22: sky (solid layer + blended layer) in the middle of the world pass must not stop later lightmaps applying\n");
  { static unsigned char rgba[16*16*4], lm[128*128]; int q;
    memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    memset(lm,255-100,sizeof lm);
    new_context(640,480);
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,6); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
    glColor3f(1,1,1); reset_capture();
    /* wall drawn BEFORE the sky texture chain */
    glBindTexture(GL_TEXTURE_2D,5);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-2,-1.5f,-8); glTexCoord2f(1,0); glVertex3f(2,-1.5f,-8); glTexCoord2f(1,1); glVertex3f(2,1.5f,-8); glTexCoord2f(0,1); glVertex3f(-2,1.5f,-8); glEnd();
    /* sky: solid layer, then the alpha layer with GL_BLEND on */
    glBindTexture(GL_TEXTURE_2D,6);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-30); glTexCoord2f(1,0); glVertex3f(1,-1,-30); glTexCoord2f(1,1); glVertex3f(0,1,-30); glEnd();
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-30); glTexCoord2f(1,0); glVertex3f(1,-1,-30); glTexCoord2f(1,1); glVertex3f(0,1,-30); glEnd();
    glDisable(GL_BLEND);
    /* wall drawn AFTER the sky */
    glBindTexture(GL_TEXTURE_2D,5);
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-2,-1.5f,-12); glTexCoord2f(1,0); glVertex3f(2,-1.5f,-12); glTexCoord2f(1,1); glVertex3f(2,1.5f,-12); glTexCoord2f(0,1); glVertex3f(-2,1.5f,-12); glEnd();
    CHECK(g_nTris==0,"nothing sent while the world pass is still running (%d tris)",g_nTris);
    /* lightmap pass for both walls */
    glDepthMask(0); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glEnable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,9);
    glBegin(GL_POLYGON); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,-1.5f,-8); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,-1.5f,-8); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,1.5f,-8); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,1.5f,-8); glEnd();
    glBegin(GL_POLYGON); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,-1.5f,-12); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,-1.5f,-12); glTexCoord2f(100.5f/128,20.5f/128); glVertex3f(2,1.5f,-12); glTexCoord2f(10.5f/128,20.5f/128); glVertex3f(-2,1.5f,-12); glEnd();
    glDisable(GL_BLEND); glDepthMask(1);
    CHECK(G.stLit==2,"both walls lit, including the one drawn before the sky (lit %d)",(int)G.stLit);
    wglSwapBuffers((HDC)1);
    { int lit=0, k2; for(k2=0;k2<g_nTris;k2++) if(g_tris[k2].modulate && fabs(g_tris[k2].r[0]-100)<1.5) lit++;
      CHECK(lit==4,"4 triangles (2 per wall) carry the lightmap brightness (%d of %d)",lit,g_nTris); }
    CHECK(g_nTris==2+2+1+1,"wall(2)+wall(2)+sky(1)+sky alpha(1) = 6 triangles, got %d",g_nTris); }
  printf("TEST 23: texture cache is a ring - a wrap only evicts what it overwrites; waits for the engine only if that was drawn recently\n");
  { static unsigned char big[128*128*4]; int n; memset(big,100,sizeof big); for(n=3;n<(int)sizeof big;n+=4) big[n]=255;
#define T23_SETUP() do{ new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); G.lightEnabled=FALSE; \
      for(n=1;n<=66;n++){ glBindTexture(GL_TEXTURE_2D,n); glTexImage2D(GL_TEXTURE_2D,0,4,128,128,0,GL_RGBA,GL_UNSIGNED_BYTE,big); } \
      for(n=1;n<=64;n++){ glBindTexture(GL_TEXTURE_2D,n); tri(-1,-1,-8,1,-1,-8,0,1,-8); } \
      wglSwapBuffers((HDC)1); wglSwapBuffers((HDC)1); wglSwapBuffers((HDC)1); }while(0)
    T23_SETUP();
    { int all=1; for(n=1;n<=64;n++) if(!G.textures[n].resident) all=0; CHECK(all && G.stWraps==0,"64 textures of 32 KB fill the 2 MB cache exactly, no wrap"); }
    g_nDrains=0;
    glBindTexture(GL_TEXTURE_2D,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);           /* texture 1 drawn in this frame */
    glBindTexture(GL_TEXTURE_2D,65); tri(-1,-1,-8,1,-1,-8,0,1,-8);          /* new one: wraps onto texture 1's space */
    CHECK(G.stWraps==1 && G.textures[65].resident && G.textures[65].cacheOffset==0,"new texture wrapped to the start (offset %d)",(int)G.textures[65].cacheOffset);
    CHECK(!G.textures[1].resident,"the texture it overwrote is forgotten");
    { int kept=1; for(n=2;n<=64;n++) if(!G.textures[n].resident) kept=0; CHECK(kept,"every other texture stays in the cache (the old code dropped all 64)"); }
    CHECK(g_nDrains==1 && G.stDrains==1,"overwriting a texture drawn this frame waits for the engine first (%d)",g_nDrains);
    glBindTexture(GL_TEXTURE_2D,66); tri(-1,-1,-8,1,-1,-8,0,1,-8);          /* overwrites texture 2, last drawn 3 frames ago */
    CHECK(!G.textures[2].resident && G.textures[3].resident && G.textures[66].cacheOffset==32768,"next one evicts only texture 2");
    CHECK(g_nDrains==1,"no wait when the overwritten texture was not drawn recently (%d)",g_nDrains);
    CHECK(G.stEvicted==2,"2 textures evicted in all (%d)",(int)G.stEvicted);
    { DWORD up=G.stUploads; glBindTexture(GL_TEXTURE_2D,40); tri(-1,-1,-8,1,-1,-8,0,1,-8);
      CHECK(G.stUploads==up && G.textures[40].resident,"a texture still in the cache is not copied again"); }
    glBindTexture(GL_TEXTURE_2D,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(G.textures[1].resident && G.textures[1].cacheOffset==65536 && !G.textures[3].resident,"evicted texture comes back after the newest, evicting the next oldest");
    /* Alt-Tab style loss still forgets everything */
    InvalidateHardwareCaches(); { int none=1; for(n=1;n<=66;n++) if(G.textures[n].resident) none=0; CHECK(none,"losing the cache (Alt-Tab) still forgets every texture"); }
#undef T23_SETUP
  }
  printf("TEST 24: one full state send per texture change, never MSI's cheap texture-switch calls\n");
  { static unsigned char rgba[16*16*4]; int n, trio0, sp0; memset(rgba,180,sizeof rgba); for(n=3;n<(int)sizeof rgba;n+=4) rgba[n]=255;
    new_context(640,480);
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); G.lightEnabled=FALSE;
    for(n=1;n<=2;n++){ glBindTexture(GL_TEXTURE_2D,n); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba); }
    trio0=g_nTrio; sp0=g_nSetParams;
    for(n=0;n<6;n++){ glBindTexture(GL_TEXTURE_2D,1+(n&1)); tri(-1,-1,-8,1,-1,-8,0,1,-8); }
    CHECK(g_nTrio==trio0 && g_nSetParams-sp0>=6,"no cheap calls, a full state send per texture change (trio %d, sends %d)",g_nTrio-trio0,g_nSetParams-sp0);
    CHECK(!g_lastParamsHadPMem,"and the texture is not copied again"); }
  printf("TEST 25: F11 off -> world drawn immediately, fullbright\n");
  { static unsigned char rgba[16*16*4]; int n; memset(rgba,180,sizeof rgba); for(n=3;n<(int)sizeof rgba;n+=4) rgba[n]=255;
    new_context(640,480); { WNDPROC p=g_lastProc; HWND w=(HWND)7; p(w,0x0081,0,0);
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba); reset_capture();
    glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd(); CHECK(g_nTris==0 && G.defPolys==1,"lighting on: polygon held back");
    p(w,WM_KEYDOWN,0x7A,1); CHECK(g_nTris==1 && G.defPolys==0,"switching off draws what was held back");
    reset_capture(); glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd(); CHECK(g_nTris==1 && g_tris[0].modulate==0,"lighting off: drawn at once, fullbright"); } }
  printf("TEST 26: stats - triangles by kind, cache evictions and the CPU-time breakdown\n");
  { static unsigned char rgba[16*16*4], lm[128*128]; int n; static DWORD fake=0;
    memset(rgba,180,sizeof rgba); for(n=3;n<(int)sizeof rgba;n+=4) rgba[n]=255; memset(lm,255-100,sizeof lm);
    remove("minimsi_stats.txt"); g_statsPresent=1; new_context(640,480);
    CHECK(G.cycles==NULL,"no cycle counter on this test machine's stub: timing off, nothing breaks");
    G.cycles = fake_cycles;
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
    for(n=0;n<2*STATS_FRAMES+2;n++){
      glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-1,1,-0.75,0.75,1,100); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
      glBindTexture(GL_TEXTURE_2D,5);
      glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(1,1,-8); glTexCoord2f(0,1); glVertex3f(-1,1,-8); glEnd();
      glEnable(GL_BLEND); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glBindTexture(GL_TEXTURE_2D,9);
      glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(1,1,-8); glTexCoord2f(0,1); glVertex3f(-1,1,-8); glEnd();
      glDisable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,5);
      glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);   /* alias models: GLQuake uses MODULATE */
      glBegin(GL_TRIANGLE_FAN); glTexCoord2f(0,0); glVertex3f(-1,-1,-9); glTexCoord2f(1,0); glVertex3f(1,-1,-9); glTexCoord2f(1,1); glVertex3f(1,1,-9); glEnd();
      glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
      glBegin(GL_TRIANGLES); glVertex3f(-1,-1,-9); glVertex3f(1,-1,-9); glVertex3f(1,1,-9); glEnd();
      glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,640,480,0,-99999,99999);
      glBegin(GL_QUADS); glVertex3f(10,10,0); glVertex3f(50,10,0); glVertex3f(50,50,0); glVertex3f(10,50,0); glEnd();
      wglSwapBuffers((HDC)1); }
    { FILE *f=fopen("minimsi_stats.txt","rb"); static char buf[4096]; memset(buf,0,sizeof buf); if(f){ fread(buf,1,sizeof buf-1,f); fclose(f); }
      CHECK(strstr(buf,"world lit 2, world unlit (sky/water, or lighting off) 0, models 1, particles 1, sprites 0, 2D/HUD 2")!=NULL,"triangles counted by kind: %s",buf);
      CHECK(strstr(buf,"textures evicted")!=NULL,"eviction count reported");
      CHECK(strstr(buf,"time per frame (CPU about")!=NULL && strstr(buf,"MSI triangles")!=NULL && strstr(buf,"GLQuake itself")!=NULL,"time breakdown line written");
      CHECK(strstr(buf,"MiniMSI split: transform+project")!=NULL,"MiniMSI time split line written");
      CHECK(strstr(buf,"--- MiniMSI started: ")==buf&&strstr(buf,"light detail 2\n")!=NULL,"start line names the light detail");
      CHECK(strstr(buf,"had a long wait for the card\n")!=NULL&&strstr(buf,"vertical blank")==NULL,"frame start/end line written");
      CHECK(G.renderDepth==0,"render-time nesting balanced (%d)",G.renderDepth); (void)fake; }
    g_statsPresent=0; remove("minimsi_stats.txt"); }
  printf("TEST 27: fast float helpers - FastFloor in every FPU rounding mode, opacity, outcodes\n");
  { int modes[4]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}, mi, bad=0; float x;
    for(mi=0;mi<4;mi++){ fesetround(modes[mi]);
      for(x=0.0f;x<300.0f;x+=0.125f) if(FastFloor(x)!=(int)floor(x)) bad++;
      { float xs[]={0.0f,0.49999997f,0.5f,0.99999994f,1.0f,126.99999f,127.0f,127.5f,4194303.0f}; int q; for(q=0;q<9;q++) if(FastFloor(xs[q])!=(int)floor(xs[q])) bad++; } }
    fesetround(FE_TONEAREST);
    CHECK(bad==0,"FastFloor == floor in all four rounding modes (%d wrong)",bad);
    CHECK(OpacityOf(1,1,1)==100 && OpacityOf(0,0,0)==0 && OpacityOf(0.35f,0.35f,0.35f)==35 && OpacityOf(-1,-1,-1)==0 && OpacityOf(5,5,5)==100,"opacity percentages");
  }
  printf("TEST 28: back-face culling follows GL (front = counter-clockwise on screen; glCullFace mode)\n");
  { new_context(640,480); glDisable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); G.lightEnabled=FALSE;
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-1,1,-0.75,0.75,1,100); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
#define CCW() tri(-1,-1,-8, 1,-1,-8, 0,1,-8)
#define CW()  tri(-1,-1,-8, 0,1,-8, 1,-1,-8)
    CHECK(G.cullMode==GL_BACK && !G.cullFace,"GL defaults: culling off, mode GL_BACK");
    reset_capture(); CCW(); CW(); CHECK(g_nTris==2,"culling off: both windings drawn (%d)",g_nTris);
    glEnable(GL_CULL_FACE);
    reset_capture(); CCW(); CHECK(g_nTris==1,"GL_BACK keeps a counter-clockwise (front) triangle");
    reset_capture(); CW();  CHECK(g_nTris==0,"GL_BACK culls a clockwise (back) triangle");
    glCullFace(GL_FRONT);
    reset_capture(); CCW(); CHECK(g_nTris==0,"GL_FRONT (GLQuake's setting) culls the counter-clockwise one");
    reset_capture(); CW();  CHECK(g_nTris==1,"GL_FRONT keeps the clockwise one (Quake's winding)");
    CHECK(G.stCulled>=2,"culled triangles counted (%d)",(int)G.stCulled);
    glCullFace(GL_FRONT_AND_BACK); reset_capture(); CCW(); CW(); CHECK(g_nTris==0,"GL_FRONT_AND_BACK culls both");
    /* strip: GL swaps the order of every second triangle so a flat strip keeps one facing */
    glCullFace(GL_FRONT); reset_capture();
    glBegin(GL_TRIANGLE_STRIP); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(-1,1,-8); glVertex3f(1,1,-8); glVertex3f(-1,3,-8); glEnd();
    CHECK(g_nTris==0,"a counter-clockwise strip is culled whole under GL_FRONT (%d left)",g_nTris);
    glCullFace(GL_BACK); reset_capture();
    glBegin(GL_TRIANGLE_STRIP); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(-1,1,-8); glVertex3f(1,1,-8); glVertex3f(-1,3,-8); glEnd();
    CHECK(g_nTris==3,"and kept whole under GL_BACK (%d)",g_nTris);
    /* fan */
    glCullFace(GL_FRONT); reset_capture();
    glBegin(GL_TRIANGLE_FAN); glVertex3f(0,0,-8); glVertex3f(1,0,-8); glVertex3f(1,1,-8); glVertex3f(0,1,-8); glVertex3f(-1,1,-8); glEnd();
    CHECK(g_nTris==0,"counter-clockwise fan culled under GL_FRONT (%d)",g_nTris);
    /* clipped: crosses the near plane and the screen edges */
    reset_capture(); tri(-30,-30,-8, 30,-30,-8, 0,30,-8); CHECK(g_nTris==0,"edge-clipped front-facing triangle culled too (%d)",g_nTris);
    reset_capture(); tri(-30,-30,-8, 0,30,-8, 30,-30,-8); CHECK(g_nTris>=2,"edge-clipped back-facing one drawn, clipped (%d)",g_nTris);
    /* crosses the near plane (one vertex behind the eye); facing taken from the plane: (b-a)x(c-a) . (eye-a) > 0 = front */
    reset_capture(); tri(-3,-1,-6, 3,-1,-6, 0,2,0.5f); CHECK(g_nTris==0,"near-clipped front-facing triangle culled (%d)",g_nTris);
    reset_capture(); tri(-3,-1,-6, 0,2,0.5f, 3,-1,-6); CHECK(g_nTris>=1,"near-clipped back-facing one drawn (%d)",g_nTris);
    /* mirror: GLQuake flips the projection and switches to GL_BACK */
    glMatrixMode(GL_PROJECTION); glScalef(-1,1,1); glMatrixMode(GL_MODELVIEW); glCullFace(GL_BACK);
    reset_capture(); CW(); CHECK(g_nTris==1,"mirrored view: object-space clockwise is counter-clockwise on screen, kept by GL_BACK");
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-1,1,-0.75,0.75,1,100); glMatrixMode(GL_MODELVIEW);
    /* held-back world polygons keep the culling state they were drawn with */
    { static unsigned char rgba[16*16*4]; memset(rgba,180,sizeof rgba);
      G.lightEnabled=TRUE; glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
      glCullFace(GL_FRONT); glEnable(GL_CULL_FACE); reset_capture();
      glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();  /* CCW: culled */
      glBegin(GL_POLYGON); glTexCoord2f(0,0); glVertex3f(-1,-1,-9); glTexCoord2f(1,1); glVertex3f(0,1,-9); glTexCoord2f(1,0); glVertex3f(1,-1,-9); glEnd();  /* CW: kept  */
      CHECK(G.defPolys==2,"both held back");
      glDisable(GL_CULL_FACE); glCullFace(GL_BACK);   /* like GL_Set2D before the swap */
      wglSwapBuffers((HDC)1);
      CHECK(g_nTris==1,"at the swap they are culled with the state they were drawn with (%d drawn)",g_nTris);
      CHECK(!G.cullFace && G.cullMode==GL_BACK,"and the current state is restored afterwards"); }
#undef CCW
#undef CW
  }
  printf("TEST 30: frame buffering - nothing reaches MSI until the swap, then everything in order\n");
  { static unsigned char rgba[16*16*4]; int q; memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    g_nobufferPresent=0; new_context(640,480); CHECK(G.buffered,"buffering on by default");
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); G.lightEnabled=FALSE;
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glClearColor(0.5f,0,0,1); glClear(GL_COLOR_BUFFER_BIT); reset_capture();
    tri(-1,-1,-8,1,-1,-8,0,1,-8); tri(-1,-1,-9,1,-1,-9,0,1,-9);
    CHECK(g_nStart==0 && g_nTris==0 && g_nSetParams==0,"during the frame: no msiStartFrame, no state, no triangles yet (%d/%d/%d)",g_nStart,g_nSetParams,g_nTris);
    CHECK(G.nCmd>=3,"recorded instead (%d commands)",G.nCmd);
    wglSwapBuffers((HDC)1);
    CHECK(g_nStart==1 && g_lastClearRGB==1 && g_nTris==2 && g_nSetParams>=1,"at the swap: frame started (with the colour clear asked for), state + upload + 2 triangles sent (%d %d %d)",g_nStart,g_nTris,g_nSetParams);
    CHECK(G.nCmd==0 && G.nArena==0,"list emptied");
  }
  printf("TEST 31: a texture changed mid-frame is safe - pending commands go first\n");
  { static unsigned char rgba[16*16*4], rgba2[16*16*4]; int q; memset(rgba,180,sizeof rgba); memset(rgba2,20,sizeof rgba2); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=rgba2[q]=255;
    g_nobufferPresent=0; new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); G.lightEnabled=FALSE;
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba); reset_capture();
    tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_nSetParams==0,"upload still pending");
    glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba2);
    CHECK(g_nSetParams>=1 && g_nTris==1 && g_lastParamsHadPMem,"re-specifying the texture sent the pending upload (old pixels) and triangle first");
    tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1);
    CHECK(g_nTris==2 && g_nStart==1,"rest sent at the swap, one frame start (%d)",g_nStart);
    /* lightmap updates do NOT force a send (they are only read by the CPU) */
    { static unsigned char lm[128*128]; memset(lm,100,sizeof lm); glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
      glBindTexture(GL_TEXTURE_2D,5); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8);
      glBindTexture(GL_TEXTURE_2D,9); glTexSubImage2D(GL_TEXTURE_2D,0,0,0,128,4,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
      CHECK(g_nTris==0,"a lightmap update mid-frame does not send early"); wglSwapBuffers((HDC)1); }
  }
  printf("TEST 32: minimising mid-frame throws the recorded frame away\n");
  { g_nobufferPresent=0; new_context(640,480); glDisable(GL_TEXTURE_2D); G.lightEnabled=FALSE;
    { WNDPROC wp=g_lastProc; HWND w=(HWND)7; wp(w,0x0081,0,0);
      reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(G.nCmd>0,"recorded");
      wp(w,WM_SIZE,SIZE_MINIMIZED,0); CHECK(G.nCmd==0 && !G.frameOpen,"discarded on minimise");
      wglSwapBuffers((HDC)1); CHECK(g_nTris==0 && g_nStart==0,"nothing sent while minimised");
      wp(w,WM_SIZE,SIZE_MAXIMIZED,0); reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1);
      CHECK(g_nTris==1 && g_nStart==1,"next frame after restore draws normally"); }
  }
  printf("TEST 33: frames bigger than the command list / vertex arena are sent in parts, intact\n");
  { int pass, nT[2]; float lastX[2], firstX[2];
    for(pass=0;pass<2;pass++){ int k; g_nobufferPresent = pass; new_context(640,480); glDisable(GL_TEXTURE_2D); G.lightEnabled=FALSE; reset_capture();
      for(k=0;k<5;k++){ int i; glBegin(GL_TRIANGLE_STRIP); for(i=0;i<8000;i++) glVertex3f(-3.0f+6.0f*(i/2)/4000.0f+0.001f*k, (i&1)?1.0f:-1.0f, -8.0f-0.01f*k); glEnd(); }
      wglSwapBuffers((HDC)1); nT[pass]=g_nTris; firstX[pass]=g_tris[0].x[0]; lastX[pass]=g_tris[g_nTris-1].x[2]; }
    CHECK(nT[0]==nT[1] && nT[0]==5*7998,"all %d triangles delivered both ways (%d)",nT[1],nT[0]);
    /* separate triangles: 3 new vertices each, so the vertex arena fills before the list */
    { double sum[2]; for(pass=0;pass<2;pass++){ int k,i; g_nobufferPresent = pass; new_context(640,480); glDisable(GL_TEXTURE_2D); G.lightEnabled=FALSE; reset_capture();
        for(k=0;k<4;k++){ glBegin(GL_TRIANGLES); for(i=0;i<8190;i++) glVertex3f(-3.0f+6.0f*(float)i/8190.0f, (i%3==1)?1.0f:-1.0f+0.0001f*(i%3), -8.0f-0.01f*k-0.0001f*i); glEnd(); }
        wglSwapBuffers((HDC)1); nT[pass]=g_nTris; sum[pass]=0; for(i=0;i<g_nTris;i++) sum[pass]+=g_tris[i].x[0]+2*g_tris[i].y[1]+3*g_tris[i].z[2]; }
      CHECK(nT[0]==nT[1] && nT[0]==4*2730 && fabs(sum[0]-sum[1])<1e-3*fabs(sum[0]),"arena overflow: %d triangles, identical data (%.3f vs %.3f)",nT[0],sum[0],sum[1]); }
    CHECK(fabs(firstX[0]-firstX[1])<1e-4 && fabs(lastX[0]-lastX[1])<1e-4,"same vertex data (%.3f/%.3f, %.3f/%.3f)",firstX[0],firstX[1],lastX[0],lastX[1]);
    g_nobufferPresent=1; }
  printf("TEST 36: screen flash tint: on at strength 3 by default; MINIMSI.FLASH can hold another strength, or 0 for off\n");
  { remove("MINIMSI.FLASH");
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-3.0f)<1e-6,"no file: on, strength 3 (%.2f)",G.tintGain);
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff) fclose(ff); }
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-3.0f)<1e-6,"empty MINIMSI.FLASH: still on at 3");
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("2.25\r\n",ff); fclose(ff);} }
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-2.25f)<1e-6,"MINIMSI.FLASH containing 2.25: that strength (%.2f)",G.tintGain);
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("5",ff); fclose(ff);} }
    new_context(640,480); CHECK(fabs(G.tintGain-5.0f)<1e-6,"5 read as 5 (%.2f)",G.tintGain);
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("99",ff); fclose(ff);} }
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-10.0f)<1e-6,"silly values are capped at 10 (%.2f)",G.tintGain);
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("0\n",ff); fclose(ff);} }
    new_context(640,480); CHECK(!G.flashOn,"MINIMSI.FLASH containing 0: starts off");
    { WNDPROC wp=g_lastProc; HWND w=(HWND)7; wp(w,0x0081,0,0); wp(w,WM_KEYDOWN,0x7B,0x00580001); CHECK(G.flashOn && fabs(G.tintGain-3.0f)<1e-6,"F12 turns it on, at the default strength"); }
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("strong\n",ff); fclose(ff);} }
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-3.0f)<1e-6,"text without a number is ignored");
    remove("MINIMSI.FLASH"); }
  printf("TEST 37: underwater world surfaces (GL_TRIANGLE_FAN, both passes) are lit; model fans are not held back\n");
  { static unsigned char rgba[16*16*4], lm[128*128]; int q; memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255; memset(lm,255-100,sizeof lm);
    new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm);
    glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); glColor3f(1,1,1); reset_capture();
    /* DrawGLWaterPoly: base pass as a fan */
    glBindTexture(GL_TEXTURE_2D,5);
    glBegin(GL_TRIANGLE_FAN); glTexCoord2f(0,0); glVertex3f(-2,-1.5f,-8); glTexCoord2f(1,0); glVertex3f(2,-1.6f,-8.1f); glTexCoord2f(1,1); glVertex3f(2,1.5f,-8); glTexCoord2f(0,1); glVertex3f(-2,1.4f,-7.9f); glEnd();
    CHECK(g_nTris==0 && G.defPolys==1,"underwater fan held back (%d held, %d drawn)",G.defPolys,g_nTris);
    /* DrawGLWaterPolyLightmap: lightmap pass, same warped positions, also a fan */
    glEnable(GL_BLEND); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glBindTexture(GL_TEXTURE_2D,9);
    glBegin(GL_TRIANGLE_FAN); glTexCoord2f(0.1f,0.1f); glVertex3f(-2,-1.5f,-8); glTexCoord2f(0.2f,0.1f); glVertex3f(2,-1.6f,-8.1f); glTexCoord2f(0.2f,0.2f); glVertex3f(2,1.5f,-8); glTexCoord2f(0.1f,0.2f); glVertex3f(-2,1.4f,-7.9f); glEnd();
    glDisable(GL_BLEND);
    CHECK(G.stLit==1,"matched and lit (%d)",(int)G.stLit);
    wglSwapBuffers((HDC)1);
    CHECK(g_nTris==2 && g_tris[0].modulate==1 && fabs(g_tris[0].r[0]-100)<1.5 && fabs(g_tris[1].r[2]-100)<1.5,"drawn as 2 lit triangles (%d tris, r %.1f)",g_nTris,g_nTris?g_tris[0].r[0]:-1);
    /* an alias-model fan (GL_MODULATE) is drawn at once, not held back */
    glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE); glBindTexture(GL_TEXTURE_2D,5); reset_capture();
    glBegin(GL_TRIANGLE_FAN); glTexCoord2f(0,0); glVertex3f(-1,-1,-8); glTexCoord2f(1,0); glVertex3f(1,-1,-8); glTexCoord2f(1,1); glVertex3f(0,1,-8); glEnd();
    CHECK(G.defPolys==0 && g_nTris==1,"model fan drawn straight away (%d held, %d drawn)",G.defPolys,g_nTris);
    glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); }
  printf("TEST 41: flash as a tint - everything drawn before the flash is tinted, the HUD after it is not\n");
  { static unsigned char rgba[16*16*4]; int q; memset(rgba,180,sizeof rgba); for(q=3;q<(int)sizeof rgba;q+=4) rgba[q]=255;
    g_nobufferPresent=0; new_context(640,480); G.lightEnabled=FALSE; G.flashOn=TRUE; G.tintGain=1.0f;
    glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba); reset_capture();
    glColor3f(1,1,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);                                   /* the 3D scene (REPLACE) */
    glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1,0,0,0.5f); glBegin(GL_QUADS); glVertex3f(10,10,-10); glVertex3f(10,-10,-10); glVertex3f(-10,-10,-10); glVertex3f(-10,10,-10); glEnd();   /* damage flash */
    glDisable(GL_BLEND); glEnable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,640,480,0,-1,1); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glColor3f(1,1,1); glBegin(GL_QUADS); glTexCoord2f(0,0); glVertex2f(0,400); glTexCoord2f(1,0); glVertex2f(640,400); glTexCoord2f(1,1); glVertex2f(640,480); glTexCoord2f(0,1); glVertex2f(0,480); glEnd();   /* HUD */
    wglSwapBuffers((HDC)1);
    CHECK(g_nTris==3,"scene (1) + HUD (2) drawn, no flash layer (%d)",g_nTris);
    CHECK(g_tris[0].modulate==1 && fabs(g_tris[0].mr-255)<0.5f && fabs(g_tris[0].mg-127.5f)<0.5f && fabs(g_tris[0].mb-127.5f)<0.5f,
          "scene tinted red: modulate on, colour 255/127/127 (got %d, %.1f/%.1f/%.1f)",g_tris[0].modulate,g_tris[0].mr,g_tris[0].mg,g_tris[0].mb);
    CHECK(g_tris[1].modulate==0 && fabs(g_tris[1].mg-255)<0.5f,"HUD drawn after the flash: untouched (modulate %d, g %.1f)",g_tris[1].modulate,g_tris[1].mg);
    CHECK(G.stTints==1,"one tint counted");
    /* next frame without a flash: no tint */
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-4,4,-3,3,4,4096); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glEnable(GL_DEPTH_TEST);
    reset_capture(); tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1);
    CHECK(g_nTris==1 && g_tris[0].modulate==0 && fabs(g_tris[0].mg-255)<0.5f,"the next frame is not tinted");
    g_nobufferPresent=1; }
  printf("TEST 42: flash tint strength scales GLQuake's alpha\n");
  { g_nobufferPresent=0; new_context(640,480); G.lightEnabled=FALSE; /* flash on by default, strength 3 */
    glDisable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); reset_capture(); glColor3f(1,1,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1,0,0,0.2f); glBegin(GL_QUADS); glVertex3f(10,10,-10); glVertex3f(10,-10,-10); glVertex3f(-10,-10,-10); glVertex3f(-10,10,-10); glEnd(); glDisable(GL_BLEND);
    wglSwapBuffers((HDC)1);
    /* alpha 0.2 x 3 = 0.6: green and blue scaled by 0.4 */
    CHECK(g_nTris==1 && fabs(g_tris[0].mg-102.0f)<0.6f && fabs(g_tris[0].mr-255.0f)<0.6f,"strength 3: green 255 x 0.4 = 102 (got %.1f)",g_tris[0].mg);
    g_nobufferPresent=1; }
  printf("TEST 43: the underwater / slime / lava colour is split from the flashes and kept at GLQuake's own strength\n");
  { static float water[4]={130,80,50,128}, slime[4]={0,25,5,150}, lava[4]={255,80,0,150};
    static float dmg[3][3]={{255,0,0},{220,50,50},{200,100,100}}, bonus[3]={215,186,69}, pw[4][4]={{0,0,255,30},{0,255,0,20},{100,100,100,100},{255,255,0,30}};
    float sh[4][4], bl[4], f[3], e[3]; int w, k, j, bad, miss; unsigned seed=12345;
    remove("MINIMSI.FLASH"); new_context(640,480); G.lightEnabled=FALSE;
    CHECK(fabs(G.tintGain-3.0f)<1e-6 && fabs(G.waterGain-1.0f)<1e-6,"defaults: flashes x3, underwater x1");
    /* in water, nothing else: GLQuake's own strength, not x3 */
    memcpy(sh[0],water,sizeof water); calc_blend(1,sh,bl); tint_of(bl,f,&w);
    for(j=0;j<3;j++) e[j]=(1-128/255.0f)+(128/255.0f)*water[j]/255.0f;
    CHECK(w==1 && fabs(f[0]-e[0])<0.003f && fabs(f[1]-e[1])<0.003f && fabs(f[2]-e[2])<0.003f,
          "water alone: x1 tint %.3f %.3f %.3f (expected %.3f %.3f %.3f)",f[0],f[1],f[2],e[0],e[1],e[2]);
    memcpy(sh[0],slime,sizeof slime); calc_blend(1,sh,bl); tint_of(bl,f,&w); CHECK(w==1 && fabs(f[0]-(1-150/255.0f))<0.003f,"slime recognised (r %.3f)",f[0]);
    memcpy(sh[0],lava,sizeof lava); calc_blend(1,sh,bl); tint_of(bl,f,&w); CHECK(w==1 && fabs(f[0]-1.0f)<0.003f && fabs(f[2]-(1-150/255.0f))<0.003f,"lava recognised");
    /* water + damage: the damage part still gets x3 */
    memcpy(sh[0],water,sizeof water); calc_blend(1,sh,bl); tint_of(bl,f,&w); sh[1][0]=255; sh[1][1]=0; sh[1][2]=0; sh[1][3]=40; calc_blend(2,sh,bl); tint_of(bl,f,&w);
    { float ad=3*40/255.0f, aw=128/255.0f; e[0]=((1-aw)+aw*130/255.0f)*1.0f; e[1]=((1-aw)+aw*80/255.0f)*(1-ad); e[2]=((1-aw)+aw*50/255.0f)*(1-ad);
      CHECK(w==1 && fabs(f[0]-e[0])<0.004f && fabs(f[1]-e[1])<0.004f && fabs(f[2]-e[2])<0.004f,"water + damage: water x1, damage x3 (%.3f %.3f %.3f vs %.3f %.3f %.3f)",f[0],f[1],f[2],e[0],e[1],e[2]); }
    /* random mixes: with a contents colour it is always found and the rest is right; without one it is never "found" */
    bad=0; miss=0;
    for(k=0;k<20000;k++){ int n=0, hasC=(k&1), c=(k>>1)%3, wantN; float ref[4][4]; int rn=0;
      if(hasC){ memcpy(sh[n++], c==0?water:c==1?slime:lava, sizeof water); }
      if(urand(&seed)<0.7f){ int d=(int)(urand(&seed)*2.99f); sh[n][0]=dmg[d][0]; sh[n][1]=dmg[d][1]; sh[n][2]=dmg[d][2]; sh[n][3]=1+urand(&seed)*149; memcpy(ref[rn++],sh[n],sizeof sh[n]); n++; }
      if(urand(&seed)<0.5f){ sh[n][0]=bonus[0]; sh[n][1]=bonus[1]; sh[n][2]=bonus[2]; sh[n][3]=1+urand(&seed)*149; memcpy(ref[rn++],sh[n],sizeof sh[n]); n++; }
      if(urand(&seed)<0.4f){ int q=(int)(urand(&seed)*3.99f); memcpy(sh[n],pw[q],sizeof pw[q]); memcpy(ref[rn++],sh[n],sizeof sh[n]); n++; }
      if(n==0) continue;
      if(hasC){ float pure[4]; calc_blend(1,sh,pure); G.contentsLock=-1; tint_of(pure,e,&w); }   /* in the water a frame before */
      else { G.contentsLock=-1; G.lastBlend[3]=-1; }
      calc_blend(n,sh,bl); tint_of(bl,f,&w);
      if(hasC){ float rb[4], ce[3], fe[3]; const float *C= c==0?water:c==1?slime:lava; float ac=C[3]/255.0f;
        if(!w){ miss++; continue; }
        if(rn){ calc_blend(rn,ref,rb); } else { rb[0]=rb[1]=rb[2]=rb[3]=0; }
        for(j=0;j<3;j++){ float ar=rb[3]*3; if(ar>1) ar=1; fe[j]=(1-ar)+ar*rb[j]; ce[j]=(1-ac)+ac*C[j]/255.0f; if(fabs(f[j]-fe[j]*ce[j])>0.01f) { bad++; if(bad<6) printf("   split c%d n%d bl %.3f %.3f %.3f %.3f got %.3f %.3f %.3f want %.3f %.3f %.3f\n",c,n,bl[0],bl[1],bl[2],bl[3],f[0],f[1],f[2],fe[0]*ce[0],fe[1]*ce[1],fe[2]*ce[2]); break; } }
      } else if(w){ bad++; if(bad<12) printf("   false n%d bl %.3f %.3f %.3f %.3f\n",n,bl[0],bl[1],bl[2],bl[3]); }
      wantN=n; (void)wantN; }
    CHECK(miss==0,"once in the water, its colour is always found under any mix of flashes (%d missed)",miss);
    CHECK(bad==0,"no false finds and every split right (%d wrong of 20000)",bad);
    /* not yet locked on: only a near-exact match counts */
    G.contentsLock=-1; memcpy(sh[0],water,sizeof water); memcpy(sh[1],pw[0],sizeof pw[0]); calc_blend(2,sh,bl); tint_of(bl,f,&w);
    CHECK(w==0,"jumping into water with the quad on: first frame treated as all flash");
    tint_of(bl,f,&w); CHECK(w==1 && G.contentsLock==0,"found on the next frame, as the colour has not changed");
    G.contentsLock=-1; G.lastBlend[3]=0; memcpy(sh[1],pw[2],sizeof pw[2]); calc_blend(2,sh,bl); tint_of(bl,f,&w); tint_of(bl,f,&w);
    CHECK(w==1,"in water with the ring of shadows: found too");
    G.contentsLock=-1; G.lastBlend[3]=0; sh[1][0]=255; sh[1][1]=0; sh[1][2]=0; sh[1][3]=100; calc_blend(2,sh,bl); tint_of(bl,f,&w);
    CHECK(w==0 && G.contentsLock==-1,"jumping into water while badly hurt: treated as all flash at first");
    sh[1][3]=0; calc_blend(2,sh,bl); tint_of(bl,f,&w); CHECK(w==1 && G.contentsLock==0,"found once the damage flash fades");
    sh[1][3]=100; calc_blend(2,sh,bl); tint_of(bl,f,&w); CHECK(w==1,"and kept under the next damage flash");
    /* a frame with no flash at all (out of the water): the lock goes */
    G.lightEnabled=FALSE; G.buffered=TRUE; wglSwapBuffers((HDC)1);   /* ends the frame the flashes above were in */
    CHECK(G.contentsLock==0,"kept while flashes keep coming");
    tri(-1,-1,-8,1,-1,-8,0,1,-8); wglSwapBuffers((HDC)1); G.buffered=FALSE;
    CHECK(G.contentsLock==-1,"a frame without any flash forgets the water");
    /* the second number in MINIMSI.FLASH */
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("3 0\r\n",ff); fclose(ff);} }
    new_context(640,480); CHECK(G.flashOn && fabs(G.tintGain-3)<1e-6 && G.waterGain==0.0f,"\"3 0\": flashes x3, no underwater colour");
    memcpy(sh[0],water,sizeof water); calc_blend(1,sh,bl); tint_of(bl,f,&w); CHECK(w==1 && f[0]==1.0f && f[1]==1.0f && f[2]==1.0f,"so being in water alone tints nothing");
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("2.5, 1.5",ff); fclose(ff);} }
    new_context(640,480); CHECK(fabs(G.tintGain-2.5f)<1e-6 && fabs(G.waterGain-1.5f)<1e-6,"\"2.5, 1.5\" read (%.2f %.2f)",G.tintGain,G.waterGain);
    { FILE *ff=fopen("MINIMSI.FLASH","w"); if(ff){ fputs("4",ff); fclose(ff);} }
    new_context(640,480); CHECK(fabs(G.tintGain-4)<1e-6 && fabs(G.waterGain-1)<1e-6,"one number: underwater stays x1");
    remove("MINIMSI.FLASH");
    /* end to end through GL calls: in water, the scene is tinted at x1 */
    g_nobufferPresent=0; new_context(640,480); G.lightEnabled=FALSE; glDisable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); reset_capture();
    glColor3f(1,1,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    memcpy(sh[0],water,sizeof water); calc_blend(1,sh,bl); glColor4f(bl[0],bl[1],bl[2],bl[3]);
    glBegin(GL_QUADS); glVertex3f(10,10,-10); glVertex3f(10,-10,-10); glVertex3f(-10,-10,-10); glVertex3f(-10,10,-10); glEnd(); glDisable(GL_BLEND);
    wglSwapBuffers((HDC)1);
    CHECK(g_nTris==1 && fabs(g_tris[0].mr-255*0.754f)<1.5f && fabs(g_tris[0].mb-255*0.596f)<1.5f,"scene in water: %.0f %.0f %.0f",g_tris[0].mr,g_tris[0].mg,g_tris[0].mb);
    g_nobufferPresent=1; }
  printf("TEST 44: colours are limited to 0..1 as in GL (torches: over 1 used to overflow to black on the card)\n");
  { new_context(640,480);
    glColor3f(1.8f,1.8f,1.8f); CHECK(G.curR==1&&G.curG==1&&G.curB==1&&G.curA==1,"grey 1.8 -> 1");
    glColor3f(1.5f,0.25f,-0.5f); CHECK(G.curR==1&&G.curG==0.25f&&G.curB==0,"mixed: %.2f %.2f %.2f",G.curR,G.curG,G.curB);
    glColor4f(0.5f,2,1,3); CHECK(G.curR==0.5f&&G.curG==1&&G.curB==1&&G.curA==1,"4f"); { float q[4]={-0.0f,9,0.75f,-1}; glColor4fv(q); CHECK(G.curR==0&&G.curG==1&&G.curB==0.75f&&G.curA==0,"4fv"); }
    { unsigned char q[4]={0,128,255,64}; int bad=0; glColor4ubv(q); CHECK(fabs(G.curG-128/255.0f)<1e-6&&G.curB==1&&fabs(G.curA-64/255.0f)<1e-6,"4ubv");
      for(i=0;i<256;i++){ q[0]=(unsigned char)i; glColor3ubv(q); if(fabs(G.curR-i/255.0f)>1e-6) bad++; } CHECK(!bad,"3ubv table"); }
    reset_capture(); glEnable(GL_DEPTH_TEST); glBegin(GL_TRIANGLES); glColor3f(2.5f,2.5f,2.5f); glVertex3f(-1,-1,-8); glVertex3f(1,-1,-8); glVertex3f(0,1,-8); glEnd(); CHECK(g_nTris==1&&g_v0[0][0].mr==255.0f,"MSI never gets more than 255 (%.1f)",g_v0[0][0].mr); }
  printf("TEST 45: opaque black next to see-through texels, and textures under 8 texels\n");
  { unsigned char px[16*16*4]; WORD *w=(WORD*)g_lastTexels; int bad=0; new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST);
    for(i=0;i<256;i++){ px[i*4]=px[i*4+1]=px[i*4+2]=0; px[i*4+3]=(i&1)?0:255; }
    glBindTexture(GL_TEXTURE_2D,5); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,px); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    for(i=0;i<256;i++) if((i&1)? w[i]!=0 : (w[i]==0||w[i]>1)) bad++; CHECK(!bad&&g_lastP.msiTexture.Transparency,"black stays solid, holes stay holes (%d wrong)",bad);
    for(i=0;i<256;i++) px[i*4+3]=255; glBindTexture(GL_TEXTURE_2D,6); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,px); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(w[0]==0&&!g_lastP.msiTexture.Transparency,"no holes in the texture: true black");
    for(i=0;i<8;i++){ px[i*4]=(unsigned char)(i*32); px[i*4+1]=255; px[i*4+2]=0; }
    glBindTexture(GL_TEXTURE_2D,7); glTexImage2D(GL_TEXTURE_2D,0,4,4,2,0,GL_RGBA,GL_UNSIGNED_BYTE,px); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_lastP.msiTexture.Width==8&&g_lastP.msiTexture.Height==8,"4x2 sent as 8x8 (%ldx%ld)",(long)g_lastP.msiTexture.Width,(long)g_lastP.msiTexture.Height);
    bad=0; for(k=0;k<8;k++) for(i=0;i<8;i++) if((w[k*8+i]>>11)!=((((k/4)*4+i/2)*32)>>3)) bad++; CHECK(!bad,"each texel repeated in place (%d wrong)",bad); }
  printf("TEST 46: lighting read just inside the corners, with a centre point where the middle differs\n");
  { static unsigned char lm[128*128]; static unsigned char tx[16*16*4]; int x,y,n1; g_asShipped=1; memset(tx,255,sizeof tx);
    for(y=0;y<128;y++) for(x=0;x<128;x++) lm[y*128+x]=(unsigned char)(255-((x>=1&&x<=15&&y>=1&&y<=15)?200:20));   /* bright inside, dark outermost texel */
    #define T46(detail) new_context(640,480); G.lightDetail=detail; glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); \
      glBindTexture(GL_TEXTURE_2D,1); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,tx); glBindTexture(GL_TEXTURE_2D,9); glTexImage2D(GL_TEXTURE_2D,0,1,128,128,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,lm); \
      { static const float q[4][2]={{-2,-2},{-2,2},{2,2},{2,-2}}; int j; glBindTexture(GL_TEXTURE_2D,1); glColor3f(1,1,1); glBegin(GL_POLYGON); for(j=0;j<4;j++){ glTexCoord2f(q[j][0],q[j][1]); glVertex3f(q[j][0],q[j][1],-8); } glEnd(); \
        glEnable(GL_BLEND); glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_COLOR); glBindTexture(GL_TEXTURE_2D,9); glBegin(GL_POLYGON); for(j=0;j<4;j++){ glTexCoord2f((8.5f+q[j][0]*4)/128,(8.5f+q[j][1]*4)/128); glVertex3f(q[j][0],q[j][1],-8); } glEnd(); glDisable(GL_BLEND); } reset_capture(); wglSwapBuffers((HDC)1);
    T46(0) CHECK(g_nTris==2&&fabs(g_v0[0][0].mr-20)<1.5,"detail 0: dark corner texel used (%.0f, %d tris)",g_v0[0][0].mr,g_nTris);
    T46(1) CHECK(g_nTris==2&&fabs(g_v0[0][0].mr-200)<1.5,"detail 1: read a texel further in, no extra triangles (%.0f, %d tris)",g_v0[0][0].mr,g_nTris);
    T46(2) n1=g_nTris; CHECK(n1==4,"detail 2: fan of 4 around the centre (%d)",n1);
    CHECK(fabs(g_v0[0][0].mr-200)<1.5&&fabs(g_v0[0][0].x-320)<0.6&&fabs(g_v0[0][0].y-240)<0.6,"centre vertex: %.0f at %.1f,%.1f",g_v0[0][0].mr,g_v0[0][0].x,g_v0[0][0].y);
    CHECK(fabs(g_v0[0][0].u)<1e-4&&fabs(g_v0[0][0].v)<1e-4,"with the texture position of the middle");
    memset(lm,255-150,sizeof lm); T46(2) CHECK(g_nTris==2&&fabs(g_v0[0][0].mr-150)<1.5,"evenly lit: no centre point (%d tris)",g_nTris);
    { FILE *ff=fopen("MINIMSI.LIGHT","w"); if(ff){ fputs("1\r\n",ff); fclose(ff);} } new_context(640,480); CHECK(G.lightDetail==1,"MINIMSI.LIGHT holding 1"); remove("MINIMSI.LIGHT"); new_context(640,480); CHECK(G.lightDetail==2,"default 2");
    /* sampling against a plain bilinear lookup */
    { gltexture_t t; unsigned seed=7; float worst=0; for(i=0;i<128*128;i++) lm[i]=(unsigned char)(urand(&seed)*255); memset(&t,0,sizeof t); t.lum=lm; t.width=t.height=128;
      for(i=0;i<20000;i++){ float u=urand(&seed)*1.02f-0.01f,v=urand(&seed)*1.02f-0.01f; double X=u*128-0.5,Y=v*128-0.5,fx,fy,e,g; int x0,y0,x1,y1; if(X<0)X=0;if(X>127)X=127;if(Y<0)Y=0;if(Y>127)Y=127; x0=(int)X;y0=(int)Y;x1=x0<127?x0+1:x0;y1=y0<127?y0+1:y0;fx=X-x0;fy=Y-y0;
        e=((255-lm[y0*128+x0])*(1-fx)+(255-lm[y0*128+x1])*fx)*(1-fy)+((255-lm[y1*128+x0])*(1-fx)+(255-lm[y1*128+x1])*fx)*fy; g=SampleLight(&t,u,v)*255; if(fabs(e-g)>worst) worst=(float)fabs(e-g); }
      CHECK(worst<2.5f,"SampleLight within %.2f of an exact lookup, on random noise",worst); }
    g_asShipped=0; }
  printf("TEST 47: world drawn nearest first within a texture, nearer textures first, blended last, texture changes unchanged\n");
  { static unsigned char tx[16*16*4]; int s0,s1; float z[8]; memset(tx,255,sizeof tx);
    #define T47(on) g_asShipped=1; new_context(640,480); g_asShipped=0; G.sortWorld=on; G.lightDetail=0; glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); for(i=1;i<=3;i++){ glBindTexture(GL_TEXTURE_2D,i); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,tx); } \
      { static const float d[7][3]={{1,40,0},{1,30,0},{1,20,0},{3,25,1},{2,12,0},{2,10,0},{2,8,0}}; int j; reset_capture(); G.buffered=TRUE; for(j=0;j<7;j++){ float q=d[j][1]; glBindTexture(GL_TEXTURE_2D,(int)d[j][0]); if(d[j][2]) glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glBegin(GL_POLYGON); glVertex3f(-1,-1,-q); glVertex3f(-1,1,-q); glVertex3f(1,1,-q); glEnd(); glDisable(GL_BLEND); } wglSwapBuffers((HDC)1); G.buffered=FALSE; } for(i=0;i<7;i++) z[i]=1.0f/g_v0[i][0].invW;
    T47(0) s0=g_nSetParams; CHECK(g_nTris==7&&fabs(z[0]-40)<0.1&&fabs(z[6]-8)<0.1,"off: as GLQuake sent them");
    T47(1) s1=g_nSetParams; CHECK(g_nTris==7&&fabs(z[0]-8)<0.1&&fabs(z[1]-10)<0.1&&fabs(z[2]-12)<0.1&&fabs(z[3]-20)<0.1&&fabs(z[4]-30)<0.1&&fabs(z[5]-40)<0.1&&fabs(z[6]-25)<0.1,"on: %.0f %.0f %.0f %.0f %.0f %.0f, blended %.0f",z[0],z[1],z[2],z[3],z[4],z[5],z[6]);
    CHECK(s1<=s0,"no more state sends than before (%d, was %d)",s1,s0); }
  printf("TEST 48: 8-bit textures - same colours through a shared palette, half the memory\n");
  { static unsigned char a[16*16*4],b[16*16*4],big[32*32*4]; int bad=0; g_asShipped=1; new_context(640,480); g_asShipped=0; CHECK(G.tex8&&G.sortWorld&&G.lightDetail==2,"on without any file, with the draw order and full lighting"); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST);
    for(i=0;i<256;i++){ a[i*4]=(unsigned char)((i&7)*30); a[i*4+1]=(unsigned char)((i>>3&3)*60); a[i*4+2]=(unsigned char)((i>>5)*30); a[i*4+3]=(i%5)?255:0; b[i*4]=(unsigned char)(255-(i&3)*8); b[i*4+1]=0; b[i*4+2]=9; b[i*4+3]=255; }
    glBindTexture(GL_TEXTURE_2D,1); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,a); glBindTexture(GL_TEXTURE_2D,2); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,b);
    g_nLut=0; glBindTexture(GL_TEXTURE_2D,1); tri(-1,-1,-8,1,-1,-8,0,1,-8);
    CHECK(g_lastP.msiTexture.Planes==8&&g_lastP.msiTexture.CacheOffset>=512&&g_lastP.msiTexture.msiLUT.CacheOffset==0&&g_nLut==1,"8-bit, behind the palette at offset 0, palette sent");
    for(i=0;i<256;i++){ WORD c=(WORD)(((a[i*4]>>3)<<11)|((a[i*4+1]>>2)<<5)|(a[i*4+2]>>3)); if(a[i*4+3]==0){ if(g_lastTexels[i]!=0) bad++; } else if(g_lastTexels[i]==0||(g_lastLut[g_lastTexels[i]]!=c&&!(c==0&&g_lastLut[g_lastTexels[i]]==1))) bad++; } CHECK(!bad,"every texel gives its own colour back (%d wrong)",bad);
    CHECK(g_lastP.msiTexture.Transparency&&g_lastP.msiTexture.KeyingColor==0&&g_lastP.msiTexture.KeyingColorMask==0xFF,"index 0 is the see-through one");
    glBindTexture(GL_TEXTURE_2D,2); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nLut==1&&g_lastP.msiTexture.pMem!=NULL&&G.textures[2].cacheOffset-G.textures[1].cacheOffset==256,"second texture: palette not sent again, 256 bytes used");
    for(i=0;i<1024;i++){ big[i*4]=(unsigned char)(i<<3); big[i*4+1]=(unsigned char)((i>>5)<<2); big[i*4+2]=0; big[i*4+3]=255; }
    glBindTexture(GL_TEXTURE_2D,3); glTexImage2D(GL_TEXTURE_2D,0,4,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,big); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_lastP.msiTexture.Planes==16&&g_lastP.msiTexture.KeyingColorMask==0xFFFF,"too many colours: that texture stays 16-bit");
    { WNDPROC wp=g_lastProc; HWND w=(HWND)7; g_nLut=0; wp(w,WM_SIZE,SIZE_MINIMIZED,0); wp(w,WM_SIZE,SIZE_MAXIMIZED,0); glBindTexture(GL_TEXTURE_2D,1); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nLut==1&&g_lastP.msiTexture.pMem!=NULL,"after Alt-Tab palette and texture are sent again"); }
  }
  printf("TEST 49: unknown option files change nothing\n");
  { g_options="TEX8 TRIPLE NOSORT"; g_asShipped=1; new_context(640,480); g_asShipped=0; g_options=NULL; CHECK(G.tex8&&G.sortWorld&&G.lightDetail==2&&g_initCalls==1,"same as with no files"); }
  printf("TEST 52: Matrox's splash screen: once, after msiInit and before anything is drawn; MINIMSI.NOSPLASH; failure is harmless\n");
  { g_nSplash=0; new_context(640,480); CHECK(g_nSplash==1&&g_splashAfterInit==1&&g_splashStarts==0,"shown once, first (%d, %d, %d)",g_nSplash,g_splashAfterInit,g_splashStarts);
    CHECK(G.palDirty,"the palette is sent afterwards"); wglSwapBuffers((HDC)1); wglSwapBuffers((HDC)1); CHECK(g_nSplash==1,"not again while playing");
    g_nSplash=0; g_options="NOSPLASH"; new_context(640,480); g_options=NULL; CHECK(g_nSplash==0&&G.msiReady,"off with the file");
    for(i=0;i<2;i++){ g_splashResult=i?-1:0; new_context(640,480); CHECK(G.msiReady&&G.fakeContext!=NULL,"returned %d: the game still starts",g_splashResult); } g_splashResult=1;
    g_nSplash=0; memset(&G,0,sizeof G); g_initFail=1; wglCreateContext((HDC)1); g_initFail=0; CHECK(g_nSplash==0,"card did not start: no splash"); }
  printf("TEST 53: mouse pointer hidden from before the splash to the first frame, then put back exactly\n");
  { static const int start[3]={0,-1,2}; for(i=0;i<3;i++){ wglDeleteContext((HGLRC)1); g_cursor=start[i]; new_context(640,480); CHECK(g_cursorAtSplash<0&&g_cursor<0,"count %d: hidden (%d, %d)",start[i],g_cursorAtSplash,g_cursor);
      wglSwapBuffers((HDC)1); CHECK(g_cursor==start[i],"count %d: back to it after the first frame (%d)",start[i],g_cursor); wglSwapBuffers((HDC)1); wglDeleteContext((HGLRC)1); CHECK(g_cursor==start[i],"and once only (%d)",g_cursor); }
    g_cursor=0; new_context(640,480); wglDeleteContext((HGLRC)1); CHECK(g_cursor==0,"stopped before the first frame: put back");
    memset(&G,0,sizeof G); g_initFail=1; wglCreateContext((HDC)1); g_initFail=0; CHECK(g_cursor==0,"card did not start: put back for the error box");
    g_options="NOSPLASH"; new_context(640,480); g_options=NULL; CHECK(g_cursor==0,"no splash: pointer left alone"); }
  printf("TEST 50: unchanged state is not looked at twice; changed state always is\n");
  { static unsigned char tx[16*16*4]; int s; memset(tx,200,sizeof tx); new_context(640,480); glEnable(GL_TEXTURE_2D); glEnable(GL_DEPTH_TEST); for(i=1;i<=2;i++){ glBindTexture(GL_TEXTURE_2D,i); glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,tx); }
    glBindTexture(GL_TEXTURE_2D,1); tri(-1,-1,-8,1,-1,-8,0,1,-8); s=g_nSetParams; for(i=0;i<5;i++) tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s,"same state: nothing sent");
    glDepthFunc(GL_ALWAYS); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+1,"depth function"); glDisable(GL_DEPTH_TEST); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+2,"depth test"); glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+3,"texture mode");
    glDisable(GL_TEXTURE_2D); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+4&&!g_lastTexEnable,"texturing off"); glEnable(GL_TEXTURE_2D); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+5&&g_lastTexEnable,"and on");
    glBindTexture(GL_TEXTURE_2D,2); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_lastP.msiTexture.pMem!=NULL,"other texture"); s=g_nSetParams; glTexImage2D(GL_TEXTURE_2D,0,4,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,tx); tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+1&&g_lastP.msiTexture.pMem!=NULL,"changed texels are sent");
    wglSwapBuffers((HDC)1); s=g_nSetParams; tri(-1,-1,-8,1,-1,-8,0,1,-8); CHECK(g_nSetParams==s+1,"new frame: state sent afresh"); }
  printf("TEST 51: entity matrices (translate, scale, rotate by 0) match the full multiplication\n");
  { mat4_t m,a,b; unsigned seed=3; int bad=0; for(k=0;k<500;k++){ float x=urand(&seed)*200-100,y=urand(&seed)*200-100,z=urand(&seed)*200-100; for(i=0;i<16;i++) m.m[i]=urand(&seed)*4-2; a=b=m; mat4_translate(&a,x,y,z); { mat4_t t; mat4_identity(&t); t.m[12]=x;t.m[13]=y;t.m[14]=z; mat4_mul(&b,&t,&b); } for(i=0;i<16;i++) if(fabs(a.m[i]-b.m[i])>1e-3) bad++;
      a=b=m; mat4_scale(&a,x,y,z); { mat4_t t; mat4_identity(&t); t.m[0]=x;t.m[5]=y;t.m[10]=z; mat4_mul(&b,&t,&b); } for(i=0;i<16;i++) if(fabs(a.m[i]-b.m[i])>1e-3) bad++; a=m; mat4_rotate(&a,0,0,0,1); if(memcmp(&a,&m,sizeof m)) bad++; } CHECK(!bad,"%d wrong",bad); }
  printf("\n%d checks, %d failed\n",checks,fails);
  return fails?1:0;
}
