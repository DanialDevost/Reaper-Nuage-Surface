#pragma once
#include <cmath>
namespace ReaVoEdgeEdit {
enum class Choice { Clip, Head, Tail };
enum class Edge { Head, Tail };
// Official ApplyNudge ABI: set (not relative), native left trim/right edge,
// seconds (not milliseconds), no snapping for exact cursor alignment.
struct TrimRequest{int flag,what,units;double value;bool reverse;int copies;};
constexpr TrimRequest trimRequest(Edge edge,double cursor){
 return {1,edge==Edge::Head?1:3,1,cursor,false,0};
}
inline bool edgeAligned(Edge edge,double start,double end,double cursor){
 const double actual=edge==Edge::Head?start:end;
 return std::isfinite(actual)&&std::isfinite(cursor)&&std::abs(actual-cursor)<=0.0001;
}

inline bool intersects(double start,double end,double cursor){
 return std::isfinite(start)&&std::isfinite(end)&&std::isfinite(cursor)&&end>start&&cursor>=start&&cursor<=end;
}
inline Edge pick(Choice choice,double start,double end,double cursor){
 if(choice==Choice::Head)return Edge::Head;
 if(choice==Choice::Tail)return Edge::Tail;
 return cursor-start<=end-cursor?Edge::Head:Edge::Tail;
}
}
