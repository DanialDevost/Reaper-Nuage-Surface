#include "../src/reavo_pad_window.h"
#include <cstdlib>
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){return DefWindowProcW(h,m,w,l);}
static void check(bool v){if(!v)std::abort();}
int main(){
 auto module=GetModuleHandleW(nullptr);
 auto r=ReaVoPadWindow::defaultBounds(nullptr,971,237);
 check(ReaVoPadWindow::usableBounds(r));
 RECT off{200000,200000,201000,200300};check(!ReaVoPadWindow::usableBounds(off));
 for(int i=0;i<2;++i){
  auto v=ReaVoPadWindow::create(module,L"ReaVoTestFrame",L"ReaVoTestCanvas",proc,proc,r,971,237);
  check(v.frame&&v.canvas&&v.error==0);
  check(IsWindowUnicode(v.frame)&&IsWindowUnicode(v.canvas)&&GetParent(v.canvas)==v.frame);
  ShowWindow(v.frame,SW_SHOWNOACTIVATE);check(IsWindowVisible(v.frame)&&IsWindowVisible(v.canvas));
  DestroyWindow(v.frame);check(!IsWindow(v.frame)&&!IsWindow(v.canvas));
 }
}
