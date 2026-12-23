#pragma once
// Read-only, bounded classic ZIP reader for theme assets (stored and DEFLATE).
// Central directory offsets allow arbitrary order, comments and data descriptors.
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
namespace ThemeZip {
using Bytes=std::vector<uint8_t>;
inline uint32_t u16(const Bytes& b,size_t p){if(p>b.size()||b.size()-p<2)throw std::runtime_error("zip bounds");return uint32_t(b[p])|(uint32_t(b[p+1])<<8);}
inline uint32_t u32(const Bytes& b,size_t p){return u16(b,p)|(u16(b,p+2)<<16);}
inline uint32_t crc(const Bytes& b){uint32_t c=~0u;for(auto v:b){c^=v;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);}return ~c;}
struct Bits{
 const uint8_t* data;size_t size,pos=0;uint32_t buf=0;int n=0;
 unsigned read(int k){while(n<k){if(pos>=size)throw std::runtime_error("deflate EOF");buf|=uint32_t(data[pos++])<<n;n+=8;}unsigned v=buf&((1u<<k)-1);buf>>=k;n-=k;return v;}
 void align(){buf=0;n=0;}
};
struct Tree{
 std::map<unsigned,int> codes;
 explicit Tree(const std::vector<int>& lengths){unsigned counts[16]{},next[16]{};for(int n:lengths){if(n<0||n>15)throw std::runtime_error("deflate length");if(n)++counts[n];}
 unsigned c=0;for(int n=1;n<=15;++n){c=(c+counts[n-1])<<1;if(c+counts[n]>(1u<<n))throw std::runtime_error("deflate tree");next[n]=c;}
 for(size_t i=0;i<lengths.size();++i){int n=lengths[i];if(n)codes[(1u<<n)|next[n]++]=(int)i;}}
 int symbol(Bits& b)const{unsigned c=1;for(int i=0;i<15;++i){c=(c<<1)|b.read(1);auto it=codes.find(c);if(it!=codes.end())return it->second;}throw std::runtime_error("deflate symbol");}
};
inline Bytes inflate(const uint8_t* src,size_t size,size_t limit){
 Bits b{src,size};Bytes out;out.reserve(limit);auto put=[&](uint8_t v){if(out.size()>=limit)throw std::runtime_error("deflate size");out.push_back(v);};
 const int lb[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
 const int db[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
 bool last=false;do{last=b.read(1)!=0;unsigned type=b.read(2);
 if(type==0){b.align();unsigned n=b.read(16);if(b.read(16)!=(n^65535u))throw std::runtime_error("deflate block");for(unsigned j=0;j<n;++j)put((uint8_t)b.read(8));continue;}
 std::vector<int> l,d;
 if(type==1){for(int j=0;j<288;++j)l.push_back(j<144?8:j<256?9:j<280?7:8);d.assign(32,5);}
 else if(type==2){unsigned nl=b.read(5)+257,nd=b.read(5)+1,nc=b.read(4)+4;const int order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};std::vector<int> cl(19),all;
 for(unsigned i=0;i<nc;++i)cl[order[i]]=b.read(3);Tree ct(cl);
 while(all.size()<nl+nd){int v=ct.symbol(b);if(v<16){all.push_back(v);continue;} unsigned n=0;int val=0;
 if(v==16){if(all.empty())throw std::runtime_error("deflate repeat");val=all.back();n=b.read(2)+3;}else if(v==17)n=b.read(3)+3;else if(v==18)n=b.read(7)+11;else throw std::runtime_error("deflate repeat");
 if(all.size()+n>nl+nd)throw std::runtime_error("deflate repeat overflow");all.insert(all.end(),n,val);}
 l.assign(all.begin(),all.begin()+nl);d.assign(all.begin()+nl,all.end());}
 else throw std::runtime_error("deflate type");
 Tree lt(l),dt(d);for(;;){int v=lt.symbol(b);if(v<256){put((uint8_t)v);continue;}if(v==256)break;
 int i=v-257;if(i<0||i>=29)throw std::runtime_error("deflate len");unsigned n=lb[i]+b.read(i<8||i==28?0:(i-4)/4);
 int j=dt.symbol(b);if(j<0||j>=30)throw std::runtime_error("deflate dist");unsigned dist=db[j]+b.read(j<4?0:(j-2)/2);
 if(dist>out.size())throw std::runtime_error("deflate reference");while(n--)put(out[out.size()-dist]);}
 }while(!last);if(out.size()!=limit)throw std::runtime_error("deflate size mismatch");return out;
}
struct Entry{size_t offset,compressed,size;uint32_t checksum,method,flags;};
struct Archive{
 Bytes data;std::map<std::string,Entry> entries;
 bool parse(Bytes bytes){try{data=std::move(bytes);entries.clear();if(data.size()<22)return false;size_t e=data.size()-22,low=e>65535?e-65535:0;
 for(;;){if(u32(data,e)==0x06054b50u&&e+22+u16(data,e+20)==data.size())break;if(e==low)return false;--e;}
 if(u16(data,e+4)||u16(data,e+6)||u16(data,e+8)!=u16(data,e+10))return false;
 size_t p=u32(data,e+16),cd=p;if(p>e||u32(data,e+12)!=e-p)return false;unsigned count=u16(data,e+10);if(count==65535)return false;
 for(unsigned j=0;j<count;++j){if(p>e||e-p<46||u32(data,p)!=0x02014b50u)return false;
 size_t nl=u16(data,p+28),xl=u16(data,p+30),cl=u16(data,p+32),lp=u32(data,p+42);
 if(nl+xl+cl>e-p-46||lp>cd||cd-lp<30||u32(data,lp)!=0x04034b50u||u16(data,p+34))return false;
 std::string name((char*)data.data()+p+46,nl);
 size_t ln=u16(data,lp+26),lx=u16(data,lp+28),start=lp+30+ln+lx;
 Entry a{start,u32(data,p+20),u32(data,p+24),u32(data,p+16),u16(data,p+10),u16(data,p+8)};
 if(start>cd||a.compressed>cd-start||ln!=nl||std::string((char*)data.data()+lp+30,ln)!=name||u16(data,lp+8)!=a.method||u16(data,lp+6)!=a.flags)return false;
 if(!entries.emplace(name,a).second)return false;p+=46+nl+xl+cl;}return p==e;
 }catch(...){entries.clear();return false;}}
 Bytes get(const std::string& name,size_t limit=16*1024*1024)const{try{auto it=entries.find(name);if(it==entries.end())return {};const Entry& a=it->second;
 if((a.flags&1)||a.size>limit)return {};Bytes b;
 if(a.method==0&&a.compressed==a.size)b.assign(data.begin()+a.offset,data.begin()+a.offset+a.size);
 else if(a.method==8)b=inflate(data.data()+a.offset,a.compressed,a.size);else return {};
 if(crc(b)!=a.checksum)return {};return b;}catch(...){return {};}}
};
}
