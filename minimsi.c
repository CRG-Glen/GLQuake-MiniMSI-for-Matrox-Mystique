/****************************************************************************
 *
 *  MiniMSI  --  a "MiniGL"-style opengl32.dll replacement that translates
 *               the OpenGL calls GLQuake makes into Matrox Simple Interface
 *               (MSI) calls, so GLQuake can be hardware accelerated on a
 *               Matrox Mystique (MGA-1064SG / MGA-1164SG).
 *
 *  Build target: Win32, Windows 95/98, linked against MSI95.LIB (from the
 *  official MSISDK) instead of a real OpenGL ICD. The resulting DLL is
 *  renamed opengl32.dll and placed in the GLQuake game directory, exactly
 *  the way 3dfx's original MiniGL was distributed.
 *
 *  Tested on a real Mystique (Pentium 100 and 200). See README.md for the
 *  install notes, the option files and how it all works. The code is C89:
 *  Open Watcom rejects declarations after statements.
 *
 ****************************************************************************/

#include <windows.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "msi95.h"          /* from the official MSISDK, MSI95/msi95.h    */

/* ------------------------------------------------------------------------
 * Minimal OpenGL type / constant defines.
 *
 * We don't #include <GL/gl.h> - we ARE opengl32.dll, and pulling in the
 * real header would just redeclare the functions we're defining below.
 * These enum values are the standard, ABI-fixed OpenGL 1.1 values that
 * GLQuake's compiled .exe already expects; they're not something we get
 * to choose.
 * ------------------------------------------------------------------------ */
typedef unsigned int   GLenum;
typedef unsigned char  GLboolean;
typedef int             GLint;
typedef unsigned int   GLuint;
typedef int             GLsizei;
typedef float           GLfloat;
typedef double           GLclampd;
typedef unsigned char   GLubyte;
typedef void            GLvoid;

#define GL_FALSE 0
#define GL_TRUE  1

#define GL_POINTS           0x0000
#define GL_LINES            0x0001
#define GL_TRIANGLES        0x0004
#define GL_TRIANGLE_STRIP   0x0005
#define GL_TRIANGLE_FAN     0x0006
#define GL_QUADS            0x0007
#define GL_POLYGON          0x0009

#define GL_NEVER    0x0200
#define GL_LESS     0x0201
#define GL_EQUAL    0x0202
#define GL_LEQUAL   0x0203
#define GL_GREATER  0x0204
#define GL_NOTEQUAL 0x0205
#define GL_GEQUAL   0x0206
#define GL_ALWAYS   0x0207

#define GL_ZERO 0
#define GL_ONE  1
#define GL_SRC_COLOR           0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_DST_COLOR           0x0306
#define GL_SRC_ALPHA           0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303

#define GL_FRONT          0x0404
#define GL_BACK           0x0405
#define GL_FRONT_AND_BACK 0x0408

#define GL_CULL_FACE   0x0B44
#define GL_DEPTH_TEST  0x0B71
#define GL_BLEND       0x0BE2
#define GL_ALPHA_TEST  0x0BC0
#define GL_TEXTURE_2D  0x0DE1
#define GL_FOG         0x0B60

#define GL_FLAT   0x1D00
#define GL_SMOOTH 0x1D01

#define GL_MODELVIEW  0x1700
#define GL_PROJECTION 0x1701
#define GL_TEXTURE    0x1702

/* Distinct from the matrix-MODE constants above - these are the
   glGetFloatv/glGetIntegerv query names for reading a matrix back. */
#define GL_MODELVIEW_MATRIX  0x0BA6
#define GL_PROJECTION_MATRIX 0x0BA7

#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100

#define GL_RGB            0x1907
#define GL_RGBA           0x1908
#define GL_LUMINANCE      0x1909
#define GL_LUMINANCE_ALPHA 0x190A
#define GL_ALPHA          0x1906
#define GL_INTENSITY      0x8049
#define GL_UNSIGNED_BYTE  0x1401

#define GL_MODULATE 0x2100
#define GL_DECAL    0x2101
#define GL_REPLACE  0x1E01
#define GL_TEXTURE_ENV      0x2300
#define GL_TEXTURE_ENV_MODE 0x2200

#define GL_NEAREST 0x2600
#define GL_LINEAR  0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S     0x2802
#define GL_TEXTURE_WRAP_T     0x2803
#define GL_REPEAT 0x2901
#define GL_CLAMP  0x2900

#define GL_FILL 0x1B02
#define GL_LINE 0x1B01

#define GL_VENDOR     0x1F00
#define GL_RENDERER   0x1F01
#define GL_VERSION    0x1F02
#define GL_EXTENSIONS 0x1F03

#define GL_NO_ERROR 0

/* msiRenderTriangle's Opacity argument is documented as a 0-100 PERCENTAGE,
   not a 0-255 byte - see the comment at its call site in EmitTriangle. */
#define MSI_OPACITY_OPAQUE 100

/* ------------------------------------------------------------------------
 * 4x4 matrix helpers (column-major, standard GL convention).
 * ------------------------------------------------------------------------ */
typedef struct { float m[16]; } mat4_t;

static void mat4_identity(mat4_t *r)
{
    memset(r->m, 0, sizeof(r->m));
    r->m[0] = r->m[5] = r->m[10] = r->m[15] = 1.0f;
}

static void mat4_mul(const mat4_t *a, const mat4_t *b, mat4_t *out)
{
    mat4_t t;
    int col, row, k;
    for (col = 0; col < 4; col++) {
        for (row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (k = 0; k < 4; k++)
                sum += a->m[k * 4 + row] * b->m[col * 4 + k];
            t.m[col * 4 + row] = sum;
        }
    }
    *out = t;
}

/* Translate, scale and rotate-by-nothing only touch part of the matrix (or
   none of it); GLQuake uses all of them for every entity it draws. */
static void mat4_translate(mat4_t *m, float x, float y, float z)
{
    int i;
    for (i = 0; i < 4; i++)
        m->m[12 + i] = m->m[i] * x + m->m[4 + i] * y + m->m[8 + i] * z + m->m[12 + i];
}

static void mat4_scale(mat4_t *m, float x, float y, float z)
{
    int i;
    for (i = 0; i < 4; i++) { m->m[i] *= x; m->m[4 + i] *= y; m->m[8 + i] *= z; }
}

static void mat4_rotate(mat4_t *m, float deg, float x, float y, float z)
{
    float rad, c, s, len;
    mat4_t t;
    if (deg == 0.0f) return;
    rad = deg * (float)(3.14159265358979323846 / 180.0);
    c = (float)cos(rad); s = (float)sin(rad);
    len = (float)sqrt(x * x + y * y + z * z);
    if (len < 1e-8f) return;
    x /= len; y /= len; z /= len;
    mat4_identity(&t);
    t.m[0]  = x * x * (1 - c) + c;
    t.m[1]  = y * x * (1 - c) + z * s;
    t.m[2]  = x * z * (1 - c) - y * s;
    t.m[4]  = x * y * (1 - c) - z * s;
    t.m[5]  = y * y * (1 - c) + c;
    t.m[6]  = y * z * (1 - c) + x * s;
    t.m[8]  = x * z * (1 - c) + y * s;
    t.m[9]  = y * z * (1 - c) - x * s;
    t.m[10] = z * z * (1 - c) + c;
    mat4_mul(m, &t, m);
}

static void mat4_frustum(mat4_t *m, float l, float r, float b, float t, float n, float f)
{
    mat4_identity(m);
    m->m[0]  = (2 * n) / (r - l);
    m->m[5]  = (2 * n) / (t - b);
    m->m[8]  = (r + l) / (r - l);
    m->m[9]  = (t + b) / (t - b);
    m->m[10] = -(f + n) / (f - n);
    m->m[11] = -1.0f;
    m->m[14] = -(2 * f * n) / (f - n);
    m->m[15] = 0.0f;
}

static void mat4_ortho(mat4_t *m, float l, float r, float b, float t, float n, float f)
{
    mat4_identity(m);
    m->m[0]  = 2.0f / (r - l);
    m->m[5]  = 2.0f / (t - b);
    m->m[10] = -2.0f / (f - n);
    m->m[12] = -(r + l) / (r - l);
    m->m[13] = -(t + b) / (t - b);
    m->m[14] = -(f + n) / (f - n);
}

/* transform a point by a 4x4 matrix -> homogeneous clip coords */
static void mat4_transform(const mat4_t *m, float x, float y, float z,
                            float *ox, float *oy, float *oz, float *ow)
{
    *ox = m->m[0]*x + m->m[4]*y + m->m[8]*z  + m->m[12];
    *oy = m->m[1]*x + m->m[5]*y + m->m[9]*z  + m->m[13];
    *oz = m->m[2]*x + m->m[6]*y + m->m[10]*z + m->m[14];
    *ow = m->m[3]*x + m->m[7]*y + m->m[11]*z + m->m[15];
}

/* ------------------------------------------------------------------------
 * Global renderer state
 * ------------------------------------------------------------------------ */

#define MAX_MATRIX_STACK   32
#define MAX_IMM_VERTS     8192   /* one glBegin..glEnd can be huge: GLQuake
                                     draws every particle in a frame as a
                                     single GL_TRIANGLES batch (thousands of
                                     vertices). The old cap of 64 silently
                                     dropped everything past the first 21
                                     particles and any long model strip. */

typedef struct {
    float x, y, z;          /* object space, as given to glVertex3f */
    float u, v;              /* current texcoord at the time of glVertex */
    float r, g, b, a;        /* current color at the time of glVertex   */
} imm_vertex_t;

typedef struct {
    BOOL     used;
    int      width, height;      /* power-of-two, as uploaded            */
    WORD    *pixels565;          /* system-memory copy, RGB 5:6:5        */
    BYTE    *pixels8;            /* the same as indices into s_pal565, or NULL (stays 16-bit) */
    BOOL     enlarged;           /* was under 8 texels on a side: repeated up to 8 */
    BOOL     resident;           /* uploaded into the MSI texture cache  */
    LONG     cacheOffset;        /* offset in the card cache if resident  */
    BOOL     hasTransparency;    /* texel value 0x0000 treated as key    */
    BOOL     isLightmap;         /* uploaded with a non-RGBA format - see
                                     the FlushPrimitive comment on why
                                     these are skipped rather than drawn */
    DWORD    lastFrame;          /* G.frameNo when last drawn with (cache eviction) */
    BYTE    *lum;                /* lightmaps only: the raw GL_LUMINANCE bytes as
                                     GLQuake uploaded them (stored INVERTED: 255-light),
                                     128x128 - sampled for per-vertex lighting */
} gltexture_t;

/* Mirror of what is currently programmed into MSI's rendering state, so a
   draw only pays for a full msiSetParameters when something other than
   "which cached texture" actually changed. The first-draft fast path only
   ever updated texture offset/planes/size, which silently left stale state
   behind: after any untextured draw (a full parameter set with texturing
   OFF - the polyblend quad, for one), the next draw with an already-
   resident texture went through the fast path with texturing still off in
   hardware, and rendered flat vertex colour (white, for white vertices)
   instead of the texture. Depth-test enable/compare changes made between
   draws had the same problem. */
typedef struct {
    BOOL  valid;
    BOOL  texEnable, modulate, decal, transparency;
    BOOL  depthEnable;
    DWORD depthCompare;
    LONG  cacheOffset;
    int   width, height, planes;
} hwstate_t;

#define MAX_TEXTURES 2048

/* Deferred world polygons (per-vertex lightmap lighting) - see
   "Deferred world polygons" below. Sizes are generous: a big Quake view
   shows a few thousand world polygons. */
#define DEF_MAX_POLYS 8192
#define DEF_POLY_CAP  512     /* most vertices one held-back polygon may have (Quake's: a few dozen) */
#define DEF_MAX_VERTS 65536
#define DEF_MAX_MVPS  256
#define DEF_HASH      8192   /* power of two */


static struct {
    /* MSI / window plumbing */
    HDC          hdc;
    HGLRC        fakeContext;      /* opaque token we hand back to GLQuake */
    HWND         hwnd;
    T_msiInfo   *msiInfo;
    BOOL         msiReady;
    BOOL         frameOpen;

    /* GL state */
    GLenum       matrixMode;
    mat4_t       modelview[MAX_MATRIX_STACK];
    mat4_t       projection[MAX_MATRIX_STACK];
    int          modelviewTop, projectionTop;
    mat4_t       cachedMVP;        /* combined projection*modelview, recomputed
                                       only when dirty - see UpdateMVPIfDirty.
                                       Multiplying it out on every vertex
                                       would be wasted CPU: it only changes
                                       when a matrix-stack call changes it. */
    BOOL         mvpDirty;

    int          viewportX, viewportY, viewportW, viewportH;
    int          gameW, gameH;     /* GLQuake's window client size (GL coords) */
    int          scrW, scrH;       /* the MSI mode actually initialised */
    float        scaleX, scaleY;   /* scr / game */
    BOOL         projSetupDirty;   /* viewport or depth range changed: see SetupProjection */
    float        svX, svY, svW, svH; /* GL viewport in MSI screen space, top-left origin */
    BOOL         pendingClearColor;/* glClear(COLOR) seen before the frame opened */
    GLenum       blendSrc, blendDst; /* glBlendFunc factors */
    float        depthRangeNear, depthRangeFar;

    BOOL         depthTest, blend, alphaTest, cullFace, texture2D;
    GLenum       cullMode;         /* glCullFace: GL_BACK (GL default), GL_FRONT (GLQuake) */
    /* Whole-frame command list (see "Command list" below) */
    BOOL         buffered;         /* always on in the DLL; the native tests turn it off to see MSI calls as they happen */
    imm_vertex_t *vbase;           /* where glVertex writes: G.verts, or straight into the held-back store */
    int          vcap;
    BOOL         hwFrameStarted;   /* msiStartFrame really called for the open frame */
    int          nCmd, nArena, nParams;
    BOOL         startClearColor;  /* msiStartFrame arguments, captured when the frame opened */
    float        startR, startG, startB, startZ;
    DWORD        stSubmits;        /* command-list submissions per stats interval */
    DWORD        depthCompare;      /* msiCMP_* */

    float        clearColor[4];
    float        clearDepth;

    GLenum       texEnvMode;        /* GL_MODULATE / GL_DECAL / GL_REPLACE */

    /* immediate mode capture */
    GLenum       primType;
    int          vertCount;
    imm_vertex_t verts[MAX_IMM_VERTS];
    float        curU, curV;
    float        curR, curG, curB, curA;

    /* texture objects */
    gltexture_t  textures[MAX_TEXTURES];
    GLuint       boundTexture;
    LONG         texHeapCursor;    /* bump allocator offset, bytes */
    LONG         texCacheCapacity; /* real size, from msiInit's T_msiInfo - see below */
    hwstate_t    hw;               /* last state actually sent to MSI */
    const gltexture_t *keyTex;     /* the GL state G.hw was built from - see BindCurrentTextureForRender */
    BOOL         keyValid, keyTexOn, keyDepth;
    DWORD        keyCompare;
    GLenum       keyEnv;
    BOOL         tex8;             /* textures in the card as 8-bit palette indices (always; the native tests turn it off) */
    BOOL         palDirty;         /* palette grew (or was lost): send it with the next texture */
    BOOL         sortWorld;        /* draw the world front to back (always; the native tests turn it off) */

    GLenum       lastError;

    /* window / input plumbing (see MsiWindowProc) */
    HWND         msiWnd;           /* MSI's own full-screen window */
    BOOL         minimized;        /* MSI lost its surfaces (Alt-Tab): draw nothing */
    BOOL         activated;        /* first frame done; WM_ACTIVATE now forwarded */

    /* per-primitive / per-projection decisions */
    BOOL         projIsOrtho;      /* last projection call was glOrtho (2D) */
    BOOL         skipPrim;         /* current glBegin..glEnd will not be drawn */
    BOOL         flashOn;          /* R_PolyBlend shown as a tint (F12 switches it) */
    BOOL         tintPending;      /* a flash was issued this frame */
    float        tintR, tintG, tintB;
    float        tintGain;         /* flash strength: 3 unless MINIMSI.FLASH holds a number */
    float        waterGain;        /* underwater/slime/lava colour: 1 (GLQuake's own) unless MINIMSI.FLASH has a second number */
    int          tintArena, tintParams; /* recorded work before the flash, to be tinted */
    DWORD        stTints;
    DWORD        stTintsWater;     /* of those, how many had the underwater colour in them */
    int          contentsLock;     /* s_contentsShift entry seen in recent frames, or -1 */
    BOOL         tintSeen;         /* a flash quad came this frame */
    float        lastBlend[4];     /* the previous flash colour and alpha */

    /* optional statistics (MINIMSI.STATS), dumped every STATS_FRAMES frames */
    BOOL         statsOn;

    /* per-vertex lightmap lighting (this branch) */
    BOOL         lightEnabled;     /* F11 switches it */
    int          lightDetail;      /* 0 = corners only, 1 = better sampling, 2 = plus a centre point */
    LONG         texCacheReported; /* raw msiInit MemSize, for the log */
    BOOL         consumePrim;      /* current primitive is a lightmap-pass polygon to read */
    BOOL         deferPrim;        /* current primitive is a world polygon to hold back */
    int          defPolys, defVerts, defMvps;
    int          defHead[DEF_HASH];/* hash of first-vertex position -> newest polygon (1-based) */
    DWORD        stDeferred, stLit;

    DWORD        stFrames, stTris, stSkipped, stUploads, stUploadBytes,
                 stSetParams, stWraps, stLastTick;
    DWORD        stEvicted, stDrains, stCulled, stCentres;
    DWORD        stLongWaits;      /* frames with a long wait for the card in msiStartFrame */
    double       cyEndFrame;
    DWORD        stKind[7];        /* triangles by kind - see KIND_* */
    int          triKind;
    DWORD        frameNo;          /* counts swaps; starts at 2 (see EvictOverlapping) */

    /* CPU-time breakdown for MINIMSI.STATS (Pentium time-stamp counter;
       NULL on processors without one, e.g. 486 / 5x86 - then no timing). */
    DWORD      (*cycles)(void);
    int          renderDepth;
    DWORD        renderStart, lastSwapCy;
    double       cyFrame, cyRender, cyTri, cyState, cyFrameCalls, cyLight, cyXform, cyClip, cyDefer,
                 cySetup, cyTexUp;
    DWORD        mvpSerial, defMvpSerial; /* bumped whenever cachedMVP is recomputed */
    DWORD        stClipped;        /* triangles that needed clipping */

} G;

#define STATS_FRAMES 100


/* What each drawn triangle belongs to, for the stats file. */
enum { KIND_WORLD_LIT, KIND_WORLD, KIND_MODEL, KIND_PARTICLE, KIND_SPRITE, KIND_2D, KIND_OTHER };

/* ---- Pentium cycle counter (only used with MINIMSI.STATS) --------------
   RDTSC exists from the Pentium on. On a 486 / 5x86 it is an illegal
   instruction, so it is only used when CPUID says the counter is there
   (and CPUID itself only when the EFLAGS ID bit can be toggled). */
#if defined(__WATCOMC__) && defined(__386__)
int CpuIdSupported(void);
#pragma aux CpuIdSupported = \
    "pushfd"              \
    "pop  eax"            \
    "mov  ecx, eax"       \
    "xor  eax, 200000h"   \
    "push eax"            \
    "popfd"               \
    "pushfd"              \
    "pop  eax"            \
    "push ecx"            \
    "popfd"               \
    "xor  eax, ecx"       \
    "shr  eax, 21"        \
    "and  eax, 1"         \
    value [eax] modify [ecx];
DWORD CpuIdFeatures(void);
#pragma aux CpuIdFeatures = \
    "mov  eax, 1"         \
    0x0f 0xa2             \
    value [edx] modify [eax ebx ecx];
DWORD RdtscLow(void);
#pragma aux RdtscLow = 0x0f 0x31 value [eax] modify [edx];
static DWORD ReadCycles(void) { return RdtscLow(); }
static BOOL  CpuHasTsc(void)  { return CpuIdSupported() && (CpuIdFeatures() & 0x10); }
#else
static DWORD ReadCycles(void) { return 0; }
static BOOL  CpuHasTsc(void)  { return FALSE; }
#endif

#define CY_NOW()          (G.cycles ? G.cycles() : 0)
#define CY_ADD(acc, t0)   do { if (G.cycles) (acc) += (double)(DWORD)(G.cycles() - (t0)); } while (0)

/* Float bit tricks for the hot paths. On a Pentium every float compare costs
   an FNSTSW/SAHF round trip and every float->int cast a pair of FLDCW
   (control-word) writes through Watcom's __CHP helper. For floats >= 0 the
   bit patterns order the same way as the values, and the sign bit is bit 31,
   so many tests can be done with plain integer instructions instead. */
#define FBITS(f)   (*(int *)&(f))     /* int: 32 bits on both Watcom and the test build */
#define FBITS_0_0001  0x38D1B717   /* 0.0001f */
#define FBITS_1_0     0x3F800000   /* 1.0f    */

/* floor(x) for 0 <= x < 4,000,000, whatever rounding mode the FPU is in. */
static int FastFloor(float x)
{
    float t = x + 12582912.0f;              /* 1.5 * 2^23: integer part ends up in the low mantissa bits */
    int   i = FBITS(t) - 0x4B400000;
    float fi = (float)i;                    /* int -> float is cheap (FILD) */
    if (FBITS(fi) > FBITS(x)) i--;          /* rounded up: step back (both >= 0) */
    return i;
}

/* FPU precision. Windows runs the FPU at 53-bit precision, where FDIV takes
   33 cycles on a Pentium; at 24-bit it takes 19. Everything MiniMSI computes
   ends up in 32-bit floats anyway, and MSI's own triangle set-up (inside
   msiRenderTriangle) is the kind of code Direct3D drivers of the time ran at
   24-bit precision, because Direct3D switched the FPU to it by default. So
   while MiniMSI is working - including while it feeds MSI - the FPU is set
   to 24-bit, and put back exactly as it was before returning to GLQuake
   (whose own timekeeping is in doubles). */
#if defined(__WATCOMC__) && defined(__386__)
unsigned short FpuGetCW(void);
#pragma aux FpuGetCW = "push eax" "fnstcw [esp]" "pop eax" value [ax];
void FpuSetCW(unsigned short cw);
#pragma aux FpuSetCW = "push eax" "fldcw [esp]" "pop eax" parm [ax];
static unsigned short s_fpuSaved;
static void FpuFast(void)    { s_fpuSaved = FpuGetCW(); FpuSetCW((unsigned short)(s_fpuSaved & ~0x0300)); } /* PC = 00: 24-bit */
static void FpuRestore(void) { FpuSetCW(s_fpuSaved); }
#else
static void FpuFast(void)    { }
static void FpuRestore(void) { }
#endif

/* Entry/exit of MiniMSI's real work (they nest: only the outermost counts).
   Times it for the stats, and switches the FPU precision (see above). */
static void RenderEnter(void)
{
    if (G.renderDepth++ == 0) {
        FpuFast();
        if (G.cycles) G.renderStart = G.cycles();
    }
}
static void RenderLeave(void)
{
    if (--G.renderDepth == 0) {
        if (G.cycles) G.cyRender += (double)(DWORD)(G.cycles() - G.renderStart);
        FpuRestore();
    }
}

/* ------------------------------------------------------------------------
 * MSI plumbing helpers
 * ------------------------------------------------------------------------ */

/* What the depth buffer must be cleared to so that "nothing drawn yet"
   passes the depth test GLQuake is currently using. This matters because
   GLQuake (gl_ztrick, on by default) NEVER clears depth: it alternates the
   depth range and function every frame - odd frames [0,0.5] with LEQUAL,
   even frames [1,0.5] with GEQUAL (larger z = closer). It also never calls
   glClearDepth, so GL's default of 1.0 applies. The first-draft wrapper
   cleared Z to 0.0 at every frame start, which is right for GEQUAL frames
   but means NOTHING can pass a LEQUAL test - so every other frame drew
   nothing and showed the red clear colour full-screen. Always clearing Z
   (cheap: hardware fill) with the value matching the active function is
   robust, and costs only the speed-up ztrick existed to provide. */
static float CurrentZClearValue(void)
{
    if (G.depthCompare == msiCMP_GEQUAL || G.depthCompare == msiCMP_GREATER)
        return 0.0f;
    return G.clearDepth;
}

/* ------------------------------------------------------------------------
 * Command list
 *
 * Everything MiniMSI asks of MSI during a frame (state changes, texture
 * uploads, triangles, clears, lines) is recorded here and only sent at the
 * buffer swap: msiStartFrame, the whole list, msiEndFrame. msiStartFrame is
 * where MSI waits for the card to finish the PREVIOUS frame. Called at the
 * first draw of each frame, it would leave the CPU idle there (up to 14 ms a
 * frame on a Pentium 100 in simple scenes) instead of preparing the rest of
 * the frame. This way all of GLQuake's work and all of MiniMSI's
 * transforming, clipping and lighting for frame N happen while the card is
 * still drawing frame N-1. MSI gets the same calls in the same order either
 * way; only their timing changes.
 *
 * Screen-space vertices live in a per-frame arena that triangles point
 * into. The list is also sent early when it fills, and before a texture
 * whose pixels a pending upload refers to is changed or freed.
 * (The native tests can switch this off - G.buffered - to see calls as they happen.)
 * ------------------------------------------------------------------------ */
enum { CMD_TRI, CMD_PARAMS, CMD_DRAIN, CMD_CLEARZ, CMD_CLEARBACK, CMD_LINE };
typedef struct {
    int          op;
    T_msiVertex *a, *b, *c;
    DWORD        x0, x1, x2;
    float        f0, f1, f2;
    BYTE         opacity;
} cmd_t;
#define CMD_MAX    16384
#define ARENA_MAX  24576
#define PARAMS_MAX 1024
static cmd_t           s_cmd[CMD_MAX];
static DWORD           s_projGen = 1;   /* lazy projection tag; outside G so a context reset never reuses an old value */
static T_msiVertex     s_arena[ARENA_MAX];
static T_msiParameters s_params[PARAMS_MAX];

static void HwStartFrame(void)
{
    DWORD t0 = CY_NOW();
    msiStartFrame(G.startClearColor, G.startR, G.startG, G.startB, TRUE, G.startZ);
    if (G.cycles) {
        DWORD dt = G.cycles() - t0;
        G.cyFrameCalls += (double)dt;
        if (dt > 200000) G.stLongWaits++;       /* over 2 ms at 100 MHz, 1 ms at 200 */
    }
    G.hwFrameStarted = TRUE;
}

static void CmdDiscard(void)
{
    G.tintPending = FALSE;
    G.nCmd = G.nArena = G.nParams = 0;
    s_projGen++;
    G.hwFrameStarted = FALSE;
}

/* Send everything recorded so far, in order. */
static void CmdSubmit(void)
{
    int i;
    DWORD t0;
    if (G.minimized) { CmdDiscard(); return; }
    if (G.tintPending) {
        /* Screen flash (see RecordTint): scale the colours of everything
           recorded before the flash; textured draws in REPLACE mode are
           switched to MODULATE so the colour applies to them as well. */
        for (i = 0; i < G.tintArena; i++) {
            T_msiVertex *v = &s_arena[i];
            v->mr *= G.tintR; v->mg *= G.tintG; v->mb *= G.tintB;
            v->r  *= G.tintR; v->g  *= G.tintG; v->b  *= G.tintB;
        }
        for (i = 0; i < G.tintParams; i++) {
            T_msiParameters *pp = &s_params[i];
            if (pp->msiTexture.Enable && !pp->msiTexture.Modulate && !pp->msiTexture.Decal)
                pp->msiTexture.Modulate = TRUE;
        }
        G.tintPending = FALSE;
    }
    if (G.frameOpen && !G.hwFrameStarted) HwStartFrame();
    for (i = 0; i < G.nCmd; i++) {
        cmd_t *c = &s_cmd[i];
        switch (c->op) {
        case CMD_TRI:
            t0 = CY_NOW();                      /* timed as a run: reading the clock per triangle costs time itself */
            do {
                msiRenderTriangle(c->a, c->b, c->c, c->opacity);
                c++; i++;
            } while (i < G.nCmd && c->op == CMD_TRI);
            i--;
            CY_ADD(G.cyTri, t0);
            break;
        case CMD_PARAMS:
            t0 = CY_NOW();
            msiSetParameters(&s_params[c->x0]);
            CY_ADD(G.cyState, t0);
            break;
        case CMD_DRAIN:
            /* msi95.pdf: asking for direct access "blocks waiting for the
               graphics engine to finish pending rendering". */
            t0 = CY_NOW();
            msiSetParameters(NULL);
            msiSetParameters((T_msiParameters *)-1);
            CY_ADD(G.cyState, t0);
            break;
        case CMD_CLEARZ:
            msiClearZ(c->f0);
            break;
        case CMD_CLEARBACK:
            msiClearBack(c->f0, c->f1, c->f2);
            break;
        case CMD_LINE:
            msiDrawSingleLine(c->x0, c->x1, c->x2, 0x00000000);   /* 0 = solid linestyle */
            break;
        }
    }
    G.nCmd = G.nArena = G.nParams = 0;
    s_projGen++;           /* arena reused from the start: re-project on demand */
    G.stSubmits++;
}

/* Make room before taking arena pointers (a send in between would let the
   arena be reused under them). */
static void CmdReserve(int verts, int cmds)
{
    if (G.nArena + verts > ARENA_MAX || G.nCmd + cmds > CMD_MAX)
        CmdSubmit();
}

static cmd_t *CmdPush(int op)
{
    cmd_t *c;
    if (G.nCmd >= CMD_MAX) CmdSubmit();
    c = &s_cmd[G.nCmd++];
    c->op = op;
    return c;
}

/* A triangle whose vertices are in the arena (callers reserved space). */
static void RecTri(T_msiVertex *a, T_msiVertex *b, T_msiVertex *c, BYTE opacity)
{
    cmd_t *k;
    if (G.nCmd >= CMD_MAX) {              /* cannot happen after CmdReserve; be safe */
        CmdSubmit();
        msiRenderTriangle(a, b, c, opacity);
    } else {
        k = &s_cmd[G.nCmd++];
        k->op = CMD_TRI; k->a = a; k->b = b; k->c = c; k->opacity = opacity;
    }
    G.stTris++;
    G.stKind[G.triKind]++;
}

/* A pending upload in the command list points at this texture's pixels:
   send the list before they are changed or freed. */
static void BeforeTextureChange(const gltexture_t *t)
{
    if (G.nCmd && t->pixels565) CmdSubmit();
}

static void RecClearZ(float z)
{
    cmd_t *c = CmdPush(CMD_CLEARZ);
    c->f0 = z;
}

/* Frames open lazily, at the first actual draw (or at swap time if only a
   clear was requested), rather than at glClear: the depth function that
   decides the Z clear value is set AFTER glClear in GLQuake's R_Clear, so
   opening at glClear would use the previous frame's (opposite) function.
   Colour is only cleared if GLQuake explicitly asked - with gl_clear 0
   (default) it relies on the scene covering the screen, and clearing to
   red every frame would just turn any gap into a red flash. */
static void EnsureFrameOpen(void)
{
    if (G.frameOpen || G.minimized) return;
    G.hw.valid = FALSE; /* don't assume any state survives into a new frame */
    G.startClearColor = G.pendingClearColor;
    G.startR = G.clearColor[0] * 255.0f;
    G.startG = G.clearColor[1] * 255.0f;
    G.startB = G.clearColor[2] * 255.0f;
    G.startZ = CurrentZClearValue();
    G.pendingClearColor = FALSE;
    G.frameOpen = TRUE;
    G.hwFrameStarted = FALSE;
    if (!G.buffered) HwStartFrame();
}

static void CloseFrame(void)
{
    if (!G.frameOpen) return;
    CmdSubmit();                       /* starts the frame first if need be */
    /* Wait=FALSE: per the SDK docs, if the graphics engine is still busy
       MSI95 simply postpones the flip to the next msiStartFrame, so the
       CPU can start on the next frame instead of blocking here every
       frame (the first draft used Wait=TRUE for simplicity, which
       serialises CPU and graphics engine completely). */
    {
        DWORD t0 = CY_NOW();
        msiEndFrame(FALSE, 0, FALSE);
        CY_ADD(G.cyFrameCalls, t0);
        CY_ADD(G.cyEndFrame, t0);
    }
    G.frameOpen = FALSE;
    G.hwFrameStarted = FALSE;
}

/* Pack an 0..255-range r,g,b triple into whatever the back buffer's actual
   pixel format is. msiDrawSingleLine's "color" parameter (unlike the float
   r,g,b MSI takes everywhere else) must already be formatted this way -
   see msi95.pdf: "Color to use for the lines. This must be formatted in
   the current pixel format." We use the depths/shifts msiInit reported
   in T_msiInfo rather than hardcoding 5:6:5, since that's the documented,
   robust way to do this and doesn't assume a specific channel order. */
static DWORD PackFramebufferColor(float r, float g, float b)
{
    DWORD ri, gi, bi;
    if (G.msiInfo) {
        int rd = G.msiInfo->msiColor.rDepth;
        int gd = G.msiInfo->msiColor.gDepth;
        int bd = G.msiInfo->msiColor.bDepth;
        ri = ((DWORD)r) >> (8 - rd);
        gi = ((DWORD)g) >> (8 - gd);
        bi = ((DWORD)b) >> (8 - bd);
        return (ri << G.msiInfo->msiColor.rBitShift) |
               (gi << G.msiInfo->msiColor.gBitShift) |
               (bi << G.msiInfo->msiColor.bBitShift);
    }
    /* Fallback: documented 16bpp TrueColor layout is 5:6:5 RGB. */
    ri = ((DWORD)r) >> 3; gi = ((DWORD)g) >> 2; bi = ((DWORD)b) >> 3;
    return (ri << 11) | (gi << 5) | bi;
}

/* How many bytes make up one texel of a given upload format. Regular
   wall/sprite/particle textures are always GL_RGBA (4 bytes, see gl_draw.c),
   but GLQuake's lightmaps, which gl_rsurf.c uploads (and re-uploads through
   glTexSubImage2D every time a dynamic light changes), are GL_LUMINANCE by
   default: 1 byte per texel.
   Quake's `-lm_a`/`-lm_i`/`-lm_2` command-line switches can select the
   other formats below instead. */
static int BytesPerTexel(GLenum format)
{
    switch (format) {
    case GL_RGBA:            return 4;
    case GL_LUMINANCE_ALPHA:  return 2;
    case GL_LUMINANCE:
    case GL_ALPHA:
    case GL_INTENSITY:        return 1;
    default:                  return 4; /* GL_RGB and anything unrecognized */
    }
}

/* Extract one texel's RGB (for the 565 conversion) and alpha (for the
   transparency-key fold), regardless of which of the formats above it
   came from. */
static void ExtractTexel(const unsigned char *texel, GLenum format,
                          unsigned char *outR, unsigned char *outG,
                          unsigned char *outB, unsigned char *outA)
{
    switch (format) {
    case GL_RGBA:
        *outR = texel[0]; *outG = texel[1]; *outB = texel[2]; *outA = texel[3];
        break;
    case GL_LUMINANCE:
        *outR = *outG = *outB = texel[0]; *outA = 255;
        break;
    case GL_ALPHA:
        *outR = *outG = *outB = 255; *outA = texel[0];
        break;
    case GL_INTENSITY:
        *outR = *outG = *outB = *outA = texel[0];
        break;
    case GL_LUMINANCE_ALPHA:
        *outR = *outG = *outB = texel[0]; *outA = texel[1];
        break;
    default: /* GL_RGB or unrecognized: treat as opaque RGB */
        *outR = texel[0]; *outG = texel[1]; *outB = texel[2]; *outA = 255;
        break;
    }
}

/* 8-bit textures. Every GLQuake texture is made from Quake's one 256-colour
   palette, so it can be stored in the card as one byte per texel plus a
   palette shared by all of them: half the texture memory, half the upload,
   and half the memory the card reads while drawing, with exactly the same
   colours. The palette is collected as textures arrive (index 0 is the
   transparent colour). A texture that would need a 257th colour simply stays
   16-bit. The palette lives at the very start of the texture cache. */
#define PAL_BYTES 512
static WORD s_pal565[256];
static BYTE s_palIndex[65536];      /* 5:6:5 colour -> palette index, 0 = not in it yet */
static int  s_palCount = 1;

static BOOL MakeIndexed(gltexture_t *t)
{
    int i, n = t->width * t->height;
    BYTE *p = (BYTE *)malloc((size_t)n);
    if (!p) return FALSE;
    for (i = 0; i < n; i++) {
        WORD c = t->pixels565[i];
        BYTE k;
        if (c == 0 && t->hasTransparency) { p[i] = 0; continue; }
        k = s_palIndex[c];
        if (!k) {
            if (s_palCount >= 256) { free(p); return FALSE; }
            k = (BYTE)s_palCount++;
            s_palIndex[c] = k;
            s_pal565[k] = c;
            G.palDirty = TRUE;
        }
        p[i] = k;
    }
    t->pixels8 = p;
    return TRUE;
}
static LONG TextureBytes(const gltexture_t *t) { return (LONG)t->width * t->height * (t->pixels8 ? 1 : 2); }

/* Build the state a draw needs, from the current GL state plus (optionally)
   the bound texture. tex == NULL means an untextured draw. */
static void DesiredState(const gltexture_t *tex, hwstate_t *d)
{
    memset(d, 0, sizeof(*d));
    d->valid        = TRUE;
    d->depthEnable  = G.depthTest;
    d->depthCompare = G.depthCompare;
    if (tex) {
        d->texEnable    = TRUE;
        d->modulate     = (G.texEnvMode == GL_MODULATE);
        d->decal        = (G.texEnvMode == GL_DECAL);
        d->transparency = tex->hasTransparency;
        d->cacheOffset  = tex->cacheOffset;
        d->width        = tex->width;
        d->height       = tex->height;
        d->planes       = tex->pixels8 ? 8 : 16;
    }
}

/* Send a complete parameter set. If copyFrom is non-NULL its pixels are
   copied into the texture cache at d->cacheOffset (documented case: pHeap
   NULL, pMem in system memory, CacheOffset = destination). If NULL, the
   texture is assumed already resident at d->cacheOffset (documented case:
   pHeap NULL, pMem NULL, CacheOffset in cache). Updates the mirror on
   success. */
static BOOL SendParams(const hwstate_t *d, const gltexture_t *copyFrom)
{
    T_msiParameters *pp;
    cmd_t *c;
    if (G.nParams >= PARAMS_MAX || G.nCmd >= CMD_MAX) CmdSubmit();
    pp = &s_params[G.nParams];
#define p (*pp)
    memset(&p, 0, sizeof(p));

    p.msiTexture.Enable = d->texEnable;
    if (d->texEnable) {
        p.msiTexture.Width        = d->width;
        p.msiTexture.Height       = d->height;
        p.msiTexture.Planes       = d->planes;
        if (copyFrom)                               /* copy from system memory; else already cached */
            p.msiTexture.pMem = copyFrom->pixels8 ? (LPBYTE)copyFrom->pixels8 : (LPBYTE)copyFrom->pixels565;
        if (d->planes == 8) {
            p.msiTexture.msiLUT.CacheOffset = 0;
            if (G.palDirty) { p.msiTexture.msiLUT.pMem = (LPBYTE)s_pal565; G.palDirty = FALSE; }
        }
        p.msiTexture.pHeap = NULL;
        p.msiTexture.CacheOffset  = d->cacheOffset;
        p.msiTexture.Clamp_u      = FALSE;
        p.msiTexture.Clamp_v      = FALSE;
        p.msiTexture.Modulate     = d->modulate;
        p.msiTexture.Decal        = d->decal;
        p.msiTexture.Transparency = d->transparency;
        p.msiTexture.KeyingColor     = 0x0000;
        p.msiTexture.KeyingColorMask = (WORD)(d->planes == 8 ? 0x00FF : 0xFFFF);
    }
    p.msiDepth.Enable  = d->depthEnable;
    p.msiDepth.Compare = d->depthCompare;
    p.msiColor.Dither  = TRUE;

#undef p
    c = CmdPush(CMD_PARAMS);
    c->x0 = (DWORD)G.nParams++;
    G.hw = *d;
    G.keyValid = FALSE;
    G.stSetParams++;
    return TRUE;
}

/* Push a texture's converted pixels into the MSI texture cache. Must be
   called inside a StartFrame/EndFrame pair (msiSetParameters requirement).
   Bump allocator over the texture cache, sized from the REAL capacity
   msiInit reported (see G.texCacheCapacity / wglCreateContext) rather
   than a guessed constant. When the cache fills it wraps around and marks
   every texture non-resident (not true LRU: anything still needed is
   simply re-uploaded when next bound). No OutputDebugStringA on failure:
   with no debugger attached it is a real source of slowdown, and this can
   run every frame for every still-unresident texture. */
/* Wait for the graphics engine to finish everything queued before the texture
   cache is overwritten. When the
   cache wraps, the first textures of the frame are overwritten while triangles
   that sample them may still be queued - which shows up as a surface wearing
   another surface's texture until the next frame. msi95.pdf: asking
   for direct access "blocks waiting for the graphics engine to finish pending
   rendering", so a direct-access enter/leave pair is the documented way to wait. */
static void DrainEngine(void)
{
    CmdPush(CMD_DRAIN);
    G.hw.valid = FALSE;     /* leaving direct access: do not trust the old state */
}

/* Mark non-resident every cached texture that overlaps [start, end), the
   space about to be overwritten. Returns TRUE if one of them was drawn in
   this frame or the previous one (triangles using it may still be queued).
   G.frameNo starts at 2, so a texture never drawn (lastFrame 0) never counts. */
static BOOL EvictOne(gltexture_t *t, LONG start, LONG end, const gltexture_t *keep);
static BOOL EvictOverlapping(LONG start, LONG end, const gltexture_t *keep)
{
    int i;
    BOOL recent = FALSE;
    for (i = 0; i < MAX_TEXTURES; i++)
        if (EvictOne(&G.textures[i], start, end, keep)) recent = TRUE;
    return recent;
}

static BOOL EvictOne(gltexture_t *t, LONG start, LONG end, const gltexture_t *keep)
{
    BOOL recent = FALSE;
    {
        LONG ts, te;
        if (!t->resident || t == keep) return FALSE;
        ts = t->cacheOffset;
        te = ts + TextureBytes(t);
        if (ts < end && te > start) {
            t->resident = FALSE;
            G.stEvicted++;
            /* With the command list, the upload is sent after msiStartFrame,
               which has waited for the previous frame: only this frame's
               triangles can still be queued then. */
            if (t->lastFrame == G.frameNo || (!G.buffered && t->lastFrame + 1 == G.frameNo))
                recent = TRUE;
        }
    }
    return recent;
}

/* The cache is a ring: new textures go after the last one, and when the end
   is reached it starts again from the beginning. Only the textures actually
   overwritten are forgotten. (Forgetting EVERY texture at a wrap would mean
   copying everything still in view in again over the next frame or two: about
   2 MB on a 4 MB card at 640x480, a visible stutter.) */
static void UploadTextureToCache(gltexture_t *tex)
{
    hwstate_t d;
    LONG sizeBytes = TextureBytes(tex);
    LONG offset, first = G.tex8 ? PAL_BYTES : 0;

    if (first + sizeBytes > G.texCacheCapacity)
        return; /* doesn't fit even in a fully empty cache */
    offset = (G.texHeapCursor + 31) & ~31; /* 5 LSBs must be 0, per spec */
    if (offset < first) offset = first;
    if (offset + sizeBytes > G.texCacheCapacity) {
        offset = first;
        G.stWraps++;
    }
    if (EvictOverlapping(offset, offset + sizeBytes, tex)) {
        DrainEngine();
        G.stDrains++;
    }

    DesiredState(tex, &d);
    d.cacheOffset = offset;
    if (SendParams(&d, tex)) {
        tex->cacheOffset = offset;
        tex->resident = TRUE;
        G.texHeapCursor = offset + sizeBytes;
        G.stUploads++;
        G.stUploadBytes += (DWORD)sizeBytes;
    }
}

/* Make sure the currently bound texture (if any) is uploaded, and that
   MSI's state matches what this draw needs. */
static void BindCurrentTextureForRender(void)
{
    gltexture_t *tex = NULL;
    hwstate_t d;

    /* Most primitives (the strips of one model, polygons sharing a texture)
       need exactly the state the last one did. */
    if (G.keyValid && G.hw.valid && G.keyTexOn == G.texture2D && G.keyDepth == G.depthTest &&
        G.keyCompare == G.depthCompare && G.keyEnv == G.texEnvMode) {
        if (!G.texture2D) return;
        if (G.keyTex == &G.textures[G.boundTexture] && G.keyTex->resident) return;   /* (already marked as used this frame) */
    }

    if (G.texture2D && G.boundTexture > 0 && G.boundTexture < MAX_TEXTURES &&
        G.textures[G.boundTexture].used && G.textures[G.boundTexture].pixels565) {
        tex = &G.textures[G.boundTexture];
        tex->lastFrame = G.frameNo;
        if (!tex->resident)
            UploadTextureToCache(tex);
        if (!tex->resident)
            tex = NULL; /* couldn't cache it: draw flat rather than with a stale texture */
    }

    DesiredState(tex, &d);

    if (!G.hw.valid ||
        d.texEnable     != G.hw.texEnable     ||
        d.modulate      != G.hw.modulate      ||
        d.decal         != G.hw.decal         ||
        d.transparency  != G.hw.transparency  ||
        d.depthEnable   != G.hw.depthEnable   ||
        d.depthCompare  != G.hw.depthCompare ||
        (d.texEnable &&
         (d.cacheOffset != G.hw.cacheOffset || d.width != G.hw.width || d.height != G.hw.height ||
          d.planes != G.hw.planes))) {
        /* Always a full msiSetParameters: MSI's cheaper offset/planes/size
           calls for switching textures gave surfaces the wrong texture when
           a whole frame of triangles reached MSI in one burst (86Box). */
        SendParams(&d, NULL);
    }
    if (G.boundTexture < MAX_TEXTURES && (tex || !G.texture2D)) {
        G.keyValid = TRUE; G.keyTexOn = G.texture2D; G.keyDepth = G.depthTest;
        G.keyCompare = G.depthCompare; G.keyEnv = G.texEnvMode; G.keyTex = tex;
    }
}

/* ------------------------------------------------------------------------
 * Vertex transform + clip + submit
 * ------------------------------------------------------------------------ */

typedef struct { float sx, sy, sz, invW, r,g,b, mr,mg,mb, u, v; } screen_vert_t;

/* Recompute the combined projection*modelview matrix only if something
   actually changed it since the last time - see the cachedMVP comment
   in the G struct. Every matrix-stack-modifying function below sets
   G.mvpDirty = TRUE; this is the only place that clears it. */
static void UpdateMVPIfDirty(void)
{
    if (!G.mvpDirty) return;
    mat4_mul(&G.projection[G.projectionTop], &G.modelview[G.modelviewTop], &G.cachedMVP);
    G.mvpDirty = FALSE;
    G.mvpSerial++;
}

/* GL's viewport is given in the game window's pixels with a BOTTOM-left
   origin; MSI wants TOP-left coordinates in its own (possibly different
   sized) screen mode. Recomputed whenever the viewport changes.
   The old code used the GL y offset directly as a top-down offset, which
   is only right when the viewport starts at y=0. GLQuake's default view
   (viewsize 100, status bar showing) has a non-zero bottom offset equal to
   the status bar height, so the whole 3D view was shifted DOWN by that
   amount, leaving a band at the top never drawn - which, since GLQuake
   clears to solid red as a "nothing drawn here" indicator, showed up red. */
static void UpdateScreenViewport(void)
{
    G.svX = (float)G.viewportX * G.scaleX;
    G.svW = (float)G.viewportW * G.scaleX;
    G.svH = (float)G.viewportH * G.scaleY;
    G.svY = (float)(G.gameH - (G.viewportY + G.viewportH)) * G.scaleY;
    G.projSetupDirty = TRUE;
}

/* A vertex in clip space, carrying its original attributes along so the
   clipper can interpolate everything together (object-space position,
   uv and colour are all affine in clip space, so plain linear
   interpolation by the clip parameter stays perspective-correct). */
typedef struct {
    imm_vertex_t v;
    float cx, cy, cz, cw;
} cvert_t;

#define NUM_CLIP_PLANES 6

/* Signed distance to each frustum plane; >= 0 means inside. Standard GL
   clip volume: -w <= x,y,z <= w. */
static float PlaneDist(const cvert_t *c, int plane)
{
    switch (plane) {
    case 0:  return c->cz + c->cw;   /* near   */
    case 1:  return c->cw - c->cz;   /* far    */
    case 2:  return c->cx + c->cw;   /* left   */
    case 3:  return c->cw - c->cx;   /* right  */
    case 4:  return c->cy + c->cw;   /* bottom */
    default: return c->cw - c->cy;   /* top    */
    }
}

static void LerpClip(const cvert_t *a, const cvert_t *b, float t, cvert_t *o)
{
#define L(f) o->f = a->f + t * (b->f - a->f)
    /* (object-space v.x/y/z are not used after the transform: not interpolated) */
    L(v.u); L(v.v);
    L(v.r); L(v.g); L(v.b); L(v.a);
    L(cx); L(cy); L(cz); L(cw);
#undef L
}

#define POLY_MAX  128
#define CLIP_MAX  (POLY_MAX + 2 * NUM_CLIP_PLANES)

/* Per-primitive scratch, static rather than on the stack: a full primitive
   can be thousands of vertices (all of a frame's particles are one
   glBegin(GL_TRIANGLES)).
   Speed: in strips and fans each vertex is shared by up to three triangles,
   and projecting one takes four divides. Doing that per triangle, and copying
   the vertices, cost about three times as much on a Pentium 100 as MSI's own
   msiRenderTriangle. So each vertex is transformed AND projected exactly once,
   straight into the T_msiVertex MSI reads, and a triangle that needs no
   clipping just passes three pointers (MSI's own tutorial reuses vertices
   between calls the same way). Only triangles crossing a screen edge or the
   near plane take the slower clipping path. */
static const imm_vertex_t *s_iv;                 /* vertices being drawn      */
static const mat4_t  *s_forceMVP;                /* replay: the matrix the polygon was held with */
static float          s_c4[MAX_IMM_VERTS][4];    /* clip-space x, y, z, w     */
static unsigned char  s_oc[MAX_IMM_VERTS];       /* outcodes, 0 = on screen   */
static T_msiVertex   *s_proj[MAX_IMM_VERTS];     /* projected copy in the arena ... */
static DWORD          s_projTag[MAX_IMM_VERTS];  /* ... valid while == s_projGen    */
static cvert_t        s_clipA[CLIP_MAX], s_clipB[CLIP_MAX], s_clipIn[CLIP_MAX];
static BOOL           s_clipOk[CLIP_MAX];

/* Sutherland-Hodgman. MSI does no clipping at all (msi95.pdf: "The triangle
   passed to this function must be clipped to the viewport as no 3D clipping
   will be performed"). Only the planes in `mask` (the OR of the input
   vertices' outcodes) are visited: a point between two points inside a plane
   is inside it too, so clipping can never push anything out of a plane none
   of the inputs was outside. Each plane's distances are worked out once per
   vertex. Returns a pointer to the result (one of the scratch buffers) and its
   length via *outN. Input must be convex. */
static float s_dist[CLIP_MAX];

static const cvert_t *ClipPolygon(const cvert_t *in, int n, unsigned mask, int *outN)
{
    const cvert_t *src = in;
    cvert_t *dst;
    int plane, i, m, prev;

    for (plane = 0; plane < NUM_CLIP_PLANES && n >= 3; plane++) {
        int anyOut = 0;
        if (!(mask & (1u << plane))) continue;
        for (i = 0; i < n; i++) {
            s_dist[i] = PlaneDist(&src[i], plane);
            if (FBITS(s_dist[i]) < 0) anyOut = 1;
        }
        if (!anyOut) continue;

        dst = (src == s_clipA) ? s_clipB : s_clipA;
        m = 0;
        prev = n - 1;
        for (i = 0; i < n; i++) {
            float dc = s_dist[i], dp = s_dist[prev];
            if (FBITS(dc) >= 0) {
                if (FBITS(dp) < 0 && m < CLIP_MAX)
                    LerpClip(&src[prev], &src[i], dp / (dp - dc), &dst[m++]);
                if (m < CLIP_MAX)
                    dst[m++] = src[i];
            } else if (FBITS(dp) >= 0) {
                if (m < CLIP_MAX)
                    LerpClip(&src[prev], &src[i], dp / (dp - dc), &dst[m++]);
            }
            prev = i;
        }
        src = dst;
        n = m;
    }
    *outN = n;
    return src;
}

/* Clip space -> screen, for the current primitive (set by SetupProjection). */
static float s_xB, s_xA, s_yB, s_yA, s_zB, s_zA, s_xMax, s_yMax;
static int   s_xMaxBits, s_yMaxBits;
static float s_vp[6];             /* the same six in one row, for ProjectVert */

#define SCREEN_EDGE_EPS 0.0625f   /* keep strictly inside the last pixel */

static void SetupProjection(void)
{
    if (!G.projSetupDirty) return;
    G.projSetupDirty = FALSE;
    s_xA = 0.5f * G.svW;  s_xB = G.svX + s_xA;            /* sx = xB + ndcx * xA */
    s_yA = -0.5f * G.svH; s_yB = G.svY - s_yA;            /* sy = yB + ndcy * yA (y flipped) */
    s_zA = 0.5f * (G.depthRangeFar - G.depthRangeNear);
    s_zB = G.depthRangeNear + s_zA;
    s_xMax = (float)G.scrW - SCREEN_EDGE_EPS;
    s_yMax = (float)G.scrH - SCREEN_EDGE_EPS;
    s_vp[0] = s_xA; s_vp[1] = s_yA; s_vp[2] = s_zA;
    s_vp[3] = s_xB; s_vp[4] = s_yB; s_vp[5] = s_zB;
    s_xMaxBits = FBITS(s_xMax);
    s_yMaxBits = FBITS(s_yMax);
}

/* The two hottest pieces of arithmetic, written out for the Pentium's FPU:
   its adds and multiplies take three cycles but one can be started every
   cycle, so independent sums are interleaved (FXCH is free there). Both give
   the same bits as the C versions below, which the native tests use.
   TransformVerts: out[i] = m * (x, y, z, 1) for n vertices.
   ProjectVert:    o->invW = 1/w; o->x, y, z = (c * invW) * A + B, with
                   s_vp = { xA, yA, zA, xB, yB, zB } (set in SetupProjection). */
#if defined(__WATCOMC__) && defined(__386__)
void TransformVerts(const imm_vertex_t *v, const float *m, float *out, int n);
#pragma aux TransformVerts = \
    "again:" \
    "fld  dword ptr [esi]"    "fmul dword ptr [ebx]" \
    "fld  dword ptr [esi]"    "fmul dword ptr [ebx+4]" \
    "fld  dword ptr [esi]"    "fmul dword ptr [ebx+8]" \
    "fld  dword ptr [esi]"    "fmul dword ptr [ebx+12]" \
    "fld  dword ptr [esi+4]"  "fmul dword ptr [ebx+16]" \
    "fld  dword ptr [esi+4]"  "fmul dword ptr [ebx+20]" \
    "fld  dword ptr [esi+4]"  "fmul dword ptr [ebx+24]" \
    "fxch st(2)" \
    "faddp st(6),st"  "faddp st(4),st"  "faddp st(2),st" \
    "fld  dword ptr [esi+4]"  "fmul dword ptr [ebx+28]" \
    "fld  dword ptr [esi+8]"  "fmul dword ptr [ebx+32]" \
    "fld  dword ptr [esi+8]"  "fmul dword ptr [ebx+36]" \
    "fxch st(2)" \
    "faddp st(3),st"  "faddp st(5),st"  "faddp st(3),st" \
    "fld  dword ptr [esi+8]"  "fmul dword ptr [ebx+40]" \
    "fld  dword ptr [esi+8]"  "fmul dword ptr [ebx+44]" \
    "fxch st(5)"  "fadd dword ptr [ebx+48]" \
    "fxch st(4)"  "fadd dword ptr [ebx+52]" \
    "fxch st(1)"  "faddp st(3),st" \
    "fxch st(1)"  "faddp st(4),st" \
    "fxch st(1)"  "fadd dword ptr [ebx+56]" \
    "fxch st(3)"  "fadd dword ptr [ebx+60]" \
    "fxch st(1)"  "fstp dword ptr [edi+4]" \
    "fxch st(1)"  "fstp dword ptr [edi]" \
    "fstp dword ptr [edi+12]" \
    "fstp dword ptr [edi+8]" \
    "add  esi,36"  "add  edi,16" \
    "dec  ecx" \
    "jnz  again" \
    parm [esi] [ebx] [edi] [ecx] modify exact [esi edi ecx 8087];
void ProjectVert(const float *c4, const float *vp, T_msiVertex *o);
#pragma aux ProjectVert = \
    "fld1"                    "fdiv dword ptr [esi+12]" \
    "fld  dword ptr [esi]"    "fmul st,st(1)" \
    "fld  dword ptr [esi+4]"  "fmul st,st(2)" \
    "fld  dword ptr [esi+8]"  "fmul st,st(3)" \
    "fxch st(2)"  "fmul dword ptr [ebx]" \
    "fxch st(1)"  "fmul dword ptr [ebx+4]" \
    "fxch st(2)"  "fmul dword ptr [ebx+8]" \
    "fxch st(1)"  "fadd dword ptr [ebx+12]" \
    "fxch st(2)"  "fadd dword ptr [ebx+16]" \
    "fxch st(1)"  "fadd dword ptr [ebx+20]" \
    "fxch st(3)" \
    "fstp dword ptr [edi+12]" \
    "fstp dword ptr [edi+4]" \
    "fstp dword ptr [edi]" \
    "fstp dword ptr [edi+8]" \
    parm [esi] [ebx] [edi] modify exact [8087];
#else
static void TransformVerts(const imm_vertex_t *v, const float *m, float *out, int n)
{
    for (; n > 0; n--, v++, out += 4) {
        float x = v->x, y = v->y, z = v->z;
        out[0] = m[0]*x + m[4]*y + m[8]*z  + m[12];
        out[1] = m[1]*x + m[5]*y + m[9]*z  + m[13];
        out[2] = m[2]*x + m[6]*y + m[10]*z + m[14];
        out[3] = m[3]*x + m[7]*y + m[11]*z + m[15];
    }
}
static void ProjectVert(const float *c4, const float *vp, T_msiVertex *o)
{
    float rw = 1.0f / c4[3];
    o->invW = rw;
    o->x = c4[0] * rw * vp[0] + vp[3];
    o->y = c4[1] * rw * vp[1] + vp[4];
    o->z = c4[2] * rw * vp[2] + vp[5];
}
#endif

/* Clip space -> MSI vertex. One divide. The clamps are belt and braces: points
   exactly on a clip boundary can land a hair outside after rounding, and
   MSI's invW must stay in (0, 32768). */
static BOOL ProjectToMsi(const imm_vertex_t *iv, const float *c4, T_msiVertex *o)
{
    int   b;
    if (FBITS(c4[3]) <= FBITS_0_0001) return FALSE;  /* also catches negative w */
    ProjectVert(c4, s_vp, o);                        /* w > 0.0001, so 1/w < 10000: inside MSI's range */
    b = FBITS(o->x);
    if (b < 0) o->x = 0.0f; else if (b > s_xMaxBits) FBITS(o->x) = s_xMaxBits;
    b = FBITS(o->y);
    if (b < 0) o->y = 0.0f; else if (b > s_yMaxBits) FBITS(o->y) = s_yMaxBits;
    b = FBITS(o->z);
    if (b < 0) o->z = 0.0f; else if (b > FBITS_1_0) o->z = 1.0f;
    o->r = o->mr = iv->r * 255.0f;
    if (FBITS(iv->g) == FBITS(iv->r) && FBITS(iv->b) == FBITS(iv->r)) {
        /* white or grey (the lit world, models): one multiply, then copies */
        int c = FBITS(o->r);
        FBITS(o->g) = c; FBITS(o->mg) = c; FBITS(o->b) = c; FBITS(o->mb) = c;
    } else {
        o->g = o->mg = iv->g * 255.0f;
        o->b = o->mb = iv->b * 255.0f;
    }
    o->u = iv->u; o->v = iv->v;
    return TRUE;
}

/* GL's alpha as MSI's 0-100 screen-door opacity (only used with blending on;
   MSI takes one opacity per triangle, so the three alphas are averaged). */
static BYTE OpacityOf(float a0, float a1, float a2)
{
    float f = (a0 + a1 + a2) * (100.0f / 3.0f) + 0.5f;
    int pct;
    if (FBITS(f) < 0) return 0;
    pct = FastFloor(f > 101.0f ? 101.0f : f);
    return (BYTE)(pct > 100 ? 100 : pct);
}

/* msiRenderTriangle's Opacity is a 0-100 PERCENTAGE (0 = fully transparent,
   100 = fully opaque), msi95.pdf; screen-door, not true alpha blending. */
/* Back-face culling, as GL does it. GLQuake enables GL_CULL_FACE for the 3D
   view and relies on it: alias models (monsters, the view weapon) are sent
   whole, so without culling about half their triangles - the far side - were
   transformed and drawn only to be hidden by the Z buffer. GL decides by the
   triangle's winding on screen (front = counter-clockwise, glFrontFace's
   default, which GLQuake never changes); MSI's y axis runs downwards, so a
   counter-clockwise triangle has a NEGATIVE signed area here. Zero-area
   triangles cover no pixels and are dropped too (only while culling is on). */
static BOOL Culled(const T_msiVertex *a, const T_msiVertex *b, const T_msiVertex *c)
{
    float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    int bits = FBITS(area);
    if ((bits & 0x7FFFFFFF) == 0) return TRUE;           /* +0 / -0: degenerate */
    if (bits < 0) return G.cullMode != GL_BACK;          /* front-facing */
    return G.cullMode != GL_FRONT;                       /* back-facing  */
}

/* The same decision before projecting, from clip-space x, y, w (all three
   w > 0 here): the screen-space signed area has the sign of
   -det[x y w] (the viewport flips y), so front-facing <=> det > 0. Lets a
   culled triangle skip projecting its vertices altogether - in a model
   strip or fan the back-facing half shares few vertices with the front. */
static BOOL CulledClip(int i0, int i1, int i2)
{
    const float *a = s_c4[i0], *b = s_c4[i1], *c = s_c4[i2];
    float det = a[0] * (b[1] * c[3] - c[1] * b[3])
              - b[0] * (a[1] * c[3] - c[1] * a[3])
              + c[0] * (a[1] * b[3] - b[1] * a[3]);
    int bits = FBITS(det);
    if ((bits & 0x7FFFFFFF) == 0) return TRUE;
    if (bits > 0) return G.cullMode != GL_BACK;          /* front-facing */
    return G.cullMode != GL_FRONT;
}

/* Screen-space copy of captured vertex i, projected on first use. Callers
   have reserved arena space (CmdReserve) for it. */
static T_msiVertex *GetProj(int i)
{
    if (s_projTag[i] != s_projGen) {
        T_msiVertex *o = &s_arena[G.nArena++];
        ProjectToMsi(&s_iv[i], s_c4[i], o);
        s_proj[i] = o;
        s_projTag[i] = s_projGen;
    }
    return s_proj[i];
}

static void MakeCVert(int i, cvert_t *c)
{
    c->v = s_iv[i];
    c->cx = s_c4[i][0]; c->cy = s_c4[i][1]; c->cz = s_c4[i][2]; c->cw = s_c4[i][3];
}

/* Project and fan-triangulate a clipped (convex) polygon. A triangle with a
   vertex that cannot be projected is dropped, as before. */
static int s_primCount;      /* vertices in the primitive being drawn */
static void EmitClippedFan(const cvert_t *poly, int n)
{
    int i;
    T_msiVertex *mv;
    if (n < 3) return;
    /* Room for this polygon, and still for the rest of the primitive (its
       vertices and at most as many triangles): DrawTri relies on that. */
    CmdReserve(n + s_primCount, n + s_primCount);
    mv = &s_arena[G.nArena];
    G.nArena += n;
    for (i = 0; i < n; i++)
        s_clipOk[i] = ProjectToMsi(&poly[i].v, &poly[i].cx, &mv[i]);
    for (i = 1; i + 1 < n; i++) {
        if (!s_clipOk[0] || !s_clipOk[i] || !s_clipOk[i + 1]) continue;
        if (G.cullFace && Culled(&mv[0], &mv[i], &mv[i + 1])) { G.stCulled++; continue; }
        RecTri(&mv[0], &mv[i], &mv[i + 1],
               G.blend ? OpacityOf(poly[0].v.a, poly[i].v.a, poly[i + 1].v.a) : MSI_OPACITY_OPAQUE);
    }
}

/* One triangle, by index into the captured, already-transformed vertices.
   Trivially reject if all three are outside the same plane, trivially
   accept if none is outside any plane (cull, then project lazily), clip
   otherwise. */
#define PROJ(i) (s_projTag[i] == s_projGen ? s_proj[i] : GetProj(i))
#define PUSH_TRI(va, vb, vc, op_) do { \
        cmd_t *k_ = &s_cmd[G.nCmd++]; \
        k_->op = CMD_TRI; k_->a = (va); k_->b = (vb); k_->c = (vc); k_->opacity = (op_); \
        G.stTris++; G.stKind[G.triKind]++; } while (0)
static void DrawTri(int i0, int i1, int i2)
{
    unsigned o0 = s_oc[i0], o1 = s_oc[i1], o2 = s_oc[i2];
    cvert_t tri[3];
    const cvert_t *r;
    int n;

    if (o0 & o1 & o2) return;
    if (!(o0 | o1 | o2)) {
        T_msiVertex *a, *b, *c;
        if (G.cullFace && CulledClip(i0, i1, i2)) { G.stCulled++; return; }
        a = PROJ(i0); b = PROJ(i1); c = PROJ(i2);       /* (room was made in DrawCaptured) */
        PUSH_TRI(a, b, c, (BYTE)(G.blend ? OpacityOf(s_iv[i0].a, s_iv[i1].a, s_iv[i2].a) : MSI_OPACITY_OPAQUE));
        return;
    }
    {
        DWORD tc = CY_NOW();
        MakeCVert(i0, &tri[0]); MakeCVert(i1, &tri[1]); MakeCVert(i2, &tri[2]);
        r = ClipPolygon(tri, 3, o0 | o1 | o2, &n);
        CY_ADD(G.cyClip, tc);
    }
    G.stClipped++;
    EmitClippedFan(r, n);
}

/* Blend modes screen-door opacity cannot stand in for. With blending on:
   - ADDITIVE (src ONE or SRC_ALPHA, dst ONE): the result only ever
     brightens the scene. GLQuake draws every dynamic light's glow this way
     (R_RenderDlights, gl_flashblend, on by default): a fan with a dim
     orange centre and a BLACK rim. Additive, black does nothing; drawn
     opaque it is a solid dark disc, and at partial opacity the black rim
     would darken the scene instead of leaving it alone. Skipping loses only
     the glow.
   - MULTIPLICATIVE (src ZERO with dst SRC_COLOR / ONE_MINUS_SRC_COLOR, or
     src DST_COLOR with dst ZERO): darkens by a per-pixel factor, e.g.
     GLQuake's lightmap pass (already skipped via isLightmap; this also
     catches the same blend on anything else).
   Everything else (notably GLQuake's default SRC_ALPHA / ONE_MINUS_SRC_ALPHA,
   used for water, particles and sprites) keeps the alpha-derived opacity
   approximation. */
static BOOL BlendIsUnrepresentable(void)
{
    if (!G.blend) return FALSE;
    if ((G.blendSrc == GL_ONE || G.blendSrc == GL_SRC_ALPHA) && G.blendDst == GL_ONE)
        return TRUE;                                   /* additive */
    if (G.blendSrc == GL_ZERO &&
        (G.blendDst == GL_SRC_COLOR || G.blendDst == GL_ONE_MINUS_SRC_COLOR))
        return TRUE;                                   /* multiplicative */
    if (G.blendSrc == GL_DST_COLOR && G.blendDst == GL_ZERO)
        return TRUE;                                   /* multiplicative */
    return FALSE;
}

/* Is the bound texture one of GLQuake's lightmaps? */
static BOOL BoundTextureIsLightmap(void)
{
    return G.texture2D && G.boundTexture > 0 && G.boundTexture < MAX_TEXTURES &&
           G.textures[G.boundTexture].used && G.textures[G.boundTexture].isLightmap;
}

/* GLQuake's full-view colour flash (R_PolyBlend in gl_rmain.c): damage red,
   item-pickup gold, weapon-fire flash, underwater/slime/lava, powerup tints. It
   is one untextured, alpha-blended GL_QUADS covering the whole view, drawn
   with depth testing OFF while the 3D (perspective) projection is still
   set - 2D menu/HUD drawing has already switched to glOrtho by then, which
   is how Draw_FadeScreen (the darkened menu background) is told apart and
   left alone. MSI has no alpha blending: opacity is screen-door, so a
   partly transparent full-screen quad shows as a pale dithered mesh and,
   because it is a full-screen fill, also costs a great deal of fill rate
   (this is the "flash slows the game dramatically" effect). So it is never
   drawn as such: with the flash on (F12) its colour tints the frame instead,
   see RecordTint. */
static BOOL IsScreenFlashQuad(void)
{
    return G.primType == GL_QUADS && G.blend &&
           !G.texture2D && !G.depthTest && !G.projIsOrtho;
}

/* Screen flash as a tint: instead of drawing the flash as a layer, remember its
   colour and, when the frame is sent, tint everything drawn before it -
   which is exactly what the flash covers (the HUD comes later and stays
   untinted, as in GL). GL blends the flash colour c over the scene with its
   alpha a: scene*(1-a) + c*a. MSI can only multiply (texture x vertex
   colour), so each channel is scaled by (1-a) + a*c instead: the same hue
   shift, no dither and no extra fill. It does not brighten dark areas the
   way the real blend does. Needs the whole-frame command list. */
static void FlushDeferred(void);
/* GLQuake's steady colours for being inside water, slime and lava
   (view.c: cshift_water, cshift_slime, cshift_lava; colour and alpha out
   of 255). V_CalcBlend always composites this "contents" colour first and
   the damage, pickup and powerup colours over it, so it can be split off
   again. It gets its own strength: boosted like a short flash, a colour
   that stays on the whole time you are underwater swamps the view. */
static const float s_contentsShift[3][4] = {
    { 130.0f / 255.0f, 80.0f / 255.0f, 50.0f / 255.0f, 128.0f / 255.0f },   /* water */
    {   0.0f,          25.0f / 255.0f,  5.0f / 255.0f, 150.0f / 255.0f },   /* slime */
    { 255.0f / 255.0f, 80.0f / 255.0f,  0.0f,          150.0f / 255.0f }    /* lava  */
};

/* One flash layer (colour c, alpha a) as a per-channel multiplier. */
static void TintFactor(const float *c, float a, float *f)
{
    int j;
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    for (j = 0; j < 3; j++) {
        float x = (1.0f - a) + a * c[j];
        f[j] = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    }
}

/* Can blend (premultiplied colour pm, alpha a) be contents colour k with
   other colours over it? If so, gives what is left (colour rest, alpha
   *ar). maxRest limits how much may be left. */
static BOOL SplitContents(int k, float a, const float *pm, float maxRest, float *rest, float *ar)
{
    const float *s = s_contentsShift[k];
    float r, pr[3];
    int j;
    if (a < s[3] - 0.004f) return FALSE;
    r = 1.0f - (1.0f - a) / (1.0f - s[3]);
    if (r < 0.0f) r = 0.0f;
    if (r > maxRest) return FALSE;
    for (j = 0; j < 3; j++) {
        pr[j] = pm[j] - s[j] * s[3] * (1.0f - r);
        if (pr[j] < -0.006f || pr[j] > r + 0.006f) return FALSE;
    }
    for (j = 0; j < 3; j++) rest[j] = r > 0.0001f ? pr[j] / r : 0.0f;
    *ar = r;
    return TRUE;
}

static void RecordTint(void)
{
    float a = G.curA, pm[3], rest[3], f[3], g[3], ar = 0.0f;
    int k, j, found = -1;
    BOOL steady;
    if (!G.buffered) return;
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    pm[0] = G.curR * a; pm[1] = G.curG * a; pm[2] = G.curB * a;
    rest[0] = G.curR; rest[1] = G.curG; rest[2] = G.curB;
    G.tintSeen = TRUE;
    /* Already in water (slime, lava) last frame: take that colour out
       whatever is drawn over it. Otherwise accept an exact match (the
       colour on its own), or a match with a powerup colour over it when
       the blend is the same as last frame's: damage and pickup flashes
       fade every frame, and a big one can by chance look like water. */
    steady = fabs(G.curR - G.lastBlend[0]) < 0.002f && fabs(G.curG - G.lastBlend[1]) < 0.002f &&
             fabs(G.curB - G.lastBlend[2]) < 0.002f && fabs(a - G.lastBlend[3]) < 0.002f;
    G.lastBlend[0] = G.curR; G.lastBlend[1] = G.curG; G.lastBlend[2] = G.curB; G.lastBlend[3] = a;
    if (G.contentsLock >= 0 && SplitContents(G.contentsLock, a, pm, 1.0f, rest, &ar))
        found = G.contentsLock;
    for (k = 0; k < 3 && found < 0; k++)
        if (SplitContents(k, a, pm, steady ? 0.45f : 0.02f, rest, &ar))
            found = k;
    G.contentsLock = found;
    if (found >= 0) a = ar;
    FlushDeferred();                    /* held-back world polygons are drawn before the flash too */
    TintFactor(rest, a * G.tintGain, f);           /* the flashes: GLQuake's alpha x strength (3) */
    if (found >= 0) {
        const float *c = s_contentsShift[found];
        TintFactor(c, c[3] * G.waterGain, g);           /* underwater: x1 by default */
        for (j = 0; j < 3; j++) f[j] *= g[j];
        G.stTintsWater++;
    }
    if (G.tintPending) { G.tintR *= f[0]; G.tintG *= f[1]; G.tintB *= f[2]; }
    else               { G.tintR = f[0];  G.tintG = f[1];  G.tintB = f[2]; }
    G.tintPending = TRUE;
    G.tintArena = G.nArena;
    G.tintParams = G.nParams;
    G.stTints++;
}

/* Decided once per glBegin so glVertex/glTexCoord calls for a primitive
   that will not be drawn can return immediately (GLQuake issues its whole
   lightmap pass, one glBegin/glEnd per lightmapped surface, in addition to
   the base texture pass, and a glow fan per dynamic light - all of it used
   to be collected, transformed-nothing and then thrown away at glEnd). */
static BOOL ShouldConsume(void);   /* lightmap-pass polygon we can use; defined below */
static BOOL ShouldDefer(void);
static BOOL ShouldSkipPrimitive(void)
{
    if (ShouldConsume())                     return FALSE; /* read, not drawn */
    if (G.blend && BoundTextureIsLightmap()) return TRUE;
    if (BlendIsUnrepresentable())            return TRUE;
    if (IsScreenFlashQuad()) {
        /* never drawn as a layer (MSI would show it as a dithered mesh); with
           the flash on, its colour tints the frame instead */
        if (G.flashOn) RecordTint();
        return TRUE;
    }
    return FALSE;
}

/* Decompose the captured glBegin(...) .. glEnd() primitive into triangles,
   clip them, and submit each one. */
static void DrawCaptured(const imm_vertex_t *verts, int count, GLenum prim)
{
    int i;

    if (count < 2) return;

    {
        DWORD ts = CY_NOW();
        double msiBefore = G.cyFrameCalls + G.cyState;   /* MSI calls in here are counted there */
        EnsureFrameOpen();
        if (!s_forceMVP) UpdateMVPIfDirty();
        SetupProjection();
        CY_ADD(G.cySetup, ts);
        G.cySetup -= (G.cyFrameCalls + G.cyState) - msiBefore;
    }

    /* Room for everything this primitive can need when nothing is clipped
       (one projected vertex each, never more triangles than vertices), so
       the per-triangle code need not check. Clipping makes its own room. */
    s_primCount = count;
    CmdReserve(count, count + 8);           /* + 8: state changes, a cache wait */

    /* Transform every captured vertex exactly once, and project the ones
       on screen straight into MSI's vertex format. */
    s_iv = verts;
    s_projGen++;                 /* new vertices: nothing projected yet */
    {
        const float *m = s_forceMVP ? s_forceMVP->m : G.cachedMVP.m;
        DWORD tx = CY_NOW();
        TransformVerts(verts, m, s_c4[0], count);
        for (i = 0; i < count; i++) {
            const float *o = s_c4[i];
            int iw = FBITS(o[3]), b;
            unsigned oc = 0;
            if (iw > FBITS_0_0001) {
                /* In front of the eye: outside a plane <=> |x| > w (|y|, |z|
                   likewise), and the sign says which side. Plain integer
                   compares on the stored values - see FBITS. */
                b = FBITS(o[2]); if ((b & 0x7FFFFFFF) > iw) oc  = b < 0 ? 1u : 2u;    /* near, far   */
                b = FBITS(o[0]); if ((b & 0x7FFFFFFF) > iw) oc |= b < 0 ? 4u : 8u;    /* left, right */
                b = FBITS(o[1]); if ((b & 0x7FFFFFFF) > iw) oc |= b < 0 ? 16u : 32u;  /* bottom, top */
            } else {
                /* Behind the eye (or w ~ 0): the signs of the plane distances. */
                float d0 = o[3] + o[2], d1 = o[3] - o[2], d2 = o[3] + o[0], d3 = o[3] - o[0], d4 = o[3] + o[1], d5 = o[3] - o[1];
                oc =  ((unsigned int)FBITS(d0) >> 31)
                   | (((unsigned int)FBITS(d1) >> 31) << 1)
                   | (((unsigned int)FBITS(d2) >> 31) << 2)
                   | (((unsigned int)FBITS(d3) >> 31) << 3)
                   | (((unsigned int)FBITS(d4) >> 31) << 4)
                   | (((unsigned int)FBITS(d5) >> 31) << 5);
                /* on screen but not projectable (w ~ 0): let the clipper decide */
                if (!oc) oc = 1u;
            }
            /* Projection itself happens later, only for vertices of
               triangles that are actually drawn (GetProj). */
            s_oc[i] = (unsigned char)oc;
        }
        CY_ADD(G.cyXform, tx);
    }

    /* Texture and other MSI state for this primitive. */
    {
        DWORD ts = CY_NOW();
        double msiBefore = G.cyFrameCalls + G.cyState;
        BindCurrentTextureForRender();
        CY_ADD(G.cySetup, ts);
        G.cySetup -= (G.cyFrameCalls + G.cyState) - msiBefore;
    }

    switch (prim) {
    case GL_TRIANGLES:
        for (i = 0; i + 2 < count; i += 3)
            DrawTri(i, i + 1, i + 2);
        break;

    case GL_TRIANGLE_STRIP:
        for (i = 0; i + 2 < count; i++) {
            if (i & 1) DrawTri(i + 1, i, i + 2);
            else       DrawTri(i, i + 1, i + 2);
        }
        break;

    case GL_QUADS:
        for (i = 0; i + 3 < count; i += 4) {
            DrawTri(i, i + 1, i + 2);
            DrawTri(i, i + 2, i + 3);
        }
        break;

    case GL_TRIANGLE_FAN:
        /* Alias-model fans are NOT convex polygons, so each triangle is
           clipped on its own rather than clipping the fan as one shape. */
        for (i = 1; i + 1 < count; i++)
            DrawTri(0, i, i + 1);
        break;

    case GL_POLYGON:
        /* Every Quake BSP surface. GL requires these to be convex, so the
           polygon can be clipped as a whole (fewer triangles emitted than
           clipping each fan triangle separately). Oversized ones fall back
           to per-triangle clipping. */
        if (count <= POLY_MAX) {
            unsigned orAll = 0, andAll = 0x3Fu;
            const cvert_t *r;
            int n;
            for (i = 0; i < count; i++) { orAll |= s_oc[i]; andAll &= s_oc[i]; }
            if (andAll) break;                       /* wholly outside one plane */
            if (!orAll) {
                T_msiVertex *a = PROJ(0), *b = PROJ(1), *c;
                for (i = 1; i + 1 < count; i++, b = c) {
                    c = PROJ(i + 1);
                    if (G.cullFace && Culled(a, b, c)) { G.stCulled++; continue; }
                    PUSH_TRI(a, b, c, (BYTE)(G.blend ? OpacityOf(verts[0].a, verts[i].a, verts[i + 1].a) : MSI_OPACITY_OPAQUE));
                }
                break;
            }
            {
                DWORD tc = CY_NOW();
                for (i = 0; i < count; i++) MakeCVert(i, &s_clipIn[i]);
                r = ClipPolygon(s_clipIn, count, orAll, &n);
                CY_ADD(G.cyClip, tc);
            }
            G.stClipped++;
            EmitClippedFan(r, n);
        } else {
            for (i = 1; i + 1 < count; i++)
                DrawTri(0, i, i + 1);
        }
        break;

    case GL_LINES:
        /* Rare in GLQuake (a couple of debug/menu paths). Only lines
           wholly on screen are drawn - MSI does no clipping. */
        for (i = 0; i + 1 < count; i += 2) {
            const T_msiVertex *sa, *sb;
            DWORD color, xy0, xy1;
            cmd_t *k;
            if (s_oc[i] | s_oc[i + 1]) continue;
            CmdReserve(2, 1);
            sa = GetProj(i); sb = GetProj(i + 1);
            color = PackFramebufferColor(sa->r, sa->g, sa->b);
            /* Low word = x, high word = y - matches the SDK's own
               PT(x,y) macro exactly, so plain MAKELONG is correct here. */
            xy0 = MAKELONG((short)sa->x, (short)sa->y);
            xy1 = MAKELONG((short)sb->x, (short)sb->y);
            k = CmdPush(CMD_LINE);
            k->x0 = color; k->x1 = xy0; k->x2 = xy1;
        }
        break;

    default:
        break; /* GL_POINTS etc: not used by GLQuake's core render path */
    }
    if (!G.buffered) CmdSubmit();
}

/* ------------------------------------------------------------------------
 * Deferred world polygons: per-vertex lighting from GLQuake's lightmaps
 *
 * GLQuake (without multitexture) draws the world twice: first every polygon
 * textured at full brightness (glColor3f(1,1,1)), then, at the end of
 * R_DrawWorld, a second pass of the SAME polygons using the lightmap
 * textures with a multiplicative blend (R_BlendLightmaps). MSI cannot do
 * that blend, so without what follows the world would be fullbright.
 *
 * What is done instead: opaque textured GL_POLYGONs (the base pass) are held
 * back instead of being drawn. When the lightmap pass arrives, each of its
 * polygons is matched to its held-back twin by vertex position (the two
 * passes use the very same float positions), the lightmap is sampled at
 * each vertex, and the result is applied as that vertex's colour, which MSI
 * multiplies into the texture (texture mode MODULATE, forced for lit
 * polygons - GLQuake itself uses REPLACE for the world). The held-back
 * polygons are then drawn, in their original order, at the next draw of any
 * other kind, at a state change that would alter how they draw, or at buffer
 * swap. Anything that finds no match (sky, water, anything unusual) is
 * simply drawn fullbright, as before: nothing can go missing.
 *
 * Quality: lighting is per vertex, smooth across each polygon between its
 * corners. Two things keep that close to GLQuake's own lightmaps:
 *  - The brightness for a corner is read three quarters of a lightmap texel
 *    in from it (LIGHT_INSET). A polygon's corners are mostly where walls meet,
 *    and Quake's lightmaps are darkest in exactly that outermost texel:
 *    reading the corner itself makes whole surfaces about a quarter too
 *    dark. (Going further in starts to show a step where one
 *    wall is made of two polygons.)
 *  - A polygon whose middle is clearly brighter or darker than its corners
 *    suggest (a pool of light on a floor) also gets a vertex in its centre
 *    and is drawn as a fan around it: two more triangles. Its edges are not
 *    touched, so no cracks can open towards its neighbours.
 * ------------------------------------------------------------------------ */

typedef struct {
    int    first, n;          /* vertices in s_defVert */
    GLuint tex;
    BOOL   depthTest, lit, blend, cull;
    GLenum prim;              /* GL_POLYGON, or GL_TRIANGLE_FAN (underwater surfaces) */
    GLenum cullMode;
    DWORD  depthCompare;
    GLenum texEnv;
    int    mvp;               /* index into s_defMVP */
    int    bucket, next;      /* hash chain (1-based indices, 0 = end) */
    int    centre;            /* index in s_defVert of a lit centre vertex, or -1 */
} defpoly_t;

static defpoly_t    s_defPoly[DEF_MAX_POLYS];
static imm_vertex_t s_defVert[DEF_MAX_VERTS];
static mat4_t       s_defMVP[DEF_MAX_MVPS];

static unsigned HashPos(const imm_vertex_t *v)
{
    unsigned a, b, c, h;
    memcpy(&a, &v->x, 4); memcpy(&b, &v->y, 4); memcpy(&c, &v->z, 4);
    /* Positions are mostly whole numbers, so what tells them apart is in the
       upper bits. No multiplications: they take a Pentium 10 cycles each. */
    h = (a >> 11) ^ (b >> 14) ^ (c >> 8) ^ (a >> 19) ^ (b >> 6) ^ (c >> 17);
    return h & (DEF_HASH - 1);
}

static BOOL SamePositions(const imm_vertex_t *a, const imm_vertex_t *b, int n)
{
    int i;
    /* Both passes hand over the very same floats, so bit-equality is equality. */
    for (i = 0; i < n; i++)
        if (FBITS(a[i].x) != FBITS(b[i].x) || FBITS(a[i].y) != FBITS(b[i].y) ||
            FBITS(a[i].z) != FBITS(b[i].z))
            return FALSE;
    return TRUE;
}

#define LM_SIZE 128             /* GLQuake's lightmaps are 128x128 (BLOCK_WIDTH, BLOCK_HEIGHT) */
/* Bilinear brightness (0..1) of a lightmap at texture coordinate (u,v).
   Texels are stored inverted (255 - light); luxel centres sit at +0.5. */
static float s_byteToFloat[256]; /* n / 255, for glColor3ubv / 4ubv */
static float s_frac[256];        /* n / 256 */
static float s_lumTab[256];     /* stored lightmap byte -> brightness 0..1 (GLQuake stores 255 - light) */
static void InitLumTab(void)
{
    int i;
    for (i = 0; i < 256; i++) {
        s_lumTab[i] = (float)(255 - i) * (1.0f / 255.0f);
        s_frac[i] = (float)i * (1.0f / 256.0f);
        s_byteToFloat[i] = (float)i / 255.0f;
    }
}

static float SampleLight(const gltexture_t *lm, float u, float v)
{
    /* Texel position in 1/256ths, by adding 2^15 * 1.5: for 0..127 the low
       mantissa bits of the sum are then the position itself, without any
       float -> int conversion. */
    float x = u * (float)LM_SIZE + (49152.0f - 0.5f);
    float y = v * (float)LM_SIZE + (49152.0f - 0.5f);
    int ix = FBITS(x) - 0x47400000, iy = FBITS(y) - 0x47400000;
    const BYTE *row0, *row1;
    float fx, fy, a, b, c, d;
    int x0;

    /* clamp to the texels: 0 .. LM_SIZE-1 */
    if (ix < 0) ix = 0; else if (ix > (LM_SIZE - 1) * 256) ix = (LM_SIZE - 1) * 256;
    if (iy < 0) iy = 0; else if (iy > (LM_SIZE - 1) * 256) iy = (LM_SIZE - 1) * 256;
    x0 = ix >> 8;
    fx = s_frac[ix & 255]; fy = s_frac[iy & 255];
    row0 = lm->lum + (iy >> 8) * LM_SIZE + x0;
    row1 = row0 + (iy < (LM_SIZE - 1) * 256 ? LM_SIZE : 0);
    x0 = ix < (LM_SIZE - 1) * 256 ? 1 : 0;
    /* brightness straight from a 256-entry table: no byte -> float
       conversions, and the inversion is folded in (it is affine, so
       interpolating brightness equals inverting the interpolated byte) */
    a = s_lumTab[row0[0]]; b = s_lumTab[row0[x0]];
    c = s_lumTab[row1[0]]; d = s_lumTab[row1[x0]];
    a += (b - a) * fx;
    c += (d - c) * fx;
    return a + (c - a) * fy;
}

/* The order to draw the held-back polygons in. The picture does not depend
   on it (the depth buffer decides what is seen), but the work for the card
   does: a surface drawn after the one hiding it is rejected by the depth
   test, a surface drawn before it is drawn for nothing. GLQuake groups the
   world by texture and hands each group over farthest first - the worst
   order. So each texture's polygons are drawn in reverse, nearest first, and
   the groups with the nearest polygons (on average) go first. The number of
   texture changes stays the same.
   Only the world itself (the polygons under the first matrix) is reordered,
   and see-through ones (the upper sky layer) keep their place after it. */
static int s_order[DEF_MAX_POLYS];
#define MAX_GROUPS 256
static void OrderDeferred(int n)
{
    static struct { int first, count; float depth; } grp[MAX_GROUPS];
    static short rank[MAX_GROUPS];
    int i, j, k, nWorld = 0, nGrp = 0, out = 0;
    const float *m = s_defMVP[0].m;

    while (nWorld < n && s_defPoly[nWorld].mvp == 0) nWorld++;
    for (i = 0; i < nWorld && nGrp < MAX_GROUPS; i = j) {
        const defpoly_t *a = &s_defPoly[i];
        float sum = 0.0f;
        if (a->blend) { j = i + 1; continue; }
        for (j = i; j < nWorld && s_defPoly[j].tex == a->tex && !s_defPoly[j].blend; j++) {
            const imm_vertex_t *v = &s_defVert[s_defPoly[j].first];
            sum += m[3] * v->x + m[7] * v->y + m[11] * v->z + m[15];     /* depth of its first corner */
        }
        grp[nGrp].first = i; grp[nGrp].count = j - i;
        grp[nGrp].depth = sum / (float)(j - i);
        for (k = nGrp; k > 0 && grp[rank[k - 1]].depth > grp[nGrp].depth; k--) rank[k] = rank[k - 1];
        rank[k] = (short)nGrp;
        nGrp++;
    }
    if (i < nWorld) {                       /* too many groups to sort: leave everything as it came */
        for (i = 0; i < n; i++) s_order[i] = i;
        return;
    }
    for (k = 0; k < nGrp; k++)
        for (j = grp[rank[k]].first + grp[rank[k]].count - 1; j >= grp[rank[k]].first; j--)
            s_order[out++] = j;
    for (i = 0; i < nWorld; i++)
        if (s_defPoly[i].blend) s_order[out++] = i;
    for (; i < n; i++) s_order[out++] = i;
}

/* A lit polygon with a centre vertex, as a fan around it - unless it is so
   small on screen that nobody could tell. */
static BOOL DrawWithCentre(const defpoly_t *p)
{
    static imm_vertex_t fan[DEF_POLY_CAP + 2];
    const imm_vertex_t *c = &s_defVert[p->centre], *v = &s_defVert[p->first];
    const float *m = s_defMVP[p->mvp].m;
    float w = m[3] * c->x + m[7] * c->y + m[11] * c->z + m[15];
    float r = (float)(fabs(v->x - c->x) + fabs(v->y - c->y) + fabs(v->z - c->z));
    if (r * G.svW < w * 24.0f) return FALSE;     /* under about 12 pixels from centre to corner */
    fan[0] = *c;
    memcpy(&fan[1], v, (size_t)p->n * sizeof(imm_vertex_t));
    fan[p->n + 1] = v[0];
    DrawCaptured(fan, p->n + 2, GL_TRIANGLE_FAN);
    G.stCentres++;
    return TRUE;
}

/* Draw everything held back, then forget it. */
static void FlushDeferredBody(void)
{
    int i, n = G.defPolys;
    BOOL sTex = G.texture2D, sDepth = G.depthTest, sBlend = G.blend, sCull = G.cullFace;
    GLenum sCullMode = G.cullMode;
    GLuint sBound = G.boundTexture;
    DWORD sCmp = G.depthCompare;
    GLenum sEnv = G.texEnvMode;

    if (!n) return;
    if (!G.minimized) {
        G.texture2D = TRUE;
        if (G.sortWorld) OrderDeferred(n);
        for (i = 0; i < n; i++) {
            defpoly_t *p = &s_defPoly[G.sortWorld ? s_order[i] : i];
            G.blend        = p->blend;
            G.cullFace     = p->cull;
            G.cullMode     = p->cullMode;
            G.boundTexture = p->tex;
            G.depthTest    = p->depthTest;
            G.depthCompare = p->depthCompare;
            G.texEnvMode   = p->lit ? GL_MODULATE : p->texEnv;
            s_forceMVP     = &s_defMVP[p->mvp];
            G.triKind      = p->lit ? KIND_WORLD_LIT : KIND_WORLD;
            if (p->centre < 0 || !DrawWithCentre(p))
                DrawCaptured(&s_defVert[p->first], p->n, p->prim);
        }
        s_forceMVP = NULL;
    }
    for (i = 0; i < n; i++)
        G.defHead[s_defPoly[i].bucket] = 0;
    G.defPolys = G.defVerts = G.defMvps = 0;

    G.texture2D = sTex; G.depthTest = sDepth; G.blend = sBlend;
    G.boundTexture = sBound; G.depthCompare = sCmp; G.texEnvMode = sEnv;
    G.cullFace = sCull; G.cullMode = sCullMode;
}

static void FlushDeferred(void)
{
    if (!G.defPolys) return;
    RenderEnter();
    FlushDeferredBody();
    RenderLeave();
}

/* glEnd of a held-back base-pass polygon. */
static void DeferCaptured(void)
{
    int n = G.vertCount, b;
    defpoly_t *p;

    /* (room was made at glBegin, and the vertices are already in place) */
    UpdateMVPIfDirty();
    /* Usually the matrix has not been recomputed since the last polygon: a
       counter says so without comparing 64 bytes. */
    if (!G.defMvps ||
        (G.defMvpSerial != G.mvpSerial &&
         memcmp(&s_defMVP[G.defMvps - 1], &G.cachedMVP, sizeof(mat4_t)))) {
        s_defMVP[G.defMvps++] = G.cachedMVP;
    }
    G.defMvpSerial = G.mvpSerial;

    p = &s_defPoly[G.defPolys++];
    p->first = G.defVerts; p->n = n;
    G.defVerts += n;
    p->tex = G.boundTexture; p->depthTest = G.depthTest; p->blend = G.blend;
    p->cull = G.cullFace; p->cullMode = G.cullMode; p->prim = G.primType;
    p->depthCompare = G.depthCompare; p->texEnv = G.texEnvMode;
    p->mvp = G.defMvps - 1; p->lit = FALSE; p->centre = -1;
    b = (int)HashPos(&s_defVert[p->first]);
    p->bucket = b; p->next = G.defHead[b]; G.defHead[b] = G.defPolys;
    G.stDeferred++;
}

/* Brightness for each corner of p (its lightmap coordinates are in G.verts),
   and a centre vertex if the middle needs one - see "Quality" above. */
#define LIGHT_INSET   (0.75f / (float)LM_SIZE)
#define LIGHT_INSET1  (1.0f / (float)LM_SIZE)      /* without centre vertices */
#define CENTRE_LIMIT  0.05f          /* how far off the middle may be, 1 = full brightness */
static void LightPolygon(defpoly_t *p, const gltexture_t *lm)
{
    imm_vertex_t *dv = &s_defVert[p->first], *c;
    int n = p->n, i;
    float cu = 0.0f, cv = 0.0f, k, sum = 0.0f, mid, inset = G.lightDetail >= 2 ? LIGHT_INSET : LIGHT_INSET1;

    if (G.lightDetail <= 0) {                       /* at the corner itself */
        for (i = 0; i < n; i++) {
            float br = SampleLight(lm, G.verts[i].u, G.verts[i].v);
            dv[i].r *= br; dv[i].g *= br; dv[i].b *= br;
        }
        return;
    }
    for (i = 0; i < n; i++) { cu += G.verts[i].u; cv += G.verts[i].v; }
    k = 1.0f / (float)n;
    cu *= k; cv *= k;
    for (i = 0; i < n; i++) {
        /* towards the middle by the inset in each direction, but not past it */
        float u = G.verts[i].u, v = G.verts[i].v, d, br;
        d = cu - u;
        if ((FBITS(d) & 0x7FFFFFFF) > FBITS(inset)) FBITS(d) = FBITS(inset) | (FBITS(d) & 0x80000000);
        u += d;
        d = cv - v;
        if ((FBITS(d) & 0x7FFFFFFF) > FBITS(inset)) FBITS(d) = FBITS(inset) | (FBITS(d) & 0x80000000);
        v += d;
        br = SampleLight(lm, u, v);
        sum += br;
        dv[i].r *= br; dv[i].g *= br; dv[i].b *= br;
    }
    if (G.lightDetail < 2) return;
    mid = SampleLight(lm, cu, cv);
    if (fabs(mid - sum * k) < CENTRE_LIMIT || G.defVerts + 1 + DEF_POLY_CAP > DEF_MAX_VERTS) return;
    p->centre = G.defVerts++;
    c = &s_defVert[p->centre];
    memset(c, 0, sizeof(*c));
    for (i = 0; i < n; i++) {
        c->x += dv[i].x; c->y += dv[i].y; c->z += dv[i].z;
        c->u += dv[i].u; c->v += dv[i].v;
    }
    c->x *= k; c->y *= k; c->z *= k; c->u *= k; c->v *= k;
    c->r = c->g = c->b = mid; c->a = dv[0].a;
}

/* glEnd of a lightmap-pass polygon: light its held-back base twin. */
static void ConsumeLightmapPoly(void)
{
    const gltexture_t *lm = &G.textures[G.boundTexture];
    int n = G.vertCount, idx;

    if (n < 3 || !lm->lum) return;
    for (idx = G.defHead[HashPos(&G.verts[0])]; idx; idx = s_defPoly[idx - 1].next) {
        defpoly_t *p = &s_defPoly[idx - 1];
        if (!p->lit && p->n == n && SamePositions(&s_defVert[p->first], G.verts, n)) {
            LightPolygon(p, lm);
            p->lit = TRUE;
            G.stLit++;
            return;
        }
    }
}

/* Lightmap-pass polygon whose brightness can be applied? (stock GLQuake:
   GL_POLYGON, GL_LUMINANCE lightmap, blend ZERO / ONE_MINUS_SRC_COLOR) */
static BOOL ShouldConsume(void)
{
    return G.lightEnabled && (G.primType == GL_POLYGON || G.primType == GL_TRIANGLE_FAN) && G.blend &&
           G.blendSrc == GL_ZERO && G.blendDst == GL_ONE_MINUS_SRC_COLOR &&
           BoundTextureIsLightmap() && G.textures[G.boundTexture].lum;
}

/* Base-pass world polygon to hold back? Textured and depth-tested; blended
   ones too (GLQuake's sky is drawn in two layers, the second blended, in the
   middle of the world pass - treating that as "some other kind of draw" used
   to flush everything held so far before the lightmap pass had arrived, so
   every surface drawn before the sky came out unlit whenever sky was in
   view). Blend modes that are skipped anyway never get here. */
static BOOL ShouldDefer(void)
{
    const gltexture_t *t;
    if (!G.lightEnabled || G.minimized) return FALSE;
    /* World surfaces under water (SURF_UNDERWATER) are not GL_POLYGONs:
       GLQuake warps them and draws BOTH passes as GL_TRIANGLE_FAN
       (DrawGLWaterPoly / DrawGLWaterPolyLightmap in gl_rsurf.c). If
       those fans were not held back and matched too, every surface in a
       water-filled area - the floor and walls of a pool, seen from above or
       below - would be drawn fullbright. Alias models are fans too, but GLQuake
       draws them with GL_MODULATE (per-vertex shading), the world with
       GL_REPLACE: only REPLACE fans are world surfaces. */
    if (G.primType != GL_POLYGON &&
        !(G.primType == GL_TRIANGLE_FAN && G.texEnvMode == GL_REPLACE && !G.projIsOrtho))
        return FALSE;
    if (!G.texture2D || !G.depthTest) return FALSE;
    if (G.boundTexture == 0 || G.boundTexture >= MAX_TEXTURES) return FALSE;
    t = &G.textures[G.boundTexture];
    return t->used && !t->isLightmap && t->pixels565;
}

/* Decompose the captured glBegin(...) .. glEnd() primitive into triangles,
   clip them, and submit each one. */
static void FlushPrimitive(void)
{
    int count = G.vertCount;

    if (count < 2) { G.vertCount = 0; G.consumePrim = G.deferPrim = FALSE; return; }

    /* Decided at glBegin (ShouldSkipPrimitive): lightmap pass, additive /
       multiplicative blends and the screen-flash quad are not drawn, and
       their vertices were not even collected. */
    if (G.skipPrim || G.minimized) {
        G.vertCount = 0;
        G.consumePrim = G.deferPrim = FALSE;
        return;
    }
    if (G.consumePrim) {
        DWORD t0 = CY_NOW();
        ConsumeLightmapPoly();
        CY_ADD(G.cyLight, t0);
        G.consumePrim = FALSE; G.vertCount = 0; return;
    }
    if (G.deferPrim)   {
        DWORD td = CY_NOW();
        DeferCaptured();
        CY_ADD(G.cyDefer, td);
        G.deferPrim = FALSE; G.vertCount = 0; return;
    }

    if (G.projIsOrtho)                  G.triKind = KIND_2D;
    else if (G.primType == GL_POLYGON)  G.triKind = KIND_WORLD;
    else if (G.primType == GL_TRIANGLE_FAN || G.primType == GL_TRIANGLE_STRIP) G.triKind = KIND_MODEL;
    else if (G.primType == GL_TRIANGLES) G.triKind = KIND_PARTICLE;
    else if (G.primType == GL_QUADS)    G.triKind = KIND_SPRITE;
    else                                G.triKind = KIND_OTHER;
    DrawCaptured(G.verts, count, G.primType);
    G.vertCount = 0;
}

/* ==========================================================================
 *  Exported OpenGL / WGL entry points
 *
 *  Only the functions GLQuake's gl_vidnt.c and gl_*.c actually call are
 *  implemented. See README.md for how that list was determined and what
 *  to add if a linker error shows an entry point we missed.
 * ========================================================================== */

#ifdef __cplusplus
extern "C" {
#endif

/* ---- WGL / pixel format plumbing ------------------------------------- */

/* The only display modes MSI95 supports (msi95.pdf, "Screen Resolution"
   table): 512x384, 640x400 and 640x480, all 16-bit. msiInit takes the size
   from GLQuake's window, so ANY other GLQuake video mode (320x240, 800x600,
   ...) made msiInit fail, wglCreateContext return NULL, and GLQuake print
   its generic - and here quite misleading - "make sure you are in 65535
   color mode" message. GLQuake persists the last chosen video mode in
   config.cfg, so one trip through its Video menu could make this fail on
   every later launch. Rather than fail, pick the nearest supported mode
   (smallest one at least as large as the request, else 640x480) and scale
   GLQuake's coordinates to fill it - see UpdateScreenViewport. */
static const struct { int w, h; } k_msiModes[] = { {512, 384}, {640, 400}, {640, 480} };
#define NUM_MSI_MODES 3

static void ChooseMsiMode(int gw, int gh, int *mw, int *mh)
{
    int i, best = -1;
    for (i = 0; i < NUM_MSI_MODES; i++)
        if (k_msiModes[i].w == gw && k_msiModes[i].h == gh) {
            *mw = gw; *mh = gh; return;
        }
    for (i = 0; i < NUM_MSI_MODES; i++)
        if (k_msiModes[i].w >= gw && k_msiModes[i].h >= gh &&
            (best < 0 || k_msiModes[i].w * k_msiModes[i].h <
                         k_msiModes[best].w * k_msiModes[best].h))
            best = i;
    if (best < 0) best = NUM_MSI_MODES - 1; /* larger than anything supported: 640x480 */
    *mw = k_msiModes[best].w;
    *mh = k_msiModes[best].h;
}

/* MSI95 writes its own diagnostics (every msiInit failure has a specific
   message: "Can't get exclusive full screen mode", "Can't set Display
   Mode", "Can't create the Z buffer surface", ...) to a file named
   msidebug.log in the current directory when msiDBG_DumpToFile is passed
   to msiInit. NOTE the name: the SDK header's comment says MSIDBUG.LOG,
   but the string inside Msi95.dll itself is "msidebug.log". After a failed msiInit,
   read the tail of that file back so the reason can be shown directly. */
static void ReadMsiLogTail(char *out, int outSize)
{
    FILE *f;
    long len, start;
    size_t n;
    char *nl;

    out[0] = 0;
    f = fopen("msidebug.log", "rb");
    if (!f) {
        strcpy(out, "(no msidebug.log was written in the current directory)");
        return;
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    start = (len > outSize - 1) ? len - (outSize - 1) : 0;
    fseek(f, start, SEEK_SET);
    n = fread(out, 1, (size_t)(outSize - 1), f);
    out[n] = 0;
    fclose(f);
    if (start > 0 && (nl = strchr(out, '\n')) != NULL)   /* drop a cut-off first line */
        memmove(out, nl + 1, strlen(nl + 1) + 1);
    if (!out[0])
        strcpy(out, "(msidebug.log exists but is empty)");
}

/* ------------------------------------------------------------------------
 * MSI's full-screen window and keyboard / mouse input
 *
 * msiInit creates its own full-screen DirectDraw window and that window
 * takes the focus - GLQuake's own window (the one its message handler,
 * MainWndProc, lives on) is left behind it, inactive. Windows delivers every
 * key and mouse-button message to the focused window, so with the default
 * window procedure (msiInit's lpWindowProc = NULL) none of them ever reached
 * GLQuake, and GLQuake also believed it had lost the focus (WM_ACTIVATE
 * "inactive"), so it never captured the mouse. Pressing Alt-F4 on MSI's
 * window "fixed" the keyboard only because DefWindowProc turned it into
 * WM_CLOSE and destroyed that window, handing the focus back to GLQuake's -
 * while MSI kept (not) rendering into the dead display.
 *
 * Fix: give msiInit a window procedure that hands the input messages to
 * GLQuake's window procedure, tells GLQuake when it gains/loses the focus,
 * never lets the window be closed from outside, and notes MSI's own
 * minimise/restore (Alt-Tab) so the lost texture cache is rebuilt. Anything
 * else goes to DefWindowProc, exactly as Matrox's own samples do.
 * ------------------------------------------------------------------------ */

/* Everything MSI loses on Alt-Tab (texture cache, back buffer) has to be
   rebuilt: forget what is resident and what state the hardware is in. */
static void InvalidateHardwareCaches(void)
{
    int i;
    CmdDiscard();
    for (i = 0; i < MAX_TEXTURES; i++)
        G.textures[i].resident = FALSE;
    G.texHeapCursor = 0;
    G.hw.valid = FALSE;
    G.palDirty = TRUE;
}

#define VK_LIGHT_KEY 0x7A   /* F11: lightmap lighting on/off */
#define VK_FLASH_KEY 0x7B   /* F12: screen flash (pickups, damage, firing) on/off */

/* Run-time lighting switch (F11). Switching off: anything held back is
   drawn first, then the world is drawn fullbright and the lightmap pass is
   skipped again, which saves the held-back list and the per-vertex sampling.
   Messages are only handled between frames (GLQuake pumps them from its main
   loop), so nothing is half-drawn when this runs. */
static void ToggleLighting(void)
{
    FlushDeferred();
    G.lightEnabled = !G.lightEnabled;
    if (G.statsOn) {
        FILE *f = fopen("minimsi_stats.txt", "a");
        if (f) { fputs(G.lightEnabled ? "--- lighting switched ON (F11)\n" : "--- lighting switched OFF (F11)\n", f); fclose(f); }
    }
}

/* Run-time switch for GLQuake's full-view colour flash (F12): pickups,
   damage, weapon fire, underwater and powerup colours, shown as a tint (see
   RecordTint). MINIMSI.FLASH sets the strength, or 0 to start with it off. */
static void ToggleFlash(void)
{
    G.flashOn = !G.flashOn;
    if (G.statsOn) {
        FILE *f = fopen("minimsi_stats.txt", "a");
        if (f) { fputs(G.flashOn ? "--- screen flash switched ON (F12)\n" : "--- screen flash switched OFF (F12)\n", f); fclose(f); }
    }
}

static LRESULT CALLBACK MsiWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    static UINT wheelMsg = 0;   /* Win95's registered "MSWHEEL_ROLLMSG" */

    if (!G.msiWnd) G.msiWnd = hwnd;
    if (!wheelMsg) wheelMsg = RegisterWindowMessageA("MSWHEEL_ROLLMSG");

    if (G.msiReady && G.hwnd && hwnd == G.msiWnd) {
        /* F11 switches the lightmap lighting, F12 the screen flash, while
           playing. These keys are kept from the game (GLQuake's default
           config binds F11 to zoom_in and F12 to screenshot; the screenshot
           cannot work through MSI anyway). */
        if ((msg == WM_KEYDOWN || msg == WM_KEYUP) && (wp == VK_LIGHT_KEY || wp == VK_FLASH_KEY)) {
            if (msg == WM_KEYDOWN && !(lp & 0x40000000L)) {   /* ignore auto-repeat */
                if (wp == VK_LIGHT_KEY) ToggleLighting();
                else                    ToggleFlash();
            }
            return 0;
        }
        switch (msg) {
        case WM_KEYDOWN:    case WM_KEYUP:
        case WM_SYSKEYDOWN: case WM_SYSKEYUP:
        case WM_CHAR:       case WM_SYSCHAR:
        case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP:
        case WM_MOUSEMOVE:
        case WM_MOUSEWHEEL:
            /* Deliberately NOT passed on to DefWindowProc afterwards: for
               Alt-F4 that would be WM_SYSCOMMAND/SC_CLOSE and destroy MSI's
               window. GLQuake sees F4 with Alt held and ignores it. */
            SendMessageA(G.hwnd, msg, wp, lp);
            return 0;
        case WM_ACTIVATE:
            /* Until the first frame GLQuake is still starting up (and the
               first swap sends the initial activation itself). */
            if (G.activated)
                SendMessageA(G.hwnd, WM_ACTIVATE, wp, 0);
            break; /* DefWindowProc still has to run for this one */
        default:
            if (wheelMsg && msg == wheelMsg) {
                SendMessageA(G.hwnd, msg, wp, lp);
                return 0;
            }
            break;
        }
    }

    switch (msg) {
    case WM_CLOSE:
        return 0;       /* only wglDeleteContext / msiExit may destroy it */
    case WM_SYSCOMMAND:
        switch (wp & 0xFFF0) {
        case SC_CLOSE:        /* Alt-F4 / window menu / taskbar close */
        case SC_KEYMENU:      /* a lone Alt press opening a menu */
        case SC_SCREENSAVE:
        case SC_MONITORPOWER:
            return 0;
        }
        break;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) {
            /* MSI has lost its surfaces and disabled its entry points:
               touch nothing until it is maximised again. */
            G.minimized = TRUE;
            G.frameOpen = FALSE;
            CmdDiscard();
            G.pendingClearColor = FALSE;
        } else if (wp == SIZE_MAXIMIZED) {
            G.minimized = FALSE;
            InvalidateHardwareCaches();
        }
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static BOOL FileThere(const char *name) { return GetFileAttributesA(name) != 0xFFFFFFFFUL; }

/* The mouse pointer is hidden from before the splash until GLQuake has been
   told it is the active application (the first frame) and hides it itself.
   ShowCursor counts, so it is put back by exactly as much as was taken. */
static int s_pointerHidden;
static void HidePointer(void)
{
    int left = 8;
    while (left-- > 0) {
        s_pointerHidden++;
        if (ShowCursor(FALSE) < 0) break;
    }
}
static void RestorePointer(void)
{
    while (s_pointerHidden > 0) { ShowCursor(TRUE); s_pointerHidden--; }
}

/* Matrox's own splash screen, built into Msi95.dll: about nine seconds (two
   of black while the monitor settles, then seven of animation ending in a
   fade to black). The MSI documentation asks games to show it right after
   msiInit. It overwrites the texture cache, so it must come before any
   texture is loaded. If it fails, the game simply carries on. */
static void ShowSplash(void)
{
#if defined(__WATCOMC__) && defined(__386__)
    unsigned short cw = FpuGetCW();
#endif
    if (msiSplashScreen() != TRUE)
        msiEndFrame(FALSE, 0, FALSE);   /* it can stop in mid-frame; harmless if it did not */
#if defined(__WATCOMC__) && defined(__386__)
    FpuSetCW(cw);
#endif
}


__declspec(dllexport) HGLRC WINAPI wglCreateContext(HDC hdc)
{
    RECT rc;
    int gw, gh, mw, mh;
    BOOL splash = !FileThere("MINIMSI.NOSPLASH");
    DWORD dbg = msiDBG_Release;

    G.hdc = hdc;
    G.hwnd = WindowFromDC(hdc);
    GetClientRect(G.hwnd, &rc);
    gw = rc.right - rc.left;
    gh = rc.bottom - rc.top;
    if (gw <= 0 || gh <= 0) { gw = 640; gh = 480; }

    ChooseMsiMode(gw, gh, &mw, &mh);

    /* Screen flash (GLQuake's pickup / damage / powerup colour): shown as a
       tint, on from the start at strength 3 (1 = GLQuake's own alpha). F12
       switches it on and off. MINIMSI.FLASH, if present, may hold a
       different strength (0.1 to 10), or 0 to start with it off, and a
       second number for the underwater colour (default 1, 0 = none). */
    G.flashOn = TRUE;
    G.tintGain = 3.0f;
    G.waterGain = 1.0f;
    G.contentsLock = -1;
    {
        FILE *ff = fopen("MINIMSI.FLASH", "r");
        if (ff) {
            char buf[64];
            double v[2];
            int n = 0;
            if (fgets(buf, sizeof(buf), ff)) {
                char *p = buf;
                while (*p && n < 2) {
                    if ((*p >= '0' && *p <= '9') || (*p == '.' && p[1] >= '0' && p[1] <= '9')) {
                        v[n++] = atof(p);
                        while ((*p >= '0' && *p <= '9') || *p == '.') p++;
                    } else p++;
                }
            }
            if (n >= 1) {
                if (v[0] <= 0.0) G.flashOn = FALSE;
                else             G.tintGain = (float)(v[0] < 0.1 ? 0.1 : v[0] > 10.0 ? 10.0 : v[0]);
            }
            if (n >= 2)
                G.waterGain = (float)(v[1] > 10.0 ? 10.0 : v[1]);   /* 0 = no underwater colour */
            fclose(ff);
        }
    }
    if (FileThere("MINIMSI.STATS")) G.statsOn = TRUE;
    /* World lighting detail. MINIMSI.LIGHT may hold 2 (the default: full, with
       a centre point where it is needed), 1 (no centre points: about 4% faster)
       or 0 (read right at the corners). */
    G.lightDetail = 2;
    {
        FILE *lf = fopen("MINIMSI.LIGHT", "r");
        if (lf) {
            int c = fgetc(lf);
            if (c >= '0' && c <= '2') G.lightDetail = c - '0';
            fclose(lf);
        }
    }
    G.sortWorld = TRUE;
    G.tex8      = TRUE;
    G.palDirty  = TRUE;
    G.lightEnabled = TRUE;      /* F11 switches it */
    G.buffered = TRUE;          /* whole-frame command list (the native tests turn it off) */
    G.frameNo = 2;
    G.cullMode = GL_BACK;       /* GL's default; GLQuake sets GL_FRONT */
    G.vbase = G.verts; G.vcap = MAX_IMM_VERTS;
    InitLumTab();
    CmdDiscard();
    G.cycles = (G.statsOn && CpuHasTsc()) ? ReadCycles : NULL;

    G.hwnd = WindowFromDC(hdc);   /* must be set before msiInit calls the window proc */
    if (splash) HidePointer();
    G.msiInfo = msiInit(mw, mh, 16, TRUE, dbg, MsiWindowProc);
    if (!G.msiInfo && !(mw == 640 && mh == 480)) {
        mw = 640; mh = 480;
        G.msiInfo = msiInit(mw, mh, 16, TRUE, dbg, MsiWindowProc);
    }
    if (!G.msiInfo) {
        /* MSI's own log is off in normal use; try once more with it on, so
           the error box below can show MSI's reason for failing. */
        dbg = msiDBG_DumpToFile;
        G.msiInfo = msiInit(mw, mh, 16, TRUE, dbg, MsiWindowProc);
    }
    if (!G.msiInfo) {
        char msg[1536], tail[480], cwd[200];
        RestorePointer();
        cwd[0] = 0;
        GetCurrentDirectoryA(sizeof(cwd), cwd);
        ReadMsiLogTail(tail, sizeof(tail));
        wsprintfA(msg,
            "MiniMSI: msiInit failed (tried %dx%d, 16-bit with Z-buffer).\n\n"
            "MSI95's own log says (end of %s\\msidebug.log):\n"
            "----------------------------------------\n%s\n"
            "----------------------------------------\n\n"
            "GLQuake's own \"65535 color mode\" message that follows is generic "
            "and not the real problem. Common causes: another program or a hung "
            "glquake.exe still holding the Mystique (check the task list, or "
            "reboot); or the card not having enough video memory for this "
            "mode with a Z-buffer.", mw, mh, cwd, tail);
        MessageBoxA(NULL, msg, "MiniMSI", MB_OK | MB_ICONERROR);
        return NULL;
    }
    if (splash) ShowSplash();
    G.gameW = gw; G.gameH = gh;
    G.scrW  = mw; G.scrH  = mh;
    G.scaleX = (float)mw / (float)gw;
    G.scaleY = (float)mh / (float)gh;
    G.msiReady = TRUE;

    /* Real hardware-reported texture cache size, not a guess. A
       fixed size that did not match the card's actual texture memory would
       leave textures that never fit drawn solid white, and slow everything
       down with failed uploads. An implausible reported value (0, or
       absurdly large - driver quirk, wrong mode, etc.) falls back to 2 MB
       rather than being trusted blindly. */
    G.texCacheReported = G.msiInfo->msiTexture.MemSize;
    G.texCacheCapacity = G.msiInfo->msiTexture.MemSize;
    if (G.texCacheCapacity <= 0 || G.texCacheCapacity > 16L * 1024 * 1024)
        G.texCacheCapacity = 2L * 1024 * 1024;

    mat4_identity(&G.modelview[0]);
    mat4_identity(&G.projection[0]);
    G.modelviewTop = G.projectionTop = 0;
    G.mvpDirty = TRUE; /* force the first real computation - G is otherwise
                           zero-initialized, which would leave cachedMVP a
                           degenerate all-zero matrix until something marks
                           it dirty for real */
    G.depthRangeNear = 0.0f; G.depthRangeFar = 1.0f;
    G.viewportX = G.viewportY = 0;
    G.viewportW = gw;
    G.viewportH = gh;
    UpdateScreenViewport();
    G.clearDepth = 1.0f; /* GL's default; GLQuake never calls glClearDepth */
    G.blendSrc = GL_ONE; G.blendDst = GL_ZERO; /* GL's defaults */
    G.pendingClearColor = FALSE;
    G.depthCompare = msiCMP_LEQUAL;
    G.texEnvMode = GL_MODULATE;

    if (G.statsOn) {
        FILE *f = fopen("minimsi_stats.txt", "a");
        if (f) {
            char line[400];
            wsprintfA(line, "--- MiniMSI started: screen %dx%d, game window %dx%d, texture cache reported %d bytes, using %d bytes; "
                      "screen flash %s, tint strength x%d.%02d, underwater x%d.%02d; "
                      "light detail %d\n",
                      (int)G.scrW, (int)G.scrH, (int)G.gameW, (int)G.gameH, (int)G.texCacheReported, (int)G.texCacheCapacity,
                      G.flashOn ? "on" : "off", (int)G.tintGain, (int)(G.tintGain * 100.0f + 0.5f) % 100,
                      (int)G.waterGain, (int)(G.waterGain * 100.0f + 0.5f) % 100,
                      G.lightDetail);
            fputs(line, f);
            fclose(f);
        }
    }
    G.fakeContext = (HGLRC)1; /* opaque non-NULL token; MSI has no real ctx */
    return G.fakeContext;
}

__declspec(dllexport) BOOL WINAPI wglDeleteContext(HGLRC hglrc)
{
    /* Stop forwarding to GLQuake's window before MSI tears its own down: the
       activation changes msiExit causes are not wanted during shutdown. */
    G.activated = FALSE;
    if (G.frameOpen) CloseFrame();
    if (G.msiReady) msiExit();
    RestorePointer();
    memset(&G, 0, sizeof(G));
    return TRUE;
}

__declspec(dllexport) BOOL WINAPI wglMakeCurrent(HDC hdc, HGLRC hglrc)
{
    return (hglrc == G.fakeContext || hglrc == NULL);
}

__declspec(dllexport) HGLRC WINAPI wglGetCurrentContext(void) { return G.fakeContext; }
__declspec(dllexport) HDC   WINAPI wglGetCurrentDC(void)      { return G.hdc; }

__declspec(dllexport) PROC WINAPI wglGetProcAddress(LPCSTR name)
{
    /* GLQuake probes for GL_EXT_texture_object / vertex_array / SGIS
       multitexture extensions via this. We advertise none of them (see
       glGetString(GL_EXTENSIONS) below), so GLQuake's CheckTextureExtensions
       falls back to plain LoadLibrary("opengl32.dll") + GetProcAddress
       for glBindTexture, which resolves fine since we export it normally. */
    return NULL;
}

/* Pixel format / swap calls - and the single most important architectural
   fact in this whole file, found only by an actual "ChoosePixelFormat
   failed" error on real hardware:
   GLQuake calls the PLAIN names - ChoosePixelFormat, SetPixelFormat,
   SwapBuffers (confirmed straight from gl_vidnt.c) - and on real Windows
   those five pixel-format/swap functions (also DescribePixelFormat and
   GetPixelFormat, which stock GLQuake happens not to call) are actually
   exported by GDI32.DLL, not opengl32.dll - they're declared in
   wingdi.h, but linked from gdi32.lib. So GLQuake's import table binds
   its calls to the plain names straight to the REAL SYSTEM gdi32.dll,
   completely bypassing whatever we export under those same plain names
   here. Exporting only the plain names is therefore not enough: the game
   would open its window and then fail.
   The real GDI32 implementations aren't dead ends, though: internally,
   each one does LoadLibrary("opengl32.dll") + GetProcAddress for a
   "wgl"-prefixed sibling (wglChoosePixelFormat, wglSetPixelFormat,
   wglSwapBuffers, etc.) and calls that. Windows' DLL search order checks
   the launching .exe's own folder before System32, so that LoadLibrary
   call resolves to THIS DLL - meaning the fix is simply to also export
   the wgl-prefixed names, which is what GDI32 is actually looking for.
   (Confirmed against Wine's gdi32/opengl.c, which reimplements exactly
   this forwarding behavior, and a contemporary OpenGL-on-Windows
   developer reference describing the same real Windows 9x mechanism.)
   The plain names are kept too - zero cost, and harmless insurance in
   case a non-stock build ever calls them directly instead. */
static int DoChoosePixelFormat(HDC hdc, const PIXELFORMATDESCRIPTOR *ppfd)
{
    (void)hdc; (void)ppfd;
    return 1;
}
static BOOL DoSetPixelFormat(HDC hdc, int fmt, const PIXELFORMATDESCRIPTOR *ppfd)
{
    (void)hdc; (void)fmt; (void)ppfd;
    return TRUE;
}
static int DoDescribePixelFormat(HDC hdc, int fmt, UINT bytes, LPPIXELFORMATDESCRIPTOR ppfd)
{
    (void)hdc; (void)fmt; (void)bytes;
    if (ppfd) {
        memset(ppfd, 0, sizeof(*ppfd));
        ppfd->nSize = sizeof(*ppfd);
        ppfd->nVersion = 1;
        ppfd->dwFlags = PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | PFD_DRAW_TO_WINDOW;
        ppfd->iPixelType = PFD_TYPE_RGBA;
        ppfd->cColorBits = 16;
        ppfd->cDepthBits = 16;
    }
    return 1;
}
/* MINIMSI.STATS: one line per STATS_FRAMES frames in minimsi_stats.txt.
   Whole numbers only (wsprintf has no floating point). */
static void DumpStats(void)
{
    DWORD now, ms, n;
    FILE *f;
    char line[512];

    if (++G.stFrames < STATS_FRAMES) return;
    n = G.stFrames;
    now = GetTickCount();
    ms = G.stLastTick ? now - G.stLastTick : 0;
    G.stLastTick = now;
    if (ms) {
        wsprintfA(line,
            "%u frames in %u ms = %u.%u fps | per frame: %u tris drawn, %u back faces culled, %u prims skipped, "
            "%u tex uploads (%u KB), %u state sends | cache wraps: %u "
            "(%u textures evicted, %u engine waits) | world polys per frame: %u held back, %u lit | "
            "flash frames: %u (%u underwater) | centre points: %u\n",
            (unsigned)n, (unsigned)ms, (unsigned)(n * 1000 / ms), (unsigned)((n * 10000 / ms) % 10),
            (unsigned)(G.stTris / n), (unsigned)(G.stCulled / n), (unsigned)(G.stSkipped / n),
            (unsigned)(G.stUploads / n), (unsigned)(G.stUploadBytes / n / 1024),
            (unsigned)(G.stSetParams / n), (unsigned)G.stWraps,
            (unsigned)G.stEvicted, (unsigned)G.stDrains,
            (unsigned)(G.stDeferred / n), (unsigned)(G.stLit / n),
            (unsigned)G.stTints, (unsigned)G.stTintsWater, (unsigned)(G.stCentres / n));
        f = fopen("minimsi_stats.txt", "a");
        if (f) {
            fputs(line, f);
            wsprintfA(line,
                "    tris per frame by kind: world lit %u, world unlit (sky/water, or lighting off) %u, "
                "models %u, particles %u, sprites %u, 2D/HUD %u, other %u\n",
                (unsigned)(G.stKind[KIND_WORLD_LIT] / n), (unsigned)(G.stKind[KIND_WORLD] / n),
                (unsigned)(G.stKind[KIND_MODEL] / n), (unsigned)(G.stKind[KIND_PARTICLE] / n),
                (unsigned)(G.stKind[KIND_SPRITE] / n), (unsigned)(G.stKind[KIND_2D] / n),
                (unsigned)(G.stKind[KIND_OTHER] / n));
            fputs(line, f);
            if (!G.cycles) {
                fputs("    time breakdown: not available (needs a Pentium or later)\n", f);
            } else if (G.cyFrame > 0.0) {
                double cpms  = G.cyFrame / (double)ms;          /* CPU cycles per millisecond */
                double fr    = (double)n * cpms;                /* cycles -> ms per frame */
                double tot   = G.cyFrame / fr;
                double rend  = G.cyRender / fr;
                double tri   = G.cyTri / fr;
                double st    = G.cyState / fr;
                double fc    = G.cyFrameCalls / fr;
                double li    = G.cyLight / fr;
                double xf    = G.cyXform / fr;
                double cl    = G.cyClip / fr;
                double df    = G.cyDefer / fr;
                double su    = G.cySetup / fr;
                double tu    = G.cyTexUp / fr;
                double oth;
                double mini  = rend - tri - st - fc;
                double quake = tot - rend;
                double usTri = G.stTris ? G.cyTri / (cpms / 1000.0) / (double)G.stTris : 0.0;
                oth = mini - li - xf - cl - df - su - tu;
                #define T10(x) ((x) > 0.0 ? (int)((x) * 10.0 + 0.5) : 0)
                wsprintfA(line,
                    "    time per frame (CPU about %d MHz): %d.%d ms = GLQuake itself %d.%d + MiniMSI %d.%d "
                    "(lighting %d.%d of it) + MSI triangles %d.%d (%d.%d us each) + MSI state/textures %d.%d "
                    "+ MSI frame start/end %d.%d\n",
                    (int)(cpms / 1000.0 + 0.5),
                    T10(tot) / 10, T10(tot) % 10, T10(quake) / 10, T10(quake) % 10,
                    T10(mini) / 10, T10(mini) % 10, T10(li) / 10, T10(li) % 10,
                    T10(tri) / 10, T10(tri) % 10, T10(usTri) / 10, T10(usTri) % 10,
                    T10(st) / 10, T10(st) % 10, T10(fc) / 10, T10(fc) % 10);
                fputs(line, f);
                wsprintfA(line,
                    "    MiniMSI split: transform+project %d.%d, clipping %d.%d (%u polys/tris clipped per frame), "
                    "holding back world polys %d.%d, lighting %d.%d, per-primitive setup %d.%d, lightmap/texture updates %d.%d, "
                    "everything else %d.%d ms\n",
                    T10(xf) / 10, T10(xf) % 10, T10(cl) / 10, T10(cl) % 10, (unsigned)(G.stClipped / n),
                    T10(df) / 10, T10(df) % 10, T10(li) / 10, T10(li) % 10, T10(su) / 10, T10(su) % 10,
                    T10(tu) / 10, T10(tu) % 10, T10(oth) / 10, T10(oth) % 10);
                fputs(line, f);
                {
                    double ef = G.cyEndFrame / fr;
                    wsprintfA(line,
                        "    frame start %d.%d, frame end %d.%d ms | %u of %u frames had a long wait for the card\n",
                        T10(fc - ef) / 10, T10(fc - ef) % 10, T10(ef) / 10, T10(ef) % 10,
                        (unsigned)G.stLongWaits, (unsigned)n);
                    fputs(line, f);
                }
                #undef T10
            }
            fclose(f);
        }
    }
    G.stFrames = G.stTris = G.stSkipped = G.stUploads = G.stUploadBytes =
        G.stSetParams = G.stWraps = G.stDeferred = G.stLit = 0;
    G.stEvicted = G.stDrains = G.stCulled = G.stSubmits = 0;
    G.stTints = G.stTintsWater = G.stCentres = 0;
    G.stLongWaits = 0;
    G.cyEndFrame = 0.0;
    memset(G.stKind, 0, sizeof(G.stKind));
    G.cyFrame = G.cyRender = G.cyTri = G.cyState = G.cyFrameCalls = G.cyLight = 0.0;
    G.cyXform = G.cyClip = G.cyDefer = G.cySetup = G.cyTexUp = 0.0;
    G.stClipped = 0;
}

static BOOL DoSwapBuffersBody(HDC hdc)
{
    (void)hdc;
    FlushDeferred();
    if (G.minimized) { G.pendingClearColor = FALSE; return TRUE; }
    /* A frame that only cleared (nothing drawn) still has to be presented. */
    if (!G.frameOpen && G.pendingClearColor)
        EnsureFrameOpen();
    CloseFrame();
    G.pendingClearColor = FALSE;

    /* MSI's window took the focus when it was created, before GLQuake was
       ready to hear about it: tell GLQuake it is the active application
       now. After this MsiWindowProc forwards every later change itself. */
    if (!G.activated) {
        G.activated = TRUE;
        if (G.hwnd && G.msiWnd && GetActiveWindow() == G.msiWnd)
            SendMessageA(G.hwnd, WM_ACTIVATE, WA_ACTIVE, 0);
        RestorePointer();       /* GLQuake has hidden it by now, if it wants it hidden */
    }
    return TRUE;
}

static BOOL DoSwapBuffers(HDC hdc)
{
    BOOL r;
    RenderEnter();
    r = DoSwapBuffersBody(hdc);
    RenderLeave();
    G.tintPending = FALSE;      /* a flash never carries into the next frame, even one with nothing drawn */
    if (!G.tintSeen) G.contentsLock = -1;   /* no flash at all: out of the water */
    G.tintSeen = FALSE;
    G.frameNo++;
    if (G.cycles) {
        DWORD now = G.cycles();
        if (G.lastSwapCy) G.cyFrame += (double)(DWORD)(now - G.lastSwapCy);
        G.lastSwapCy = now;
    }
    if (G.statsOn && !G.minimized) DumpStats();
    return r;
}

__declspec(dllexport) int WINAPI ChoosePixelFormat(HDC hdc, const PIXELFORMATDESCRIPTOR *ppfd)
{ return DoChoosePixelFormat(hdc, ppfd); }
__declspec(dllexport) BOOL WINAPI SetPixelFormat(HDC hdc, int fmt, const PIXELFORMATDESCRIPTOR *ppfd)
{ return DoSetPixelFormat(hdc, fmt, ppfd); }
__declspec(dllexport) int WINAPI DescribePixelFormat(HDC hdc, int fmt, UINT bytes, LPPIXELFORMATDESCRIPTOR ppfd)
{ return DoDescribePixelFormat(hdc, fmt, bytes, ppfd); }
__declspec(dllexport) BOOL WINAPI SwapBuffers(HDC hdc)
{ return DoSwapBuffers(hdc); }

/* These are the ones GDI32 actually looks up via GetProcAddress - see
   the long comment above. This is the real fix. */
__declspec(dllexport) int WINAPI wglChoosePixelFormat(HDC hdc, const PIXELFORMATDESCRIPTOR *ppfd)
{ return DoChoosePixelFormat(hdc, ppfd); }
__declspec(dllexport) BOOL WINAPI wglSetPixelFormat(HDC hdc, int fmt, const PIXELFORMATDESCRIPTOR *ppfd)
{ return DoSetPixelFormat(hdc, fmt, ppfd); }
__declspec(dllexport) int WINAPI wglDescribePixelFormat(HDC hdc, int fmt, UINT bytes, LPPIXELFORMATDESCRIPTOR ppfd)
{ return DoDescribePixelFormat(hdc, fmt, bytes, ppfd); }
__declspec(dllexport) int WINAPI wglGetPixelFormat(HDC hdc)
{ (void)hdc; return 1; }
__declspec(dllexport) BOOL WINAPI wglSwapBuffers(HDC hdc)
{ return DoSwapBuffers(hdc); }

/* ---- Simple state setters --------------------------------------------- */

__declspec(dllexport) void WINAPI glViewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    FlushDeferred();   /* held-back polygons belong to the old viewport */
    G.viewportX = x; G.viewportY = y; G.viewportW = w; G.viewportH = h;
    UpdateScreenViewport();
}

__declspec(dllexport) void WINAPI glDepthRange(GLclampd n, GLclampd f)
{
    FlushDeferred();
    G.depthRangeNear = (float)n; G.depthRangeFar = (float)f;
    G.projSetupDirty = TRUE;
}

/* glDrawBuffer/glReadBuffer: in stock GLQuake these are only used for two
   things - the little spinning "disc" I/O indicator (gl_draw.c's
   Draw_BeginDisc/EndDisc, which briefly targets GL_FRONT so the icon
   appears before a level load blocks the main loop) and the obscure
   "envmap" dev console command (gl_rmisc.c's R_Envmap_f, which nobody
   runs during normal play). MSI has no exposed notion of "front buffer"
   as a draw target separate from its StartFrame/EndFrame-managed back
   buffer, so there's no clean way to honor GL_FRONT here. Accepted as a
   deliberate, purely cosmetic simplification: the disc icon will appear
   on the next swap rather than instantly, nothing else depends on this. */
__declspec(dllexport) void WINAPI glDrawBuffer(GLenum mode) { (void)mode; }
__declspec(dllexport) void WINAPI glReadBuffer(GLenum mode) { (void)mode; }

/* Only ever called with GL_MODELVIEW_MATRIX (gl_rmain.c's R_SetupGL,
   once per frame, feeding r_world_matrix which other game code reads
   back afterward) - so this is worth doing for real rather than
   stubbing, and it's cheap since we already keep our own matrix stack. */
__declspec(dllexport) void WINAPI glGetFloatv(GLenum pname, GLfloat *params)
{
    if (!params) return;
    switch (pname) {
    case GL_MODELVIEW_MATRIX:
        memcpy(params, G.modelview[G.modelviewTop].m, sizeof(float) * 16);
        break;
    case GL_PROJECTION_MATRIX:
        memcpy(params, G.projection[G.projectionTop].m, sizeof(float) * 16);
        break;
    default:
        memset(params, 0, sizeof(float) * 16); /* safe default for anything else */
        break;
    }
}

/* Stock GLQuake's only fog-related calls (gl_rmain.c) are inside a
   "/ ***** Experimental silly looking fog ***** /" comment block and are
   never actually compiled in - so these aren't needed for an unmodified
   build. Exported anyway as harmless no-ops in case a mod/sourceport
   variant does call them; MSI has no fog hardware to wire them to. */
__declspec(dllexport) void WINAPI glFogi(GLenum pname, GLint param) { (void)pname; (void)param; }
__declspec(dllexport) void WINAPI glFogf(GLenum pname, GLfloat param) { (void)pname; (void)param; }
__declspec(dllexport) void WINAPI glFogfv(GLenum pname, const GLfloat *params) { (void)pname; (void)params; }

__declspec(dllexport) void WINAPI glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    G.clearColor[0] = r; G.clearColor[1] = g; G.clearColor[2] = b; G.clearColor[3] = a;
}

__declspec(dllexport) void WINAPI glClearDepth(GLclampd d) { G.clearDepth = (float)d; }

static void ClearBody(GLuint mask);
__declspec(dllexport) void WINAPI glClear(GLuint mask) { RenderEnter(); ClearBody(mask); RenderLeave(); }
static void ClearBody(GLuint mask)
{
    BOOL wantColor = (mask & GL_COLOR_BUFFER_BIT) != 0;
    BOOL wantDepth = (mask & GL_DEPTH_BUFFER_BIT) != 0;
    FlushDeferred();
    if (!G.frameOpen) {
        /* Deferred - see EnsureFrameOpen. Depth is always cleared when the
           frame opens, so only colour needs remembering. */
        if (wantColor) G.pendingClearColor = TRUE;
    } else {
        /* Mid-frame clear (rare in GLQuake), in order with everything else. */
        if (wantColor) {
            cmd_t *c = CmdPush(CMD_CLEARBACK);
            c->f0 = G.clearColor[0]*255.0f; c->f1 = G.clearColor[1]*255.0f; c->f2 = G.clearColor[2]*255.0f;
        }
        if (wantDepth) RecClearZ(CurrentZClearValue());
        if (!G.buffered) CmdSubmit();
    }
}

__declspec(dllexport) void WINAPI glEnable(GLenum cap)
{
    switch (cap) {
    case GL_DEPTH_TEST: G.depthTest = TRUE; break;
    case GL_BLEND:      G.blend = TRUE; break;
    case GL_ALPHA_TEST: G.alphaTest = TRUE; break;
    case GL_CULL_FACE:  G.cullFace = TRUE; break;
    case GL_TEXTURE_2D: G.texture2D = TRUE; break;
    default: break;
    }
}
__declspec(dllexport) void WINAPI glDisable(GLenum cap)
{
    switch (cap) {
    case GL_DEPTH_TEST: G.depthTest = FALSE; break;
    case GL_BLEND:      G.blend = FALSE; break;
    case GL_ALPHA_TEST: G.alphaTest = FALSE; break;
    case GL_CULL_FACE:  G.cullFace = FALSE; break;
    case GL_TEXTURE_2D: G.texture2D = FALSE; break;
    default: break;
    }
}

__declspec(dllexport) void WINAPI glDepthFunc(GLenum func)
{
    DWORD before = G.depthCompare;
    switch (func) {
    case GL_NEVER:    G.depthCompare = msiCMP_NEVER; break;
    case GL_LESS:     G.depthCompare = msiCMP_LESS; break;
    case GL_EQUAL:    G.depthCompare = msiCMP_EQUAL; break;
    case GL_LEQUAL:   G.depthCompare = msiCMP_LEQUAL; break;
    case GL_GREATER:  G.depthCompare = msiCMP_GREATER; break;
    case GL_NOTEQUAL: G.depthCompare = msiCMP_NOTEQUAL; break;
    case GL_GEQUAL:   G.depthCompare = msiCMP_GEQUAL; break;
    case GL_ALWAYS:   G.depthCompare = msiCMP_ALWAYS; break;
    }
    /* (Held-back polygons carry their own depth function; nothing to do for them.) */
    /* If the function flips direction while a frame is already open (a draw
       happened before GLQuake's R_Clear set this frame's function), the Z
       we cleared at frame start no longer matches - redo it. */
    if (G.frameOpen) {
        BOOL wasRev = (before == msiCMP_GEQUAL || before == msiCMP_GREATER);
        BOOL isRev  = (G.depthCompare == msiCMP_GEQUAL || G.depthCompare == msiCMP_GREATER);
        if (wasRev != isRev) {
            RecClearZ(CurrentZClearValue());
            if (!G.buffered) CmdSubmit();
        }
    }
}

__declspec(dllexport) void WINAPI glDepthMask(GLboolean flag)  { /* MSI has no separate write mask; ignored */ }
__declspec(dllexport) void WINAPI glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { /* not supported by MSI; ignored */ }
__declspec(dllexport) void WINAPI glCullFace(GLenum mode)       { G.cullMode = mode; }
__declspec(dllexport) void WINAPI glShadeModel(GLenum mode)     { /* MSI always gouraud-interpolates; ignored */ }
__declspec(dllexport) void WINAPI glPolygonMode(GLenum face, GLenum mode) { /* wireframe not supported; ignored */ }
__declspec(dllexport) void WINAPI glAlphaFunc(GLenum func, GLfloat ref)   { /* approximated via texture transparency key; see README */ }
/* Recorded rather than ignored: MSI has no per-pixel blend equation, only a
   per-triangle opacity (screen-door transparency), so which blend modes can
   be approximated and which cannot has to be known at draw time - see
   BlendIsUnrepresentable. The first draft ignored this call, which turned
   GLQuake's additive dynamic-light glow blobs into solid dark discs. */
__declspec(dllexport) void WINAPI glBlendFunc(GLenum sfactor, GLenum dfactor)
{
    G.blendSrc = sfactor;
    G.blendDst = dfactor;
}
__declspec(dllexport) void WINAPI glHint(GLenum target, GLenum mode) { }
__declspec(dllexport) void WINAPI glFinish(void) { }
__declspec(dllexport) void WINAPI glFlush(void)  { }

__declspec(dllexport) void WINAPI glTexEnvf(GLenum target, GLenum pname, GLfloat param)
{
    if (pname == GL_TEXTURE_ENV_MODE) G.texEnvMode = (GLenum)param;
}
__declspec(dllexport) void WINAPI glTexEnvi(GLenum target, GLenum pname, GLint param)
{
    if (pname == GL_TEXTURE_ENV_MODE) G.texEnvMode = (GLenum)param;
}
__declspec(dllexport) void WINAPI glTexParameterf(GLenum target, GLenum pname, GLfloat param) { /* filtering/wrap: MSI has no bilinear filter at all; wrap handled per-texture at upload */ }
__declspec(dllexport) void WINAPI glTexParameteri(GLenum target, GLenum pname, GLint param)   { }

/* ---- Matrix stack ------------------------------------------------------ */

__declspec(dllexport) void WINAPI glMatrixMode(GLenum mode) { G.matrixMode = mode; }

static mat4_t *CurTop(void)
{
    return (G.matrixMode == GL_PROJECTION) ? &G.projection[G.projectionTop]
                                            : &G.modelview[G.modelviewTop];
}

/* Every function below that actually changes a matrix's value (or which
   of the two stacks' "top" entries is in play) marks G.mvpDirty - see
   UpdateMVPIfDirty / the cachedMVP comment in the G struct. */

__declspec(dllexport) void WINAPI glLoadIdentity(void) { mat4_identity(CurTop()); G.mvpDirty = TRUE; }

__declspec(dllexport) void WINAPI glLoadMatrixf(const GLfloat *m)
{
    memcpy(CurTop()->m, m, sizeof(float) * 16);
    G.mvpDirty = TRUE;
}

__declspec(dllexport) void WINAPI glMultMatrixf(const GLfloat *m)
{
    mat4_t rhs;
    memcpy(rhs.m, m, sizeof(float) * 16);
    mat4_mul(CurTop(), &rhs, CurTop());
    G.mvpDirty = TRUE;
}

__declspec(dllexport) void WINAPI glPushMatrix(void)
{
    if (G.matrixMode == GL_PROJECTION) {
        if (G.projectionTop + 1 < MAX_MATRIX_STACK) {
            G.projection[G.projectionTop + 1] = G.projection[G.projectionTop];
            G.projectionTop++;
        }
    } else {
        if (G.modelviewTop + 1 < MAX_MATRIX_STACK) {
            G.modelview[G.modelviewTop + 1] = G.modelview[G.modelviewTop];
            G.modelviewTop++;
        }
    }
    /* the copied-down value is identical to before, so the combined MVP
       doesn't actually change here - no need to mark dirty */
}
__declspec(dllexport) void WINAPI glPopMatrix(void)
{
    if (G.matrixMode == GL_PROJECTION) { if (G.projectionTop > 0) G.projectionTop--; }
    else                                { if (G.modelviewTop  > 0) G.modelviewTop--; }
    G.mvpDirty = TRUE; /* the entry now on top can genuinely differ from before */
}

__declspec(dllexport) void WINAPI glTranslatef(GLfloat x, GLfloat y, GLfloat z) { mat4_translate(CurTop(), x, y, z); G.mvpDirty = TRUE; }
__declspec(dllexport) void WINAPI glScalef(GLfloat x, GLfloat y, GLfloat z)     { mat4_scale(CurTop(), x, y, z); G.mvpDirty = TRUE; }
__declspec(dllexport) void WINAPI glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z) { mat4_rotate(CurTop(), a, x, y, z); G.mvpDirty = TRUE; }

__declspec(dllexport) void WINAPI glFrustum(GLclampd l, GLclampd r, GLclampd b, GLclampd t, GLclampd n, GLclampd f)
{
    mat4_t fr;
    mat4_frustum(&fr, (float)l, (float)r, (float)b, (float)t, (float)n, (float)f);
    mat4_mul(CurTop(), &fr, CurTop());
    G.mvpDirty = TRUE;
    if (G.matrixMode == GL_PROJECTION) G.projIsOrtho = FALSE;
}
__declspec(dllexport) void WINAPI glOrtho(GLclampd l, GLclampd r, GLclampd b, GLclampd t, GLclampd n, GLclampd f)
{
    mat4_t o;
    mat4_ortho(&o, (float)l, (float)r, (float)b, (float)t, (float)n, (float)f);
    mat4_mul(CurTop(), &o, CurTop());
    G.mvpDirty = TRUE;
    if (G.matrixMode == GL_PROJECTION) G.projIsOrtho = TRUE;
}

/* ---- Immediate mode ----------------------------------------------------- */

__declspec(dllexport) void WINAPI glBegin(GLenum mode)
{
    G.primType = mode;
    G.vertCount = 0;
    G.consumePrim = G.deferPrim = FALSE;
    G.skipPrim = ShouldSkipPrimitive();
    if (G.skipPrim)                G.stSkipped++;
    else if (ShouldConsume())      G.consumePrim = TRUE;
    else if (ShouldDefer())        G.deferPrim = TRUE;
    else if (G.defPolys)           FlushDeferred();   /* keep draw order: held-back polygons first */
    G.vbase = G.verts; G.vcap = MAX_IMM_VERTS;
    if (G.deferPrim) {
        /* Capture straight into the held-back store: no copy at glEnd. */
        if (G.defPolys >= DEF_MAX_POLYS || G.defVerts + DEF_POLY_CAP > DEF_MAX_VERTS ||
            G.defMvps >= DEF_MAX_MVPS)
            FlushDeferred();
        G.vbase = &s_defVert[G.defVerts];
        G.vcap  = DEF_POLY_CAP;
    }
}
__declspec(dllexport) void WINAPI glEnd(void) { RenderEnter(); FlushPrimitive(); RenderLeave(); }

/* GL limits colours to 0..1. This matters: GLQuake lights its torches with
   brightnesses well over 1 (R_DrawAliasModel's "make torches light"), and
   MSI passes whatever it is given to the card, where anything of 256 or more
   overflows into the sign bit and is drawn BLACK. */
#define LIMIT01(dst, src) do { float c_ = (src); int b_ = FBITS(c_); \
        if ((unsigned int)b_ > FBITS_1_0) FBITS(dst) = b_ < 0 ? 0 : FBITS_1_0; else FBITS(dst) = b_; } while (0)
__declspec(dllexport) void WINAPI glColor3f(GLfloat r, GLfloat g, GLfloat b)
{
    LIMIT01(G.curR, r);
    FBITS(G.curA) = FBITS_1_0;
    if (FBITS(g) == FBITS(r) && FBITS(b) == FBITS(r)) {     /* models: always grey */
        int c = FBITS(G.curR);
        FBITS(G.curG) = c; FBITS(G.curB) = c;
        return;
    }
    LIMIT01(G.curG, g); LIMIT01(G.curB, b);
}
__declspec(dllexport) void WINAPI glColor3fv(const GLfloat *v) { LIMIT01(G.curR, v[0]); LIMIT01(G.curG, v[1]); LIMIT01(G.curB, v[2]); G.curA=1.0f; }
__declspec(dllexport) void WINAPI glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { LIMIT01(G.curR, r); LIMIT01(G.curG, g); LIMIT01(G.curB, b); LIMIT01(G.curA, a); }
__declspec(dllexport) void WINAPI glColor4fv(const GLfloat *v) { LIMIT01(G.curR, v[0]); LIMIT01(G.curG, v[1]); LIMIT01(G.curB, v[2]); LIMIT01(G.curA, v[3]); }
/* (particles set a colour each: a table instead of three divisions) */
__declspec(dllexport) void WINAPI glColor3ubv(const GLubyte *v) { G.curR=s_byteToFloat[v[0]]; G.curG=s_byteToFloat[v[1]]; G.curB=s_byteToFloat[v[2]]; G.curA=1.0f; }
__declspec(dllexport) void WINAPI glColor4ubv(const GLubyte *v) { G.curR=s_byteToFloat[v[0]]; G.curG=s_byteToFloat[v[1]]; G.curB=s_byteToFloat[v[2]]; G.curA=s_byteToFloat[v[3]]; }

__declspec(dllexport) void WINAPI glTexCoord2f(GLfloat u, GLfloat v) { G.curU = u; G.curV = v; }
__declspec(dllexport) void WINAPI glTexCoord2fv(const GLfloat *tc)   { G.curU = tc[0]; G.curV = tc[1]; }

#define PUSH_VERTEX(X, Y, Z) do { \
        imm_vertex_t *iv_; \
        if (G.skipPrim || G.vertCount >= G.vcap) return;    /* (absurdly large batch: drop the excess) */ \
        iv_ = &G.vbase[G.vertCount++]; \
        iv_->x = (X); iv_->y = (Y); iv_->z = (Z); \
        iv_->u = G.curU; iv_->v = G.curV; \
        iv_->r = G.curR; iv_->g = G.curG; iv_->b = G.curB; iv_->a = G.curA; \
    } while (0)

__declspec(dllexport) void WINAPI glVertex3f(GLfloat x, GLfloat y, GLfloat z) { PUSH_VERTEX(x, y, z); }
__declspec(dllexport) void WINAPI glVertex3fv(const GLfloat *v) { PUSH_VERTEX(v[0], v[1], v[2]); }
__declspec(dllexport) void WINAPI glVertex2f(GLfloat x, GLfloat y) { PUSH_VERTEX(x, y, 0.0f); }

/* ---- Textures ------------------------------------------------------------ */

__declspec(dllexport) void WINAPI glGenTextures(GLsizei n, GLuint *textures)
{
    int i, found = 0;
    static GLuint nextId = 1;
    for (i = 0; i < n; i++) {
        while (nextId < MAX_TEXTURES && G.textures[nextId].used) nextId++;
        if (nextId >= MAX_TEXTURES) { textures[i] = 0; continue; }
        G.textures[nextId].used = TRUE;
        textures[i] = nextId;
        nextId++;
        found++;
    }
}

__declspec(dllexport) void WINAPI glDeleteTextures(GLsizei n, const GLuint *textures)
{
    int i;
    for (i = 0; i < n; i++) {
        GLuint id = textures[i];
        if (id > 0 && id < MAX_TEXTURES && G.textures[id].used) {
            BeforeTextureChange(&G.textures[id]);
            if (G.textures[id].pixels565) free(G.textures[id].pixels565);
            if (G.textures[id].pixels8) free(G.textures[id].pixels8);
            if (G.textures[id].lum) free(G.textures[id].lum);
            memset(&G.textures[id], 0, sizeof(gltexture_t));
            G.keyValid = FALSE;
            /* Note: cache space is not reclaimed from the bump allocator -
               see README "texture cache management". */
        }
    }
}

/* GLQuake never calls glGenTextures (zero occurrences in the whole engine
   source - its GL_Bind just hands its own self-assigned texture numbers
   straight to glBindTexture, which is legal in GL 1.1). The first draft only
   marked a texture "used" inside glGenTextures, and every draw path checks
   that flag - so NO GLQuake texture was ever actually drawn textured, in any
   build: every surface rendered as flat vertex colour (white for the world,
   per-vertex-lit grey for models with no skin), every lightmap went
   unrecognised, and glTexSubImage2D returned early. Binding a texture
   number is what brings it into existence, exactly as GLQuake treats it. */
__declspec(dllexport) void WINAPI glBindTexture(GLenum target, GLuint texture)
{
    (void)target;
    G.boundTexture = texture;
    if (texture > 0 && texture < MAX_TEXTURES)
        G.textures[texture].used = TRUE;
}

static void TexImage2DBody(GLint level, GLsizei width, GLsizei height, GLenum format, const GLvoid *pixels);
__declspec(dllexport) void WINAPI glTexImage2D(GLenum target, GLint level, GLint internalFormat,
                                                GLsizei width, GLsizei height, GLint border,
                                                GLenum format, GLenum type, const GLvoid *pixels)
{
    DWORD t0;
    (void)target; (void)internalFormat; (void)border; (void)type;
    RenderEnter(); t0 = CY_NOW();
    TexImage2DBody(level, width, height, format, pixels);
    CY_ADD(G.cyTexUp, t0); RenderLeave();
}
/* RGBA (or other non-lightmap format) -> RGB 5:6:5, low alpha -> the transparency key. */
/* The transparency key is colour 0, so an opaque black texel in a texture
   that also has see-through ones (sprites, the status bar's numbers and
   faces) must not be stored as 0 too: it would become a hole. The nearest
   other colour, a blue nobody can see, is used instead. */
#define ALMOST_BLACK 0x0001
static void ConvertTexels(gltexture_t *t, int width, int height, GLenum format, const unsigned char *src)
{
    int x, y, bpp = BytesPerTexel(format);
    if (format == GL_RGBA)
        for (x = 0; x < width * height; x++)
            if (src[x * 4 + 3] < 128) { t->hasTransparency = TRUE; break; }
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            const unsigned char *texel = src + ((size_t)y * width + x) * bpp;
            unsigned char r, g, b, a;
            WORD c;
            ExtractTexel(texel, format, &r, &g, &b, &a);
            c = (WORD)(((WORD)(r >> 3) << 11) | ((WORD)(g >> 2) << 5) | (WORD)(b >> 3));
            if (format == GL_RGBA && a < 128)
                c = 0x0000; /* fold low-alpha texels to the transparency key */
            else if (c == 0 && t->hasTransparency)
                c = ALMOST_BLACK;
            t->pixels565[(size_t)y * width + x] = c;
        }
    }
}

static void TexImage2DBody(GLint level, GLsizei width, GLsizei height, GLenum format, const GLvoid *pixels)
{
    gltexture_t *tex;
    const unsigned char *src = (const unsigned char *)pixels;

    if (level != 0) return; /* the Mystique has no mipmapping: only level 0 is kept */
    if (G.boundTexture == 0 || G.boundTexture >= MAX_TEXTURES) return;

    tex = &G.textures[G.boundTexture];
    BeforeTextureChange(tex);
    tex->used = TRUE;
    if (tex->pixels565) { free(tex->pixels565); tex->pixels565 = NULL; }
    if (tex->pixels8)   { free(tex->pixels8);   tex->pixels8 = NULL; }
    tex->enlarged = FALSE;

    tex->width = width;
    tex->height = height;
    tex->resident = FALSE;
    tex->hasTransparency = FALSE;
    /* Regular wall/sprite/particle textures are always GL_RGBA (confirmed
       in gl_draw.c); GLQuake's lightmaps are the one real exception,
       uploaded as GL_LUMINANCE (or GL_ALPHA/GL_INTENSITY/GL_LUMINANCE_ALPHA
       if started with -lm_a/-lm_i/-lm_2) - anything non-RGBA is a lightmap
       in practice. Flagged here so FlushPrimitive can skip drawing them:
       MSI has no per-pixel blend equation to reproduce the multiplicative
       GL_ZERO/GL_ONE_MINUS_SRC_COLOR blend GLQuake's non-multitexture
       lightmap pass uses (R_BlendLightmaps in gl_rsurf.c), and drawing it
       with our alpha-derived screen-door opacity instead just paints a
       fully-opaque, wrongly-lit layer over the already-lit base texture
       pass - worse than the flatter-but-correct vertex-colour lighting
       this wrapper already applies on that base pass (see README Risk #2). */
    tex->isLightmap = (format != GL_RGBA);
    /* A lightmap is never drawn (see above), so its texels are never read
       back: don't allocate or convert them. GLQuake re-uploads whole
       lightmaps whenever a dynamic light or an animated light style changes
       one, so converting them was pure wasted CPU every frame. */
    if (tex->lum) { free(tex->lum); tex->lum = NULL; }
    if (tex->isLightmap) {
        /* Keep the raw luminance (the default lightmap format) so the
           lightmap pass can be turned into per-vertex brightness. */
        if (format == GL_LUMINANCE && pixels && width == LM_SIZE && height == LM_SIZE) {
            tex->lum = (BYTE *)malloc((size_t)width * height);
            if (tex->lum) memcpy(tex->lum, src, (size_t)width * height);
        }
        return;
    }
    tex->pixels565 = (WORD *)malloc((size_t)width * height * sizeof(WORD));
    if (!tex->pixels565) return;
    ConvertTexels(tex, width, height, format, src);

    if (width < 8 || height < 8) {
        /* MSI takes 8 texels a side at least. Repeating whole texels up to
           that gives the same picture (there is no filtering). */
        int w = width < 8 ? 8 : width, h = height < 8 ? 8 : height, x, y;
        WORD *big = (WORD *)malloc((size_t)w * h * sizeof(WORD));
        if (!big) { free(tex->pixels565); tex->pixels565 = NULL; return; }
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                big[y * w + x] = tex->pixels565[(y * height / h) * width + x * width / w];
        free(tex->pixels565);
        tex->pixels565 = big;
        tex->width = w; tex->height = h;
        tex->enlarged = TRUE;
    }
    if (G.tex8) MakeIndexed(tex);
}

/* Used by gl_rsurf.c to patch dynamic-light updates into an already
   uploaded lightmap texture at runtime (a small changed rectangle rather
   than the whole image). Since this wrapper doesn't do real multitexture
   lightmapping in the first place (see README Risk #2 - we use per-vertex
   colour modulation instead), whatever texture object this writes into
   may never actually get sampled by our simplified render path. Still,
   it has to behave safely and consistently with glTexImage2D rather than
   silently doing nothing or crashing, in case that changes later or a
   mod's rendering path relies on it more directly: patch the matching
   sub-rectangle into the texture's existing system-memory copy and mark
   it non-resident so the next bind re-uploads the fresh data. */
static void TexSubImage2DBody(GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
                              GLenum format, GLenum type, const GLvoid *pixels);
__declspec(dllexport) void WINAPI glTexSubImage2D(GLenum target, GLint level,
                                                   GLint xoffset, GLint yoffset,
                                                   GLsizei width, GLsizei height,
                                                   GLenum format, GLenum type,
                                                   const GLvoid *pixels)
{
    DWORD t0;
    (void)target;
    RenderEnter(); t0 = CY_NOW();
    TexSubImage2DBody(level, xoffset, yoffset, width, height, format, type, pixels);
    CY_ADD(G.cyTexUp, t0); RenderLeave();
}
static void TexSubImage2DBody(GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
                              GLenum format, GLenum type, const GLvoid *pixels)
{
    gltexture_t *tex;
    int x, y, bpp;
    const unsigned char *src = (const unsigned char *)pixels;

    if (level != 0) return;
    if (G.boundTexture == 0 || G.boundTexture >= MAX_TEXTURES) return;
    tex = &G.textures[G.boundTexture];
    if (tex->used && tex->isLightmap) {
        /* Dynamic-light / light-style update: just patch the raw bytes. */
        if (tex->lum && format == GL_LUMINANCE && pixels) {
            for (y = 0; y < height; y++) {
                int dstY = yoffset + y;
                int x0 = xoffset < 0 ? -xoffset : 0;
                int x1 = (xoffset + width > tex->width) ? tex->width - xoffset : width;
                if (dstY < 0 || dstY >= tex->height || x1 <= x0) continue;
                memcpy(tex->lum + (size_t)dstY * tex->width + xoffset + x0,
                       src + (size_t)y * width + x0, (size_t)(x1 - x0));
            }
        }
        return;
    }
    if (!tex->used || !tex->pixels565 || tex->enlarged) return;
    BeforeTextureChange(tex);
    if (tex->pixels8) { free(tex->pixels8); tex->pixels8 = NULL; }

    /* This is GLQuake's actual dynamic-lightmap-update path (R_BlendLightmaps
       patching changed lightmap rows every time a light changes) - always
       non-RGBA in practice, same as the initial upload in glTexImage2D. The
       old hardcoded "*4 bytes/texel" here had exactly the same out-of-bounds
       read bug as glTexImage2D's did, just hit far more often, since this
       runs every frame near any dynamic light rather than once at load time. */
    bpp = BytesPerTexel(format);
    for (y = 0; y < height; y++) {
        int dstY = yoffset + y;
        if (dstY < 0 || dstY >= tex->height) continue;
        for (x = 0; x < width; x++) {
            int dstX = xoffset + x;
            const unsigned char *texel;
            unsigned char r, g, b, a;
            WORD c;
            if (dstX < 0 || dstX >= tex->width) continue;
            texel = src + ((size_t)y * width + x) * bpp;
            ExtractTexel(texel, format, &r, &g, &b, &a);
            c = (WORD)(((WORD)(r >> 3) << 11) | ((WORD)(g >> 2) << 5) | (WORD)(b >> 3));
            if (format == GL_RGBA && a < 128) {
                c = 0x0000;
                tex->hasTransparency = TRUE;
            } else if (c == 0 && format == GL_RGBA)
                c = ALMOST_BLACK;
            tex->pixels565[dstY * tex->width + dstX] = c;
        }
    }
    if (G.tex8) MakeIndexed(tex);
    tex->resident = FALSE; /* force re-upload to the MSI cache next bind */
}

/* Only called by gl_rmisc.c's "envmap" dev console command (R_Envmap_f),
   which nobody runs during normal play - it grabs six 256x256 views to
   write env0.rgb..env5.rgb for building environment-map textures offline.
   A real implementation would mean reading back MSI's actual framebuffer
   memory and converting from its 16bpp format, which is real work for a
   feature that isn't part of normal gameplay at all. Stubbed as a filled
   black buffer so the command completes without crashing rather than
   producing useful images - worth revisiting only if you actually want
   working envmap generation. */
__declspec(dllexport) void WINAPI glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                                                GLenum format, GLenum type, GLvoid *pixels)
{
    if (pixels) memset(pixels, 0, (size_t)width * height * 4);
}

/* ---- Queries -------------------------------------------------------------- */

__declspec(dllexport) const GLubyte * WINAPI glGetString(GLenum name)
{
    switch (name) {
    case GL_VENDOR:     return (const GLubyte *)"MiniMSI Project";
    case GL_RENDERER:   return (const GLubyte *)"Matrox Mystique (MSI)";
    case GL_VERSION:    return (const GLubyte *)"1.0 MiniMSI";
    case GL_EXTENSIONS: return (const GLubyte *)""; /* deliberately empty, see wglGetProcAddress */
    default: return (const GLubyte *)"";
    }
}

__declspec(dllexport) void WINAPI glGetIntegerv(GLenum pname, GLint *params)
{
    if (params) *params = 0;
}

__declspec(dllexport) GLenum WINAPI glGetError(void)
{
    GLenum e = G.lastError;
    G.lastError = GL_NO_ERROR;
    return e;
}

/* ---- DLL entry ------------------------------------------------------------- */

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        memset(&G, 0, sizeof(G));
        break;
    case DLL_PROCESS_DETACH:
        if (G.msiReady) {
            G.activated = FALSE;
            if (G.frameOpen) CloseFrame();
            msiExit();
        }
        break;
    }
    return TRUE;
}

#ifdef __cplusplus
}
#endif
