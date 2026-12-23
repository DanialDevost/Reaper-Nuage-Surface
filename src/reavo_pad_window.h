#pragma once
#include <windows.h>
// Shared Win32 creation path used by the actual Pad and Windows smoke test.
namespace ReaVoPadWindow {
struct Result {HWND frame=nullptr,canvas=nullptr;const char* stage="not started";DWORD error=0;};
inline bool registerClass(HINSTANCE module,const wchar_t* name,WNDPROC proc,bool frame,DWORD& error){
 WNDCLASSW wc{};wc.style=CS_DBLCLKS;wc.hInstance=module;wc.lpfnWndProc=proc;wc.lpszClassName=name;
 wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
 if(frame)wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
 if(RegisterClassW(&wc))return true;
 error=GetLastError();if(error!=ERROR_CLASS_ALREADY_EXISTS)return false;
 WNDCLASSW existing{};if(!GetClassInfoW(module,name,&existing)){error=GetLastError();return false;}
 if(existing.lpfnWndProc!=proc){error=ERROR_CLASS_ALREADY_EXISTS;return false;}
 error=0;return true;
}
inline RECT defaultBounds(HWND host,int w,int h){
 RECT outer{0,0,w,h};AdjustWindowRectEx(&outer,(WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_SYSMENU),FALSE,WS_EX_APPWINDOW);
 const int ow=outer.right-outer.left,oh=outer.bottom-outer.top;
 HMONITOR mon=MonitorFromWindow(host,MONITOR_DEFAULTTOPRIMARY);MONITORINFO info{};info.cbSize=sizeof(info);
 if(!GetMonitorInfoW(mon,&info))return {100,100,100+ow,100+oh};
 const RECT a=info.rcWork;const int ww=a.right-a.left,hh=a.bottom-a.top;
 const int fw=ow<ww?ow:ww,fh=oh<hh?oh:hh;
 const int x=a.left+(ww-fw)/2,y=a.top+(hh-fh)/2;
 return {x,y,x+fw,y+fh};
}
inline bool usableBounds(const RECT& r){
 const long w=r.right-r.left,h=r.bottom-r.top;
 if(w<510||h<165||w>=16000||h>=16000)return false;
 const HMONITOR mon=MonitorFromRect(&r,MONITOR_DEFAULTTONULL);if(!mon)return false;
 MONITORINFO info{};info.cbSize=sizeof(info);if(!GetMonitorInfoW(mon,&info))return false;
 RECT overlap{};if(!IntersectRect(&overlap,&r,&info.rcWork))return false;
 // Require a meaningful visible area and a visible title bar, not merely
 // one pixel intersecting a disconnected monitor's replacement.
 return overlap.right-overlap.left>=160&&overlap.bottom-overlap.top>=80&&
        r.top>=info.rcWork.top&&r.top<info.rcWork.bottom-30;
}
inline Result create(HINSTANCE module,const wchar_t* frameClass,const wchar_t* canvasClass,
 WNDPROC frameProc,WNDPROC canvasProc,const RECT& r,int w,int h){
 Result v;
 v.stage="register canvas";if(!registerClass(module,canvasClass,canvasProc,false,v.error))return v;
 v.stage="register frame";if(!registerClass(module,frameClass,frameProc,true,v.error))return v;
 v.stage="create frame";SetLastError(0);
 v.frame=CreateWindowExW(WS_EX_APPWINDOW,frameClass,L"ReaVo Pad",(WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_SYSMENU)|WS_CLIPCHILDREN,
   r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,module,nullptr);
 if(!v.frame){v.error=GetLastError();return v;}
 v.stage="create canvas";SetLastError(0);
 v.canvas=CreateWindowExW(0,canvasClass,L"",WS_CHILD|WS_VISIBLE,0,0,w,h,v.frame,(HMENU)(INT_PTR)1301,module,nullptr);
 if(!v.canvas){v.error=GetLastError();DestroyWindow(v.frame);v.frame=nullptr;return v;}
 v.stage="created";v.error=0;return v;
}
}
