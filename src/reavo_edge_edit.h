#pragma once
#include <cmath>
namespace ReaVoEdgeEdit {
enum class Choice { Clip, Head, Tail };
enum class Edge { Head, Tail };
inline bool intersects(double start,double end,double cursor){
 return std::isfinite(start)&&std::isfinite(end)&&std::isfinite(cursor)&&end>start&&cursor>=start&&cursor<=end;
}
inline Edge pick(Choice choice,double start,double end,double cursor){
 if(choice==Choice::Head)return Edge::Head;
 if(choice==Choice::Tail)return Edge::Tail;
 return cursor-start<=end-cursor?Edge::Head:Edge::Tail;
}
}
