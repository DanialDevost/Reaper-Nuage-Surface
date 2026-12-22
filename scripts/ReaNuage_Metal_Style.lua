-- Shared metallic rack/button faces for ReaNuage's ReaImGui windows.
-- Native ImGui widgets retain their IDs, hit testing, navigation and state.
-- Match the MixConsole's nuageHeader / consoleRackHeader colour calculation.
local M={}
local function rgb(r,g,b) return (r<<24)|(g<<16)|(b<<8)|255 end
local function channel(c,s) return (c>>s)&255 end
local function mix(a,b,t)
 local function m(s) return math.floor(channel(a,s)*(1-t)+channel(b,s)*t+.5) end
 return rgb(m(24),m(16),m(8))
end
local function shade(c,n)
 local function q(s) return math.max(0,math.min(255,channel(c,s)+n)) end
 return rgb(q(24),q(16),q(8))
end
local function ink(c)
 return 299*channel(c,24)+587*channel(c,16)+114*channel(c,8)>145000 and 0x121619ff or 0xebeff2ff
end
local function theme(r,key,fallback)
 local v=r.GetThemeColor and r.GetThemeColor(key,0) or -1
 if not v or v<0 then return fallback end
 local rr,gg,bb=r.ColorFromNative(v);return rgb(rr,gg,bb)
end
function M.new(r,ctx,C)
 local S={}
 local rack,slot=C.panel,C.empty
 local head=0x9da3a8ff
 function S.refresh(rackBG,slotBG)
  rack,slot=rackBG,slotBG
  local ti=theme(r,'col_main_text2',0xaebecaff)
  local lane=theme(r,'col_tr1_bg',C.bg)
  head=mix(mix(C.bg,lane,.30),mix(ti,ink(C.bg),.70),.63)
 end
 local function gradient(dl,x,y,x2,y2,top,bottom)
  if x2<=x or y2<=y then return end
  if r.ImGui_DrawList_AddRectFilledMultiColor then
   r.ImGui_DrawList_AddRectFilledMultiColor(dl,x,y,x2,y2,top,top,bottom,bottom)
  else
   local n=math.min(12,math.max(1,math.floor(y2-y)))
   for j=0,n-1 do r.ImGui_DrawList_AddRectFilled(dl,x,y+(y2-y)*j/n,x2,y+(y2-y)*(j+1)/n,mix(top,bottom,n>1 and j/(n-1) or 0)) end
  end
 end
 local function face(dl,x,y,x2,y2,col,mode,hover,pressed,focused)
  if x2-x<2 or y2-y<2 then return ink(col or head) end
  local neutral=not col or col==C.empty or col==C.dark or col==C.panel or col==rack or col==slot
  local c
  if mode=='header' or mode=='tabOn' then c=shade(head,8)
  elseif mode=='tabOff' then c=shade(head,-25)
  elseif mode=='slot' then c=neutral and shade(C.bg,-20) or col
  elseif mode=='track' then c=col or shade(head,-3)
  else c=neutral and shade(head,-3) or col end
  if pressed then c=shade(c,-13) elseif hover then c=shade(c,10) end
  local t,b
  if mode=='header' then t,b=shade(c,4),shade(c,-3)
  elseif mode=='slot' then t,b=shade(c,5),shade(c,-9)
  elseif mode=='track' then t,b=shade(c,6),shade(c,-7)
  else t,b=shade(c,13),shade(c,-12) end
  local edge=shade(c,-32)
  r.ImGui_DrawList_AddRectFilled(dl,x,y,x2,y2,edge)
  gradient(dl,x+1,y+1,x2-1,y2-1,t,b)
  if x2-x>=5 and y2-y>=5 then
   r.ImGui_DrawList_AddLine(dl,x+1,y+1,x2-1,y+1,shade(t,12),1)
   r.ImGui_DrawList_AddLine(dl,x+1,y2-2,x2-1,y2-2,shade(b,-12),1)
  end
  if focused then r.ImGui_DrawList_AddRect(dl,x+.5,y+.5,x2-.5,y2-.5,mix(c,ink(c),.65),0,0,1) end
  return ink(c)
 end
 local function text(dl,label,x,y,x2,y2,col,left)
  local visible=label:match('^(.-)##') or label
  if visible=='' or x2-x<5 or y2-y<4 then return end
  local tw,th=r.ImGui_CalcTextSize(ctx,visible)
  local tx=left and x+4 or x+math.max(3,(x2-x-tw)/2)
  local ty=y+math.max(0,(y2-y-th)/2)
  r.ImGui_DrawList_PushClipRect(dl,x+2,y,x2-2,y2,true)
  r.ImGui_DrawList_AddText(dl,tx,ty,col,visible)
  r.ImGui_DrawList_PopClipRect(dl)
 end
 local function itemRect()
  if r.ImGui_IsItemVisible and not r.ImGui_IsItemVisible(ctx) then return end
  local x,y=r.ImGui_GetItemRectMin(ctx);local x2,y2=r.ImGui_GetItemRectMax(ctx)
  return x,y,x2,y2
 end
 function S.button(label,w,h,col,mode)
  -- Draw over the completed widget: actual ImGui sizing and event handling
  -- stay intact, including tooltips, context popups and drag/drop sources.
  local clicked=r.ImGui_Button(ctx,label,w or 0,h or 0)
  local x,y,x2,y2=itemRect()
  if x then
   local dl=r.ImGui_GetWindowDrawList(ctx)
   local fg=face(dl,x,y,x2,y2,col,mode,r.ImGui_IsItemHovered(ctx),r.ImGui_IsItemActive(ctx),r.ImGui_IsItemFocused and r.ImGui_IsItemFocused(ctx))
   text(dl,label,x,y,x2,y2,fg,false)
  end
  return clicked
 end
 function S.header(label,w,h,indicator)
  w=math.max(1,w or r.ImGui_GetContentRegionAvail(ctx));h=h or 25
  local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx)
  local fg=face(dl,x,y,x+w,y+h,nil,'header')
  if indicator and w>4 then r.ImGui_DrawList_AddRectFilled(dl,x+2,y+1,x+w-2,y+3,indicator) end
  text(dl,label,x,y,x+w,y+h,fg,false)
  r.ImGui_Dummy(ctx,w,h)
 end
 function S.collapse(label)
  local expanded=r.ImGui_CollapsingHeader(ctx,label)
  local x,y,x2,y2=itemRect()
  if x then
   local dl=r.ImGui_GetWindowDrawList(ctx)
   local fg=face(dl,x,y,x2,y2,nil,'header',r.ImGui_IsItemHovered(ctx),false,r.ImGui_IsItemFocused and r.ImGui_IsItemFocused(ctx))
   local cy=(y+y2)/2
   local lamp=expanded and mix(head,C.eq,.65) or mix(head,ink(ink(head)),.65)
   r.ImGui_DrawList_AddCircleFilled(dl,x+8,cy,3.5,lamp)
   text(dl,(expanded and '-  ' or '+  ')..label,x+12,y,x2,y2,fg,true)
  end
  return expanded
 end
 function S.slotback(w,h,col)
  local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx)
  local neutral=not col or col==slot or col==C.empty
  local c=neutral and shade(C.bg,-22) or mix(shade(C.bg,-22),col,.32)
  face(dl,x,y,x+w,y+h,c,'slot')
 end
 return S
end
return M
