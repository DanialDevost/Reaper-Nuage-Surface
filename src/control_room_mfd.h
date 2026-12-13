// Included inside MasterMFD after the binding helpers.
static constexpr int CRBase=4000;
static bool crAction(int a){return a>=CRBase&&a<CRBase+200;}
static bool crTalkHeld=false;
static void releaseCRTalk(){if(crTalkHeld){crTalkHeld=false;if(CRRemote::locate())CRRemote::set("CR Talkback",0.);}}
static void crInvoke(int a){
 using namespace CRRemote;
 if(!ready())return;int op=a-CRBase;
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
}
static void crModel(){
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
  bottom(i,n,v,linked&&bindings.count(action)?action:0,false,c);
 };
 auto srcControl=[&](int d,int x,int y,int w){
  add(x,y,w,46,sourceName(sourceValue(d)));
  button(x,y+48,w/2-2,33,"<",90+d*2);button(x+w/2,y+48,w/2,33,">",91+d*2);
 };
 auto mainMode=[&](int x,int y,int w){const int n=fourCues()?6:2,cw=w/n;button(x,y,cw-2,40,"MIX",7,!mainCue()&&!on("CR External Active"));button(x+cw,y,cw-2,40,"EXT",8,!mainCue()&&on("CR External Active"));if(fourCues())for(int i=0;i<4;++i)button(x+(i+2)*cw,y,cw-2,40,"C"+std::to_string(i+1),100+i,mainCue()==i+1);};
 if(page==3){
  add(8,40,400,31,"Control Room");add(440,40,115,31,"MAIN","",200,sub==0);add(559,40,115,31,"SPEAKERS","",201,sub==1);add(678,40,115,31,"INSERT","",202,sub==2);
  if(sub==0){
   add(8,79,230,31,"PHONES");add(244,79,548,31,"CONTROL ROOM");
   srcControl(0,12,115,222);
   vol(1,12,202,222,95);button(12,302,108,40,"MUTE",1,on(mutes[1]));button(124,302,110,40,"TB",36,on(tb[0]));
   mainMode(248,115,540);
   add(248,159,540,34,mainName());
   vol(0,248,202,280,95);button(534,202,122,44,"REF",5,on("CR Reference"));button(662,202,126,44,"DIM",4,on("CR Dim"));
   button(534,253,254,44,"MUTE",0,on(mutes[0]),rgb(173,76,69));
   button(248,302,280,40,fourCues()?"MUTE ALL":on("CR Output Enable")?"OUTPUTS ON":"ENABLE OUTPUTS",6,!fourCues()&&on("CR Output Enable"));
   button(534,302,254,40,"TALKBACK (HOLD)",45,on("CR Talkback"));
   bottom(5,"Monitor",std::string(1,char('A'+integer("CR Monitor",3))));bottom(6,"Downmix",formatted("CR Downmix Slot"));
  }else if(sub==1){
   add(8,79,210,31,"DOWN MIX");add(224,79,210,31,"MONITOR SELECT");
   const char* monNames[]={"A  7.1.4","B  7.1","C  Stereo","D  Stereo"};
   for(int i=0;i<4;++i){
    const int f=integer("CR Downmix "+std::to_string(i+1)+" Format",10);
    add(8,115+i*57,210,53,"Preset "+std::to_string(i+1),f==0?"Unused":f==1?"Auto / Native":formats[std::clamp(f-2,0,8)],linked&&f?CRBase+24+i:0,linked&&f&&integer("CR Downmix Slot",3)==i);
    button(224,115+i*57,210,53,monNames[i],20+i,integer("CR Monitor",3)==i);
   }
   button(440,79,174,31,"SPEAKERS",40,!on("CR Solo Source"));button(618,79,174,31,"SOURCE",41,on("CR Solo Source"));
   const unsigned available=maskFor(soloFormat()),mask=soloMask();
   int k=0;for(int role=0;role<16;++role)if(available&(1u<<role)){button(440+(k%4)*88,115+(k/4)*38,84,34,roles[role],50+role,(mask&(1u<<role))!=0,rgb(162,125,48));++k;}
   const char* groupNames[]={"L/R","Front","Surround","LFE","Height"};
   for(int i=0;i<5;++i){unsigned m=group(i)&available;add(440+(i%3)*117,270+(i/3)*30,113,28,groupNames[i],"",linked&&m?CRBase+70+i:0,linked&&m&&m==mask,rgb(162,125,48));}
   button(440,333,174,28,"TO CENTER",43,integer("CR Solo Listen",2)==1);button(618,333,174,28,"SURROUND TO FRONT",44,integer("CR Solo Listen",2)==2);
   button(440,365,352,26,mask?"CLEAR SOLO":"ALL CHANNELS",42,mask!=0,rgb(162,125,48));
  }else{add(8,83,784,55,"Monitoring FX","Manage inserts in REAPER");button(8,146,784,55,"OPEN CONTROL ROOM PLUGIN",80);}
 }else if(page==8){
  add(8,40,784,31,"Monitor Sources");
  add(8,79,152,31,"EXTERNAL");button(8,115,152,43,"7.1",17,!on("CR External Source"));button(8,162,152,43,"STEREO",18,on("CR External Source"));
  add(166,79,184,31,"MIX SOURCES");for(int i=0;i<7;++i)button(166,115+i*38,184,35,mixName(i),10+i,integer("CR Mix Source",6)==i&&!on("CR External Active")&&!mainCue());
  add(356,79,436,31,"CONTROL ROOM");mainMode(356,115,436);
  for(int d=0;d<cueCount()+1;++d){int y=166+d*44;add(356,y,90,35,d==0?"PHONES":"CUE "+std::to_string(d));add(450,y,256,35,sourceName(sourceValue(d)));button(710,y,39,35,"<",90+d*2);button(753,y,39,35,">",91+d*2);}
 }else if(page==7){
  for(int d=0;d<cueCount();++d){int w=784/cueCount(),x=8+d*w;add(x,79,w-4,31,"CUE "+std::to_string(d+1));srcControl(d+1,x+4,115,w-12);vol(d+2,x+4,203,w-12,100);button(x+4,309,w/2-8,43,"MUTE",112+d,on(mutes[d+2]));button(x+w/2,309,w/2-8,43,"TB",121+d,on(tb[d+1]));}
 }else if(page==9){
  add(8,79,784,31,"Talkback");
  for(int d=0;d<cueCount()+1;++d){int w=784/(cueCount()+1);button(8+d*w,120,w-4,60,d==0?"PHONES":"CUE "+std::to_string(d),120+d,on(tb[d]));}
  button(8,200,784,110,"TALKBACK (HOLD)",45,on("CR Talkback"));
 }
 bottom(7,"Control Room",linked?"Linked":"Update / enable VST3");
}
