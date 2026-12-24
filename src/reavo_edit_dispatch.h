// Included after the host adapters and wheel engine. No keyboard interception.
#include "reavo_edit_keys.h"
namespace ReaVoEdit {
using namespace ReaVoEditKeys;
struct Action{int cmd=0,native=0;bool registered=false;std::string label,id;gaccel_register_t accel{};};
static std::array<Action,count> actions{};
static bool hook=false;
static int trimHeadCmd=0,trimTailCmd=0;
static ReaProject* savedRangeProject=nullptr;static Range savedRange{};
static void (*timeRange)(ReaProject*,bool,bool,double*,double*,bool)=nullptr;
static int (*undo)(ReaProject*)=nullptr;
static int (*redo)(ReaProject*)=nullptr;
static bool (*userInputs)(const char*,int,const char*,char*,int)=nullptr;
static bool (*takeString)(MediaItem_Take*,const char*,char*,bool)=nullptr;
static void (*takeFxShow)(MediaItem_Take*,int,int)=nullptr;
static void (*cursorContext)(int,TrackEnvelope*)=nullptr;
static int resolve(const char* name){
 if(!name||!apiTransportSection||!apiTransportEnumAction)return 0;
 auto* section=apiTransportSection(0);if(!section)return 0;
 for(int i=0;i<50000;++i){const char* text=nullptr;int id=apiTransportEnumAction(section,i,&text);
  if(id<=0)break;if(text&&!std::strcmp(name,text))return id;}
 return 0;
}
static bool protectedItem(MediaItem* item){
 auto* t=item&&wheelItemTrack?wheelItemTrack(item):nullptr;
 return !t||isControlRoomTrack(t);
}
static std::vector<MediaTrack*> selectedTracks(ReaProject* p){
 std::vector<MediaTrack*> out;
 if(apiGetTrack&&apiCountTracks&&apiGetVal)for(int i=0,n=apiCountTracks(p);i<n;++i)
  if(auto* t=apiGetTrack(p,i);t&&apiGetVal(t,"I_SELECTED")>.5)out.push_back(t);
 return out;
}
static void renameClips(ReaProject* p,const std::vector<MediaItem*>& items){
 if(!userInputs||!takeString||!channelViewActiveTake||!apiUndoBegin||!apiUndoEnd||!apiValidatePtr2)return;
 char name[256]{};
 if(auto* take=channelViewActiveTake(items.front()))takeString(take,"P_NAME",name,false);
 if(!userInputs("ReaVo - Rename selected clips",1,"Clip name:",name,sizeof(name))||wheelProject()!=p||!stoppedForJog())return;
 // Native input may run a message loop; revalidate the original selection.
 for(auto* item:items)if(!apiValidatePtr2(p,item,"MediaItem*")||protectedItem(item)||wheelLocked(item))return;
 apiUndoBegin(p);for(auto* item:items)if(auto* take=channelViewActiveTake(item))takeString(take,"P_NAME",name,true);
 apiUndoEnd(p,"ReaVo: Rename selected clips",4);if(apiJogUpdateArrange)apiJogUpdateArrange();
}
static void toggleTracks(ReaProject* p,const std::vector<MediaTrack*>& tracks,bool solo){
 if(!apiGetVal||!apiSetVal||!apiUndoBegin||!apiUndoEnd)return;
 const char* property=solo?"I_SOLO":"B_MUTE";
 const bool allOn=std::all_of(tracks.begin(),tracks.end(),[&](auto* t){return apiGetVal(t,property)>.5;});
 apiUndoBegin(p);for(auto* t:tracks)apiSetVal(t,property,allOn?0.:solo?2.:1.);
 apiUndoEnd(p,solo?"ReaVo: Toggle selected track solo":"ReaVo: Toggle selected track mute",-1);
 redrawNuageRacks();if(apiJogUpdateArrange)apiJogUpdateArrange();
}
static void invoke(std::size_t index){
 const auto& k=keys[index];auto& a=actions[index];auto* p=wheelProject();if(!p)return;
 // No new clip edits or wheel changes during playback/record. Marker, loop,
 // and monitoring track mute/solo remain usable during playback.
 if(!stoppedForJog()&&k.op!=Op::Marker&&k.op!=Op::Loop&&k.op!=Op::MuteTrack&&k.op!=Op::SoloTrack&&k.op!=Op::PlayStop)return;
 finishWheelUndo();
 const auto items=wheelItems(p);const auto tracks=selectedTracks(p);
 const bool badItem=std::any_of(items.begin(),items.end(),protectedItem);
 const bool locked=std::any_of(items.begin(),items.end(),wheelLocked);
 const bool badTrack=std::any_of(tracks.begin(),tracks.end(),[](auto* t){return isControlRoomTrack(t);})||
  (apiGetMasterTrack&&apiGetVal&&apiGetMasterTrack(p)&&apiGetVal(apiGetMasterTrack(p),"I_SELECTED")>.5);
 if(!scopeAllowed(k.scope,(int)items.size(),badItem,locked,(int)tracks.size(),badTrack))return;
 // A razor gesture is not a whole-clip edit. Keep it intact; use the native
 // razor commands separately until dedicated contextual range menus arrive.
 if(g_wheelRangeTool&&(k.scope==Scope::Items||k.scope==Scope::MutableItems))return;
 // Head/Tail clipboard semantics will get dedicated menus, never silently
 // delete an entire clip when the operator asked for one side.
 if(g_editEdgeChoice!=ReaVoEdgeEdit::Choice::Clip&&(k.op==Op::Cut||k.op==Op::Copy||k.op==Op::Erase||k.op==Op::Delete)){
  if(stripConsole)stripConsole("ReaVo: choose A (Clip) for whole-clip cut/copy/erase. Head/tail clipboard menus are pending.\n");return;
 }
 switch(k.op){
 case Op::Undo:if(undo)undo(p);return;
 case Op::Redo:if(redo)redo(p);return;
 case Op::Import:if(apiJogCommand)apiJogCommand(40018,0);return; // native Insert media dialog
 case Op::Split:splitWheelObjects();return;
 case Op::Name:renameClips(p,items);return;
 case Op::ClipFx:if(takeFxShow&&channelViewActiveTake)if(auto* t=channelViewActiveTake(items.front()))takeFxShow(t,0,1);return;
 case Op::MuteTrack:case Op::SoloTrack:toggleTracks(p,tracks,k.op==Op::SoloTrack);return;
 case Op::From:case Op::To:case Op::ClearRange:{
  if(!timeRange||!apiJogCursor)return;Range r{};timeRange(p,false,false,&r.start,&r.end,false);
  if(k.op==Op::ClearRange)r={0,0};else r=setPoint(r,apiJogCursor(p),k.op==Op::From);
  timeRange(p,true,false,&r.start,&r.end,false);if(apiJogUpdateArrange)apiJogUpdateArrange();return;}
 case Op::Razor:
  if(g_wheelRangeTool&&g_wheelMode==WheelMode::Select){activateWheelSelect();return;}
  setWheelSelectionTool(true);activateWheelSelect();return;
 case Op::Select:
  if(g_wheelRangeTool)setWheelSelectionTool(false);activateWheelSelect();return;
 case Op::Jog:case Op::Clip:case Op::Head:case Op::Tail:
  g_editEdgeChoice=k.op==Op::Head?ReaVoEdgeEdit::Choice::Head:k.op==Op::Tail?ReaVoEdgeEdit::Choice::Tail:ReaVoEdgeEdit::Choice::Clip;
  setWheelSelectionTool(false);setWheelMode(WheelMode::Jog);
  if(g_wheelAutoSelect)selectWheelObjects();return;
 case Op::Fade:case Op::FadeTail:case Op::Trim:case Op::TrimTail:{
  if(g_wheelRangeTool)return;
  const bool fade=k.op==Op::Fade||k.op==Op::FadeTail;
  auto choice=k.op==Op::FadeTail||k.op==Op::TrimTail?ReaVoEdgeEdit::Choice::Tail:g_editEdgeChoice;
  if(!fade){if(!trimHeadCmd)trimHeadCmd=resolve("Item: Trim items left of cursor");if(!trimTailCmd)trimTailCmd=resolve("Item: Trim items right of cursor");}
  auto* focus=g_primarySelection.get();if(!focus)focus=focusedTrack();
  if(!startEdgeEdit(fade,choice,focus,trimHeadCmd,trimTailCmd)&&stripConsole)
   stripConsole("ReaVo: Edit-to-cursor unavailable (no intersecting unlocked clip, invalid edge, or native trim command unavailable).\n");
  return;}
 case Op::Range:case Op::RangeCaps:{
  if(!timeRange||!apiJogCursor)return;Range r{};timeRange(p,false,false,&r.start,&r.end,false);
  if(savedRangeProject!=p){savedRangeProject=p;savedRange={};}
  if(r.end>r.start){savedRange=r;r={0,0};}
  else if(savedRange.end>savedRange.start)r=savedRange;
  else{double at=apiJogCursor(p);r={at,at};}
  timeRange(p,true,false,&r.start,&r.end,false);if(apiJogUpdateArrange)apiJogUpdateArrange();return;}
 case Op::Blue:ReaVoPad::dispatch(ReaVoPadActions::softCommand(9));return;
 case Op::TrackSelect:{
  if(!wheelItemTrack||!apiSetTrackSelected||!apiSetOnlySelected)return;
  std::vector<MediaTrack*> owners;for(auto* item:items){auto* t=wheelItemTrack(item);if(t&&std::find(owners.begin(),owners.end(),t)==owners.end())owners.push_back(t);}
  if(owners.empty())return;apiSetOnlySelected(owners.front());for(auto* t:owners)apiSetTrackSelected(t,true);
  ReaVoPad::selectionFeedback(owners.front());return;}
 case Op::PlayStop:if(apiPlayState&&apiPlayState()!=0){if(apiStop)apiStop();}else if(apiPlay)apiPlay();return;
 case Op::JumpLeft:case Op::JumpRight:{
  if(!apiJogCursor||!wheelTrackItemCount||!wheelTrackItem||!wheelItemValue)return;
  const bool right=k.op==Op::JumpRight;const double at=apiJogCursor(p);double best=at;bool found=false;
  for(auto* tr:tracks)if(!isControlRoomTrack(tr))for(int i=0,n=wheelTrackItemCount(tr);i<n;++i){
   auto* item=wheelTrackItem(tr,i);if(!item)continue;double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
   for(double pos:{a,b})if((right?pos>at+1e-9:pos<at-1e-9)&&(!found||(right?pos<best:pos>best))){best=pos;found=true;}}
  if(found){stationaryLocate(best);if(g_wheelAutoSelect&&g_wheelMode==WheelMode::Jog)selectWheelObjects();}return;}
 case Op::ZoomIn:case Op::ZoomOut:if(apiJogCommand)apiJogCommand(k.op==Op::ZoomIn?1012:1011,0);return;
 case Op::SoloMaster:case Op::AllLayers:case Op::EditSet:case Op::PlayMenu:case Op::Insert:
  if(stripConsole)stripConsole((std::string("ReaVo: ")+k.label+" — dedicated function not implemented yet.\n").c_str());return;
 case Op::Nudge:setWheelSelectionTool(false);setWheelMode(WheelMode::Move);return;
 case Op::Level:setWheelSelectionTool(false);setWheelMode(WheelMode::Volume);return;
 case Op::Loop:if(apiRepeat)apiRepeat(apiRepeat(-1)?0:1);return;
 case Op::QuickZoom:toggleQuickZoom();return;
 default:break;
 }
 if(!a.native&&k.native)a.native=resolve(k.native);
 if(a.native&&apiJogCommand){
  // Target native item context for clipboard operations even when the Pad
  // or mixer owns focus. The paste action retains REAPER's native clipboard.
  if((k.op==Op::Copy||k.op==Op::Cut||k.op==Op::Paste||(k.op==Op::Erase||k.op==Op::Delete))&&cursorContext)cursorContext(1,nullptr);
  apiJogCommand(a.native,0);
 }else if(k.native&&stripConsole)stripConsole((std::string("ReaVo: Native action unavailable: ")+k.native+"\n").c_str());
}
static bool command(int cmd,int){
 for(std::size_t i=0;i<count;++i)if(actions[i].registered&&actions[i].cmd==cmd){
  const unsigned vk=keys[i].vk;
  if(vk&&ReaVoPad::repeatedVK==vk&&GetTickCount64()-ReaVoPad::repeatedAt<120&&(GetAsyncKeyState(vk)&0x8000))return true;
  invoke(i);return true;}
 return false;
}
static void unregisterActions(){
 if(!g_host)return;
 if(hook)g_host->Register("-hookcommand",(void*)command);hook=false;
 for(auto& a:actions){if(a.registered)g_host->Register("-gaccel",&a.accel);a=Action{};}
}
static void registerActions(){
 if(!g_host||hook)return;
 timeRange=(decltype(timeRange))g_host->GetFunc("GetSet_LoopTimeRange2");
 undo=(decltype(undo))g_host->GetFunc("Undo_DoUndo2");redo=(decltype(redo))g_host->GetFunc("Undo_DoRedo2");
 userInputs=(decltype(userInputs))g_host->GetFunc("GetUserInputs");takeString=(decltype(takeString))g_host->GetFunc("GetSetMediaItemTakeInfo_String");
 takeFxShow=(decltype(takeFxShow))g_host->GetFunc("TakeFX_Show");cursorContext=(decltype(cursorContext))g_host->GetFunc("SetCursorContext");
 hook=g_host->Register("hookcommand",(void*)command)!=0;if(!hook)return;
 for(std::size_t i=0;i<count;++i){auto& a=actions[i];auto& k=keys[i];a.label=std::string("ReaVo: Edit - ")+k.label;
  a.id=std::string("REAVO_EDIT_")+k.id;a.native=resolve(k.native);a.cmd=g_host->Register("command_id",(void*)a.id.c_str());
  if(a.cmd){a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=a.label.c_str();a.registered=g_host->Register("gaccel",&a.accel)!=0;}}
}
}
