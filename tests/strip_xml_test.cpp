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
    auto check=[](bool b){if(!b)throw std::runtime_error("Curve test failed");};
    auto near=[](double a,double b){return std::abs(a-b)<1e-9;};
    using StripXML::encoderStep;
    const StripXML::Model *gate=nullptr,*comp=nullptr,*limit=nullptr;
    int corrected=0;
    for(auto& m:models){
      if(m.id=="reagate")gate=&m;if(m.id=="reacomp")comp=&m;if(m.id=="realimit")limit=&m;
      for(auto& kv:m.params){auto* p=&kv.second;if(StripXML::curved(p)){++corrected;check(m.id=="reagate"||m.id=="reacomp"||m.id=="realimit");}
        for(double n:{0.,.0001,.001,.005,.1,.5,.98,1.}){
          auto up=encoderStep(n,1,false,p),down=encoderStep(n,-1,false,p);
          check(up>=0&&up<=1&&down>=0&&down<=1&&std::isfinite(up)&&std::isfinite(down));
          if(!p->choices){check(up>=n-1e-10&&down<=n+1e-10);check(near(encoderStep(n,0,false,p),n));}
        }
      }
    }
    check(corrected==22&&gate&&comp&&limit);
    // ChannelSettings preserves independent geometry (including empty
    // cells) rather than packing the Focus encoder assignments into rows.
    check(gate->settings.rows==6&&gate->settings.knobs.size()==11);
    check(comp->settings.rows==6&&comp->settings.knobs.size()==11);
    check(comp->settings.knobs.count({3,1})==0);
    check(comp->settings.inlineKnobs()==std::vector<std::string>({"0:_Threshold","1:_Ratio","2:_Attack","3:_Release"}));
    check(gate->settings.inlineKnobs()==std::vector<std::string>({"0:_Threshold","2:_Release","1:_Attack","9:_Dry"}));
    check(limit->settings.inlineKnobs()==std::vector<std::string>({"0:_Threshold","2:_Release","1:_Ceiling"}));
    for(const auto& m:models){
      const auto preview=m.settings.inlineKnobs();
      check(preview.size()==std::min(size_t(4),m.settings.knobs.size()));
      size_t i=0;for(const auto& cell:m.settings.knobs){if(i==preview.size())break;check(preview[i++]==cell.second);}
    }
    check(comp->settings.knobs.at({3,2})=="11:_Wet");
    check(comp->settings.knobs.at({4,2})=="13:_RMS_size");
    check(comp->settings.knobs.at({6,1})=="10:_Dry");
    check(comp->settings.knobs.at({6,2})=="4:_Pre_comp");
    check(comp->settings.switches.count("3:_Release")==1);
    check(comp->settings.switches.find("3:_Release")->second=="16:_Auto_Release");
    check(comp->settings.switches.find("11:_Wet")->second=="15:_Auto_Make_Up_Gain");
    check(comp->settings.switches.find("7:_Hipass")->second=="12:_Filter_Preview");
    check(comp->normal[4].param=="3:_Release"&&comp->alt[4].param=="6:_Lowpass");
    check(limit->settings.knobs.at({1,2})=="2:_Release"&&limit->settings.knobs.at({2,1})=="1:_Ceiling");
    for(const auto& m:models){
      check(m.settings.rows>0);
      for(const auto& pos:m.settings.knobs)check(m.param(pos.second)!=nullptr);
      for(const auto& sw:m.settings.switches)check(m.param(sw.first)&&m.param(sw.second)&&m.param(sw.second)->kind=="toggle");
    }
    auto* th=comp->param("0:_Threshold");
    for(double db:{-70.,-54.,-40.,-20.,0.}){
      double n=std::pow(10.,db/20.)/2.;
      check(near(20.*std::log10(encoderStep(n,1,false,th)/n),.5));
      check(near(20.*std::log10(encoderStep(n,1,true,th)/n),.1));
      check(near(encoderStep(encoderStep(n,1,false,th),-1,false,th),n));
    }
    double bottom=encoderStep(0.,1,false,th);
    check(near(bottom,.00005)&&encoderStep(bottom,-1,false,th)==0.);
    auto* attack=comp->param("2:_Attack");
    check(encoderStep(0.,1,false,attack)*500.<.1);
    check((encoderStep(.5,1,false,attack)-.5)*500.>2.5);
    check(near(encoderStep(encoderStep(.1,1,false,attack),-1,false,attack),.1));
    auto* ratio=comp->param("1:_Ratio");
    check(encoderStep(0.,1,false,ratio)*99.<.05);
    check(encoderStep(.98,1,false,ratio)==1.);
    check(near(encoderStep(1.,-1,false,ratio),.98));
    auto* rel=limit->param("2:_Release");
    check(near(-20.*std::log10(encoderStep(.001,1,false,rel)/.001),-.5));
    check(near(encoderStep(.5,1,false,limit->param("0:_Threshold")),.505));
    check(near(encoderStep(.5,1,false,limit->param("1:_Ceiling")),.505));
    check(near(encoderStep(.5,1,false,comp->param("14:_Knee")),.505));
    // Rendering and absolute editing are exact inverses in the continuous
    // portion of each curve, with explicit special endpoint behavior.
    using StripXML::displayPosition;using StripXML::nativePosition;
    for(const auto& m:models)for(const auto& kv:m.params){
      const auto* p=&kv.second;
      check(near(displayPosition(0.,p),0.)&&near(displayPosition(1.,p),1.));
      check(near(nativePosition(0.,p),0.)&&near(nativePosition(1.,p),1.));
      double prev=0.;
      for(int i=0;i<=1000;++i){
        const double n=i/1000.,x=displayPosition(n,p);
        check(std::isfinite(x)&&x>=prev-1e-10&&x<=1.);prev=x;
        double back=nativePosition(x,p);
        if(x>0.&&x<1.)check(near(back,n));
        if(!StripXML::curved(p))check(near(x,n)&&near(back,n));
      }
    }
    for(double db:{-80.,-54.,-40.,-20.,0.}){
      const double n=std::pow(10.,db/20.)/2.;
      check(near(nativePosition(displayPosition(n,th),th),n));
    }
    check(displayPosition(.005,th)>.45);
    check(displayPosition(.001,attack)>.09);
    check(near(displayPosition(encoderStep(.1,1,false,attack),attack)-displayPosition(.1,attack),.005));
    check(near(nativePosition(displayPosition(.98,ratio),ratio),.98));
    check(displayPosition(.98,ratio)<1.&&displayPosition(1.,ratio)==1.);
    check(near(nativePosition(displayPosition(.001,rel),rel),.001));
    for(auto& m:models)std::cout<<m.name<<": "<<m.param(m.in[0])->label<<" / "<<m.param(m.in[1])->label<<"\n";
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 7;}
}
