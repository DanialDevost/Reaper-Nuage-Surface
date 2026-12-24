#pragma once
#include <algorithm>
#include <cstdint>
namespace ReaVoPadActions {
constexpr int slots=10, softKeys=12, megaModes=6;
constexpr int trackFirst=200, all=210, bankUp=211, bankDown=212, softFirst=100, home=300, megaFirst=310;
constexpr unsigned doublePressMs=350;
constexpr int lastBank(int count){return count>0?(count-1)/slots:0;}
constexpr int clampBank(int bank,int count){return std::clamp(bank,0,lastBank(count));}
constexpr int trackIndex(int bank,int slot){return bank*slots+slot;}
enum SelectKind {Toggle,Exclusive,Range};
inline SelectKind selection(bool shift,bool same,std::uint64_t elapsed){
 return shift?Range:same&&elapsed<=doublePressMs?Exclusive:Toggle;
}
constexpr int softCommand(int slot){return softFirst+slot;}
constexpr int trackCommand(int slot){return trackFirst+slot;}
constexpr const char* megaNames[]={"PROJECT","SETUP","MONITOR","RECORD","MIXER","EDITOR"};
}
