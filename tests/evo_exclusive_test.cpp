#include "../src/evo_exclusive.h"
#include <vector>
#include <utility>
int main(){
 int routes[]={4,-1,6,8};
 std::vector<std::pair<int,bool>> log;
 auto write=[&](int i,bool b){log.emplace_back(i,b);return true;};
 if(!EvoExclusive::select(routes,4,2,write)||log!=std::vector<std::pair<int,bool>>{{4,true},{8,true},{6,false}})return 1;
 log.clear();routes[1]=-2;
 if(EvoExclusive::select(routes,4,2,write)||!log.empty())return 2;
 routes[1]=-1;
 if(EvoExclusive::select(routes,4,2,[&](int i,bool b){log.emplace_back(i,b);return i!=8;})||log!=std::vector<std::pair<int,bool>>{{4,true},{8,true}})return 3;
 return 0;
}
