// Register explicit Main actions for region ID navigation, range recall and selection.
namespace SoftKeyNative {
struct A {std::string id,label;int cmd=0;gaccel_register_t accel{};bool registered=false;};
static std::array<A,20> acts{};
static int (*enumerate)(ReaProject*,int,bool*,double*,double*,const char**,int*,int*)=nullptr;
static void (*range)(ReaProject*,bool,bool,double*,double*,bool)=nullptr;
static bool (*inputs)(const char*,int,const char*,char*,int)=nullptr;
static int (*countItems)(ReaProject*)=nullptr;
static MediaItem* (*getItem)(ReaProject*,int)=nullptr;
static bool hooked=false;
static bool hook(int cmd,int){
 int n=-1;for(int i=0;i<(int)acts.size();++i)if(acts[i].registered&&acts[i].cmd==cmd){n=i;break;}if(n<0)return false;
 if(n>=18){
  if(!countItems||!getItem||!wheelItemValue||!wheelSetItemSelected||!apiJogCursor)return true;
  double cursor=apiJogCursor(nullptr);for(int i=0,total=countItems(nullptr);i<total;++i){
   auto* item=getItem(nullptr,i);if(!item)continue;double pos=wheelItemValue(item,"D_POSITION"),end=pos+wheelItemValue(item,"D_LENGTH");
   wheelSetItemSelected(item,n==18?pos<cursor:end>cursor);
  }
  if(apiJogUpdateArrange)apiJogUpdateArrange();return true;
 }
 bool wantRegion=n!=16,recall=n>=8&&n<16||n==17;int id=n<16?n%8+1:0;
 if(n>=16){
  if(!inputs)return true;char buf[32]="1";
  if(!inputs(n==16?"Go to marker":"Recall region",1,"Number:",buf,sizeof(buf)))return true;
  char* end=nullptr;long v=std::strtol(buf,&end,10);if(!end||*end||v<1||v>2147483647L)return true;id=(int)v;
 }
 if(!enumerate)return true;
 for(int i=0;i<100000;++i){bool region=false;double start=0,end=0;const char* name=nullptr;int number=0,color=0;
  if(!enumerate(nullptr,i,&region,&start,&end,&name,&number,&color))break;
  if(region!=wantRegion||number!=id)continue;
  if(recall&&range){range(nullptr,true,false,&start,&end,false);range(nullptr,true,true,&start,&end,false);}
  stationaryLocate(start);break;
 }
 return true;
}
static void init(){
 if(!g_host)return;
 enumerate=(decltype(enumerate))g_host->GetFunc("EnumProjectMarkers3");
 range=(decltype(range))g_host->GetFunc("GetSet_LoopTimeRange2");
 inputs=(decltype(inputs))g_host->GetFunc("GetUserInputs");
 countItems=(decltype(countItems))g_host->GetFunc("CountMediaItems");getItem=(decltype(getItem))g_host->GetFunc("GetMediaItem");
 hooked=g_host->Register("hookcommand",(void*)hook)!=0;if(!hooked)return;
 for(int i=0;i<(int)acts.size();++i){
  auto& a=acts[i];
  if(i<8){a.id="REANUAGE_GOTO_REGION_"+std::to_string(i+1);a.label="ReaNuage: Go to region "+std::to_string(i+1);}
  else if(i<16){a.id="REANUAGE_RECALL_REGION_"+std::to_string(i-7);a.label="ReaNuage: Recall region "+std::to_string(i-7);}
  else if(i==16){a.id="REANUAGE_GOTO_MARKER_NUMBER";a.label="ReaNuage: Go to marker by number";}
  else if(i==17){a.id="REANUAGE_RECALL_REGION_NUMBER";a.label="ReaNuage: Recall region by number";}
  else if(i==18){a.id="REANUAGE_SELECT_BEFORE_CURSOR";a.label="ReaNuage: Select items from project start to edit cursor";}
  else {a.id="REANUAGE_SELECT_AFTER_CURSOR";a.label="ReaNuage: Select items from edit cursor to project end";}
  a.cmd=g_host->Register("command_id",(void*)a.id.c_str());if(!a.cmd)continue;a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=a.label.c_str();a.registered=g_host->Register("gaccel",&a.accel)!=0;
 }
}
static void close(){
 if(!g_host)return;for(auto& a:acts){if(a.registered)g_host->Register("-gaccel",&a.accel);a.registered=false;}
 if(hooked)g_host->Register("-hookcommand",(void*)hook);hooked=false;
}
} // namespace SoftKeyNative
