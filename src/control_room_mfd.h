// Included inside MasterMFD after the binding helpers.
static constexpr int CRBase=4000;
static bool crAction(int a){return a>=CRBase&&a<CRBase+256;}
// Momentary gate on the dedicated native input track. Destination controls
// operate on existing sends; no routing or input monitoring is created.
namespace CRTalk {
struct Routes {MediaTrack* track=nullptr;int index[5]{-1,-1,-1,-1,-1};bool valid=false;};
static ReaProject* heldProject=nullptr;
static MediaTrack* heldTrack=nullptr;
static std::string heldGuid;
static bool pendingRelease=false;
static Routes routes(){
 Routes r;
 if(!CRSources::ready())return r;
 r.track=CRNative::roleTrack("TALKBACK");if(!r.track)return r;
 if(apiGetVal(r.track,"B_MAINSEND")>.5||apiSendCount(r.track,1)!=0)return r;
 MediaTrack* dest[5]{};for(int i=0;i<5;++i){dest[i]=CRSources::destination(i+1);if(!dest[i])return r;}
 for(int j=0,n=apiSendCount(r.track,0);j<n;++j){
   auto* t=static_cast<MediaTrack*>(apiGetSetSendInfo(r.track,0,j,"P_DESTTRACK",nullptr));
   int d=-1;for(int i=0;i<5;++i)if(t==dest[i]){d=i;break;}
   if(d<0||r.index[d]>=0||apiSendValue(r.track,0,j,"I_SRCCHAN")<0||apiSendValue(r.track,0,j,"I_DSTCHAN")<0)return r;
   r.index[d]=j;
 }
 for(int j:r.index)if(j<0)return r;
 r.valid=true;return r;
}
static bool available(){return routes().valid;}
static bool enabled(const Routes& r,int d){return r.valid&&d>=0&&d<5&&apiSendValue(r.track,0,r.index[d],"B_MUTE")<.5;}
static bool enabled(int d){return enabled(routes(),d);}
static bool any(const Routes& r){for(int i=0;i<5;++i)if(enabled(r,i))return true;return false;}
static bool open(){auto* t=CRNative::valid()?CRNative::roleTrack("TALKBACK"):nullptr;return t&&apiGetVal&&apiGetVal(t,"B_MUTE")<.5;}
static bool held(){return heldTrack!=nullptr&&!pendingRelease;}
static bool canStart(){const auto r=routes();return r.valid&&any(r)&&!heldTrack&&apiGetVal(r.track,"B_MUTE")>.5;}
static bool toggle(int d){
 const auto r=routes();if(!r.valid||d<0||d>=5||heldTrack||open())return false;
 const bool mute=enabled(r,d);return apiSetSendValue(r.track,0,r.index[d],"B_MUTE",mute?1.:0.)&&enabled(r,d)==!mute;
}
static std::string gainText(int d){
 const auto r=routes();if(!r.valid||d<0||d>=5)return "--";
 double v=apiSendValue(r.track,0,r.index[d],"D_VOL");if(v<=0.)return "-inf dB";
 char b[48]{};snprintf(b,sizeof(b),"%.1f dB",CRLevels::db(v));return b;
}
static bool configureGain(int d){
 auto r=routes();if(!r.valid||d<0||d>=5||heldTrack||open()||!g_host)return false;
 auto input=(bool(*)(const char*,int,const char*,char*,int))g_host->GetFunc("GetUserInputs");if(!input)return false;
 auto* p=wheelProject();const auto guid=focusGuid(r.track);
 double v=apiSendValue(r.track,0,r.index[d],"D_VOL");
 char b[80]{};snprintf(b,sizeof(b),"%.1f",CRLevels::db(v));
 if(!input("Talkback Send Level",1,"Level (dB, -80 = off)",b,sizeof(b)))return true;
 double db=0.;if(!CRLevels::readNumber(b,db)||db< -80.||db>12.)return false;
 r=routes();if(!r.valid||wheelProject()!=p||focusGuid(r.track)!=guid||heldTrack||open())return false;
 return apiSetSendValue(r.track,0,r.index[d],"D_VOL",db<=-80.?0.:CRLevels::amp(db));
}
static bool sameHeld(){
 if(!heldTrack||!heldProject||!apiValidatePtr2||!apiWheelProject||heldGuid.empty())return false;
 bool projectExists=false;
 for(int i=0;;++i){auto* p=apiWheelProject(i,nullptr,0);if(!p)break;if(p==heldProject){projectExists=true;break;}}
 // Release the original GUID even if the track was renamed or retagged.
 return projectExists&&apiValidatePtr2(heldProject,heldTrack,"MediaTrack*")&&focusGuid(heldTrack)==heldGuid;
}
static bool release(){
 if(!heldTrack)return true;
 pendingRelease=true;
 if(sameHeld()&&!CRSources::setTrackMute(heldTrack,true))return false;
 heldTrack=nullptr;heldProject=nullptr;heldGuid.clear();pendingRelease=false;return true;
}
static bool start(){
 const auto r=routes();if(!r.valid||!any(r)||heldTrack||apiGetVal(r.track,"B_MUTE")<.5)return false;
 auto* p=wheelProject();const auto guid=focusGuid(r.track);if(!p||guid.empty())return false;
 heldProject=p;heldTrack=r.track;heldGuid=guid;pendingRelease=false;
 if(!CRSources::setTrackMute(r.track,false)){release();return false;}
 return true;
}
static bool closeMic(){
 if(heldTrack)return release();
 auto* t=CRNative::valid()?CRNative::roleTrack("TALKBACK"):nullptr;
 return t&&CRSources::setTrackMute(t,true);
}
static void service(){
 if(!heldTrack)return;
 if(pendingRelease||wheelProject()!=heldProject||!sameHeld()){release();return;}
 const auto r=routes();if(!r.valid||r.track!=heldTrack||!any(r))release();
}
}
static bool crTalkHeld=false,crTalkNative=false;
static bool startCRTalk(){
 if(crTalkHeld)return false;
 crTalkNative=CRNative::present();
 if(crTalkNative){if(!CRTalk::start())return false;}
 else if(!CRRemote::ready()||!CRRemote::set("CR Talkback",1.))return false;
 crTalkHeld=true;return true;
}
static void releaseCRTalk(){
 if(!crTalkHeld)return;
 crTalkHeld=false;
 if(crTalkNative){if(!CRTalk::release())routeNotice("Talkback mute failed - check input track");}
 else if(CRRemote::locate())CRRemote::set("CR Talkback",0.);
 crTalkNative=false;
}
static void serviceCRTalk(HWND hwnd){
 if(crTalkHeld&&(GetCapture()!=hwnd||!IsWindowVisible(hwnd)||IsIconic(hwnd)))releaseCRTalk();
 CRTalk::service();
 if(crTalkHeld&&crTalkNative&&!CRTalk::held())releaseCRTalk();
}
static void crInvoke(int a){
 using namespace CRRemote;
 int op=a-CRBase;
 if(CRNative::present()){
  if(!CRSources::ready())return;
  bool ok=false;
  if(op>=200&&op<208)ok=CRSources::chooseMix(op-200,isAltHeld());
  else if(op==208)ok=CRSources::toggleSum();
  else if(op>=210&&op<216)ok=CRSources::chooseExternal(op-210);
  else if(op>=220&&op<256)ok=CRSources::chooseDestination((op-220)/6,(op-220)%6);
  else if(op>=140&&op<=143){
    auto* project=wheelProject();HMENU menu=CreatePopupMenu();if(!menu)return;
    const int d=op==140?1:0, count=op<=141?6:4;
    for(int i=0;i<count;++i){
      std::string name;bool available=false,active=false;
      if(op<=141){
        name=CRSources::categoryNames[i];active=CRSources::selected(d)==i;
        available=CRSources::receives(d).valid&&(i==0?(CRSources::sum()||CRSources::activeCount(false)<=1):i==1?CRSources::activeCount(true)<=1:true);
      }else if(op==142){name=std::string(1,char('A'+i))+"  "+CRMonitors::name(i);active=CRMonitors::on(i);available=CRMonitors::available(i);}
      else{name=CRLevels::foldAvailable(i)?CRLevels::title(i):"Unused";active=CRLevels::foldOn(i);available=CRLevels::foldAvailable(i);}
      AppendMenuA(menu,MF_STRING|(active?MF_CHECKED:0)|(available?MF_ENABLED:MF_GRAYED),i+1,name.c_str());
    }
    POINT pt{};GetCursorPos(&pt);const int pick=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);DestroyMenu(menu);
    if(pick<1||pick>count||wheelProject()!=project||!CRSources::ready())return;
    if(op<=141)ok=CRSources::chooseDestination(d,pick-1);
    else if(op==142)ok=CRMonitors::choose(pick-1);
    else ok=CRLevels::chooseFold(pick-1);
  }
  else if(op>=110&&op<116)ok=CRLevels::toggleMute(op-110);
  else if(op==4)ok=CRLevels::toggleDim();
  else if(op==5){if(isAltHeld())CRLevels::configureReference();else CRLevels::toggleReference();ok=true;}
  else if(op==6)ok=CRLevels::muteAll();
  else if(op>=20&&op<24)ok=CRMonitors::choose(op-20);
  else if(op>=24&&op<28)ok=CRLevels::chooseFold(op-24);
  else if(op==42)ok=CRSpeakers::clear();
  else if(op>=50&&op<66)ok=CRSpeakers::toggle(op-50,selectionCtrl());
  else if(op>=70&&op<75)ok=CRSpeakers::toggleGroup(op-70);
  else if(op>=120&&op<125)ok=CRTalk::toggle(op-120);
  else if(op>=130&&op<135)ok=CRTalk::configureGain(op-130);
  else if(op==46)ok=CRTalk::closeMic();
  else return;
  if(!ok)routeNotice("Check native Control Room track, receive or insert configuration");
  redrawNuageRacks();return;
 }
 if(!ready())return;
 if(op>=0&&op<4)CRRemote::toggle(mutes[op]);
 else if(op==4)CRRemote::toggle("CR Dim");else if(op==5)CRRemote::toggle("CR Reference");else if(op==6){if(fourCues()){for(int i=0;i<6;++i)set(mutes[i],1.);}else CRRemote::toggle("CR Output Enable");}
 else if(op==7)set("CR External Active",0);else if(op==8)set("CR External Active",1);
 else if(op>=10&&op<17){set("CR Mix Source",(op-10)/6.);set("CR External Active",0);}
 else if(op==17||op==18)set("CR External Source",op-17);
 else if(op>=20&&op<24)set("CR Monitor",(op-20)/3.);
 else if(op>=24&&op<28){int f=integer("CR Downmix "+std::to_string(op-23)+" Format",10);if(f)set("CR Downmix Slot",(op-24)/3.);}
 else if(op>=30&&op<36){int d=(op-30)/2;stepSource(d,(op%2)?1:-1);}
 else if(op>=36&&op<39)CRRemote::toggle(tb[op-36]);
 else if(op==40)set("CR Solo Source",0);else if(op==41)set("CR Solo Source",1);
 else if(op==42)setMask(0);
 else if(op==43){if(soloMask())set("CR Solo Listen",integer("CR Solo Listen",2)==1?0.:.5);}
 else if(op==44){unsigned m=group(2)&maskFor(soloFormat());if(m){if(soloMask()==m&&integer("CR Solo Listen",2)==2)setMask(0);else{setMask(m);set("CR Solo Listen",1.);}}}
 else if(op>=50&&op<66){unsigned bit=1u<<(op-50),old=soloMask();if(maskFor(soloFormat())&bit)setMask(selectionCtrl()?(old==bit?0:bit):old^bit);}
 else if(op>=70&&op<75){unsigned m=group(op-70)&maskFor(soloFormat());if(m)setMask(soloMask()==m?0:m);}
 else if(op==80&&apiFXShow)apiFXShow(cached.track,cached.fx,3);
 else if(op>=90&&op<90+2*(cueCount()+1))stepSource((op-90)/2,op%2?1:-1);
 else if(op>=100&&op<100+cueCount()&&fourCues())set("CR Main Cue",(op-99)/4.);
 else if(op>=110&&op<110+cueCount()+2)CRRemote::toggle(mutes[op-110]);
 else if(op>=120&&op<120+cueCount()+1)CRRemote::toggle(tb[op-120]);
 else if(op>=150&&op<150+cueCount()+1){
   const int d=op-150,max=sourceMax(d);HMENU menu=CreatePopupMenu();if(!menu)return;
   for(int i=0;i<=max;++i)if(i<12||on("CR Extra Cue Inputs"))AppendMenuA(menu,MF_STRING|(sourceValue(d)==i?MF_CHECKED:0),i+1,sourceName(i).c_str());
   POINT pt{};GetCursorPos(&pt);const int pick=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);DestroyMenu(menu);
   if(pick>0&&pick<=max+1&&ready()&&d<=cueCount()&&sourceMax(d)==max&&(pick<=12||on("CR Extra Cue Inputs")))set(sourceParam(d),double(pick-1)/max);
 }
}
static void crNativeSourceModel(){
  const bool linked=CRSources::ready();
 auto key=[&](int x,int y,int w,int h,const std::string& n,int op,bool on,bool enabled=true){
   add(x,y,w,h,n,"",linked&&enabled?CRBase+op:0,linked&&on,rgb(47,119,191));
 };
 auto vol=[&](int d,int x,int y,int w,int h,int bottomSlot){
   const int a=600+d;
   const std::string label=d==0?"Main Level":d==1?"Phones Level":"Studio "+std::to_string(d-1)+" Level";
   const auto c=d==0?rgb(173,76,69):rgb(105,150,76);
   if(linked&&CRLevels::ready()){auto* t=CRLevels::track(d);if(t){Binding b=base(t,BCRNative);b.logical=d;bindings[a]=b;}}
   const std::string v=linked?CRLevels::levelText(d):"--";
   const int action=bindings.count(a)?a:0;
   add(x,y,w,h,label,v,action,false,c);bottom(bottomSlot,label,v,action,false,c);
 };
 auto dest=[&](int d,int x,int y,int w,int h,int cols){
   const int cur=linked?CRSources::selected(d):-3;
   const bool valid=linked&&CRSources::receives(d).valid;
   for(int i=0;i<6;++i){
     const int cw=w/cols;
     const bool exclusiveOK=i==0?(CRSources::sum()||CRSources::activeCount(false)<=1):i==1?CRSources::activeCount(true)<=1:true;
     key(x+(i%cols)*cw,y+(i/cols)*h,cw-3,h-3,CRSources::categoryNames[i],220+d*6+i,cur==i,valid&&exclusiveOK);
   }
 };
 if(page==8){
  add(8,40,784,31,"Monitor Source — Native Control Room");
  add(8,79,95,31,"EXTERNAL");
  int row=0;
  for(int i=0;i<6;++i)if(linked&&CRSources::extTrack(i)){
    key(8,115+row*42,95,38,CRSources::extName(i),210+i,CRSources::active(CRSources::extTrack(i)),CRSources::sourcePath(CRSources::extTrack(i),true));++row;
  }
  add(107,79,95,31,"MIX SOURCES");
  key(107,114,95,29,"SUM",208,linked&&CRSources::sum());
  for(int i=0;i<8;++i)key(107,146+i*32,95,29,CRSources::mixName(i),200+i,linked&&CRSources::active(CRSources::mixTrack(i)),linked&&CRSources::sourcePath(CRSources::mixTrack(i),false));
  for(int col=0;col<6;++col){
    const int d=col<4?col+2:col==4?1:0,x=206+col*98;
    const std::string title=col<4?"STUDIO "+std::to_string(col+1):col==4?"PHONES":"CONTROL ROOM";
    add(x,79,95,31,title);add(x,114,95,30,linked?CRSources::selectedName(d):"--");
    dest(d,x,149,98,41,1);
  }
  if(linked&&!CRSources::sum()&&CRSources::activeCount(false)>1)bottom(0,"MIX","Select one source");
  else bottom(0,"MIX",linked?(CRSources::sum()?"SUM":"Exclusive"):"--");
  bottom(1,"External",linked&&CRSources::activeCount(true)>1?"Select one source":"Exclusive");
 }else if(page==3){
  add(8,40,400,31,"Native Control Room");add(440,40,115,31,"MAIN","",200,sub==0);add(559,40,115,31,"SPEAKERS","",201,sub==1);add(678,40,115,31,"CLICK","",202,sub==2);
  if(sub==0){
    // Meter-centric overview. Full routing matrices remain on MON SOURCE.
    add(12,82,204,24,"PHONES");add(228,82,376,24,"CONTROL ROOM");add(616,82,172,24,"MONITOR / SOLO");
    add(14,111,200,32,"Source",linked?CRSources::selectedName(1):"--",linked?CRBase+140:0);
    add(230,111,372,32,"Source",linked?CRSources::selectedName(0):"--",linked?CRBase+141:0);
    const auto phoneClick=CRClick::route(1),mainClick=CRClick::route(0);
    add(14,149,64,34,"CLICK","",phoneClick.valid()?2142:0,CRClick::sendOn(phoneClick),rgb(47,119,191));
    add(14,187,64,31,CRClick::sendLevel(phoneClick),"",phoneClick.valid()?2152:0);
    vol(1,14,315,200,37,1);
    vol(0,230,315,246,37,3);
    key(14,357,98,31,"MUTE",111,CRLevels::muted(1));key(116,357,98,31,"TB",120,CRTalk::enabled(0),CRTalk::available()&&!CRTalk::open());
    add(482,149,120,30,"CLICK","",mainClick.valid()?2141:0,CRClick::sendOn(mainClick),rgb(47,119,191));
    add(482,183,120,25,CRClick::sendLevel(mainClick),"",mainClick.valid()?2151:0);
    key(482,212,120,30,"REF "+CRLevels::referenceText(),5,CRLevels::referenceOn());
    key(482,246,120,29,"DIM",4,CRLevels::dimOn(),CRLevels::dimFX()>=0&&CRLevels::fxReady(CRLevels::dimFX()));
    key(482,279,120,29,"MUTE",110,CRLevels::muted(0));
    key(230,357,182,31,"MUTE ALL",6,CRLevels::allMuted());key(418,357,184,31,"TALKBACK",45,CRTalk::held(),CRTalk::canStart()||CRTalk::held());
    add(618,111,168,52,"Monitor",linked?CRMonitors::selectedName():"--",linked?CRBase+142:0);
    add(618,169,168,52,"Folddown",linked?CRLevels::foldName():"--",linked?CRBase+143:0);
    add(618,230,168,36,"SPEAKER CONTROL","",201);
    const auto sm=CRSpeakers::resolve();key(618,274,168,40,"CLEAR SOLO",42,CRSpeakers::mask(sm)!=0,sm.valid());
    bottom(5,"Monitor",linked?CRMonitors::selectedName():"--");bottom(6,"Folddown",linked?CRLevels::foldName():"--");
  }else if(sub==1){
    add(8,79,185,31,"FOLDDOWNS");
    for(int i=0;i<4;++i)key(8,116+i*48,185,44,CRLevels::foldAvailable(i)?CRLevels::title(i):"Unused",24+i,CRLevels::foldOn(i),CRLevels::foldAvailable(i));
    add(198,79,185,31,"MONITOR SELECT");
    for(int i=0;i<4;++i)key(198,116+i*48,185,44,std::string(1,char('A'+i))+"  "+CRMonitors::name(i),20+i,CRMonitors::on(i),CRMonitors::available(i));
    const auto sm=CRSpeakers::resolve();const unsigned solos=CRSpeakers::mask(sm);
    add(391,79,398,31,"MAIN OUTPUT SPEAKERS");
    if(sm.valid()){
      if(sm.standard&&sm.count<=12){
        const int xx[]={405,650,527,527,405,650,405,650,458,598,458,598};
        const int yy[]={117,117,117,156,192,192,268,268,155,155,230,230};
        for(int i=0;i<sm.count;++i){
          const int y=sm.count==10&&i>=8?192:yy[i];
          key(xx[i],y,53,31,CRSpeakers::label(sm,i),50+i,(solos&(1u<<i))!=0);
        }
      }else{
        for(int i=0;i<sm.count;++i)key(391+(i%4)*100,116+(i/4)*42,96,38,CRSpeakers::label(sm,i),50+i,(solos&(1u<<i))!=0);
      }
      const char* groupNames[]={"L/R","Front","Surround","LFE","Height"};
      for(int i=0;i<5;++i){
        const unsigned m=CRSpeakers::group(sm,i);
        key(391+(i%3)*133,305+(i/3)*29,130,27,groupNames[i],70+i,m!=0&&m==solos,m!=0);
      }
    }else add(391,117,398,110,"Speaker solo unavailable","Add or enable one ReaSurroundPan on Main");
    key(8,358,375,30,solos?"CLEAR SOLO":"ALL CHANNELS",42,solos!=0,sm.valid());
    bottom(0,"Folddown",linked?CRLevels::foldName():"--");bottom(1,"Monitor",linked?CRMonitors::selectedName():"--");
    bottom(5,"Speaker solo",sm.valid()?(solos?"Active":"All channels"):"Unavailable");
  }else if(sub==2)clickModel();
 }else if(page==7){
  add(8,40,784,31,"Studio Outputs");
  for(int i=0;i<4;++i){
    const int x=8+i*196,d=i+2;add(x,79,192,31,"STUDIO "+std::to_string(i+1));
    add(x+4,118,184,44,linked?CRSources::selectedName(d):"--");dest(d,x+4,168,184,44,2);
    vol(d,x+4,304,184,41,i*2+1);key(x+4,349,90,35,"MUTE",110+d,CRLevels::muted(d));key(x+98,349,90,35,"TB",121+i,CRTalk::enabled(i+1),CRTalk::available()&&!CRTalk::open());
  }
 }else if(page==9){
  add(8,40,784,31,"Native Talkback");
  const auto r=CRTalk::routes();const bool mic=CRTalk::open();
  add(8,79,784,35,r.valid?"Talkback destinations":"Check Talkback track routing",
      r.valid?"Enable destinations and set their individual send levels":"Requires five unique audio sends; no parent or hardware output");
  for(int i=0;i<5;++i){
    const int x=8+i*157;
    key(x,122,153,48,i==0?"PHONES":"STUDIO "+std::to_string(i),120+i,CRTalk::enabled(r,i),r.valid&&!mic&&!CRTalk::held());
    add(x,174,153,56,"Talkback Level",CRTalk::gainText(i),linked&&r.valid&&!mic&&!CRTalk::held()?CRBase+130+i:0);
  }
  key(8,239,784,91,"TALKBACK (HOLD)",45,CRTalk::held(),CRTalk::canStart()||CRTalk::held());
  key(8,335,784,49,mic?"MUTE MICROPHONE NOW":"MICROPHONE MUTED",46,mic,linked&&mic);
  bottom(0,"Microphone",mic?"OPEN":"Muted");
  bottom(1,"Talkback",CRTalk::held()?"Active":r.valid?"Momentary":"Unavailable");
 }
 if(page!=7&&!(page==3&&sub==2))bottom(7,"Control Room",linked?"Native":"Validate native tracks");
}
static void crModel(){
 if(CRNative::present()){crNativeSourceModel();return;}
 using namespace CRRemote;
 const bool linked=ready();
 auto button=[&](int x,int y,int w,int h,const std::string& n,int op,bool active=false,COLORREF c=RGB(47,119,191)){add(x,y,w,h,n,"",linked?CRBase+op:0,linked&&active,c);};
 auto vol=[&](int i,int x,int y,int w,int h){
  std::string n=i==0?"Main Level":i==1?"Phones Level":"Cue "+std::to_string(i-1)+" Level";
  int action=600+i;
  if(linked){Binding b;b.kind=BCR;b.track=cached.track;b.fx=cached.fx;b.param=param(levels[i]);b.fxGuid=cached.guid;b.hasFXGuid=true;if(b.param>=0)bindings[action]=b;}
  auto v=linked?num(value(levels[i])*80.-80.)+" dB":"--";
  const auto c=i==0?rgb(173,76,69):rgb(105,150,76);
  add(x,y,w,h,n,v,linked&&bindings.count(action)?action:0,false,c);
  bottom(page==7?(i-2)*2+1:i==1?1:page==3&&sub==0?3:0,n,v,linked&&bindings.count(action)?action:0,false,c);
 };
 auto srcControl=[&](int d,int x,int y,int w){
  add(x,y,w,46,sourceName(sourceValue(d)));
  button(x,y+48,w/2-2,33,"<",90+d*2);button(x+w/2,y+48,w/2,33,">",91+d*2);
 };
 auto mainMode=[&](int x,int y,int w){const int n=fourCues()?6:2,cw=w/n;button(x,y,cw-2,40,"MIX",7,!mainCue()&&!on("CR External Active"));button(x+cw,y,cw-2,40,"EXT",8,!mainCue()&&on("CR External Active"));if(fourCues())for(int i=0;i<4;++i)button(x+(i+2)*cw,y,cw-2,40,"C"+std::to_string(i+1),100+i,mainCue()==i+1);};
 if(page==3){
  add(8,40,400,31,"Control Room");add(440,40,115,31,"MAIN","",200,sub==0);add(559,40,115,31,"SPEAKERS","",201,sub==1);add(678,40,115,31,"INSERT","",202,sub==2);
  if(sub==0){
   add(8,79,192,31,"PHONES");add(204,79,386,31,"CONTROL ROOM");add(594,79,198,31,"MONITOR");
   add(12,118,184,43,sourceName(sourceValue(0)),"",linked?CRBase+150:0);
   vol(1,12,169,184,166);
   button(12,342,88,42,"MUTE",1,on(mutes[1]));button(104,342,92,42,"TB",36,on(tb[0]));
   mainMode(208,118,378);add(208,162,378,30,mainName());
   vol(0,208,198,255,137);
   button(467,198,119,41,"REF",5,on("CR Reference"));button(467,245,119,41,"DIM",4,on("CR Dim"));
   button(467,292,119,43,"MUTE",0,on(mutes[0]),rgb(173,76,69));
   button(208,342,255,42,fourCues()?"MUTE ALL":on("CR Output Enable")?"OUTPUTS ON":"ENABLE OUTPUTS",6,!fourCues()&&on("CR Output Enable"));
   button(467,342,119,42,"TALKBACK",45,on("CR Talkback"));
   add(599,118,189,46,"Monitor",std::string(1,char('A'+integer("CR Monitor",3))));
   add(599,169,189,46,"Downmix",formatted("CR Downmix Slot"));
   button(599,225,189,45,"CLEAR SOLO",42,soloMask()!=0,rgb(162,125,48));
   button(599,278,189,45,"SPEAKER CONTROL",201,false); // use page tab below
   cells.back().action=201;
   bottom(5,"Monitor",std::string(1,char('A'+integer("CR Monitor",3))));bottom(6,"Downmix",formatted("CR Downmix Slot"));
  }else if(sub==1){
   add(8,79,185,31,"DOWN MIX");add(198,79,185,31,"MONITOR SELECT");
   const char* monNames[]={"A  7.1.4","B  7.1","C  Stereo","D  Stereo"};
   for(int i=0;i<4;++i){
    const int f=integer("CR Downmix "+std::to_string(i+1)+" Format",10);
    add(8,116+i*48,185,44,"Preset "+std::to_string(i+1),f==0?"Unused":f==1?"Auto / Native":formats[std::clamp(f-2,0,8)],linked&&f?CRBase+24+i:0,linked&&f&&integer("CR Downmix Slot",3)==i);
    button(198,116+i*48,185,44,monNames[i],20+i,integer("CR Monitor",3)==i);
   }
   button(8,321,185,34,"SPEAKERS",40,!on("CR Solo Source"));button(198,321,185,34,"SOURCE",41,on("CR Solo Source"));
   button(8,358,375,30,soloMask()?"CLEAR SOLO":"ALL CHANNELS",42,soloMask()!=0,rgb(162,125,48));
   const unsigned available=maskFor(soloFormat()),mask=soloMask();
   // Role positions around the listening position; heights occupy the inner rows.
   const int xx[]={405,650,527,527,405,650,405,650,458,598,458,598,458,598,405,650};
   const int yy[]={117,117,117,156,192,192,268,268,155,155,192,192,230,230,155,155};
   for(int role=0;role<16;++role)if(available&(1u<<role))
     button(xx[role],yy[role],53,31,roles[role],50+role,(mask&(1u<<role))!=0,rgb(162,125,48));
   const char* groupNames[]={"L/R","Front","Surround","LFE","Height"};
   for(int i=0;i<5;++i){unsigned m=group(i)&available;add(391+(i%3)*133,305+(i/3)*29,130,27,groupNames[i],"",linked&&m?CRBase+70+i:0,linked&&m&&m==mask,rgb(162,125,48));}
   button(391,364,197,26,"TO CENTER",43,integer("CR Solo Listen",2)==1);button(592,364,197,26,"SURROUND TO FRONT",44,integer("CR Solo Listen",2)==2);
  }else{add(8,83,784,55,"Monitoring FX","Manage inserts in REAPER");button(8,146,784,55,"OPEN CONTROL ROOM PLUGIN",80);}
 }else if(page==8){
  add(8,40,784,31,"Monitor Source");
  add(8,79,95,31,"EXTERNAL");button(8,221,95,41,"7.1",17,!on("CR External Source"));button(8,265,95,41,"STEREO",18,on("CR External Source"));
  add(107,79,95,31,"MIX SOURCES");for(int i=0;i<7;++i)button(107,115+i*38,95,35,mixName(i),10+i,integer("CR Mix Source",6)==i&&!on("CR External Active")&&!mainCue());
  for(int i=0;i<4;++i){const int x=206+i*98,d=i+1;add(x,79,95,31,"CUE "+std::to_string(d));
    if(i<cueCount()){add(x,197,95,68,sourceName(sourceValue(d)),"",linked?CRBase+150+d:0);button(x,268,46,35,"<",90+d*2);button(x+48,268,47,35,">",91+d*2);}
  }
  add(598,79,95,31,"PHONES");add(598,197,95,68,sourceName(sourceValue(0)),"",linked?CRBase+150:0);
  button(598,268,46,35,"<",90);button(646,268,47,35,">",91);
  add(697,79,95,31,"CONTROL ROOM");
  button(697,128,95,36,"EXT",8,!mainCue()&&on("CR External Active"));
  button(697,167,95,36,"MIX",7,!mainCue()&&!on("CR External Active"));
  if(fourCues())for(int i=0;i<4;++i)button(697,206+i*38,95,35,"CUE "+std::to_string(i+1),100+i,mainCue()==i+1);
 }else if(page==7){
  add(8,40,784,31,"Cues");
  for(int d=0;d<4;++d){
    const int x=8+d*196;add(x,79,192,31,"CUE "+std::to_string(d+1));if(d>=cueCount())continue;
    add(x+4,118,184,48,sourceName(sourceValue(d+1)),"",linked?CRBase+151+d:0);
    button(x+4,170,90,32,"<",92+d*2);button(x+98,170,90,32,">",93+d*2);
    vol(d+2,x+4,207,184,128);
    button(x+4,341,90,43,"MUTE",112+d,on(mutes[d+2]));button(x+98,341,90,43,"TB",121+d,on(tb[d+1]));
  }
 }else if(page==9){
  add(8,79,784,31,"Talkback");
  for(int d=0;d<cueCount()+1;++d){int w=784/(cueCount()+1);button(8+d*w,120,w-4,60,d==0?"PHONES":"CUE "+std::to_string(d),120+d,on(tb[d]));}
  button(8,200,784,110,"TALKBACK (HOLD)",45,on("CR Talkback"));
 }
 bottom(7,"Control Room",linked?"Linked":"Update / enable VST3");
}
