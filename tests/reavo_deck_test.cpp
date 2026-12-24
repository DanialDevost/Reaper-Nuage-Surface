#include "../src/reavo_deck_server.h"
#include "../src/reavo_deck_monitor.h"
#include <iostream>
#include <stdexcept>
using namespace ReaVoDeckProtocol;
using namespace ReaVoDeckMonitor;
namespace net=ReaVoDeckNet;
static void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static std::string masked(int opcode,const std::string& p){
 std::string b; b+=char(128|opcode);b+=char(128|p.size());b+="abcd";
 for(size_t i=0;i<p.size();++i)b+=char(p[i]^"abcd"[i%4]);
 return b;
}
static void sendText(net::Socket s,const std::string& b){
 size_t p=0;while(p<b.size()){auto n=send(s,b.data()+p,(int)(b.size()-p),0);check(n>0,"send");p+=n;}
}
static std::string readUntil(net::Socket s,const std::string& until){
 std::string b;auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
 while(std::chrono::steady_clock::now()<deadline){if(!net::wait(s,false,30))continue;char c[8192];auto n=recv(s,c,sizeof(c),0);if(n<=0)break;b.append(c,n);if(b.find(until)!=std::string::npos)return b;}
 throw std::runtime_error("read timeout/closed: "+until);
}
static net::Socket connectLocal(unsigned short port){
 auto s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);check(s!=net::Invalid,"socket");sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 check(connect(s,(sockaddr*)&a,sizeof(a))==0,"connect");return s;
}
static const std::string req="GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: keep-alive, Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";
static net::Socket client(unsigned short port){
 auto s=connectLocal(port);sendText(s,req+"\r\n");check(readUntil(s,"\r\n\r\n").find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")!=std::string::npos,"accept response");
 sendText(s,masked(1,"{\"event\":\"hello\",\"version\":1,\"keys\":15}"));return s;
}
template<class F> static void await(F f,const char* what){for(int i=0;i<200;++i){if(f())return;std::this_thread::sleep_for(std::chrono::milliseconds(15));}throw std::runtime_error(what);}
int main(){try{
 check(accept("dGhlIHNhbXBsZSBub25jZQ==")=="s3pPLMBiTxaQ9kYGzzhZRbK+xOo=","RFC accept");
 check(!handshake(req+"\r\n").empty(),"handshake");
 check(handshake(req+"Origin: http://example.com\r\n\r\n").empty(),"origin denied");
 check(command("{\"index\":14,\"event\":\"keyDown\"}").index==14,"key parser");
 check(command("{\"event\":\"keyDown\",\"index\":15}").kind==Kind::Invalid,"out of range");
 check(command("{\"event\":\"keyDown\",\"index\":1,\"index\":2}").kind==Kind::Invalid,"duplicate");
 check(command("{\"event\":\"hello\",\"version\":1,\"keys\":15}").kind==Kind::Hello,"hello");
 auto f=masked(1,"test");unsigned char op;std::string p;auto partial=f.substr(0,5);check(decode(partial,op,p)==Parse::Need,"partial frame");check(decode(f,op,p)==Parse::Good&&op==1&&p=="test","masked");
 f=frame(1,"test");check(decode(f,op,p)==Parse::Bad,"unmasked");
 Navigation nav;State st;auto l=layout(nav,st);check(l[13].op==Op::None&&l[14].op==Op::Mode,"no template");
 st.ready=true;st.studioAvailable=true;st.dimAvailable=true;st.referenceAvailable=true;st.speakerAvailable.fill(true);st.formatAvailable.fill(true);
 st.speakerOn[2]=true;st.mute=true;st.level="-20.0 dB";
 l=layout(nav,st);check(l[2].active&&l[13].active&&l[11].op==Op::Level,"monitor state");
 st.fixed=true;check(layout(nav,st)[11].op==Op::None,"fixed level lock");
 nav.apply(Op::Destination);st.studio=true;l=layout(nav,st);check(l[0].op==Op::None&&l[12].op==Op::None&&l[13].op==Op::Mute,"studio safety");
 nav.apply(Op::SourceMenu);st.sourceAvailable.fill(true);st.sources[0]="Main Mix";st.sourceOn[0]=true;l=layout(nav,st);
 check(l[0].arg==0&&l[0].active&&l[9].op==Op::None,"mix sources");
 nav.apply(Op::Next);l=layout(nav,st);check(l[0].arg==9&&l[11].arg==20,"aux bank");
 nav.apply(Op::Next);l=layout(nav,st);check(l[0].arg==21&&l[2].arg==23&&l[13].op==Op::None,"external bank");
 nav.apply(Op::Back);nav.apply(Op::Mode);check(layout(nav,st)[13].op==Op::Monitor,"global monitor");
 check(serialize(nav,layout(nav,st)).find("\"index\":14")!=std::string::npos,"serialization");
 net::Server server;constexpr unsigned short port=17891;check(server.start(port),"start server");
 auto s=client(port);uint64_t session=0;await([&]{session=server.take().session;return session!=0;},"hello timeout");
 server.publish(session,"{\"event\":\"layout\",\"name\":\"Monitor\"}");check(readUntil(s,"Monitor").find("layout")!=std::string::npos,"state feedback");
 sendText(s,masked(1,"{\"event\":\"keyDown\",\"index\":13}")+masked(1,"{\"event\":\"keyUp\",\"index\":13}"));
 await([&]{auto b=server.take();return b.keys.size()==1&&b.keys[0]==13;},"key event");
 sendText(s,masked(9,"ping"));check(readUntil(s,"ping").find(char(0x8a))!=std::string::npos,"ping pong");
 net::closeSocket(s);await([&]{return !server.alive(session);},"disconnect");
 s=client(port);uint64_t next=0;await([&]{next=server.take().session;return next&&next!=session;},"reconnect");
 check(server.take().keys.empty(),"no stale inputs");net::closeSocket(s);server.stop();
 std::cout<<"ReaVo Deck protocol, monitor model, loopback feedback and reconnect passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
