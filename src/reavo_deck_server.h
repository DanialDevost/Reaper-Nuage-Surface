#pragma once
// Network I/O exclusively on a worker. Host state is snapshots/queued
// commands; no worker calls REAPER or owns host pointers.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <utility>
#include "reavo_deck_protocol.h"
namespace ReaVoDeckNet {
#ifdef _WIN32
using Socket=SOCKET;constexpr Socket Invalid=INVALID_SOCKET;
inline void closeSocket(Socket s){closesocket(s);}
inline bool nonblock(Socket s){u_long n=1;return ioctlsocket(s,FIONBIO,&n)==0;}
inline bool again(){return WSAGetLastError()==WSAEWOULDBLOCK;}
#else
using Socket=int;constexpr Socket Invalid=-1;
inline void closeSocket(Socket s){close(s);}
inline bool nonblock(Socket s){return fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK)==0;}
inline bool again(){return errno==EAGAIN||errno==EWOULDBLOCK;}
#endif
inline bool wait(Socket s,bool write,int ms){fd_set set;FD_ZERO(&set);FD_SET(s,&set);timeval tv{ms/1000,(ms%1000)*1000};
#ifdef _WIN32
 return select(0,write?nullptr:&set,write?&set:nullptr,nullptr,&tv)>0;
#else
 return select(s+1,write?nullptr:&set,write?&set:nullptr,nullptr,&tv)>0;
#endif
}
struct Batch{uint64_t session=0;std::vector<int> keys;};
class Server{
 using Clock=std::chrono::steady_clock;
 std::atomic<bool> stopping{false};
 std::thread worker;std::mutex mutex;
 uint64_t serial=0,session=0;std::vector<int> pending;std::string snapshot;
 Socket listener=Invalid;
 bool sendAll(Socket s,const std::string& data){
  size_t offset=0;auto deadline=Clock::now()+std::chrono::seconds(2);
  while(offset<data.size()&&!stopping&&Clock::now()<deadline){
   if(!wait(s,true,30))continue;
#ifdef _WIN32
   int n=send(s,data.data()+offset,(int)std::min<size_t>(data.size()-offset,65536),0);
#else
   auto n=send(s,data.data()+offset,std::min<size_t>(data.size()-offset,65536),MSG_NOSIGNAL);
#endif
   if(n<0&&again())continue;
   if(n<=0)return false;
   offset+=(size_t)n;
  }return offset==data.size();
 }
 bool receive(Socket s,std::string& b){char buf[4096];auto n=recv(s,buf,sizeof(buf),0);
  if(n<0&&again())return true;
  if(n<=0)return false;
  b.append(buf,(size_t)n);return b.size()<=16384;}
 void disconnect(){std::lock_guard<std::mutex> l(mutex);session=0;pending.clear();snapshot.clear();}
 void client(Socket s){
  if(!nonblock(s))return;
  std::string b;auto deadline=Clock::now()+std::chrono::seconds(5);
  size_t end=std::string::npos;
  while(!stopping&&Clock::now()<deadline){
   if(wait(s,false,30)&&!receive(s,b))return;
   end=b.find("\r\n\r\n");if(end!=std::string::npos)break;if(b.size()>8192)return;
  }
  if(end==std::string::npos||end>8192)return;
  auto reply=ReaVoDeckProtocol::handshake(b.substr(0,end+4));if(reply.empty()||!sendAll(s,reply))return;
  b.erase(0,end+4);bool hello=false;std::string sent;deadline=Clock::now()+std::chrono::seconds(5);
  while(!stopping){
   if(!hello&&Clock::now()>deadline)return;
   if(wait(s,false,25)&&!receive(s,b))return;
   for(int i=0;i<128;++i){
    unsigned char op=0;std::string p;auto parsed=ReaVoDeckProtocol::decode(b,op,p);
    if(parsed==ReaVoDeckProtocol::Parse::Need)break;
    if(parsed==ReaVoDeckProtocol::Parse::Bad)return;
    if(op==8){sendAll(s,ReaVoDeckProtocol::frame(8,p));return;}
    if(op==9){if(!sendAll(s,ReaVoDeckProtocol::frame(10,p)))return;continue;}if(op==10)continue;
    auto cmd=ReaVoDeckProtocol::command(p);
    if(!hello){if(cmd.kind!=ReaVoDeckProtocol::Kind::Hello)return;std::lock_guard<std::mutex> l(mutex);session=++serial;pending.clear();snapshot.clear();hello=true;continue;}
    if(cmd.kind==ReaVoDeckProtocol::Kind::Down){std::lock_guard<std::mutex> l(mutex);if(pending.size()>=64)return;pending.push_back(cmd.index);}
   }
   if(hello){std::string fresh;{std::lock_guard<std::mutex> l(mutex);fresh=snapshot;}
    if(!fresh.empty()&&fresh!=sent){if(!sendAll(s,ReaVoDeckProtocol::frame(1,fresh)))return;sent=std::move(fresh);}
   }
  }
 }
 void run(){
  while(!stopping){if(!wait(listener,false,30))continue;Socket s=::accept(listener,nullptr,nullptr);if(s==Invalid)continue;
   try{client(s);}catch(...){/* malformed/closed clients never terminate REAPER */}
   disconnect();closeSocket(s);
  }
 }
public:
 ~Server(){stop();}
 bool start(unsigned short port=17890){
  if(worker.joinable())return true;
#ifdef _WIN32
  WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return false;
#endif
  listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  if(listener!=Invalid){
#ifdef _WIN32
   BOOL exclusive=TRUE;setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char*)&exclusive,sizeof(exclusive));
#else
   int reuse=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse));
#endif
   sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(port);addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
   if(bind(listener,(sockaddr*)&addr,sizeof(addr))==0&&listen(listener,2)==0&&nonblock(listener)){
    stopping=false;try{worker=std::thread([this]{run();});return true;}catch(...){}
   }
   closeSocket(listener);listener=Invalid;
  }
#ifdef _WIN32
  WSACleanup();
#endif
  return false;
 }
 void stop(){if(!worker.joinable())return;stopping=true;worker.join();closeSocket(listener);listener=Invalid;disconnect();
#ifdef _WIN32
  WSACleanup();
#endif
 }
 Batch take(){std::lock_guard<std::mutex> l(mutex);Batch b{session,{}};b.keys.swap(pending);return b;}
 bool alive(uint64_t id){std::lock_guard<std::mutex> l(mutex);return id&&id==session;}
 void publish(uint64_t id,std::string value){std::lock_guard<std::mutex> l(mutex);if(id&&id==session)snapshot=std::move(value);}
};
}
