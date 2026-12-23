// Included within MasterMFD, after the existing model. No hardware mappings or
// global QCon knobset state are modified here. Uses the existing guarded bindings.
static constexpr int PadMain=29400, PadPhase=29401, PadPluginBack=29402, PadPluginPrev=29403, PadPluginNext=29404, PadPluginEditor=29405, PadPluginSelect=29410;
static int padPluginSlot=-1,padPluginPage=0;
static std::string padPluginTrack;
static GUID padPluginGuid{};
static std::vector<PluginEdit::Page> padPluginMap;
static void padPluginClear(){padPluginSlot=-1;padPluginPage=0;padPluginTrack.clear();padPluginMap.clear();padPluginGuid={};}
static int padPluginFX(MediaTrack* tr){
 if(padPluginSlot<0||!routeValid(tr)||focusGuid(tr)!=padPluginTrack||!apiFXGUID)return -1;
 const int fx=insertFX(tr,padPluginSlot);if(fx<0)return -1;
 const auto* g=apiFXGUID(tr,fx);return g&&!std::memcmp(g,&padPluginGuid,sizeof(GUID))?fx:-1;
}
static void padPluginOpen(MediaTrack* tr,int slot){
 padPluginClear();if(!routeValid(tr)||!apiFXGUID||!apiFXNumParams)return;
 const int fx=insertFX(tr,slot);if(fx<0)return;const auto* id=apiFXGUID(tr,fx);if(!id)return;
 padPluginSlot=slot;padPluginTrack=focusGuid(tr);padPluginGuid=*id;
 // Read the same saved map as the QCons, but never borrow their editor state.
 const auto file=PluginEdit::mapFile(),key=PluginEdit::identity(tr,fx);
 int count=GetPrivateProfileIntA(key.c_str(),"Pages",0,file.c_str());
 if(count>0&&count<=4096){
  padPluginMap.resize(count);
  for(int p=0;p<count;++p)for(int k=0;k<8;++k){
   char text[4096]{};auto field=std::to_string(p)+"_"+std::to_string(k);
   GetPrivateProfileStringA(key.c_str(),field.c_str(),"-1||",text,sizeof(text),file.c_str());
   std::string v(text);auto a=v.find('|'),z=a==std::string::npos?a:v.find('|',a+1);if(a==std::string::npos||z==std::string::npos)continue;
   auto& d=padPluginMap[p][k];d.index=std::atoi(v.substr(0,a).c_str());d.ident=PluginEdit::unhex(v.substr(a+1,z-a-1));d.name=PluginEdit::unhex(v.substr(z+1));
  }
 }else{const int n=std::clamp(apiFXNumParams(tr,fx),0,32768);padPluginMap.resize(std::max(1,(n+7)/8));for(int p=0;p<n;++p)padPluginMap[p/8][p%8]=PluginEdit::describe(tr,fx,p);}
}
static int padPluginParam(MediaTrack* tr,int fx,const PluginEdit::Slot& d){
 if(d.index<0||fx<0||!apiFXNumParams)return -1;const int n=apiFXNumParams(tr,fx);
 if(!d.ident.empty()&&PluginEdit::fromIdent){const int p=PluginEdit::fromIdent(tr,fx,d.ident.c_str());if(p>=0&&p<n)return p;}
 if(d.index<n&&(d.name.empty()||PluginEdit::describe(tr,fx,d.index).name==d.name))return d.index;
 return -1; // do not guess a parameter if the plugin's mapping changed
}
static bool padPluginAction(int a){return a>=PadPluginBack&&a<PadPluginSelect+16;}
static void padPluginInvoke(int a){
 auto* tr=selected();if(pressedTrack!=focusGuid(tr))return;
 if(a==PadPluginBack)padPluginClear();
 else if(a>=PadPluginSelect&&a<PadPluginSelect+16)padPluginOpen(tr,a-PadPluginSelect);
 else if(padPluginFX(tr)>=0){if(a==PadPluginPrev)padPluginPage=std::max(0,padPluginPage-1);else if(a==PadPluginNext)padPluginPage=std::min((int)padPluginMap.size()-1,padPluginPage+1);else if(a==PadPluginEditor)openInsertEditor(tr,padPluginSlot);}
}
static void padCell(ReaVoPadLayout::Box r,const std::string& n,const std::string& v="",int a=0,bool on=false,COLORREF c=RGB(53,145,157)){
 add(r.x,r.y,r.w,r.h,n,v,a,on,c);
}
static void padParam(int i,const Param& p,const Binding& b,const Binding& sw={},const std::string& swName="IN",COLORREF c=RGB(53,145,157)){
 if(b.kind!=BNone)bindings[600+i]=b;
 if(sw.kind!=BNone)bindings[620+i]=sw;
 padCell(ReaVoPadLayout::parameter(i),p.title,p.value,b.kind!=BNone?600+i:0,false,c);
 if(sw.kind!=BNone)padCell(ReaVoPadLayout::switchKey(i),swName,"",620+i,active(sw),c);
}
static void padModel(){
 if(page!=0){legacyModel();return;}
 if(sub!=6)padPluginClear();
 // Generate the existing EQ, dynamics and panner bindings with their existing
 // parameter conversion and GUID checks. Their previous screen geometry is discarded.
 legacyModel();auto old=std::move(cells);cells.clear();
 MediaTrack* tr=selected();const bool ready=routeValid(tr)&&apiGetVal;
 const COLORREF accent=rgb(53,145,157),routing=rgb(69,168,125);
 for(int i=0;i<11;++i)add(3+i*66,3,64,30,i==0?"PAD":pages[i],"",100+i,i==0);
 add(731,3,32,30,"MOVE","",90);add(765,3,32,30,IsZoomed(window)?"REST":"MAX","",91);
 const char* modes[]={"PATH","EQ","DYN","AUX 1-8","AUX 9-12","PAN","PLUG-INS","PRE"};
 for(int i=0;i<8;++i)padCell(ReaVoPadLayout::mode(i),modes[i],"",200+i,sub==i);
 const int play=apiPlayState?apiPlayState():0;
 const double position=(play&1)&&playpos?playpos(nullptr):cursor?cursor(nullptr):0.;
 double l=0,r=0;if(loop)loop(nullptr,false,true,&l,&r,false);
 add(8,75,200,30,"Position",transportTime(position));add(211,75,sub==2?132:189,30,"Range",transportLength(l,r));
 add(410,75,308,30,ready?trackName(tr,0):"Select a channel",ready?std::to_string((int)apiGetVal(tr,"IP_TRACKNUMBER")):"",0,false,ready?channelTextColor(tr):accent);
 if(!ready){bindings.clear();padPluginClear();return;}
 add(410,110,72,26,"MUTE","",apiMuteChange?41:0,apiGetVal(tr,"B_MUTE")>.5,rgb(205,154,55));
 add(486,110,72,26,"SOLO","",apiSoloChange?42:0,apiGetVal(tr,"I_SOLO")>.5,rgb(205,154,55));
 add(562,110,72,26,"ARM","",apiSetVal?44:0,apiGetVal(tr,"I_RECARM")>.5,rgb(204,71,67));
 add(638,110,72,26,"MON","",apiSetVal?45:0,apiGetVal(tr,"I_RECMON")>.5);
 add(410,140,148,27,trackModeName((int)apiGetVal(tr,"I_AUTOMODE")),"",apiSetAutoMode?29302:0);
 add(562,140,148,27,"MAIN / PARENT","",pathSwitchAvailable(tr)?PadMain:0,pathSwitchState(tr,true),routing);
 for(int i=0;i<8;++i){const int logical=ReaVoPadLayout::busSlot(i),send=nuageRouteSend(tr,logical);auto b=sendBind(tr,logical,false,true);
  const bool has=b.kind!=BNone; if(has)bindings[700+i]=b;
  padCell(ReaVoPadLayout::bus(i),"B"+std::to_string(i+1),has?auxDestinationName(tr,send):"Unassigned",has?700+i:0,has&&active(b),routing);
 }
 // Context keys above the parameter grid; switches remain independent.
 int key=0;auto keyCell=[&](const std::string& n,int a,bool on=false){if(key>=5)return;add(410+key++*61,247,58,37,n,"",a,on,accent);};
 if(sub==0){
  bindings.clear(); // The old Path page used Nuage send slots. Rebuild all bindings.
  for(int i=0;i<8;++i){auto b=sendBind(tr,ReaVoPadLayout::busSlot(i),false,true);if(b.kind!=BNone)bindings[700+i]=b;}
  auto volume=apiVolumeChange?base(tr,BVolume):Binding{};
  padParam(0,{"LEVEL",num(ampDB(surfaceVolume(tr)))+" dB",0},volume);
  const int tf=trimFX(tr);auto trim=fxBind(tr,tf,0);padParam(1,tf>=0?trimRead(tr,tf,"TRIM"):Param{"TRIM","--",0},trim);
  const int pf=surroundPanFX(tr);
  if(pf<0){auto p=nativePanBind(tr,nativePanControl(tr,0,0));padParam(2,nativePanRead(tr,nativePanControl(tr,0,0)),p);}
  else padParam(2,panRead(tr,pf,0,0),fxBind(tr,pf,panParameter(tr,pf,0,0)));
  add(602,294,192,58,"POLARITY",pathSwitchState(tr,false)?"Inverted":"Normal",pathSwitchAvailable(tr)?PadPhase:0,pathSwitchState(tr,false));
  keyCell("PAN",205);keyCell("PRE",207);keyCell("EDIT",43);
 }else if(sub==3||sub==4){
  // ReaVo: 12 auxiliaries then 8 sub buses. Second bank can show either
  // levels or panning, just like the first bank (never touch bus slots).
  for(int i=0;i<(sub==3?8:4);++i){int logical=(sub==3?0:8)+i,send=nuageRouteSend(tr,logical);bool pan=processingPage==1;
   auto b=sendBind(tr,logical,pan),sw=sendBind(tr,logical,pan,true);auto p=sendRead(tr,logical,pan);
   p.title="A"+std::to_string(logical+1)+" "+(auxSendValid(tr,send)?auxDestinationName(tr,send):"Unassigned");
   if(b.kind!=BNone)bindings[600+i]=b;
   if(sw.kind!=BNone){bindings[620+i]=sw;auto pre=sw;pre.preSwitch=true;bindings[660+i]=pre;
    padCell(ReaVoPadLayout::splitKey(i,0),"ON","",620+i,active(sw),routing);
    padCell(ReaVoPadLayout::splitKey(i,1),"PRE","",660+i,active(pre),rgb(203,133,66));}
   padCell(ReaVoPadLayout::parameter(i),p.title,p.value,b.kind!=BNone?600+i:0,false,accent);
  }
  keyCell("LEVEL",240,processingPage==0);keyCell("PAN",241,processingPage==1);
 }else if(sub==6){
  const int current=padPluginFX(tr);
  if(current>=0&&!padPluginMap.empty()){
   padPluginPage=std::clamp(padPluginPage,0,(int)padPluginMap.size()-1);
   for(int i=0;i<8;++i){const int p=padPluginParam(tr,current,padPluginMap[padPluginPage][i]);if(p<0)continue;
    const auto d=PluginEdit::describe(tr,current,p);double step=0,minorStep=0,majorStep=0;bool toggle=false;
    if(apiFXSteps)apiFXSteps(tr,current,p,&step,&minorStep,&majorStep,&toggle);
    int steps=0;if(!toggle&&step>0&&std::isfinite(step)&&apiFXParam){double lo=0,hi=1;apiFXParam(tr,current,p,&lo,&hi);double n=(hi-lo)/step;if(n>=1.&&n<=4095.)steps=(int)std::lround(n)+1;}
    auto b=fxBind(tr,current,p,toggle?2:steps,1,toggle);auto v=inlinePanParam(tr,current,p,d.name.c_str());
    padParam(i,v,toggle?Binding{}:b,toggle?b:Binding{},"TOGGLE",accent);
   }
   keyCell("BACK",PadPluginBack);keyCell("PREV",padPluginPage>0?PadPluginPrev:0);keyCell("NEXT",padPluginPage+1<(int)padPluginMap.size()?PadPluginNext:0);keyCell("EDITOR",PadPluginEditor);
   return;
  }
  if(padPluginSlot>=0)padPluginClear();
  for(int i=0;i<8;++i){const int slot=processingPage*8+i,fx=insertFX(tr,slot);auto b=insertBind(tr,slot,false),sw=insertBind(tr,slot,true);
   if(b.kind!=BNone)bindings[600+i]=b;if(sw.kind!=BNone)bindings[620+i]=sw;
   padCell(ReaVoPadLayout::parameter(i),"FX "+std::to_string(slot+1),insertName(tr,fx),b.kind!=BNone?PadPluginSelect+slot:protectedFX(tr,fx)?0:InsertPicker+slot);
   if(sw.kind!=BNone)padCell(ReaVoPadLayout::splitKey(i,0),"IN","",620+i,active(sw));
   if(!protectedFX(tr,fx))padCell(ReaVoPadLayout::splitKey(i,1),"CHOOSE","",InsertPicker+slot);
  }
  keyCell("1-8",240,processingPage==0);keyCell("9-16",241,processingPage==1);
 }else{
  // Preserve the native EQ/DYN/PAN/PRE parameter and switch actions from the
  // original Master surface, while hosting them in the new touch geometry.
  for(const auto& c:old){
   if(c.y<400||c.x<3)continue;int i=(c.x-3)/99;if(i<0||i>=8)continue;
   if(c.y==400)padCell(ReaVoPadLayout::parameter(i),c.name,c.value,c.action,c.on,c.color);
   else if(c.action)padCell(ReaVoPadLayout::switchKey(i),c.name,c.value,c.action,c.on,c.color);
  }
  if(sub==1){keyCell("GAIN/F",240,processingPage==0);keyCell("TYPE/Q",241,processingPage==1);auto it=bindings.find(690);if(it!=bindings.end())keyCell("EQ IN",690,active(it->second));}
  else if(sub==2){for(int i=0;i<5;++i)keyCell(stripTitle(tr,i),240+i,processingPage==i);}
  else if(sub==5){for(int i=0;i<3;++i)keyCell("PAGE "+std::to_string(i+1),240+i,processingPage==i);if(surroundPanFX(tr)<0&&nativePanModeAvailable(tr)){bool dual=nativePanState(tr).mode==6;keyCell("DUAL",29303,dual);keyCell("BAL",29304,!dual);}}
  if(sub==2){add(346,75,54,30,"ALT","",245,dynAlt||isAltHeld());add(325,111,69,22,"MODULE","",29100);}
 }
}
