#include "../src/strip_xml.h"
#include <iostream>
int main(int argc,char** argv){
  if(argc!=2)return 1;
  try{
    auto models=StripXML::load(argv[1]);if(models.size()!=10)return 2;
    int roles[5]{};
    for(const auto& m:models){++roles[m.role];if(!m.param(m.in[0])||!m.param(m.in[1]))return 3;}
    if(roles[0]!=1||roles[1]!=3||roles[2]!=2||roles[3]!=3||roles[4]!=1)return 4;
    bool failed=false;try{StripXML::parse("<ChannelStrip version=\"2\"/>");}catch(...){failed=true;}if(!failed)return 5;
    failed=false;try{StripXML::parse("<!DOCTYPE foo SYSTEM \"remote\"><ChannelStrip version=\"1\"/>");}catch(...){failed=true;}if(!failed)return 6;
    for(auto& m:models)std::cout<<m.name<<": "<<m.param(m.in[0])->label<<" / "<<m.param(m.in[1])->label<<"\n";
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 7;}
}
