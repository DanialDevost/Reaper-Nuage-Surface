#include "../src/evo_selectors.h"
#include <cstdlib>
#include <iostream>
using namespace EvoSelectors;
static void require(bool ok){if(!ok)std::exit(1);}
int main(){
    const Mode normal[]={Mode::Pan,Mode::EQ,Mode::Aux,Mode::Comp,Mode::Lim,Mode::Gate};
    const Mode blue[]={Mode::Path,Mode::Filters,Mode::AuxB,Mode::Plugin,Mode::Lim,Mode::Gate};
    for(int i=1;i<=6;++i){
      require(modeForButton(i,false)==normal[i-1]);
      require(modeForButton(i,true)==blue[i-1]);
      require(buttonForMode(normal[i-1])==i&&buttonForMode(blue[i-1])==i);
    }
    require(isRecordNote(0x90,0)&&isRecordNote(0x80,7));
    require(!isRecordNote(0x91,0)&&!isRecordNote(0x90,8)&&!isRecordNote(0xB0,0));
    require(wrapPage(3,4,false)==0&&wrapPage(0,4,true)==3);
    require(wrapPage(2,4,false)==3&&wrapPage(2,4,true)==1);
    require(wrapPage(0,1,true)==0&&wrapPage(0,0,false)==0);
    Buttons b;
    require(b.update(0,0,true)&&b.blue());
    require(!b.update(0,0,true));
    require(b.update(1,4,true)&&modeForButton(4,b.blue())==Mode::Plugin);
    require(!b.update(1,4,true));
    require(!b.update(1,4,false));
    require(b.update(1,4,true));
    require(b.update(1,0,true));
    require(!b.update(0,0,false)&&b.blue());
    require(!b.update(1,0,false)&&!b.blue());
    require(!b.update(2,0,true));
    std::cout<<"PASS: selector mapping, note filtering, wrapping pages and two-unit button edges\n";
}
