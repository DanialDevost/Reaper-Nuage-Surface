#pragma once
// Original ReaVo touchscreen geometry. All coordinates are logical 800 x 480.
namespace ReaVoPadLayout {
struct Box { int x,y,w,h; };
constexpr int Width=800, Height=480, Knobs=8, AuxSlots=12, BusSlots=8;
constexpr int busSlot(int i) { return AuxSlots+i; }
constexpr Box parameter(int i) { return {8+(i%4)*198,294+(i/4)*90,192,58}; }
constexpr Box switchKey(int i,int half=0) { auto p=parameter(i); return {p.x+half*96,p.y+60,half?96:192,26}; }
constexpr Box splitKey(int i,int half) { auto p=parameter(i); return {p.x+half*96,p.y+60,94,26}; }
constexpr Box mode(int i) { return {8+i*98,39,94,29}; }
constexpr Box bus(int i) { return {410+(i%4)*76,172+(i/4)*36,72,32}; }
constexpr Box graph {8,110,392,176};
constexpr Box meter {724,75,68,211};
constexpr bool contains(Box b,int x,int y) { return x>=b.x&&y>=b.y&&x<b.x+b.w&&y<b.y+b.h; }
constexpr bool inside(Box b) { return b.x>=0&&b.y>=0&&b.x+b.w<=Width&&b.y+b.h<=Height&&b.w>0&&b.h>0; }
constexpr bool overlaps(Box a,Box b) { return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h; }
}
