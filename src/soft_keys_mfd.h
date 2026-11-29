// Native Master MFD Main-section action assignments.
namespace SoftKeys {
static constexpr int Base=5000,Settings=5100,Banks=6,Slots=24;
static const char* names[]={"Edit","User","Comm"};
static int bankCount(int group){return group==1?6:4;} // retain existing extra Comm banks
#include "soft_keys_defaults.h"
static bool fillDefaults();
static std::array<std::array<std::array<std::string,Slots>,Banks>,3> ids{};
static const char* (*getText)(int,KbdSectionInfo*)=nullptr;
static const char* (*reverse)(int)=nullptr;
static int (*lookup)(const char*)=nullptr;
static bool loaded=false;
static HWND dialog=nullptr,pg=nullptr,bk=nullptr,ky=nullptr,query=nullptr,list=nullptr,current=nullptr;
static int g=0,b=0,k=0;
struct Action{int id;std::string text;};
static std::vector<Action> actions;
static std::vector<size_t> rows;
static std::string section(int x){return std::string("SoftKeys_")+names[x];}
static std::string key(int y,int z){return "Bank"+std::to_string(y+1)+"_Key"+std::to_string(z+1);}
static KbdSectionInfo* mainSection(){return apiTransportSection?apiTransportSection(0):nullptr;}
static void init(){
 if(loaded||!g_host)return;
 getText=(decltype(getText))g_host->GetFunc("kbd_getTextFromCmd");
 reverse=(decltype(reverse))g_host->GetFunc("ReverseNamedCommandLookup");
 lookup=(decltype(lookup))g_host->GetFunc("NamedCommandLookup");
 const auto path=windowSettingsPath();
 for(int x=0;x<3;++x)for(int y=0;y<Banks;++y)for(int z=0;z<Slots;++z){
  char buf[1024]{};GetPrivateProfileStringA(section(x).c_str(),key(y,z).c_str(),"",buf,sizeof(buf),path.c_str());ids[x][y][z]=buf;
 }
 loaded=true;
 // Apply once on upgrade, without changing any existing non-empty assignment.
 if(!GetPrivateProfileIntA("SoftKeys","NuageDefaultsV1",0,path.c_str())&&fillDefaults())
  WritePrivateProfileStringA("SoftKeys","NuageDefaultsV1","1",path.c_str());
}
static int resolve(const std::string& token){
 if(token.empty())return 0;
 if(token[0]=='_')return lookup?lookup(token.c_str()):0;
 char* end=nullptr;long v=std::strtol(token.c_str(),&end,10);
 return end&&!*end&&v>0?(int)v:0;
}
static std::string text(int cmd){
 auto* sec=mainSection();if(cmd<=0||!sec||!getText)return {};
 const char* n=getText(cmd,sec);return n&&*n?n:"";
}
static std::string token(int cmd){
 if(cmd<=0||!reverse)return {};
 const char* id=reverse(cmd);return id&&*id?(*id=='_'?std::string(id):"_"+std::string(id)):std::to_string(cmd);
}
static bool fillDefaults(){
 auto* sec=mainSection();if(!sec||!apiTransportEnumAction||!reverse)return false;
 std::map<std::string,int> byName;
 for(int i=0;i<100000;++i){const char* n=nullptr;int id=apiTransportEnumAction(sec,i,&n);if(id<=0)break;if(n&&*n)byName.emplace(n,id);}
 if(byName.empty())return false;
 bool ok=true;
 for(const auto& d:defaults){
  auto& val=ids[d.group][d.bank][d.key];if(!val.empty())continue;
  for(auto n:d.names){if(!n)continue;auto it=byName.find(n);if(it==byName.end())continue;
   auto id=token(it->second);if(id.empty()||resolve(id)!=it->second)continue;
   if(WritePrivateProfileStringA(section(d.group).c_str(),key(d.bank,d.key).c_str(),id.c_str(),windowSettingsPath().c_str()))val=id;else ok=false;
   break;
  }
 }
 return ok;
}
static std::wstring wide(const std::string& v){
 int n=MultiByteToWideChar(CP_UTF8,0,v.c_str(),-1,nullptr,0);if(n<=0)return {};
 std::wstring out(n,L'\0');MultiByteToWideChar(CP_UTF8,0,v.c_str(),-1,&out[0],n);out.resize(n-1);return out;
}
static std::wstring lower(std::wstring v){if(!v.empty())CharLowerBuffW(&v[0],(DWORD)v.size());return v;}
static int group(){return page==5?0:page==6?1:page==9?2:-1;}
static int bank(){return std::clamp(page==9?sub-1:sub,0,bankCount(std::max(0,group()))-1);}
static bool activePage(){return page==5||page==6||(page==9&&sub>0);}
static bool pad(int a){return a>=Base&&a<Base+Slots;}
static void tabs(){
 add(8,40,180,32,"SOFT KEY SETTINGS","",Settings);
 if(page==9)add(194,40,195,32,"TALKBACK","",200,sub==0);
 const int count=bankCount(std::max(0,group()));const int left=page==6?202:399;for(int i=0;i<count;++i)add(left+i*98,40,96,32,"BANK "+std::to_string(i+1),"",200+i+(page==9?1:0),activePage()&&bank()==i);
}
static void model(){
 init();tabs();int x=group(),y=bank();if(x<0)return;
 for(int i=0;i<Slots;++i){
  auto& id=ids[x][y][i];int cmd=resolve(id);auto n=text(cmd);bool ok=!n.empty()&&command;
  if(n.empty())n=id.empty()?"Unassigned":"Missing action";
  add(8+(i%8)*99,86+(i/8)*78,96,74,std::string(1,names[x][0])+std::to_string(i+1),n,Base+i,ok&&toggle&&toggle(cmd)==1,ok?rgb(47,119,191):rgb(57,60,62));
 }
}
static void paint(HDC dc,const Cell& c){
 bool ok=c.color==rgb(47,119,191);
 rect(dc,c.x,c.y,c.w,c.h,c.on?rgb(39,99,148):ok?rgb(25,30,34):rgb(36,38,40));
 line(dc,c.x,c.y,c.x+c.w,c.y,c.on?rgb(126,195,245):rgb(100,104,108));
 line(dc,c.x,c.y,c.x,c.y+c.h,rgb(76,80,84));
 label(dc,c.name,c.x+5,c.y+2,c.w-10,15,10,rgb(160,168,175),false,true);
 auto of=SelectObject(dc,cachedFont(12,true));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ok?rgb(235,235,235):rgb(143,148,153));
 auto w=wide(c.value);RECT r{c.x+5,c.y+19,c.x+c.w-5,c.y+c.h-4};
 DrawTextW(dc,w.c_str(),-1,&r,DT_WORDBREAK|DT_CENTER|DT_END_ELLIPSIS|DT_NOPREFIX|DT_EDITCONTROL);SelectObject(dc,of);
}
static void run(int a){if(!activePage()||!pad(a))return;int cmd=resolve(ids[group()][bank()][a-Base]);if(command&&!text(cmd).empty())command(cmd,0);}
enum{PageID=101,BankID,KeyID,SearchID,ListID,AssignID,ClearID,ReloadID,CloseID,DefaultsID};
static HWND make(const wchar_t* cls,const wchar_t* title,DWORD style,int x,int y,int w,int h,int id=0){
 HWND c=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,w,h,dialog,(HMENU)(INT_PTR)id,g_dll,nullptr);
 if(c)SendMessageW(c,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);return c;
}
static void bankOptions(){SendMessageW(bk,CB_RESETCONTENT,0,0);for(int i=0;i<bankCount(g);++i){auto v=L"Bank "+std::to_wstring(i+1);SendMessageW(bk,CB_ADDSTRING,0,(LPARAM)v.c_str());}b=std::clamp(b,0,bankCount(g)-1);SendMessageW(bk,CB_SETCURSEL,b,0);}
static void select(){
 SendMessageW(pg,CB_SETCURSEL,g,0);bankOptions();SendMessageW(ky,CB_SETCURSEL,k,0);
}
static void status(){
 auto& id=ids[g][b][k];auto n=text(resolve(id));auto msg="Assigned: "+(id.empty()?std::string("Unassigned"):n.empty()?"Missing action ("+id+")":n+" ["+id+"]");
 SetWindowTextW(current,wide(msg).c_str());
}
static void filter(){
 if(!list||!query)return;
 int len=GetWindowTextLengthW(query);std::wstring q(len+1,L'\0');GetWindowTextW(query,&q[0],len+1);q.resize(len);q=lower(q);
 std::vector<std::wstring> words;size_t p=0;while(p<q.size()){
  p=q.find_first_not_of(L" \t",p);if(p==std::wstring::npos)break;
  size_t e=q.find_first_of(L" \t",p);words.push_back(q.substr(p,e==std::wstring::npos?e:e-p));if(e==std::wstring::npos)break;p=e;
 }
 SendMessageW(list,WM_SETREDRAW,FALSE,0);SendMessageW(list,LB_RESETCONTENT,0,0);rows.clear();
 int selected=resolve(ids[g][b][k]),rowSelected=-1;
 for(size_t i=0;i<actions.size();++i){
  auto& a=actions[i];auto n=wide(a.text);auto hay=lower(n+L" "+std::to_wstring(a.id));bool ok=true;
  for(auto& word:words)if(hay.find(word)==std::wstring::npos){ok=false;break;}
  if(!ok)continue;LRESULT row=SendMessageW(list,LB_ADDSTRING,0,(LPARAM)n.c_str());if(row<0)continue;
  if(a.id==selected)rowSelected=(int)row;rows.push_back(i);
 }
 if(rowSelected>=0)SendMessageW(list,LB_SETCURSEL,rowSelected,0);
 SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);
}
static void reload(){
 actions.clear();auto* sec=mainSection();if(sec&&apiTransportEnumAction)for(int i=0;i<100000;++i){
  const char* n=nullptr;int cmd=apiTransportEnumAction(sec,i,&n);if(cmd<=0)break;if(n&&*n)actions.push_back({cmd,n});
 }
 std::sort(actions.begin(),actions.end(),[](const Action& a,const Action& b){int c=_stricmp(a.text.c_str(),b.text.c_str());return c?c<0:a.id<b.id;});filter();status();
}
static void save(const std::string& id){
 if(!WritePrivateProfileStringA(section(g).c_str(),key(b,k).c_str(),id.empty()?nullptr:id.c_str(),windowSettingsPath().c_str())){
  MessageBoxW(dialog,L"Unable to save assignment.",L"ReaNuage",MB_OK|MB_ICONERROR);return;
 }
 ids[g][b][k]=id;status();filter();if(window)refresh(true);
}
static void assign(){
 LRESULT i=SendMessageW(list,LB_GETCURSEL,0,0);if(i<0||i>=(LRESULT)rows.size())return;
 int cmd=actions[rows[(size_t)i]].id;auto id=token(cmd);
 if(!id.empty()&&resolve(id)==cmd&&!text(cmd).empty())save(id);
 else MessageBoxW(dialog,L"Action unavailable. Refresh the action list.",L"ReaNuage",MB_OK|MB_ICONWARNING);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_CREATE:{
  dialog=w;make(L"STATIC",L"Page",0,12,12,140,20);make(L"STATIC",L"Bank",0,160,12,140,20);make(L"STATIC",L"Key",0,308,12,140,20);
  pg=make(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,12,33,140,180,PageID);
  bk=make(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,160,33,140,180,BankID);
  ky=make(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,308,33,140,300,KeyID);
  for(auto n:names){auto v=wide(n);SendMessageW(pg,CB_ADDSTRING,0,(LPARAM)v.c_str());}
  
  for(int i=0;i<Slots;++i){auto v=L"Key "+std::to_wstring(i+1);SendMessageW(ky,CB_ADDSTRING,0,(LPARAM)v.c_str());}
  current=make(L"STATIC",L"",SS_LEFT|SS_NOPREFIX,12,68,600,42);
  make(L"STATIC",L"Search REAPER Main actions",0,12,115,400,20);
  query=make(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,12,137,478,25,SearchID);
  make(L"BUTTON",L"Refresh",WS_TABSTOP,500,137,110,25,ReloadID);
  list=make(L"LISTBOX",L"",WS_BORDER|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,12,170,598,310,ListID);
  SendMessageW(list,LB_SETHORIZONTALEXTENT,1200,0);
  make(L"BUTTON",L"Assign selected action",WS_TABSTOP,12,490,202,32,AssignID);
  make(L"BUTTON",L"Clear key",WS_TABSTOP,224,490,112,32,ClearID);
  make(L"BUTTON",L"Fill defaults",WS_TABSTOP,347,490,140,32,DefaultsID);
  make(L"BUTTON",L"Close",WS_TABSTOP,498,490,112,32,CloseID);
  select();reload();return 0;
 }
 case WM_COMMAND:{
  int id=LOWORD(wp),n=HIWORD(wp);
  if((id==PageID||id==BankID||id==KeyID)&&n==CBN_SELCHANGE){
   g=std::clamp((int)SendMessageW(pg,CB_GETCURSEL,0,0),0,2);
   if(id==PageID){bankOptions();}else b=std::clamp((int)SendMessageW(bk,CB_GETCURSEL,0,0),0,bankCount(g)-1);
   k=std::clamp((int)SendMessageW(ky,CB_GETCURSEL,0,0),0,Slots-1);status();filter();
  }else if(id==SearchID&&n==EN_CHANGE)filter();
  else if(id==AssignID||(id==ListID&&n==LBN_DBLCLK))assign();
  else if(id==ClearID)save("");else if(id==DefaultsID){if(MessageBoxW(dialog,L"Fill empty keys with the Nuage starting assignments? Existing assignments are kept.",L"ReaNuage",MB_YESNO|MB_ICONQUESTION)==IDYES){if(!fillDefaults())MessageBoxW(dialog,L"Some assignments could not be saved or the action list is unavailable.",L"ReaNuage",MB_OK|MB_ICONWARNING);reload();if(window)refresh(true);}}else if(id==ReloadID)reload();else if(id==CloseID)DestroyWindow(w);
  return 0;
 }
 case WM_CLOSE:DestroyWindow(w);return 0;
 case WM_DESTROY:dialog=pg=bk=ky=query=list=current=nullptr;actions.clear();rows.clear();return 0;
 }return DefWindowProcW(w,msg,wp,lp);
}
static void open(int x,int y,int z){
 init();g=std::clamp(x,0,2);b=std::clamp(y,0,bankCount(g)-1);k=std::clamp(z,0,Slots-1);
 if(dialog){select();reload();ShowWindow(dialog,SW_RESTORE);SetForegroundWindow(dialog);return;}
 WNDCLASSW wc{};wc.hInstance=g_dll;wc.lpfnWndProc=proc;wc.lpszClassName=L"ReaNuageSoftKeys";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
 if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU;RECT r{0,0,622,536};AdjustWindowRectEx(&r,style,FALSE,WS_EX_TOOLWINDOW);
 HWND w=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"ReaNuage - Soft Key Settings",style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,window,nullptr,g_dll,nullptr);
 if(w){ShowWindow(w,SW_SHOWNORMAL);SetFocus(query);}
}
static void close(){if(dialog)DestroyWindow(dialog);}
} // namespace SoftKeys
