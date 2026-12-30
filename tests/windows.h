#ifndef SHIM_WINDOWS_H
#define SHIM_WINDOWS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
typedef int BOOL; typedef int LONG; typedef unsigned int DWORD; typedef unsigned int ULONG;
typedef unsigned short WORD; typedef unsigned char BYTE; typedef BYTE *LPBYTE; typedef unsigned int UINT;
typedef short SHORT; typedef void *LPVOID; typedef const char *LPCSTR; typedef void *HDC; typedef void *HGLRC;
typedef void *HWND; typedef void *HINSTANCE; typedef intptr_t (*WNDPROC)(void*,unsigned,uintptr_t,intptr_t);
typedef void *(*PROC)(void);
#define TRUE 1
#define FALSE 0
#define WINAPI
#define CALLBACK
#define __declspec(x)
#define MAKELONG(a,b) ((LONG)(((WORD)((a)&0xffff))|((DWORD)((WORD)((b)&0xffff)))<<16))
typedef struct { int left, top, right, bottom; } RECT;
typedef struct { WORD nSize, nVersion; DWORD dwFlags; BYTE iPixelType, cColorBits; BYTE pad[40]; BYTE cDepthBits; } PIXELFORMATDESCRIPTOR;
typedef PIXELFORMATDESCRIPTOR *LPPIXELFORMATDESCRIPTOR;
#define PFD_SUPPORT_OPENGL 1
#define PFD_DOUBLEBUFFER 2
#define PFD_DRAW_TO_WINDOW 4
#define PFD_TYPE_RGBA 0
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0
#define MB_OK 0
#define MB_ICONERROR 0x10
extern int g_clientW, g_clientH; extern char g_lastMsg[1024]; extern int g_msgShown;
static inline HWND WindowFromDC(HDC d){ (void)d; return (HWND)1; }
static inline BOOL GetClientRect(HWND h, RECT *r){ (void)h; r->left=0; r->top=0; r->right=g_clientW; r->bottom=g_clientH; return 1; }
static inline void OutputDebugStringA(LPCSTR s){ (void)s; }
extern int g_statsPresent;
/* option files: STATS by variable, the others by g_options (by extension) */
extern const char *g_options;
static inline DWORD GetFileAttributesA(LPCSTR f){ const char *n=strrchr(f,'.'); if(strstr(f,"STATS")) return g_statsPresent ? 0 : 0xFFFFFFFFUL; return (n && g_options && strstr(g_options,n+1)) ? 0 : 0xFFFFFFFFUL; }
static inline DWORD GetCurrentDirectoryA(DWORD n, char *b){ strncpy(b,"C:\\QUAKE",n); return 8; }
#define wsprintfA sprintf
static inline int MessageBoxA(HWND h, LPCSTR t, LPCSTR c, UINT f){ (void)h;(void)c;(void)f; strncpy(g_lastMsg,t,1023); g_msgShown++; return 1; }
/* ---- window / message shims for the input tests ---- */
typedef intptr_t LRESULT; typedef uintptr_t WPARAM; typedef intptr_t LPARAM;
#define WM_SIZE 0x0005
#define WM_ACTIVATE 0x0006
#define WM_CLOSE 0x0010
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_SYSKEYDOWN 0x0104
#define WM_SYSKEYUP 0x0105
#define WM_SYSCHAR 0x0106
#define WM_SYSCOMMAND 0x0112
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP 0x0208
#define WM_MOUSEWHEEL 0x020A
#define SC_CLOSE 0xF060
#define SC_KEYMENU 0xF100
#define SC_SCREENSAVE 0xF140
#define SC_MONITORPOWER 0xF170
#define SIZE_MINIMIZED 1
#define SIZE_MAXIMIZED 2
#define WA_ACTIVE 1
extern int g_nSent, g_nDefProc; extern unsigned g_lastSentMsg; extern uintptr_t g_lastSentWp; extern HWND g_lastSentTo; extern HWND g_activeWnd; extern unsigned g_tick;
extern int g_nSentActivate;
static inline LRESULT SendMessageA(HWND h, UINT m, WPARAM w, LPARAM l){ (void)l; g_nSent++; g_lastSentTo=h; g_lastSentMsg=m; g_lastSentWp=w; if(m==WM_ACTIVATE) g_nSentActivate++; return 0; }
static inline LRESULT DefWindowProcA(HWND h, UINT m, WPARAM w, LPARAM l){ (void)h;(void)m;(void)w;(void)l; g_nDefProc++; return 0; }
static inline HWND GetActiveWindow(void){ return g_activeWnd; }
static inline UINT RegisterWindowMessageA(LPCSTR s){ (void)s; return 0xC0A1; }
extern int g_cursor; static inline int ShowCursor(BOOL b){ return b ? ++g_cursor : --g_cursor; }
static inline DWORD GetTickCount(void){ g_tick += 10; return g_tick; }
#endif
