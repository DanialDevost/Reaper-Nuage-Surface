#pragma once
#include <string>
#include <vector>
#include <map>
#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <algorithm>

// Small, deliberately restricted XML reader: no DTDs, external entities,
// namespaces, or mixed content. The map is data, never executable code.
namespace StripXML {
struct Node {
  std::string name;
  std::map<std::string,std::string> attrs;
  std::vector<Node> children;
  std::string get(const char* key)const{auto i=attrs.find(key);return i==attrs.end()?"":i->second;}
  const Node* child(const char* name)const{for(auto& c:children)if(c.name==name)return &c;return nullptr;}
};
struct Reader {
  const std::string& s; size_t p=0;
  bool at(const char* t)const{return s.compare(p,std::char_traits<char>::length(t),t)==0;}
  void need(bool ok){if(!ok)throw std::runtime_error("Invalid channel strip XML at "+std::to_string(p));}
  void skip(){while(p<s.size()&&std::isspace((unsigned char)s[p]))++p;}
  void trivia(){for(;;){skip();if(at("<!--")){auto e=s.find("-->",p+4);need(e!=std::string::npos);p=e+3;}else break;}}
  std::string word(){size_t a=p;while(p<s.size()&&(std::isalnum((unsigned char)s[p])||s[p]=='_'||s[p]=='-'))++p;need(p>a);return s.substr(a,p-a);}
  std::string val(){need(p<s.size()&&(s[p]=='"'||s[p]=='\''));char q=s[p++];std::string v;while(p<s.size()&&s[p]!=q){if(s[p]=='&'){auto e=s.find(';',p+1);need(e!=std::string::npos);auto t=s.substr(p,e-p+1);if(t=="&amp;")v+='&';else if(t=="&lt;")v+='<';else if(t=="&gt;")v+='>';else if(t=="&quot;")v+='"';else if(t=="&apos;")v+='\'';else need(false);p=e+1;}else{need(s[p]!='<');v+=s[p++];}}need(p<s.size());++p;return v;}
  Node node(int depth=0){need(depth<12);trivia();need(at("<"));++p;Node n;n.name=word();for(;;){skip();if(at("/>")){p+=2;return n;}if(at(">")){++p;break;}auto k=word();skip();need(at("="));++p;skip();auto v=val();need(n.attrs.emplace(k,v).second);}
    for(;;){trivia();if(at("</")){p+=2;need(word()==n.name);skip();need(at(">"));++p;return n;}need(at("<"));n.children.push_back(node(depth+1));}}
  Node read(){if(s.compare(0,3,"\xef\xbb\xbf")==0)p=3;skip();if(at("<?xml")){auto e=s.find("?>",p);need(e!=std::string::npos);p=e+2;}auto n=node();trivia();need(p==s.size());return n;}
};
enum class Curve { Native, AmplitudeDb, Logarithmic, Ratio, InverseDb };
struct Parameter {
  std::string id,name,label,kind,unit,color;
  int choices=0,minChoice=0;
  Curve curve=Curve::Native;
  double step=.005,fineStep=.001,floor=-80.,range=1.,offset=1.,finiteMax=.98;
};
inline double real(const std::string& s,double lo,double hi,double def){
  if(s.empty())return def;
  size_t n=0;double v=std::stod(s,&n);
  if(n!=s.size()||!std::isfinite(v)||v<lo||v>hi)throw std::runtime_error("Invalid curve numeric attribute");
  return v;
}
inline bool curved(const Parameter* p){return p&&p->curve!=Curve::Native;}
inline void readCurve(const Node& n,Parameter& p){
  auto c=n.get("curve");
  if(c.empty()||c=="native")return;
  if(p.kind!="continuous")throw std::runtime_error("Curve requires a continuous parameter");
  if(c=="amplitude_db"){
    p.curve=Curve::AmplitudeDb;
    p.step=real(n.get("step"),.001,12.,.5);
    p.fineStep=real(n.get("fineStep"),.001,12.,.1);
    p.floor=real(n.get("floor"),-140.,-20.,-80.);
  }else if(c=="logarithmic"){
    p.curve=Curve::Logarithmic;
    if(n.get("range").empty()||n.get("offset").empty())throw std::runtime_error("Logarithmic curve needs range and offset");
    p.range=real(n.get("range"),.001,1000000.,1.);
    p.offset=real(n.get("offset"),.000001,p.range,1.);
    p.step=real(n.get("step"),.000001,.1,.005);
    p.fineStep=real(n.get("fineStep"),.000001,.1,.001);
  }else if(c=="ratio"){
    p.curve=Curve::Ratio;
    p.range=real(n.get("range"),1.,10000.,99.);
    p.finiteMax=real(n.get("finiteMax"),.5,.999,.98);
    p.step=real(n.get("step"),.000001,.1,.005);
    p.fineStep=real(n.get("fineStep"),.000001,.1,.001);
  }else if(c=="inverse_db"){
    p.curve=Curve::InverseDb;
    p.step=real(n.get("step"),.001,12.,.5);
    p.fineStep=real(n.get("fineStep"),.001,12.,.1);
    p.floor=real(n.get("floor"),-140.,-20.,-94.);
  }else throw std::runtime_error("Unknown encoder curve: "+c);
  if(p.fineStep>p.step)throw std::runtime_error("Fine step exceeds normal step");
}
// Visual control coordinate is separate from the host's normalized DSP
// value. Use this pair for knobs, bars and absolute-position edits alike.
// The finite dB range reserves one normal detent for the special endpoint.
inline double dbFloorNorm(const Parameter& p){
  return std::pow(10.,(p.curve==Curve::AmplitudeDb?p.floor-20.*std::log10(2.):p.floor)/20.);
}
inline double displayPosition(double n,const Parameter* p){
  n=std::clamp(n,0.,1.);
  if(!curved(p))return n;
  if(p->curve==Curve::AmplitudeDb||p->curve==Curve::InverseDb){
    const double bottom=dbFloorNorm(*p),span=-20.*std::log10(bottom);
    if(n<bottom)return 0.;
    return std::clamp((p->step+20.*std::log10(n/bottom))/(span+p->step),0.,1.);
  }
  if(p->curve==Curve::Logarithmic){
    const double k=p->range/p->offset;
    return std::clamp(std::log1p(n*k)/std::log1p(k),0.,1.);
  }
  if(p->curve==Curve::Ratio){
    if(n>p->finiteMax*(1.+1.e-9))return 1.;
    return std::clamp(std::log1p(n*p->range)/std::log1p(p->range*p->finiteMax)/(1.+p->step),0.,1.);
  }
  return n;
}
inline double nativePosition(double x,const Parameter* p){
  x=std::clamp(x,0.,1.);
  if(!curved(p))return x;
  if(p->curve==Curve::AmplitudeDb||p->curve==Curve::InverseDb){
    const double bottom=dbFloorNorm(*p),span=-20.*std::log10(bottom);
    const double pos=x*(span+p->step);
    if(pos<p->step*.5)return 0.;
    return std::clamp(bottom*std::pow(10.,std::max(0.,pos-p->step)/20.),bottom,1.);
  }
  if(p->curve==Curve::Logarithmic){
    const double k=p->range/p->offset;
    return std::clamp(std::expm1(x*std::log1p(k))/k,0.,1.);
  }
  if(p->curve==Curve::Ratio){
    const double y=x*(1.+p->step);
    if(y>1.+p->step*.5)return 1.;
    return std::clamp(std::expm1(std::min(1.,y)*std::log1p(p->range*p->finiteMax))/p->range,0.,p->finiteMax);
  }
  return x;
}
inline double encoderStep(double n,int ticks,bool fine,const Parameter* p){
  n=std::clamp(n,0.,1.);
  if(!ticks)return n;
  if(p&&p->choices>1){
    const int max=p->choices-1;
    return std::clamp((int)std::lround(n*max)+ticks,p->minChoice,max)/(double)max;
  }
  if(!curved(p))return std::clamp(n+ticks*(fine?.001:.005),0.,1.);
  double d=fine?p->fineStep:p->step;
  // Amplitude dB and inverse release dB/sec share a relative logarithm.
  // Zero retains its special -inf / +inf meaning. Positive turns always
  // increase normalized value, including the descending ReaLimit rate.
  if(p->curve==Curve::AmplitudeDb||p->curve==Curve::InverseDb){
    const double minN=dbFloorNorm(*p);
    while(ticks>0){n=n<minN?minN:std::min(1.,n*std::pow(10.,d/20.));--ticks;}
    while(ticks<0){n=n<=minN*(1.+1.e-6)?0.:std::max(minN,n*std::pow(10.,-d/20.));++ticks;}
    return n;
  }
  if(p->curve==Curve::Logarithmic){
    const double k=p->range/p->offset, span=std::log1p(k);
    double x=std::clamp(std::log1p(n*k)/span+ticks*d,0.,1.);
    return std::clamp(std::expm1(x*span)/k,0.,1.);
  }
  if(p->curve==Curve::Ratio){
    const double span=std::log1p(p->range*p->finiteMax);
    // Keep infinity as a separate endpoint and skip the native plateau.
    while(ticks>0){if(n>=p->finiteMax*(1.-1.e-9))n=1.;else n=std::min(p->finiteMax,std::expm1(std::log1p(n*p->range)+d*span)/p->range);--ticks;}
    while(ticks<0){if(n>p->finiteMax*(1.+1.e-9))n=p->finiteMax;else n=std::max(0.,std::expm1(std::log1p(n*p->range)-d*span)/p->range);++ticks;}
    return n;
  }
  return n;
}
struct Encoder {std::string param,push;};
// Visual positions and hardware assignments are separate contracts.
// The key is the literal 1-based ChannelSettings row and column, not
// a packed list: intentional empty cells must remain empty.
struct SettingsLayout {
  std::map<std::pair<int,int>,std::string> knobs;
  std::multimap<std::string,std::string> switches; // anchor parameter -> switch parameter
  int rows=0;
  // Compact rack preview: first four declared knob cells in row-major
  // order. Anchored switches are not additional preview controls.
  std::vector<std::string> inlineKnobs()const{
    std::vector<std::string> ids;
    for(const auto& cell:knobs){if(ids.size()==4)break;ids.push_back(cell.second);}
    return ids;
  }
};
struct Model {
  std::string id,name,original,identity,meter,meterKey,meterIdent,meterName;
  int role=-1;
  std::map<std::string,Parameter> params;
  std::array<std::string,2> in,inSwitch;
  std::array<Encoder,8> normal,alt;
  SettingsLayout settings;
  const Parameter* param(const std::string& id)const{auto i=params.find(id);return i==params.end()?nullptr:&i->second;}
};
inline int integer(const std::string& s,int lo,int hi,int def=-1){
  if(s.empty()&&def>=0)return def;
  size_t n=0;int v=std::stoi(s,&n);if(n!=s.size()||v<lo||v>hi)throw std::runtime_error("Integer outside map range");return v;
}
inline std::vector<Model> parse(const std::string& text){
  auto root=Reader{text}.read();
  if(root.name!="ChannelStrip"||root.get("version")!="1")throw std::runtime_error("Unsupported map version");
  std::vector<Model> out;
  auto need=[](bool b){if(!b)throw std::runtime_error("Invalid or duplicate module mapping");};
  for(const auto& n:root.children){
    need(n.name=="Module");Model m;m.id=n.get("id");m.name=n.get("name");m.original=n.get("originalName");m.identity=n.get("identitySuffix");
    const std::string role=n.get("role");const char* roles[]={"GATE","COMP","TOOLS","SAT","LIMIT"};for(int i=0;i<5;++i)if(role==roles[i])m.role=i;
    need(m.role>=0&&!m.id.empty()&&!m.name.empty()&&!m.original.empty()&&!m.identity.empty());
    for(auto& x:out)need(x.id!=m.id&&x.identity!=m.identity);
    auto ps=n.child("Parameters"),f=n.child("Focus"),cs=n.child("ChannelSettings"),in=n.child("Inline"),meter=n.child("Meter");
    need(ps&&f&&cs&&in&&meter);
    for(auto& p:ps->children){Parameter a;a.id=p.get("id");a.name=p.get("name");a.label=p.get("label");a.kind=p.get("kind");a.unit=p.get("unit");a.color=p.get("color");
      need(p.name=="Parameter"&&!a.id.empty()&&!a.name.empty()&&!a.label.empty());
      need(a.kind=="continuous"||a.kind=="toggle"||a.kind=="choice");
      a.choices=integer(p.get("choices"),0,128,a.kind=="toggle"?2:0);a.minChoice=integer(p.get("minChoice"),0,127,0);
      need((a.kind=="continuous"&&a.choices==0)||(a.choices>=2&&a.minChoice<a.choices));
      readCurve(p,a);
      need(m.params.emplace(a.id,a).second);}
    m.meter=meter->get("source");m.meterKey=meter->get("key");m.meterIdent=meter->get("ident");m.meterName=meter->get("name");
    need(m.meter=="host_named_config"||m.meter=="parameter"||m.meter=="native_mixer_only"||m.meter=="unavailable"||m.meter=="not_applicable");
    if(m.meter=="parameter")need(!m.meterIdent.empty()&&!m.meterName.empty()&&!m.param(m.meterIdent));
    if(m.meter=="host_named_config")need(m.meterKey=="GainReduction_dB");
    need(in->get("from")=="ChannelSettings"&&in->get("press")=="module_bypass");
    const int row=integer(in->get("row"),1,32);
    std::map<std::string,bool> visualParams;
    for(auto& k:cs->children){auto id=k.get("param");need(m.param(id)!=nullptr);
      if(k.name=="Knob"){
        int r=integer(k.get("row"),1,32),c=integer(k.get("column"),1,2);
        need(m.settings.knobs.emplace(std::make_pair(r,c),id).second);
        need(visualParams.emplace(id,true).second);
        m.settings.rows=std::max(m.settings.rows,r);
        if(r==row)m.in[c-1]=id;
      }else if(k.name=="Switch"){
        const auto anchor=k.get("anchor");
        need(m.param(anchor)!=nullptr&&m.param(id)->kind=="toggle");
        need(visualParams.emplace(id,false).second);
        m.settings.switches.emplace(anchor,id);
      }else need(false);}
    for(const auto& sw:m.settings.switches){
      auto anchor=visualParams.find(sw.first);need(anchor!=visualParams.end()&&anchor->second);
    }
    need(!m.in[0].empty()&&!m.in[1].empty());
    for(auto& k:cs->children)if(k.name=="Switch")for(int i=0;i<2;++i)if(k.get("anchor")==m.in[i]){need(m.inSwitch[i].empty());m.inSwitch[i]=k.get("param");}
    bool type=false;
    for(auto& e:f->children){need(e.name=="Encoder");int i=integer(e.get("slot"),1,8)-1;auto layer=e.get("layer");need(layer.empty()||layer=="alt");
      if(i==0){need(!type&&layer.empty()&&e.get("turn")=="module_type"&&e.get("press")=="module_bypass");type=true;continue;}
      auto& cell=(layer=="alt"?m.alt:m.normal)[i];need(cell.param.empty());cell.param=e.get("param");cell.push=e.get("push");
      need(m.param(cell.param)!=nullptr);if(!cell.push.empty())need(m.param(cell.push)!=nullptr&&m.param(cell.push)->kind=="toggle");}
    need(type);out.push_back(std::move(m));
  }
  if(out.empty()||out.size()>128)throw std::runtime_error("Empty or oversized module map");
  return out;
}
inline std::vector<Model> load(const std::string& path){
  std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot open "+path);
  std::ostringstream b;b<<f.rdbuf();auto s=b.str();if(s.size()>1024*1024)throw std::runtime_error("Module XML too large");return parse(s);
}
} // namespace StripXML
