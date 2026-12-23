#include "../src/reavo_mixer_softkeys.h"
#include <cassert>
#include <string>
using namespace ReaVoMixKeys;
int main(){
 const auto map=parseMixerMM(
  "VERSION,2,\r\n"
  "BIND,305,,PadMode,1,0,0,0,Pad Path,,,,,,\r\n"
  "BIND,306,,PadMode,0,0,0,0,Pad EQ,,,,,,\r\n"
  "BIND,606,Mix,GoMode,0,0,0,0,Mix,Auto,Mix Menu,,,,\r\n"
  "BIND,607,,FadersTo,0,0,0,0,Faders,,,,,,\r\n"
  "BIND,invalid,nope,GoMode,0,0,0,0,ignored,,,,\r\n");
 assert(map.size()==4&&map.at(305).action=="PadMode"&&map.at(305).label=="Pad Path");
 assert(map.at(606).action=="GoMode"&&map.at(607).label=="Faders");
 const auto art=parseMixerArtwork(
  "COMPOUND,305\r\n"
  "CONTROL,CID_SW_MFX4_93\r\n"
  "PAR_CONDITION,MT_SYSTEM,0,MP_8_CURR_EDIT_FOCUS,EQ,1,Background Pink On.bmp,path\r\n"
  "IMAGE,Background Pink Off.bmp,path\r\n"
  "HELP,PAD_PATH\r\n");
 assert(art.at(305).onImage=="Background Pink On.bmp");
 assert(art.at(305).offImage=="Background Pink Off.bmp");
 assert(art.at(305).caption=="path"&&art.at(305).help=="PAD_PATH");
 const auto root=buttons(Page::Root);
 assert(root[0]==305&&root[1]==306&&root[5]==606&&root[9]==506);
 assert(buttons(Page::Automation)[5]==513);
 assert(buttons(Page::Mix)[7]==409);
 for(int bank=0;bank<3;++bank)for(int i=0;i<5;++i){
  int target=bank*5+i+1,actual=buttons(Page::Faders,bank)[5+i];
  assert(actual==(target<=12?-target:0));
 }
 assert(modeIndex(309)==5&&modeIndex(305)==0);
 assert(isSupported(410)&&!isSupported(314)&&!isSupported(507)&&!isSupported(0));
 return 0;
}
