// Included after stripSpecs in nuage.cpp; uses the host's existing FX APIs.
static std::vector<StripXML::Model> g_stripModels;
static bool (*stripGetIdent)(MediaTrack*,int,int,char*,int)=nullptr;
static int (*stripFromIdent)(MediaTrack*,int,const char*)=nullptr;
static void (*stripConsole)(const char*)=nullptr;
static void routeNotice(const char*);
struct StripCache {int state=-1;ReaProject* project=nullptr;std::array<int,5> fx{{-1,-1,-1,-1,-1}},model{{-1,-1,-1,-1,-1}};int legacy=-1,container=-1;std::array<int,6> order{{0,1,5,2,3,4}};};
static std::map<MediaTrack*,StripCache> g_stripCache;
static void reloadStripMaps(bool notify){
  try{
    const char* p=apiResourcePath?apiResourcePath():nullptr;
    if(!p||!*p)throw std::runtime_error("REAPER resource path unavailable");
    auto maps=StripXML::load(std::string(p)+"\\ReaNuage\\Maps\\Channel Strip.xml");
    g_stripModels=std::move(maps);g_stripCache.clear();
    if(notify)routeNotice("Module maps reloaded");
  }catch(const std::exception& e){
    std::string message=std::string("ReaNuage module maps: ")+e.what()+"\n";
    if(stripConsole)stripConsole(message.c_str());
    if(notify)routeNotice("XML load failed; previous maps retained");
  }
  redrawNuageRacks();
}
static int stripModelIndex(MediaTrack* tr,int fx){
  if(!tr||fx<0||!apiFXNamedConfig)return -1;
  char b[2048]{};if(!apiFXNamedConfig(tr,fx,"fx_ident",b,sizeof(b)))return -1;
  const auto ident=lowerParam(b);
  for(int i=0;i<(int)g_stripModels.size();++i){
    auto x=lowerParam(g_stripModels[i].identity);
    if(ident.size()<x.size())continue;
    size_t pos=ident.size()-x.size();
    if(ident.compare(pos,x.size(),x)==0&&(pos==0||ident[pos-1]=='/'||ident[pos-1]=='\\'))return i;
  }
  return -1;
}
static std::string stripGuid(MediaTrack* tr,int fx){
  const GUID* g=apiFXGUID?apiFXGUID(tr,fx):nullptr;if(!g)return {};
  char text[33]{};auto b=reinterpret_cast<const unsigned char*>(g);
  for(int i=0;i<16;++i)std::snprintf(text+i*2,3,"%02x",(unsigned)b[i]);
  return text;
}
static std::string stripRoleKey(int role){return "P_EXT:ReaNuage_Module_"+std::to_string(role);}
static std::string stripSaved(MediaTrack* tr,int role){char b[128]{};return apiTrackString&&apiTrackString(tr,stripRoleKey(role).c_str(),b,false)?b:"";}
static bool stripSave(MediaTrack* tr,int role,std::string value){return apiTrackString&&apiTrackString(tr,stripRoleKey(role).c_str(),value.data(),true);}
static StripCache stripResolved(MediaTrack* tr){
  if(!tr)return {};
  int state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;auto project=wheelProject();
  auto it=g_stripCache.find(tr);
  if(state>=0&&it!=g_stripCache.end()&&it->second.state==state&&it->second.project==project)return it->second;
  StripCache c;c.state=state;c.project=project;c.legacy=channelStripFX(tr);c.container=stripContainer(tr);
  if(c.legacy<0&&apiFXCount&&!g_stripModels.empty()){
    std::array<std::string,5> saved;std::array<int,5> hits{};
    for(int m=0;m<5;++m)saved[m]=stripSaved(tr,m);
    std::vector<int> candidates;
    if(c.container>=0)candidates=stripChildren(tr,c.container);
    else for(int i=0,n=apiFXCount(tr);i<n;++i)candidates.push_back(i);
    for(int fx:candidates){int i=stripModelIndex(tr,fx);if(i<0)continue;int m=g_stripModels[i].role;
      if(!saved[m].empty()&&saved[m]!=stripGuid(tr,fx))continue;
      ++hits[m];c.fx[m]=fx;c.model[m]=i;}
    for(int m=0;m<5;++m)if(hits[m]!=1)c.fx[m]=c.model[m]=-1;
  }
  if(c.container>=0){
    char saved[64]{};
    if(apiTrackString&&apiTrackString(tr,"P_EXT:ReaNuage_StripOrder",saved,false)&&std::strlen(saved)==6){
      unsigned mask=0;std::array<int,6> v{};
      for(int i=0;i<6;++i){v[i]=saved[i]-'0';if(v[i]>=0&&v[i]<6)mask|=1u<<v[i];}
      if(mask==63)c.order=v;
    }
    // Physical order is authoritative for populated roles. Empty roles retain
    // their saved slots, so deleting and re-adding does not reset the layout.
    std::vector<int> actual;unsigned present=0;
    for(int fx:stripChildren(tr,c.container)){
      int role=-1;
      if(channelEQCandidate(tr,fx)&&channelEQSignature(tr,fx)&&!channelPreSignature(tr,fx))role=5;
      else for(int i=0;i<5;++i)if(c.fx[i]==fx)role=i;
      if(role>=0&&!(present&(1u<<role))){actual.push_back(role);present|=1u<<role;}
    }
    size_t j=0;for(int& role:c.order)if(present&(1u<<role))role=actual[j++];
  }
  if(g_stripCache.size()>256)g_stripCache.clear();g_stripCache[tr]=c;return c;
}
static std::array<int,6> stripOrder(MediaTrack* tr){return stripResolved(tr).order;}
static bool stripSaveOrder(MediaTrack* tr,const std::array<int,6>& order){
  std::string v;for(int role:order)v+=char('0'+role);
  return apiTrackString&&apiTrackString(tr,"P_EXT:ReaNuage_StripOrder",v.data(),true);
}
static int stripRoleFX(MediaTrack* tr,int role){
  if(role==5)return channelEQFX(tr);
  if(role<0||role>=5)return -1;
  auto c=stripResolved(tr);return c.fx[role]>=0?c.fx[role]:c.legacy;
}
static const StripXML::Model* stripModel(MediaTrack* tr,int role){
  if(role<0||role>=5)return nullptr;int i=stripResolved(tr).model[role];
  return i>=0&&i<(int)g_stripModels.size()?&g_stripModels[i]:nullptr;
}
static int stripModuleFX(MediaTrack* tr,int role){
  if(role<0||role>=5)return -1;auto c=stripResolved(tr);return c.fx[role]>=0?c.fx[role]:c.legacy;
}
static int stripModuleRole(MediaTrack* tr,int fx){
  if(fx<0)return -1;auto c=stripResolved(tr);for(int m=0;m<5;++m)if(c.fx[m]==fx)return m;return -1;
}
static int stripFindParam(MediaTrack* tr,int fx,const std::string& id,const std::string& name){
  if(fx<0||id.empty()||!apiFXNumParams||!apiFXName||!stripGetIdent)return -1;
  int p=stripFromIdent?stripFromIdent(tr,fx,id.c_str()):-1;
  if(p<0){char* end=nullptr;long raw=std::strtol(id.c_str(),&end,10);if(end==id.c_str()||raw<0||raw>=apiFXNumParams(tr,fx))return -1;p=(int)raw;}
  if(p>=apiFXNumParams(tr,fx))return -1;
  char a[256]{},b[256]{};
  if(!stripGetIdent(tr,fx,(int)p,a,sizeof(a))||id!=a||!apiFXName(tr,fx,(int)p,b,sizeof(b))||name!=b)return -1;
  return (int)p;
}
static int stripParam(MediaTrack* tr,int fx,const StripXML::Parameter* p){return p?stripFindParam(tr,fx,p->id,p->name):-1;}
static const StripXML::Parameter* stripInlineProfile(MediaTrack* tr,int role,bool alt){auto m=stripModel(tr,role);return m?m->param(m->in[alt?1:0]):nullptr;}
static const StripXML::Parameter* stripInlineSwitch(MediaTrack* tr,int role,bool alt){auto m=stripModel(tr,role);return m?m->param(m->inSwitch[alt?1:0]):nullptr;}
// Resolve only an explicitly mapped module parameter. Never cache pointers
// across a map reload; the caller uses the result synchronously.
static const StripXML::Parameter* stripResponse(MediaTrack* tr,int fx,int role,int param){
  if(role<0||fx<0||param<0||!stripGetIdent||stripModuleFX(tr,role)!=fx)return nullptr;
  const auto* m=stripModel(tr,role);if(!m)return nullptr;
  char id[256]{};if(!stripGetIdent(tr,fx,param,id,sizeof(id)))return nullptr;
  auto p=m->param(id);return StripXML::curved(p)&&stripParam(tr,fx,p)==param?p:nullptr;
}
static Param stripMappedRead(MediaTrack* tr,int fx,const StripXML::Parameter* p){
  if(!p)return {"","--",0.};
  Param v=inlinePanParam(tr,fx,stripParam(tr,fx,p),p->label.c_str());
  if(v.value!="--"){v.norm=StripXML::displayPosition(v.norm,p);if(!p->unit.empty()&&v.value.find(p->unit)==std::string::npos)v.value+=" "+p->unit;}
  return v;
}
static int stripInlineParam(MediaTrack* tr,int fx,int role,bool alt){if(auto m=stripModel(tr,role))return stripParam(tr,fx,m->param(m->in[alt?1:0]));return preParam(tr,fx,stripSpecs[role].names[alt?1:0]);}
static double stripStep(double n,int ticks,const StripXML::Parameter* p){
  return StripXML::encoderStep(n,ticks,isShiftHeld(),p);
}
static bool stripAvailable(MediaTrack* tr,int fx,int role){return fx>=0&&(stripModel(tr,role)||preParam(tr,fx,stripSpecs[role].enabled)>=0);}
static std::string stripTitle(MediaTrack* tr,int role){if(auto m=stripModel(tr,role))return m->name;return stripResolved(tr).legacy>=0?stripSpecs[role].title:"No Module";}
static double stripGR(MediaTrack* tr,int role){
  int fx=stripModuleFX(tr,role);if(fx<0)return -1.;
  if(auto m=stripModel(tr,role)){
    double db=-1.;
    if(m->meter=="host_named_config"&&apiFXNamedConfig){char b[128]{};if(apiFXNamedConfig(tr,fx,m->meterKey.c_str(),b,sizeof(b))){char* e=nullptr;double v=std::strtod(b,&e);if(e!=b&&std::isfinite(v))db=std::abs(v);}}
    else if(m->meter=="parameter"){int p=stripFindParam(tr,fx,m->meterIdent,m->meterName);if(p>=0&&fxNativeRaw){double lo=0,hi=0;double v=fxNativeRaw(tr,fx,p,&lo,&hi);if(std::isfinite(v))db=std::abs(v);}}
    return db>=0&&apiFXGetEnabled&&!apiFXGetEnabled(tr,fx)?0.:db;
  }
  int p=preParam(tr,fx,stripSpecs[role].meter),on=preParam(tr,fx,stripSpecs[role].enabled);
  if(p<0||!apiFXNormalized)return -1.;
  return on>=0&&apiFXNormalized(tr,fx,on)>=.5&&(!apiFXGetEnabled||apiFXGetEnabled(tr,fx))?clamp01(apiFXNormalized(tr,fx,p))*(role==0?80.:24.):0.;
}
static void qFXEnable(MediaTrack*,int,bool);
