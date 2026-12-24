#pragma once
// A small bounded RFC6455 subset for the local ReaVo SDK2 bridge.
// Text messages are deliberately limited to the flat v1 command schema.
#include <array>
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <map>
#include <string>
#include <vector>
namespace ReaVoDeckProtocol {
inline std::string json(const std::string& s) {
 std::string out="\""; const char* hex="0123456789abcdef";
 for(unsigned char c:s){if(c=='"'||c=='\\'){out+='\\';out+=char(c);}
 else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
 else out+=char(c);}
 return out+'"';
}
enum class Kind { Invalid, Hello, Down, Up };
struct Command { Kind kind=Kind::Invalid; int index=-1; };
inline Command command(const std::string& s){
 size_t i=0;auto ws=[&]{while(i<s.size()&&std::isspace((unsigned char)s[i]))++i;};
 auto take=[&](char c){ws();if(i>=s.size()||s[i]!=c)return false;++i;return true;};
 auto str=[&](std::string& o){if(!take('"'))return false;while(i<s.size()&&s[i]!='"'){
  char c=s[i++];if(!std::isalnum((unsigned char)c))return false;o+=c;}return take('"');};
 if(!take('{'))return {};
 std::map<std::string,std::string> fields;
 while(true){std::string k,v;if(!str(k)||!take(':'))return {};ws();
 if(k=="event"){if(!str(v))return {};}else{
  while(i<s.size()&&std::isdigit((unsigned char)s[i])){v+=s[i++];if(v.size()>3)return {};}
  if(v.empty()||(v.size()>1&&v[0]=='0'))return {};
 }
 if(!fields.emplace(k,v).second)return {};
 if(take('}'))break;
 if(!take(',')||fields.size()>=3)return {};
 }
 ws();if(i!=s.size())return {};
 auto e=fields.find("event");if(e==fields.end())return {};
 if(e->second=="hello"&&fields.size()==3&&fields["version"]=="1"&&fields["keys"]=="15")return {Kind::Hello,-1};
 auto n=fields.find("index");if(fields.size()!=2||n==fields.end())return {};
 int idx=0;for(char c:n->second)idx=idx*10+c-'0';if(idx<0||idx>=15)return {};
 if(e->second=="keyDown")return {Kind::Down,idx};
 if(e->second=="keyUp")return {Kind::Up,idx};
 return {};
}
inline uint32_t rol(uint32_t x,int n){return (x<<n)|(x>>(32-n));}
inline std::array<unsigned char,20> sha1(const std::string& s){
 std::vector<unsigned char> b(s.begin(),s.end());uint64_t bits=uint64_t(b.size())*8;
 b.push_back(0x80);while(b.size()%64!=56)b.push_back(0);
 for(int n=7;n>=0;--n)b.push_back((unsigned char)(bits>>(n*8)));
 uint32_t h[5]={0x67452301,0xefcdab89,0x98badcfe,0x10325476,0xc3d2e1f0};
 for(size_t p=0;p<b.size();p+=64){uint32_t w[80]{};
  for(int j=0;j<16;++j)for(int k=0;k<4;++k)w[j]=(w[j]<<8)|b[p+4*j+k];
  for(int j=16;j<80;++j)w[j]=rol(w[j-3]^w[j-8]^w[j-14]^w[j-16],1);
  uint32_t a=h[0],c2=h[1],c=h[2],d=h[3],e=h[4];
  for(int j=0;j<80;++j){uint32_t f,k;if(j<20){f=(c2&c)|(~c2&d);k=0x5a827999;}else if(j<40){f=c2^c^d;k=0x6ed9eba1;}else if(j<60){f=(c2&c)|(c2&d)|(c&d);k=0x8f1bbcdc;}else{f=c2^c^d;k=0xca62c1d6;}
   uint32_t t=rol(a,5)+f+e+k+w[j];e=d;d=c;c=rol(c2,30);c2=a;a=t;}
  h[0]+=a;h[1]+=c2;h[2]+=c;h[3]+=d;h[4]+=e;
 }
 std::array<unsigned char,20> out{};for(int j=0;j<20;++j)out[j]=(unsigned char)(h[j/4]>>(24-8*(j%4)));return out;
}
inline std::string accept(const std::string& key){
 const char* abc="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 auto b=sha1(key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11");std::string o;
 for(size_t i=0;i<b.size();i+=3){unsigned n=unsigned(b[i])<<16;if(i+1<b.size())n|=unsigned(b[i+1])<<8;if(i+2<b.size())n|=b[i+2];o+=abc[(n>>18)&63];o+=abc[(n>>12)&63];o+=i+1<b.size()?abc[(n>>6)&63]:'=';o+=i+2<b.size()?abc[n&63]:'=';}return o;
}
inline std::string lower(std::string s){for(char& c:s)c=char(std::tolower((unsigned char)c));return s;}
inline std::string trim(std::string s){size_t a=s.find_first_not_of(" \t"),b=s.find_last_not_of(" \t");return a==std::string::npos?"":s.substr(a,b-a+1);}
inline std::string handshake(const std::string& request){
 // Browser origins are not authorized to operate the Control Room.
 auto p=request.find("\r\n");if(p==std::string::npos||request.substr(0,p)!="GET / HTTP/1.1")return {};
 std::map<std::string,std::string> h;
 for(size_t i=p+2;i<request.size();){auto end=request.find("\r\n",i);if(end==std::string::npos)return {};if(end==i)break;
 auto line=request.substr(i,end-i);auto sep=line.find(':');if(sep==std::string::npos)return {};
 auto k=lower(trim(line.substr(0,sep)));if(!h.emplace(k,trim(line.substr(sep+1))).second)return {};i=end+2;}
 if(h.count("origin")||lower(h["upgrade"])!="websocket"||h["sec-websocket-version"]!="13")return {};
 bool upgrade=false;auto conn=lower(h["connection"]);while(!conn.empty()){auto comma=conn.find(',');if(trim(conn.substr(0,comma))=="upgrade")upgrade=true;if(comma==std::string::npos)break;conn.erase(0,comma+1);}if(!upgrade)return {};
 auto key=h["sec-websocket-key"];if(key.size()!=24||key.substr(22)!="==")return {};
 for(size_t i=0;i<22;++i)if(!std::isalnum((unsigned char)key[i])&&key[i]!='+'&&key[i]!='/')return {};
 return "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept(key)+"\r\n\r\n";
}
inline std::string frame(unsigned char opcode,const std::string& p){
 std::string o;o+=char(0x80|opcode);
 if(p.size()<126)o+=char(p.size());else if(p.size()<=65535){o+=char(126);o+=char(p.size()>>8);o+=char(p.size());}
 else {o+=char(127);for(int i=7;i>=0;--i)o+=char(uint64_t(p.size())>>(8*i));}
 return o+p;
}
enum class Parse { Need, Good, Bad };
inline Parse decode(std::string& b,unsigned char& op,std::string& p){
 if(b.size()<2)return Parse::Need;
 unsigned char a=b[0],c=b[1];op=a&15;
 if((a&0xf0)!=0x80||!(c&0x80)||(op!=1&&op!=8&&op!=9&&op!=10))return Parse::Bad;
 size_t len=c&127,pos=2;if(len==127)return Parse::Bad;
 if(len==126){if(b.size()<4)return Parse::Need;len=(unsigned char)b[2]*256+(unsigned char)b[3];pos=4;if(len<126)return Parse::Bad;}
 if(len>4096||(op>=8&&len>125)||(op==8&&len==1))return Parse::Bad;
 if(b.size()<pos+4+len)return Parse::Need;
 p.resize(len);for(size_t j=0;j<len;++j)p[j]=b[pos+4+j]^b[pos+j%4];b.erase(0,pos+4+len);return Parse::Good;
}
}
