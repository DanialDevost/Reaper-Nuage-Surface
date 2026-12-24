#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>

namespace ReaVoEditKeys {
enum class Op {Undo,Redo,Export,Import,Tracks,Media,Split,MuteClip,Gate,Takes,PreviousTake,Wave,ClipFx,Level,
 Paste,Jog,From,To,Clip,Head,Tail,MuteTrack,SoloTrack,Razor,Name,Cut,Copy,Fade,FadeTail,Nudge,Trim,TrimTail,
 Select,Safe,Marker,Loop,Erase,QuickZoom,ClearRange};
enum class Scope {None,Items,MutableItems,Tracks};
struct Key {Op op;const char* id;const char* label;int vk,mods;Scope scope;const char* native;};
constexpr Key keys[]={
 {Op::Undo,"UNDO","Undo",'Q',1,Scope::None,nullptr},
 {Op::Redo,"REDO","Redo",'W',1,Scope::None,nullptr},
 {Op::Export,"EXPORT","Export clips (render setup)",'E',1,Scope::Items,"File: Render project to disk..."},
 {Op::Import,"IMPORT","Import media",'R',1,Scope::Tracks,nullptr},
 {Op::Tracks,"TRACKS","Track manager",'T',1,Scope::None,"View: Show track manager window"},
 {Op::Media,"MEDIA","Media explorer",'Y',1,Scope::None,"Media explorer: Show/hide media explorer"},
 {Op::Split,"SPLIT","Split selected clips at cursor",'U',1,Scope::MutableItems,nullptr},
 {Op::MuteClip,"MUTE_CLIP","Toggle selected clip mute",'I',1,Scope::MutableItems,"Item properties: Toggle mute"},
 {Op::Gate,"GATE","Remove silence (dialog)",'O',1,Scope::MutableItems,"Item: Auto trim/split items (remove silence)..."},
 {Op::Takes,"TAKES","Next take",'P',1,Scope::MutableItems,"Take: Switch items to next take"},
 {Op::PreviousTake,"PREV_TAKE","Previous take",'P',5,Scope::MutableItems,"Take: Switch items to previous take"},
 {Op::Wave,"WAVE","Waveform display settings",219,1,Scope::None,"View: Show peaks display settings"},
 {Op::ClipFx,"CLIP_FX","Clip FX chain",221,1,Scope::Items,nullptr},
 {Op::Level,"LEVEL","Clip gain wheel",220,1,Scope::None,nullptr},
 {Op::Paste,"PASTE","Paste at cursor",'A',1,Scope::Tracks,"Item: Paste items/tracks"},
 {Op::Jog,"JOG","Jog wheel",'S',1,Scope::None,nullptr},
 {Op::From,"FROM","Set time selection start",'D',1,Scope::None,nullptr},
 {Op::To,"TO","Set time selection end",'F',1,Scope::None,nullptr},
 {Op::Clip,"CLIP","Object select / jog",'G',1,Scope::None,nullptr},
 {Op::Head,"HEAD","Head trim wheel",'H',1,Scope::None,nullptr},
 {Op::Tail,"TAIL","Tail trim wheel",'J',1,Scope::None,nullptr},
 {Op::MuteTrack,"MUTE_TRACK","Toggle selected track mute",'K',1,Scope::Tracks,nullptr},
 {Op::SoloTrack,"SOLO_TRACK","Toggle selected track solo",'L',1,Scope::Tracks,nullptr},
 {Op::Razor,"RAZOR","Razor range select wheel",186,1,Scope::Tracks,nullptr},
 {Op::Name,"NAME","Rename selected clips",'Z',1,Scope::MutableItems,nullptr},
 {Op::Cut,"CUT","Cut selected clips",'X',1,Scope::MutableItems,"Edit: Cut items"},
 {Op::Copy,"COPY","Copy selected clips",'C',1,Scope::Items,"Edit: Copy items"},
 {Op::Fade,"FADE","Fade-in wheel",'V',1,Scope::None,nullptr},
 {Op::FadeTail,"FADE_TAIL","Fade-out wheel",'V',5,Scope::None,nullptr},
 {Op::Nudge,"NUDGE","Move clips wheel",'B',1,Scope::None,nullptr},
 {Op::Trim,"TRIM","Trim head wheel",'N',1,Scope::None,nullptr},
 {Op::TrimTail,"TRIM_TAIL","Trim tail wheel",'N',5,Scope::None,nullptr},
 {Op::Select,"SELECT","Toggle object selection wheel",'M',1,Scope::None,nullptr},
 {Op::Safe,"SAFE","Toggle selected clip lock",188,1,Scope::Items,"Item properties: Toggle lock"},
 {Op::Marker,"MARKER","Add marker at edit cursor",190,1,Scope::None,"Markers: Insert marker at edit cursor"},
 {Op::Loop,"LOOP","Toggle repeat",191,1,Scope::None,nullptr},
 {Op::Erase,"ERASE","Erase selected clips",46,1,Scope::MutableItems,"Item: Remove items"},
 {Op::QuickZoom,"QUICK_ZOOM","Quick zoom",9,1,Scope::None,nullptr},
 {Op::ClearRange,"CLEAR_RANGE","Clear time selection",186,5,Scope::None,nullptr}
};
constexpr std::size_t count=sizeof(keys)/sizeof(keys[0]);
struct Range{double start,end;};
inline Range setPoint(Range r,double position,bool from){
 if(!std::isfinite(position)||position<0)return r;
 if(from){r.start=position;r.end=std::max(r.end,position);}
 else{r.end=position;r.start=std::min(r.start,position);}
 return r;
}
constexpr bool scopeAllowed(Scope scope,int items,bool protectedItem,bool lockedItem,int tracks,bool protectedTrack){
 switch(scope){
  case Scope::Items:return items>0&&!protectedItem;
  case Scope::MutableItems:return items>0&&!protectedItem&&!lockedItem;
  case Scope::Tracks:return tracks>0&&!protectedTrack;
  default:return true;
 }
}
}
