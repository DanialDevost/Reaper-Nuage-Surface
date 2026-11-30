// Universal floating FX editor. Included after insertFX/insertName in nuage.cpp.
namespace PluginEdit {
struct Slot {int index=-1; std::string ident,name;};
using Page=std::array<Slot,8>;
struct State {
  MediaTrack* track=nullptr; ReaProject* project=nullptr; std::string trackGuid,key;
  GUID guid{}; int page=0; std::vector<Page> pages;
  HWND window=nullptr; DWORD opened=0; bool centered=false;
  std::map<int,DWORD> gestures;
};
static State units[2];
static int sharedOwner=-1;
static HWND (*floating)(MediaTrack*,int)=nullptr;
static bool (*endEdit)(MediaTrack*,int,int)=nullptr;
static bool (*getIdent)(MediaTrack*,int,int,char*,int)=nullptr;
static int (*fromIdent)(MediaTrack*,int,const char*)=nullptr;
static bool active(int u){return u>=0&&u<2&&units[u].track;}
// Hardware belonging to an active editor controls that editor. Shared
// Master/Transport buttons (and an idle fader bank) target the last used editor.
static int target(int source){if(active(source))return source;if(active(sharedOwner))return sharedOwner;return active(0)?0:active(1)?1:-1;}
static void choose(int u){if(active(u)){sharedOwner=u;redrawNuageRacks();}}
static int resolve(int u){
  if(!active(u))return -1;
  auto& s=units[u];
  if(s.project!=wheelProject()||!routeValid(s.track)||focusGuid(s.track)!=s.trackGuid||!apiFXCount||!apiFXGUID)return -1;
  for(int i=0,n=apiFXCount(s.track);i<n;++i)
    if(const GUID* g=apiFXGUID(s.track,i);g&&!std::memcmp(g,&s.guid,sizeof(GUID)))return i;
  return -1;
}
static std::string hex(const std::string& in){
  static const char* digits="0123456789abcdef";std::string out;
  for(unsigned char c:in){out+=digits[c>>4];out+=digits[c&15];}return out;
}
static std::string unhex(const std::string& in){
  std::string out; if(in.size()%2)return out;
  for(size_t i=0;i<in.size();i+=2){char b[3]{in[i],in[i+1],0};char* end=nullptr;long n=std::strtol(b,&end,16);if(end!=b+2)return {};out+=(char)n;}
  return out;
}
static std::string mapFile(){auto p=midiSettingsPath();return p.substr(0,p.find_last_of("\\/")+1)+"ReaNuage_PluginMaps.ini";}
static std::string identity(MediaTrack* t,int fx){
  char id[2048]{},type[128]{},name[512]{};
  if(apiFXNamedConfig){apiFXNamedConfig(t,fx,"fx_ident",id,sizeof(id));apiFXNamedConfig(t,fx,"fx_type",type,sizeof(type));}
  if(!id[0]&&apiFXGetName)apiFXGetName(t,fx,name,sizeof(name));
  return hex(std::string(type)+"|"+(id[0]?id:name));
}
static Slot describe(MediaTrack* t,int fx,int p){
  Slot s;if(p<0)return s;s.index=p;char b[512]{};
  if(apiFXName&&apiFXName(t,fx,p,b,sizeof(b)))s.name=b;
  b[0]=0;if(getIdent&&getIdent(t,fx,p,b,sizeof(b)))s.ident=b;
  return s;
}
static int param(int u,int fx,const Slot& s){
  if(s.index<0||fx<0||!apiFXNumParams)return -1;
  auto t=units[u].track;const int n=apiFXNumParams(t,fx);
  if(!s.ident.empty()&&fromIdent){int p=fromIdent(t,fx,s.ident.c_str());if(p>=0&&p<n)return p;}
  if(s.index<n&&(s.name.empty()||describe(t,fx,s.index).name==s.name))return s.index;
  if(!s.name.empty()){
    int match=-1;for(int p=0;p<n;++p)if(describe(t,fx,p).name==s.name){if(match>=0)return -1;match=p;}return match;
  }
  return -1;
}
static std::vector<Page> defaults(int u,int fx){
  auto t=units[u].track;int n=apiFXNumParams?std::max(0,apiFXNumParams(t,fx)):0;
  std::vector<Page> pages(std::max(1,(n+7)/8));
  for(int p=0;p<n;++p)pages[p/8][p%8]=describe(t,fx,p);
  return pages;
}
static void loadMap(int u,int fx){
  auto& s=units[u];auto file=mapFile();
  int count=GetPrivateProfileIntA(s.key.c_str(),"Pages",0,file.c_str());
  if(count<=0||count>4096){s.pages=defaults(u,fx);return;}
  s.pages.assign(count,Page{});
  for(int p=0;p<count;++p)for(int k=0;k<8;++k){
    char b[4096]{};auto key=std::to_string(p)+"_"+std::to_string(k);
    GetPrivateProfileStringA(s.key.c_str(),key.c_str(),"-1||",b,sizeof(b),file.c_str());
    std::string v(b);auto a=v.find('|');auto z=a==std::string::npos?a:v.find('|',a+1);
    if(a==std::string::npos||z==std::string::npos)continue;
    auto& slot=s.pages[p][k];slot.index=std::atoi(v.substr(0,a).c_str());slot.ident=unhex(v.substr(a+1,z-a-1));slot.name=unhex(v.substr(z+1));
  }
}
static void finish(int u){
  auto& s=units[u];int fx=resolve(u);
  if(fx>=0&&endEdit)for(auto& g:s.gestures)endEdit(s.track,fx,g.first);
  s.gestures.clear();
}
static HWND mapWindow=nullptr;static int mapUnit=-1,mapPage=0;static std::vector<Page> draft;
static void close(int u,bool hide=true){
  if(!active(u))return;
  if(mapWindow&&mapUnit==u)DestroyWindow(mapWindow);
  finish(u);int fx=resolve(u);
  if(hide&&fx>=0&&apiFXShow)apiFXShow(units[u].track,fx,2);
  units[u]=State{};if(sharedOwner==u)sharedOwner=target(-1);redrawNuageRacks();
}
static void open(int u,MediaTrack* t,int fx){
  if(u<0||u>=2||!routeValid(t)||fx<0||!apiFXGUID||!apiFXShow||!floating||!apiFXNumParams)return;
  const GUID* id=apiFXGUID(t,fx);if(!id)return;GUID guid=*id;
  if(resolve(u)==fx&&units[u].track==t){close(u);return;}
  int other=1-u;if(resolve(other)==fx&&units[other].track==t)close(other,false);
  close(u);
  auto& s=units[u];s.track=t;s.project=wheelProject();s.trackGuid=focusGuid(t);s.guid=guid;s.key=identity(t,fx);
  loadMap(u,fx);sharedOwner=u;s.opened=GetTickCount();apiFXShow(t,fx,3);redrawNuageRacks();
}
static void service(){
  DWORD now=GetTickCount();
  for(int u=0;u<2;++u)if(active(u)){
    auto& s=units[u];int fx=resolve(u);if(fx<0){close(u,false);continue;}
    for(auto it=s.gestures.begin();it!=s.gestures.end();){
      if(now-it->second>=250){if(endEdit)endEdit(s.track,fx,it->first);it=s.gestures.erase(it);}else ++it;
    }
    HWND w=floating?floating(s.track,fx):nullptr;
    if(!w||!IsWindow(w)||!IsWindowVisible(w)){if(now-s.opened>1500)close(u,false);continue;}
    if(!s.centered||w!=s.window){
      RECT r{};MONITORINFO m{sizeof(m)};
      if(GetWindowRect(w,&r)&&GetMonitorInfoA(MonitorFromWindow(g_windows[u]?g_windows[u]:w,MONITOR_DEFAULTTONEAREST),&m)){
        int x=m.rcWork.left+std::max(0L,(m.rcWork.right-m.rcWork.left-(r.right-r.left))/2);
        int y=m.rcWork.top+std::max(0L,(m.rcWork.bottom-m.rcWork.top-(r.bottom-r.top))/2);
        SetWindowPos(w,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        s.centered=true;s.window=w;
      }
    }
  }
}
static int count(int u){return active(u)?(int)units[u].pages.size():0;}
static int current(int u){return active(u)?units[u].page:0;}
static void setPage(int u,int p){if(!active(u)||p<0||p>=count(u))return;sharedOwner=u;finish(u);units[u].page=p;redrawNuageRacks();}
static int index(int u,int k,int fx){auto& s=units[u];return k>=0&&k<8&&s.page>=0&&s.page<count(u)?param(u,fx,s.pages[s.page][k]):-1;}
static Param read(int u,int k){
  int fx=resolve(u);if(fx<0)return {"","--",0};
  int p=index(u,k,fx);if(p<0)return {"","--",0};
  auto t=units[u].track;auto d=describe(t,fx,p);return inlinePanParam(t,fx,p,d.name.c_str());
}
static bool steps(int u,int fx,int p,double& step,bool& toggle){
  double smallStep=0,largeStep=0;step=0;toggle=false;
  return apiFXSteps&&apiFXSteps(units[u].track,fx,p,&step,&smallStep,&largeStep,&toggle);
}
static bool isToggle(int u,int k){
  int fx=resolve(u);if(fx<0)return false;int p=index(u,k,fx);double step;bool toggle;
  return p>=0&&steps(u,fx,p,step,toggle)&&toggle;
}
static void turn(int u,int k,int ticks,bool press=false){
  int fx=resolve(u);if(fx<0||!apiFXSetNormalized||!apiFXNormalized)return;
  sharedOwner=u;
  auto& s=units[u];int p=index(u,k,fx);if(p<0)return;
  double step;bool toggle;steps(u,fx,p,step,toggle);
  const double old=apiFXNormalized(s.track,fx,p);double next=old;
  if(press){if(!toggle)return;next=old>=.5?0:1;}
  else if(toggle)next=ticks>0?1:0;
  else if(step>0&&std::isfinite(step)){
    // Step sizes are in the parameter's native range; convert to normalized.
    double lo=0,hi=1;if(apiFXParam)apiFXParam(s.track,fx,p,&lo,&hi);
    double normStep=hi>lo?step/(hi-lo):step;
    if(normStep>0&&normStep<=1)next=(std::round(old/normStep)+ticks)*normStep;
    else next=old+ticks*(isShiftHeld()?.001:.01);
  }else next=old+ticks*(isShiftHeld()?.001:.01);
  next=clamp01(next);if(next==old)return;
  if(qFXWrite(s.track,fx,p,next,press||toggle)){s.gestures[p]=GetTickCount();if(press)finish(u);}
  redrawNuageRacks();
}
static void refreshEditor(){
  if(!mapWindow||!active(mapUnit))return;int fx=resolve(mapUnit);if(fx<0)return;
  auto t=units[mapUnit].track;int n=apiFXNumParams(t,fx);
  auto title=insertName(t,fx)+"   |   Page "+std::to_string(mapPage+1)+" / "+std::to_string(draft.size());
  SetWindowTextA(mapWindow,title.c_str());
  for(int k=0;k<8;++k){
    HWND c=GetDlgItem(mapWindow,100+k);SendMessageA(c,CB_RESETCONTENT,0,0);
    SendMessageA(c,CB_ADDSTRING,0,(LPARAM)"(Unassigned)");
    for(int p=0;p<n;++p){auto d=describe(t,fx,p);auto name=std::to_string(p)+": "+d.name;SendMessageA(c,CB_ADDSTRING,0,(LPARAM)name.c_str());}
    SendMessageA(c,CB_SETCURSEL,param(mapUnit,fx,draft[mapPage][k])+1,0);
  }
}
static bool saveEditor(){
  int fx=resolve(mapUnit);if(fx<0)return false;
  auto& s=units[mapUnit];auto file=mapFile();auto count=std::to_string(draft.size());
  for(size_t p=0;p<draft.size();++p)for(int k=0;k<8;++k){
    auto& slot=draft[p][k];auto key=std::to_string(p)+"_"+std::to_string(k);
    auto value=std::to_string(slot.index)+"|"+hex(slot.ident)+"|"+hex(slot.name);
    if(!WritePrivateProfileStringA(s.key.c_str(),key.c_str(),value.c_str(),file.c_str()))return false;
  }
  if(!WritePrivateProfileStringA(s.key.c_str(),"Pages",count.c_str(),file.c_str()))return false;
  for(int u=0;u<2;++u)if(active(u)&&units[u].key==s.key){
    finish(u);units[u].pages=draft;units[u].page=std::min(units[u].page,(int)draft.size()-1);
  }
  redrawNuageRacks();return true;
}
static LRESULT CALLBACK editorProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_DESTROY){mapWindow=nullptr;mapUnit=-1;draft.clear();return 0;}
  if(msg==WM_COMMAND){
    int id=LOWORD(wp),fx=resolve(mapUnit);if(fx<0){DestroyWindow(w);return 0;}
    if(id>=100&&id<108&&HIWORD(wp)==CBN_SELCHANGE){
      int p=(int)SendDlgItemMessageA(w,id,CB_GETCURSEL,0,0)-1;
      draft[mapPage][id-100]=describe(units[mapUnit].track,fx,p);return 0;
    }
    if(id==201)mapPage=std::max(0,mapPage-1);
    else if(id==202)mapPage=std::min((int)draft.size()-1,mapPage+1);
    else if(id==203&&draft.size()<4096){draft.emplace_back();mapPage=(int)draft.size()-1;}
    else if(id==204&&draft.size()>1){draft.erase(draft.begin()+mapPage);mapPage=std::min(mapPage,(int)draft.size()-1);}
    else if(id==205){draft=defaults(mapUnit,fx);mapPage=0;}
    else if(id==206){if(saveEditor())DestroyWindow(w);else MessageBoxA(w,"Could not save plug-in map.","ReaNuage",MB_ICONERROR);return 0;}
    else if(id==207){DestroyWindow(w);return 0;}
    else return 0;
    refreshEditor();return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}
static void editor(int u){
  if(resolve(u)<0)return;
  sharedOwner=u;
  if(mapWindow)DestroyWindow(mapWindow);
  mapUnit=u;draft=units[u].pages;mapPage=current(u);
  WNDCLASSA wc{};wc.hInstance=g_dll;wc.lpfnWndProc=editorProc;wc.lpszClassName="ReaNuagePluginMap";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassA(&wc);
  mapWindow=CreateWindowExA(WS_EX_TOOLWINDOW,wc.lpszClassName,"Plug-in Map",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,540,390,g_windows[u],nullptr,g_dll,nullptr);
  if(!mapWindow){mapUnit=-1;draft.clear();return;}
  auto child=[&](const char* cls,const char* label,DWORD style,int x,int y,int width,int height,int id){
    HWND h=CreateWindowExA(0,cls,label,WS_CHILD|WS_VISIBLE|style,x,y,width,height,mapWindow,(HMENU)(INT_PTR)id,g_dll,nullptr);
    SendMessageA(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);return h;
  };
  for(int k=0;k<8;++k){
    child("STATIC",("Knob "+std::to_string(k+1)).c_str(),0,12,12+k*31,70,24,0);
    child("COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,88,9+k*31,420,270,100+k);
  }
  const char* labels[]={"< Page","Page >","+ Page","- Page","Reset","Save","Cancel"};
  for(int k=0;k<7;++k)child("BUTTON",labels[k],WS_TABSTOP,10+k*73,270,70,28,201+k);
  child("STATIC","Maps are shared by all instances of this plug-in. Reset restores native order.",0,10,310,500,30,0);
  refreshEditor();ShowWindow(mapWindow,SW_SHOW);
}
} // namespace PluginEdit
