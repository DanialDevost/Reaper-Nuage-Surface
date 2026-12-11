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
struct Parameter {std::string id,name,label,kind,unit,color;int choices=0,minChoice=0;};
struct Encoder {std::string param,push;};
struct Model {
  std::string id,name,original,identity,meter,meterKey,meterIdent,meterName;
  int role=-1;
  std::map<std::string,Parameter> params;
  std::array<std::string,2> in,inSwitch;
  std::array<Encoder,8> normal,alt;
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
      need(m.params.emplace(a.id,a).second);}
    m.meter=meter->get("source");m.meterKey=meter->get("key");m.meterIdent=meter->get("ident");m.meterName=meter->get("name");
    need(m.meter=="host_named_config"||m.meter=="parameter"||m.meter=="native_mixer_only"||m.meter=="unavailable"||m.meter=="not_applicable");
    if(m.meter=="parameter")need(!m.meterIdent.empty()&&!m.meterName.empty()&&!m.param(m.meterIdent));
    if(m.meter=="host_named_config")need(m.meterKey=="GainReduction_dB");
    need(in->get("from")=="ChannelSettings"&&in->get("press")=="module_bypass");
    const int row=integer(in->get("row"),1,32);
    std::map<std::pair<int,int>,std::string> knobs;
    for(auto& k:cs->children){auto id=k.get("param");need(m.param(id)!=nullptr);
      if(k.name=="Knob"){int r=integer(k.get("row"),1,32),c=integer(k.get("column"),1,2);need(knobs.emplace(std::make_pair(r,c),id).second);if(r==row)m.in[c-1]=id;}
      else if(k.name=="Switch")need(m.param(k.get("anchor"))!=nullptr&&m.param(id)->kind=="toggle");else need(false);}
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
