#pragma once
// A selector must close all other routes before opening the requested route.
// -1 = missing, -2 = ambiguous. Never write if any route is ambiguous.
namespace EvoExclusive {
template<class Mute>
bool select(const int* routes,int count,int chosen,Mute mute){
 if(chosen<0||chosen>=count||routes[chosen]<0)return false;
 for(int i=0;i<count;++i)if(routes[i]<-1)return false;
 for(int i=0;i<count;++i)if(i!=chosen&&routes[i]>=0&&!mute(routes[i],true))return false;
 return mute(routes[chosen],false);
}
}
