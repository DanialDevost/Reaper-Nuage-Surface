-- @description ReaNuage Channel Settings v0.15 (container-aware)
-- @version 0.15
-- @requires ReaImGui
local r=reaper
local scriptdir=({r.get_action_context()})[2]:match('^(.*[\\/])')
local ok,Strip=pcall(dofile,scriptdir..'ReaNuage_Strip_Container.lua')
if not ok then r.MB('Install ReaNuage_Strip_Container.lua beside this script.\n'..tostring(Strip),'Nuage Channel Settings',0);return end
if not r.ImGui_CreateContext then r.MB('Install ReaImGui via ReaPack.','Nuage Channel Settings',0) return end
local ctx=r.ImGui_CreateContext('Nuage Channel Settings')
local section,cmd=({r.get_action_context()})[3],({r.get_action_context()})[4]
r.SetToggleCommandState(section,cmd,1); r.RefreshToolbar2(section,cmd)
r.atexit(function() r.SetToggleCommandState(section,cmd,0); r.RefreshToolbar2(section,cmd) end)
local function xml(v) return ((v & 0xffffff)<<8)|255 end -- XML signed ARGB -> ImGui RGBA
local C={bg=0x34393fff, panel=0x303940ff, border=0x56626bff, empty=0x38434cff, text=0xcbd4dcff, dark=0x151c21ff, insert=xml(-13659968),send=xml(-13666112),pre=xml(-13647680),cue=xml(-13647704),cuepre=xml(-13647775),direct=xml(-14731968),directsum=xml(-14729152),eq=xml(-14447326),filter=xml(-13582289),gain=xml(-7951168),gate=xml(-11157410),comp=xml(-11761728),sat=xml(-4179655),audio=xml(-5184772),group=xml(-12539675),output=xml(-1952202)}
-- Fixed logical-pixel geometry; independent of available content height.
local WINDOW_W,WINDOW_H=1333,561
local INSERT_H,SEND_H,DIRECT_H,CUE_H=44,44,38,96
local strip,cue=false,false
local plugins,query={},''
local i=0 while r.EnumInstalledFX do local ok,n=r.EnumInstalledFX(i); if not ok then break end plugins[#plugins+1]=n; i=i+1 end
local function db(v) return math.max(-72,20*math.log(math.max(v,0.000001),10)) end
local function amp(v) return v<=-72 and 0 or 10^(v/20) end
local function name(t) local _,n=r.GetTrackName(t);return n end
local function colorbutton(label,w,h,col) r.ImGui_PushStyleColor(ctx,r.ImGui_Col_Button(),col or C.empty); local hit=r.ImGui_Button(ctx,label,w,h);r.ImGui_PopStyleColor(ctx);return hit end
-- Keep occupied but muted slots distinguishable from empty slots.
local function blend(a,b,t)
 local function c(shift) return math.floor(((a>>shift)&255)*(1-t)+((b>>shift)&255)*t+.5) end
 return (c(24)<<24)|(c(16)<<16)|(c(8)<<8)|255
end
local function rackcolor(col,active,occupied)
 return occupied and (active and col or blend(C.empty,col,.35)) or C.empty
end
local function rackpush(col,active)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_FrameBg(),blend(C.empty,col,active and .65 or .25))
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_FrameBgHovered(),blend(C.empty,col,.8))
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_FrameBgActive(),col)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_SliderGrab(),active and blend(col,0xffffffff,.35) or blend(col,C.empty,.4))
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_SliderGrabActive(),blend(col,0xffffffff,.5))
end
-- MeterAppearance PpmMode 1001: inferred +3 dB Digital channel palette.
local meterClip,meterHigh,meterLow=xml(4291241755),xml(4294932224),xml(4289087497)
local meterBreak=3/63
local meterMid=0xd26005ff
local function metercolor(p)
 if p < meterBreak then return meterClip end
 if p<.5 then return blend(meterHigh,meterMid,(p-meterBreak)/(.5-meterBreak)) end
 return blend(meterMid,meterLow,(p-.5)*2)
end
local function same() r.ImGui_SameLine(ctx) end
local function edit(t,desc,fn) r.Undo_BeginBlock2(0);fn();r.Undo_EndBlock2(0,desc,-1);r.TrackList_AdjustWindows(false);r.UpdateArrange() end
local function get(t,k) return r.GetMediaTrackInfo_Value(t,k) end
local function set(t,k,v) r.SetMediaTrackInfo_Value(t,k,v) end
local function toggle(t,k,label,w,col) local on=get(t,k)>0;if colorbutton(label,w,24,on and col or C.empty) then edit(t,label,function()set(t,k,on and 0 or 1)end) end end
local function fxname(t,f) local _,n=r.TrackFX_GetFXName(t,f,'');return n end
-- Identify the actual product, not the user-editable display name alone.
local function isstrip(t,f)
 local ok,n=r.TrackFX_GetNamedConfigParm(t,f,'fx_name');if not ok then n=fxname(t,f) end
 if not n:lower():find('channel strip',1,true) then return false end
 local needed={['EQ Enabled']=true,['Noise Gate Enabled']=true,['Standard Comp Enabled']=true,['TP Brickwall Enabled']=true}
 for i=0,r.TrackFX_GetNumParams(t,f)-1 do local _,pn=r.TrackFX_GetParamName(t,f,i,'');needed[pn]=nil end
 return next(needed)==nil
end
local function legacyfx(t)
 for f=0,r.TrackFX_GetCount(t)-1 do if isstrip(t,f) then return f end end
end
local function combinedEQ(t,f)
 local ok,id=r.TrackFX_GetNamedConfigParm(t,f,'fx_ident')
 return ok and id:lower():find('channel eq.vst3',1,true) and Strip.param(t,f,'EQ Enabled')~=nil and Strip.param(t,f,'Pre Enabled')~=nil
end
local function nativeEQ(t,f)
 if f==nil then return false end
 local ok,n=r.TrackFX_GetNamedConfigParm(t,f,'renamed_name')
 if not ok or n~='ReaNuage EQ' then return false end
 local k,v=r.TrackFX_GetNamedConfigParm(t,f,'original_name')
 local b=r.TrackFX_GetNamedConfigParm(t,f,'BANDTYPE5')
 return k and v:lower():find('reaeq',1,true) and b
end
local function nativeEQFind(t)
 local c=Strip.container(t)
 if c then local ok,n=r.TrackFX_GetNamedConfigParm(t,c,'container_count');if ok then for i=0,tonumber(n)-1 do local k,v=r.TrackFX_GetNamedConfigParm(t,c,'container_item.'..i);if k and nativeEQ(t,tonumber(v)) then return tonumber(v) end end end end
 for f=0,r.TrackFX_GetCount(t)-1 do if nativeEQ(t,f) then return f end end
end
local function eqfx(t)
 local native=nativeEQFind(t);if native then return native end
 local st=Strip.resolve(t);if st.slots[5] then return st.slots[5].fx end
 for f=0,r.TrackFX_GetCount(t)-1 do if Strip.isEQ(t,f) or combinedEQ(t,f) then return f end end
 return legacyfx(t)
end
local function prefx(t)
 local native=nativeEQFind(t);if native then return native end
 for f=0,r.TrackFX_GetCount(t)-1 do if Strip.isPre(t,f) or combinedEQ(t,f) then return f end end
 return legacyfx(t)
end
local function fxslots(t)
 local a,un={},{};local eq,pre,c=eqfx(t),prefx(t),Strip.container(t)
 for f=0,r.TrackFX_GetCount(t)-1 do
  if f~=eq and f~=pre and f~=c and not isstrip(t,f) and Strip.classify(t,f)==nil then
   local ok,v=r.TrackFX_GetNamedConfigParm(t,f,'chain_index_to_slot');local slot=ok and tonumber(v)
   if slot and slot>=0 and not a[slot+1] then a[slot+1]=f else un[#un+1]=f end
  end
 end
 local j=1;for _,f in ipairs(un) do while a[j] do j=j+1 end;a[j]=f end;return a
end
-- Rack-only appearance; leave the central EQ/strip and channel styles untouched.
local rackBG=0x20262bff
local slotBG=0x30383fff
local grInk=0xd02d31ff
local grBG=0x151c21ff
local lastTheme=-1
local function themeRGBA(key,fallback)
 if not r.GetThemeColor then return fallback end
 local v=r.GetThemeColor(key,0);if v==nil or v<0 then return fallback end
 local rr,gg,bb=r.ColorFromNative(v);return (rr<<24)|(gg<<16)|(bb<<8)|255
end
local function refreshTheme()
 local now=r.time_precise();if now-lastTheme<.2 then return end;lastTheme=now
 C.bg=themeRGBA('col_main_bg2',C.bg);C.text=themeRGBA('col_main_text2',C.text)
 C.dark=blend(C.bg,0x000000ff,.62);C.panel=blend(C.bg,C.dark,.16)
 C.border=blend(C.bg,C.text,.28);C.empty=blend(C.bg,C.dark,.18)
 rackBG=blend(C.bg,C.dark,.30);slotBG=blend(C.bg,C.dark,.15)
 local keys={insert='col_env14',send='col_env9',pre='col_env7',direct='col_env12',directsum='col_env12',eq='col_env15',filter='col_env13',gain='env_trim_vol',gate='env_item_vol',comp='env_item_pan',tools='env_item_mute',sat='env_item_pitch',limit='env_item_sampleedit',cue='col_env10',cuepre='col_env8'}
 for k,v in pairs(keys) do C[k]=themeRGBA(v,C[k] or C.comp) end
 meterClip=themeRGBA('col_vuclip',meterClip);meterHigh=themeRGBA('col_vutop',meterHigh);meterMid=themeRGBA('col_vumid',meterMid);meterLow=themeRGBA('col_vubot',meterLow)
 grInk=themeRGBA('vu_gr_fgcol',grInk);grBG=themeRGBA('vu_gr_bgcol',grBG)
end
local function rackbegin()
 r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_ItemSpacing(),4,4)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ButtonHovered(),blend(slotBG,C.border,.45))
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ButtonActive(),blend(slotBG,C.border,.7))
end
local function rackheader(label)
 local w=r.ImGui_GetContentRegionAvail(ctx);local x,y=r.ImGui_GetCursorScreenPos(ctx);local tw=r.ImGui_CalcTextSize(ctx,label);local dl=r.ImGui_GetWindowDrawList(ctx);r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+25,rackBG,2);r.ImGui_DrawList_AddRect(dl,x,y,x+w,y+25,C.border,2);r.ImGui_DrawList_AddText(dl,x+math.max(0,(w-tw)/2),y+5,C.text,label);r.ImGui_Dummy(ctx,w,25)
end
local function rackend() r.ImGui_PopStyleColor(ctx,2);r.ImGui_PopStyleVar(ctx) end
local function slotback(w,h,col)
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx)
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+h,col or slotBG,2)
 r.ImGui_DrawList_AddRect(dl,x,y,x+w,y+h,0x46515aff,2)
end
local function insertpanel(t,w,h)
 rackbegin();rackheader('Inserts');r.ImGui_Separator(ctx)
 local aw=r.ImGui_GetContentRegionAvail(ctx);local sh=INSERT_H;local a=fxslots(t)
 for s=1,8 do r.ImGui_PushID(ctx,'fx'..s); local f=a[s];local active=f and r.TrackFX_GetEnabled(t,f);local col=f and (active and C.insert or blend(slotBG,C.insert,.35)) or slotBG;local top=math.max(17,math.floor(sh*.4));slotback(aw,sh,col)
 if colorbutton('P',24,top,active and C.insert or col) and f then edit(t,'FX bypass',function()r.TrackFX_SetEnabled(t,f,not active)end) end;same()
 if colorbutton(f and 'e' or '+',24,top,col) then if f then r.TrackFX_Show(t,f,3) else query='';r.ImGui_OpenPopup(ctx,'choose') end end;same()
 if colorbutton('v',24,top,col) then query='';r.ImGui_OpenPopup(ctx,'choose') end
 if colorbutton(f and (fxname(t,f):gsub('^.-: ',''))..'##name' or '##empty',aw,math.max(19,sh-top-4),col) then if f then r.TrackFX_Show(t,f,3) else query='';r.ImGui_OpenPopup(ctx,'choose') end end
 if r.ImGui_BeginPopup(ctx,'choose') then
 if f and r.ImGui_Selectable(ctx,'Remove FX') then edit(t,'Remove insert',function() for slot,idx in pairs(a) do r.TrackFX_SetNamedConfigParm(t,idx,'slot_hint',tostring(slot-1)) end;r.TrackFX_Delete(t,f)end) end
 local changed;changed,query=r.ImGui_InputText(ctx,'Search',query)
 if r.ImGui_BeginChild(ctx,'list',320,240) then for _,n in ipairs(plugins) do if not n:lower():find('channel strip (independent audio tools)',1,true) and n:lower():find(query:lower(),1,true) and r.ImGui_Selectable(ctx,n) then edit(t,'Add insert',function() for slot,idx in pairs(a) do r.TrackFX_SetNamedConfigParm(t,idx,'slot_hint',tostring(slot-1)) end;local nf=r.TrackFX_AddByName(t,n,false,-1);if nf>=0 then if f then r.TrackFX_Delete(t,f);nf=nf>f and nf-1 or nf;r.TrackFX_CopyToTrack(t,nf,t,f,true);nf=f else for slot=s+1,8 do if a[slot] then r.TrackFX_CopyToTrack(t,nf,t,a[slot],true);nf=a[slot];break end end end;r.TrackFX_SetNamedConfigParm(t,nf,'slot_hint',tostring(s-1)) end end);r.ImGui_CloseCurrentPopup(ctx);break end end;r.ImGui_EndChild(ctx) end;r.ImGui_EndPopup(ctx) end
 r.ImGui_PopID(ctx) end
 if colorbutton('Routing',aw,24,rackBG) then r.Main_OnCommand(40293,0) end;rackend()
end
local function sendslots(t) local a,un={},{};for j=0,r.GetTrackNumSends(t,0)-1 do local s=r.GetTrackSendInfo_Value(t,0,j,'I_SLOT_HINT');if s>=0 and not a[s+1] then a[s+1]=j else un[#un+1]=j end end;local s=1;for _,j in ipairs(un) do while a[s] do s=s+1 end;a[s]=j end;return a end
local function sendget(t,j,k) return r.GetTrackSendInfo_Value(t,0,j,k) end
local function sendset(t,j,k,v) return r.SetTrackSendInfo_Value(t,0,j,k,v) end
local function destpopup(t,j,s,a)
 if r.ImGui_BeginPopup(ctx,'dest') then
 if j and r.ImGui_Selectable(ctx,'Remove send') then edit(t,'Remove send',function() for slot,idx in pairs(a) do sendset(t,idx,'I_SLOT_HINT',slot-1) end;r.RemoveTrackSend(t,0,j) end) end
 for k=0,r.CountTracks(0)-1 do local d=r.GetTrack(0,k);if d~=t and r.ImGui_Selectable(ctx,name(d)..'##'..k) then edit(t,'Set send destination',function()
 for slot,idx in pairs(a) do sendset(t,idx,'I_SLOT_HINT',slot-1) end
 local vals={};if j then for _,key in ipairs({'D_VOL','D_PAN','B_MUTE','I_SENDMODE','I_SRCCHAN','I_DSTCHAN','I_MIDIFLAGS'}) do vals[key]=sendget(t,j,key) end end
 local n=r.CreateTrackSend(t,d);if n>=0 then sendset(t,n,'I_SLOT_HINT',s-1);if j then for key,v in pairs(vals) do sendset(t,n,key,v) end;r.RemoveTrackSend(t,0,j) else sendset(t,n,'D_VOL',1);sendset(t,n,'I_SENDMODE',s>=17 and 3 or 0);sendset(t,n,'B_MUTE',1) end end end);break end end
 r.ImGui_EndPopup(ctx) end
end
local function sendpanel(t,w,h,direct)
 rackbegin();if direct then rackheader('Direct Routing') else local hw=r.ImGui_GetContentRegionAvail(ctx);if colorbutton('Sends',math.floor((hw-4)*.45),25,not cue and C.panel or rackBG) then cue=false end;same();if colorbutton('Cue Sends',hw-4-math.floor((hw-4)*.45),25,cue and C.panel or rackBG) then cue=true end end
 r.ImGui_Separator(ctx);local a=sendslots(t);local first,last=1,8;if direct then first,last=9,16 elseif cue then first,last=17,20 end
 local aw=r.ImGui_GetContentRegionAvail(ctx);local sh=direct and DIRECT_H or (cue and CUE_H or SEND_H);local line=r.ImGui_GetTextLineHeight(ctx)
 for s=first,last do r.ImGui_PushID(ctx,'send'..s);local j=a[s];local active=j and sendget(t,j,'B_MUTE')==0;local pre=j and sendget(t,j,'I_SENDMODE')~=0;local col=direct and C.direct or (cue and (pre and C.cuepre or C.cue) or (pre and C.pre or C.send));local d=j and sendget(t,j,'P_DESTTRACK');if d==0 then d=nil end
 local bg=j and (active and col or blend(slotBG,col,.35)) or slotBG
 local rows=direct and 1 or (cue and 3 or 2);local rh=math.floor((sh-(rows-1)*4)/rows);local rem=sh-(rows-1)*4-rh*(rows-1)
 slotback(aw,sh,bg)
 if colorbutton('P',22,rh,bg) and j then edit(t,'Send mute',function()sendset(t,j,'B_MUTE',active and 1 or 0)end) end;same();if colorbutton(d and name(d)..'##dest' or tostring(s-first+1)..'  -',math.max(1,aw-26),rh,bg) then r.ImGui_OpenPopup(ctx,'dest') end;destpopup(t,j,s,a)
 if not direct then
  local lh=cue and rh or rem
  if j then
   rackpush(col,active);r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_FramePadding(),4,math.max(0,(lh-line)/2));r.ImGui_SetNextItemWidth(ctx,math.max(1,aw-46));local ch,v=r.ImGui_SliderDouble(ctx,'##vol',db(sendget(t,j,'D_VOL')),-72,12,'%.1f dB');if ch then r.SetTrackSendUIVol(t,j,amp(v),0) end;r.ImGui_PopStyleVar(ctx);r.ImGui_PopStyleColor(ctx,5);same();if colorbutton(pre and 'Pre' or 'Post',42,lh,bg) then edit(t,'Send mode',function()sendset(t,j,'I_SENDMODE',pre and 0 or 3)end) end
   if cue then rackpush(col,active);r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_FramePadding(),4,math.max(0,(rem-line)/2));r.ImGui_SetNextItemWidth(ctx,aw);local p,pv=r.ImGui_SliderDouble(ctx,'##pan',sendget(t,j,'D_PAN'),-1,1,'Pan %.2f');if p then r.SetTrackSendUIPan(t,j,pv,0) end;r.ImGui_PopStyleVar(ctx);r.ImGui_PopStyleColor(ctx,5) end
  else colorbutton('##level',aw,lh,slotBG);if cue then colorbutton('C##pan',aw,rem,slotBG) end end
 end
 r.ImGui_PopID(ctx) end
 rackend()
end
local function parameters(t,f) local p={};if f then for i=0,r.TrackFX_GetNumParams(t,f)-1 do local _,n=r.TrackFX_GetParamName(t,f,i,'');p[n]=i end end;return p end
local function param(t,f,p,n,w,col,boolean,label,choices)
 local id=p[n];label=label or n; r.ImGui_PushID(ctx,n)
 if id==nil then colorbutton(label..'##missing',w,21,C.empty);r.ImGui_PopID(ctx);return end
 local v=r.TrackFX_GetParamNormalized(t,f,id)
 if boolean then
  if colorbutton(label,w,21,v>.5 and col or C.empty) then r.TrackFX_SetParamNormalized(t,f,id,v>.5 and 0 or 1);r.TrackFX_EndParamEdit(t,f,id) end
 elseif choices then
  local _,fmt=r.TrackFX_GetFormattedParamValue(t,f,id,'');r.ImGui_SetNextItemWidth(ctx,w)
  if r.ImGui_BeginCombo(ctx,'##choice',fmt) then
   for j,ch in ipairs(choices) do if r.ImGui_Selectable(ctx,ch,math.abs(v-(j-1)/(#choices-1))<.01) then r.TrackFX_SetParamNormalized(t,f,id,(j-1)/(#choices-1));r.TrackFX_EndParamEdit(t,f,id) end end
   r.ImGui_EndCombo(ctx)
  end
 else
  local _,fmt=r.TrackFX_GetFormattedParamValue(t,f,id,'');rackpush(col,true);r.ImGui_SetNextItemWidth(ctx,w)
  local ch,nv=r.ImGui_SliderDouble(ctx,'##value',v,0,1,fmt:gsub('%%','%%%%'))
  if ch then r.TrackFX_SetParamNormalized(t,f,id,nv) end
  if r.ImGui_IsItemDeactivatedAfterEdit(ctx) then r.TrackFX_EndParamEdit(t,f,id) end
  r.ImGui_PopStyleColor(ctx,5)
 end
 if r.ImGui_IsItemHovered(ctx) then r.ImGui_SetTooltip(ctx,n) end
 r.ImGui_PopID(ctx)
end
local modules={
 {'Noise Gate','Noise Gate Enabled','GATE',C.gate,{'Threshold','Range','Attack','Hold','Release'}},
 {'Standard Comp','Standard Comp Enabled','COMP',C.comp,{'Threshold','Ratio','Attack','Release','Knee','Makeup'}},
 {'De-Esser','De-Esser Enabled','TOOLS',C.comp,{'Frequency','Threshold','Range','Attack','Release'}},
 {'Tube Saturation','Tube Saturation Enabled','SAT',C.sat,{'Drive','Mix','Output'}},
 {'TP Brickwall','TP Brickwall Enabled','LIMIT',C.sat,{'Input','Ceiling','Release'}}
}

local function clamp(v,a,b) return math.max(a,math.min(b,v)) end
local function val(t,f,p,n,default)
 local id=p[n];if not f or id==nil then return default end
 return r.TrackFX_GetParamNormalized(t,f,id)
end
-- JUCE skew: convertFrom0to1 uses exponent 1/skew; centre sets skew=log(.5)/log(proportion).
local skew=math.log(.5)/math.log((632.4555-20)/19980)
local function hzval(v) return 20+19980*v^(1/skew) end
local function hznorm(h) return clamp((h-20)/19980,0,1)^skew end
local function coeff(h,g,q,typ,sr,nativeBW)
 local w=2*math.pi*clamp(h,10,sr*.49)/sr;local c,s=math.cos(w),math.sin(w);local A=10^(g/40);local a=s/(2*clamp(q,.0001,100000));local b0,b1,b2,a0,a1,a2
 if nativeBW~=nil then
  local bw=math.max(.01,nativeBW)
  if typ==1 or typ==2 then local slope=clamp(1/(bw*bw),.01,1.2);a=.5*s*math.sqrt(math.max(0,(A+1/A)*(1/slope-1)+2))
  else local z=.34657359027997265*bw*(w>=math.pi/2 and math.pi/2 or w/s);a=s*(math.exp(z)-math.exp(-z))/2 end
 end
 if typ==0 then b0,b1,b2,a0,a1,a2=1+a*A,-2*c,1-a*A,1+a/A,-2*c,1-a/A
 elseif typ==3 then b0,b1,b2,a0,a1,a2=(1+c)/2,-(1+c),(1+c)/2,1+a,-2*c,1-a
 elseif typ==4 then b0,b1,b2,a0,a1,a2=(1-c)/2,1-c,(1-c)/2,1+a,-2*c,1-a
 else local u=2*math.sqrt(A)*a;local P,M=A+1,A-1
 if typ==1 then b0,b1,b2,a0,a1,a2=A*(P-M*c+u),2*A*(M-P*c),A*(P-M*c-u),P+M*c+u,-2*(M+P*c),P+M*c-u
 else b0,b1,b2,a0,a1,a2=A*(P+M*c+u),-2*A*(M+P*c),A*(P+M*c-u),P-M*c+u,2*(M-P*c),P-M*c-u end end
 return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0}
end
local function response(b,h,sr)
 local w=2*math.pi*math.min(h,sr*.499)/sr;local c,s,c2,s2=math.cos(w),math.sin(w),math.cos(2*w),math.sin(2*w)
 local nr,ni=b[1]+b[2]*c+b[3]*c2,b[2]*s+b[3]*s2;local dr,di=1+b[4]*c+b[5]*c2,b[4]*s+b[5]*s2
 return 10*math.log(math.max(1e-24,(nr*nr+ni*ni)/math.max(1e-30,dr*dr+di*di)),10)
end
local bandnames={'Low','Low Mid','High Mid','High'}
local drag=nil
local function eqgraph(t,f,p,gw,gh)
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx);local top=y+8;local bottom=y+gh-20;local left=x+28;local right=x+gw-8;local W,H=right-left,bottom-top
 if W<10 or H<10 then r.ImGui_Dummy(ctx,gw,gh);return end
 local function X(h) return left+math.log(clamp(h,20,20000)/20)/math.log(1000)*W end
 local function Y(g) return top+(.5-clamp(g,-24,24)/48)*H end
 local sr=r.GetSetProjectInfo(0,'PROJECT_SRATE',0,false);local ok,actual=r.GetAudioDeviceInfo('SRATE');if ok and tonumber(actual) then sr=tonumber(actual) end;if sr<1000 then sr=48000 end
 local native=nativeEQ(t,f)
 local nodes,cs={},{};local eq=f and r.TrackFX_GetEnabled(t,f) and val(t,f,p,'EQ Enabled',0)>.5
 if native then
 eq=r.TrackFX_GetEnabled(t,f)
 for i=0,5 do
  local ok,ty,ord,pt,norm=r.TrackFX_GetEQParam(t,f,i*3)
  if ok then
   local _,hs=r.TrackFX_GetFormattedParamValue(t,f,i*3,'');local hz=tonumber(hs:match('[%d%.]+')) or 1000;if hs:lower():find('khz',1,true) then hz=hz*1000 end
   local gn=r.TrackFX_GetParamNormalized(t,f,i*3+1);local amp=gn<=.5 and gn*2 or gn*6-2;local g=20*math.log(math.max(1e-12,amp),10)
   local _,bw=r.TrackFX_GetFormattedParamValue(t,f,i*3+2,'');local oct=math.max(.0001,tonumber(bw:match('[%d%.]+')) or 1);local aa=2^(oct/2);local q=aa/(aa*aa-1)
   local typ=({[0]=3,[1]=1,[2]=0,[4]=2,[5]=4})[ty]
   local on=r.TrackFX_GetEQBandEnabled(t,f,ty,ord)
   if typ then
    if i<4 then nodes[i+1]={X(hz),Y(typ>=3 and 0 or g),on,typ,ty,ord} end
    if eq and on then cs[#cs+1]=coeff(hz,g,q,typ,sr,oct) end
   end
  end
 end
 else
 local pf=prefx(t);local pp=parameters(t,pf)
 if pf and r.TrackFX_GetEnabled(t,pf) and val(t,pf,pp,'Pre Enabled',0)>.5 then
 for _,v in ipairs({{'Pre Low Cut',3},{'Pre High Cut',4}}) do
  if val(t,pf,pp,v[1]..' Enabled',0)>.5 then
   local h=hzval(val(t,pf,pp,v[1],0));local n=({1,2,4,6,8})[math.floor(val(t,pf,pp,v[1]..' Slope',.25)*4+.5)+1] or 2
   if n==1 then local k=math.tan(math.pi*clamp(h,10,sr*.49)/sr);local den=1+k
    if v[2]==3 then cs[#cs+1]={1/den,-1/den,0,(k-1)/den,0} else cs[#cs+1]={k/den,k/den,0,(k-1)/den,0} end
   else for j=1,n/2 do cs[#cs+1]=coeff(h,0,1/(2*math.cos((2*j-1)*math.pi/(2*n))),v[2],sr) end end
  end
 end end
 for i,n in ipairs(bandnames) do local h=hzval(val(t,f,p,n..' Frequency',hznorm(({100,500,2000,10000})[i])));local g=48*val(t,f,p,n..' Gain',.5)-24;local q=.1+9.9*val(t,f,p,n..' Q',.3)^(1/.45);local on=val(t,f,p,n..' Enabled',0)>.5;local ty=math.floor(val(t,f,p,n..' Type',0)*2+.5);local typ=ty==0 and 0 or (ty==1 and (i==1 and 1 or 2) or (i==1 and 3 or 4));nodes[i]={X(h),Y(typ>=3 and 0 or g),on,typ};if eq and on then cs[#cs+1]=coeff(h,g,q,typ,sr) end end
 end
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+gw,y+gh,C.dark)
 for _,h in ipairs({20,50,100,200,500,1000,2000,5000,10000,20000}) do local xx=X(h);r.ImGui_DrawList_AddLine(dl,xx,top,xx,bottom,C.border,.6);r.ImGui_DrawList_AddText(dl,math.min(xx,right-25),bottom+2,C.text,h>=1000 and (h/1000)..'k' or tostring(h)) end
 for g=-24,24,6 do local yy=Y(g);r.ImGui_DrawList_AddLine(dl,left,yy,right,yy,g==0 and blend(C.dark,C.eq,.35) or C.border,.6);r.ImGui_DrawList_AddText(dl,x+2,yy-6,C.text,tostring(g)) end
 -- Match the Surface renderer: theme EQ tint, 25% white stroke,
 -- and a 34% accent fill against the graph background.
 local active=eq or #cs>0
 local curveInk=active and blend(C.eq,0xf0f0f0ff,.25) or C.border
 local curveFill=active and blend(C.dark,C.eq,.34) or C.dark
 local nodeInk=blend(C.eq,0xf0f0f0ff,.50)
 local px,py;local zero=Y(0);local steps=math.min(400,math.floor(W));for j=0,steps do local h=20*1000^(j/steps);local g=0;for _,b in ipairs(cs) do g=g+response(b,h,sr) end;local xx,yy=X(h),Y(g);if px then r.ImGui_DrawList_AddLine(dl,xx,zero,xx,yy,curveFill,2);r.ImGui_DrawList_AddLine(dl,px,py,xx,yy,curveInk,1.5) end;px,py=xx,yy end
 for i,n in ipairs(nodes) do local col=n[3] and eq and nodeInk or C.border;r.ImGui_DrawList_AddCircleFilled(dl,n[1],n[2],4,col);r.ImGui_DrawList_AddText(dl,n[1]-3,n[2]-17,C.text,tostring(i)) end
 r.ImGui_InvisibleButton(ctx,'eqgraph',gw,gh);local mx,my=r.ImGui_GetMousePos(ctx);local near,dist=nil,15;for i,n in ipairs(nodes) do local d=math.sqrt((mx-n[1])^2+(my-n[2])^2);if d<dist then near,dist=i,d end end
 if native then
  if r.ImGui_IsItemHovered(ctx) and near then
   local n=nodes[near];if r.ImGui_IsMouseDoubleClicked(ctx,0) then r.TrackFX_SetEQBandEnabled(t,f,n[5],n[6],not n[3]) end
   local wheel=r.ImGui_GetMouseWheel(ctx);if wheel~=0 then local id=(near-1)*3+2;r.TrackFX_SetParamNormalized(t,f,id,clamp(r.TrackFX_GetParamNormalized(t,f,id)+wheel*.02,0,1));r.TrackFX_EndParamEdit(t,f,id) end
  end
  if r.ImGui_IsItemActivated(ctx) and near then drag={t=t,f=f,guid=r.TrackFX_GetFXGUID(t,f),i=near} end
  if drag and (drag.t~=t or drag.f~=f or drag.guid~=r.TrackFX_GetFXGUID(t,f)) then drag=nil end
  if drag and r.ImGui_IsItemActive(ctx) and r.ImGui_IsMouseDragging(ctx,0) then local n=nodes[drag.i];if n then
   r.TrackFX_SetEQParam(t,f,n[5],n[6],0,20*1000^clamp((mx-left)/W,0,1),false)
   if n[4]<3 then local db=math.floor((24-48*clamp((my-top)/H,0,1))*2+.5)/2;r.TrackFX_SetEQParam(t,f,n[5],n[6],1,10^(db/20),false) end
  end end
  if drag and r.ImGui_IsItemDeactivated(ctx) then r.TrackFX_EndParamEdit(t,f,(drag.i-1)*3);r.TrackFX_EndParamEdit(t,f,(drag.i-1)*3+1);drag=nil end
  return
 end
 local function write(n,v,finish) local id=p[n];if f and id~=nil then r.TrackFX_SetParamNormalized(t,f,id,clamp(v,0,1));if finish then r.TrackFX_EndParamEdit(t,f,id) end end end
 if f and r.ImGui_IsItemHovered(ctx) and near then local n=bandnames[near];if r.ImGui_IsMouseDoubleClicked(ctx,0) then write(n..' Enabled',nodes[near][3] and 0 or 1,true) end;local wheel=r.ImGui_GetMouseWheel(ctx);if wheel~=0 then write(n..' Q',val(t,f,p,n..' Q',.3)+wheel*.02,true) end end
 if f and r.ImGui_IsItemActivated(ctx) and near then drag={t=t,f=f,guid=r.TrackFX_GetFXGUID(t,f),i=near} end
 if drag and (drag.t~=t or drag.f~=f or not f or drag.guid~=r.TrackFX_GetFXGUID(t,f)) then drag=nil end
 if drag and r.ImGui_IsItemActive(ctx) and r.ImGui_IsMouseDragging(ctx,0) then local n=bandnames[drag.i];write(n..' Frequency',hznorm(20*1000^clamp((mx-left)/W,0,1)));if nodes[drag.i][4]<3 then write(n..' Gain',1-clamp((my-top)/H,0,1)) end end
 if drag and r.ImGui_IsItemDeactivated(ctx) then local n=bandnames[drag.i];for _,suffix in ipairs({' Frequency',' Gain'}) do if p[n..suffix]~=nil then r.TrackFX_EndParamEdit(t,f,p[n..suffix]) end end;drag=nil end
end
local grnames={'Gate Gain Reduction','Comp Gain Reduction','De-Esser Gain Reduction',false,'Limiter Gain Reduction'}
local function grmeter(t,f,p,j,w,col)
 local n=grnames[j];if not n then return end;local id=p[n];local range=j==1 and 80 or 24;local v=val(t,f,p,n,0);if val(t,f,p,modules[j][2],0)<.5 or (f and not r.TrackFX_GetEnabled(t,f)) then v=0 end
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx);r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+8,C.dark);if id then r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w*clamp(v,0,1),y+8,col) end;r.ImGui_Dummy(ctx,w,9);r.ImGui_Text(ctx,id and string.format('GR %.1f dB',-v*range) or 'GR unavailable')
end

-- Port of ChannelStrip.cpp StripPanel::Card::paint and ChannelLook.
local specs={
 {{-80,0,1,-45,' dB'},{0,80,1,60,' dB'},{.1,100,.4,2,' ms'},{0,1000,.4,50,' ms'},{5,2000,.4,150,' ms'}},
 {{-60,0,1,-18,' dB'},{1,20,.5,4,':1'},{.1,100,.5,10,' ms'},{5,2000,.4,100,' ms'},{0,24,1,6,' dB'},{-12,24,1,0,' dB'}},
 {{2000,16000,.65,6500,' Hz'},{-60,0,1,-25,' dB'},{0,24,1,12,' dB'},{.1,20,.45,1,' ms'},{5,500,.45,60,' ms'}},
 {{0,30,1,6,' dB'},{0,100,1,100,' %'},{-24,12,1,0,' dB'}},
 {{-12,24,1,0,' dB'},{-12,0,1,-1,' dBTP'},{10,1000,.4,100,' ms'}}}
local function stripvalue(t,f,p,j,k)
 local s=specs[j][k];local n=modules[j][3]..' '..modules[j][5][k];local v=val(t,f,p,n,((s[4]-s[1])/(s[2]-s[1]))^s[3]);return s[1]+(s[2]-s[1])*v^(1/s[3])
end
local function tanh(x) if x>20 then return 1 elseif x< -20 then return -1 end;local e=math.exp(2*x);return (e-1)/(e+1) end
local function transfer(j,u,a)
 local input=-60+60*u;local out=input
 if j==1 then out=input-(input<a[1] and a[2] or 0)
 elseif j==2 then local over=input-a[1];local slope=1-1/math.max(1,a[2]);local knee=a[5];local gr=0
  if knee<=0 then gr=math.max(0,over)*slope elseif over>=knee*.5 then gr=over*slope elseif over> -knee*.5 then gr=slope*(over+knee*.5)^2/(2*knee) end;out=input-gr+a[6]
 elseif j==3 then out=input-math.min(a[3],math.max(0,input-a[2]))
 elseif j==4 then local z=u*2-1;local origin=tanh(.18);local wet=(tanh(z*10^(a[1]/20)+.18)-origin)/(1-origin*origin);return .5-.5*clamp((z*(1-a[2]*.01)+wet*a[2]*.01)*10^(a[3]/20),-1,1)
 else out=math.min(a[2],input+a[1]) end
 return 1-clamp((out+60)/60,0,1)
end
local function stripgraph(t,f,p,j,w,h)
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx);local m=modules[j];local a={};for k=1,#specs[j] do a[k]=stripvalue(t,f,p,j,k) end
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+h,0x111518ff);r.ImGui_DrawList_AddRect(dl,x,y,x+w,y+h,0x404a50ff)
 r.ImGui_DrawList_AddLine(dl,x,y+h/2,x+w,y+h/2,0x404a50ff);r.ImGui_DrawList_AddLine(dl,x+w/2,y,x+w/2,y+h,0x404a50ff)
 local col=val(t,f,p,m[2],0)>.5 and f and r.TrackFX_GetEnabled(t,f) and m[4] or 0x677680ff
 local px,py=x,y+transfer(j,0,a)*h;for i=1,64 do local xx,yy=x+i*w/64,y+transfer(j,i/64,a)*h;r.ImGui_DrawList_AddLine(dl,px,py,xx,yy,col,1.3);px,py=xx,yy end
 r.ImGui_Dummy(ctx,w,h)
end
local activeStripDrag
local function stripcontrol(t,f,p,j,k,w)
 local m=modules[j];local s=specs[j][k];local label=m[5][k];local n=m[3]..' '..label;local id=p[n];local v=val(t,f,p,n,((s[4]-s[1])/(s[2]-s[1]))^s[3]);local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx);local h=18
 local col=m[4];local enabled=id~=nil and val(t,f,p,m[2],0)>.5 and r.TrackFX_GetEnabled(t,f)
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+h,blend(col,0x191f23ff,.68),2);r.ImGui_DrawList_AddRect(dl,x,y,x+w,y+h,0x5d6c75ff,2)
 if enabled then local xx=x+clamp(v,0,1)*(w-4);r.ImGui_DrawList_AddRectFilled(dl,xx+1,y+2,xx+4,y+h-2,col) end
 local value=stripvalue(t,f,p,j,k);local text=id and string.format((s[5]==' Hz' or (s[5]==' ms' and s[2]>=500)) and '%.0f%s' or '%.1f%s',value,s[5]) or '--';local tw=r.ImGui_CalcTextSize(ctx,text);r.ImGui_DrawList_AddText(dl,x+math.max(3,w-tw-4),y+2,enabled and C.text or 0x677680ff,text)
 r.ImGui_InvisibleButton(ctx,'##stripval'..k,w,h)
 if id then
  local mx,my=r.ImGui_GetMousePos(ctx);local guid=r.TrackFX_GetFXGUID(t,f)
  local function write(vv,finish) r.TrackFX_SetParamNormalized(t,f,id,clamp(vv,0,1));if finish then r.TrackFX_EndParamEdit(t,f,id) end end
  if r.ImGui_IsItemActivated(ctx) then activeStripDrag={t=t,guid=guid,id=id,x=mx,y=my,v=v} end
  local d=activeStripDrag;local ours=d and d.t==t and d.guid==guid and d.id==id
  if ours and r.ImGui_IsItemActive(ctx) and r.ImGui_IsMouseDragging(ctx,0) then write(d.v+((mx-d.x)-(my-d.y))/200) end
  if r.ImGui_IsItemHovered(ctx) then
   if r.ImGui_IsMouseDoubleClicked(ctx,0) then write(((s[4]-s[1])/(s[2]-s[1]))^s[3],true);activeStripDrag=nil
   else local wheel=r.ImGui_GetMouseWheel(ctx);if wheel~=0 then write(v+wheel*.02,true) end end
   r.ImGui_SetTooltip(ctx,n..' — '..text..' | Drag, scroll, double-click to reset')
  end
  if ours and r.ImGui_IsItemDeactivated(ctx) then r.TrackFX_EndParamEdit(t,f,id);activeStripDrag=nil end
 end
end
local function stripcard(t,f,p,j,m,w,h)
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx);local col=m[4];local width=math.max(16,w-8)
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+width,y+22,blend(col,0x2d363cff,.77),2);r.ImGui_DrawList_AddRectFilled(dl,x,y,x+width,y+2,col)
 local tw=r.ImGui_CalcTextSize(ctx,m[3]);r.ImGui_DrawList_AddText(dl,x+(width-tw)/2,y+5,C.text,m[3]);r.ImGui_Dummy(ctx,width,22)
 param(t,f,p,m[2],width,col,true,'In')
 -- Compact names fit the narrow module cards; full names are in tooltips.
 local title=({'Noise Gate','Std. Comp','De-Esser','Tube Sat.','TP Limiter'})[j];r.ImGui_Text(ctx,title);if r.ImGui_IsItemHovered(ctx) then r.ImGui_SetTooltip(ctx,m[1]) end
 local line=r.ImGui_GetTextLineHeight(ctx);local graphh=math.max(36,math.min(66,h-112-#m[5]*(line+26)))
 stripgraph(t,f,p,j,width,graphh)
 if j~=4 then grmeter(t,f,p,j,width,col) else r.ImGui_Dummy(ctx,width,9+line+4) end
 for k,label in ipairs(m[5]) do r.ImGui_Text(ctx,label);stripcontrol(t,f,p,j,k,width) end
end

-- Mapped knobs use the same independent geometry and normalized response
-- as the native Focus GUI. FX identity is revalidated on every edit.
local mappedDrag
local function liveFX(t,g)
 if not r.ValidatePtr2(0,t,'MediaTrack*') then return nil end
 local c=Strip.container(t)
 if c then for _,f in ipairs(Strip.children(t,c) or {}) do if r.TrackFX_GetFXGUID(t,f)==g then return f end end end
 for f=0,r.TrackFX_GetCount(t)-1 do if r.TrackFX_GetFXGUID(t,f)==g then return f end end
end
local function qstate(id)
 local cmd=r.NamedCommandLookup('_REANUAGE_QLINK_'..id)
 return cmd~=0 and r.GetToggleCommandStateEx(0,cmd)==1
end
local function finishMapped()
 if mappedDrag then
  for _,v in ipairs(mappedDrag.targets) do local f=liveFX(v.t,v.guid);if f then local id=Strip.mappedParam(v.t,f,v.p);if id~=nil then r.TrackFX_EndParamEdit(v.t,f,id) end end end
  mappedDrag=nil
 end
end
r.atexit(finishMapped)
local function targets(t,f,model,p,id)
 local a={{t=t,guid=r.TrackFX_GetFXGUID(t,f),p=p,start=r.TrackFX_GetParamNormalized(t,f,id)}}
 if qstate('TOGGLE') and not qstate('SUS') and r.IsTrackSelected(t) then
  for j=0,r.CountSelectedTracks2(0,false)-1 do
   local peer=r.GetSelectedTrack2(0,j,false)
   if peer~=t then local item=Strip.resolve(peer).slots[model.role]
    if item and item.model and item.model.id==model.id then
     local pi=Strip.mappedParam(peer,item.fx,p);if pi~=nil then a[#a+1]={t=peer,guid=item.guid,p=p,start=r.TrackFX_GetParamNormalized(peer,item.fx,pi)} end
    end
   end
  end
 end
 return a
end
local function mappedWrite(a,v,p,absolute)
 local x=Strip.displayPosition(v,p);local base=Strip.displayPosition(a[1].start,p)
 for j,item in ipairs(a) do local f=liveFX(item.t,item.guid)
  if f then local id=Strip.mappedParam(item.t,f,item.p);if id~=nil then
   local n=(j==1 or absolute or qstate('ABS')) and v or Strip.nativePosition(Strip.displayPosition(item.start,p)+x-base,p)
   local choices=tonumber(p.choices)
   if choices and choices>1 then n=math.max(tonumber(p.minChoice) or 0,math.min(choices-1,math.floor(n*(choices-1)+.5)))/(choices-1) end
   r.TrackFX_SetParamNormalized(item.t,f,id,n)
  end end
 end
end
local function mappedSwitch(t,f,model,p,w,h,col)
 local id=Strip.mappedParam(t,f,p);if id==nil then r.ImGui_Dummy(ctx,w,h);return end
 local on=r.TrackFX_GetParamNormalized(t,f,id)>.5
 if colorbutton(p.label..'##'..p.id,w,h,on and col or C.empty) then
  finishMapped();local a=targets(t,f,model,p,id);mappedDrag={targets=a};mappedWrite(a,on and 0 or 1,p,true);finishMapped()
 end
 if r.ImGui_IsItemHovered(ctx) then r.ImGui_SetTooltip(ctx,p.name) end
end
local function mappedKnob(t,f,model,p,w,h,col)
 local id=Strip.mappedParam(t,f,p);local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx)
 if id==nil then r.ImGui_Dummy(ctx,w,h);return end
 local n=r.TrackFX_GetParamNormalized(t,f,id);local pos=Strip.displayPosition(n,p)
 local radius=math.max(3,math.min(15,w/2-3,(h-23)/2))
 local cx,cy=x+w/2,y+radius+1
 local a=math.rad(-135+270*pos)
 r.ImGui_DrawList_AddCircleFilled(dl,cx,cy,radius,blend(C.dark,col,.20))
 r.ImGui_DrawList_AddCircle(dl,cx,cy,radius,blend(C.border,col,.40))
 r.ImGui_DrawList_AddLine(dl,cx+math.sin(a)*radius*.45,cy-math.cos(a)*radius*.45,cx+math.sin(a)*(radius-2),cy-math.cos(a)*(radius-2),C.text,2)
 local _,fmt=r.TrackFX_GetFormattedParamValue(t,f,id)
 local function label(text,yy)
  text=tostring(text or '');local tw=r.ImGui_CalcTextSize(ctx,text)
  r.ImGui_DrawList_PushClipRect(dl,x,yy,x+w,yy+13,true)
  r.ImGui_DrawList_AddText(dl,x+math.max(0,(w-tw)/2),yy,C.text,text)
  r.ImGui_DrawList_PopClipRect(dl)
 end
 label(p.label,y+h-25);label(fmt,y+h-13)
 r.ImGui_InvisibleButton(ctx,'##knob'..p.id,w,h)
 if r.ImGui_IsItemActivated(ctx) then
  finishMapped();local mx,my=r.ImGui_GetMousePos(ctx)
  mappedDrag={t=t,guid=r.TrackFX_GetFXGUID(t,f),param=p.id,x=mx,y=my,start=pos,targets=targets(t,f,model,p,id)}
 end
 local d=mappedDrag;local ours=d and d.t==t and d.guid==r.TrackFX_GetFXGUID(t,f) and d.param==p.id
 if ours and r.ImGui_IsItemActive(ctx) and r.ImGui_IsMouseDragging(ctx,0) then
  local mx,my=r.ImGui_GetMousePos(ctx);local fine=r.ImGui_GetKeyMods and r.ImGui_Mod_Shift and (r.ImGui_GetKeyMods(ctx)&r.ImGui_Mod_Shift())~=0
  mappedWrite(d.targets,Strip.nativePosition(d.start+((mx-d.x)-(my-d.y))/(fine and 800 or 160),p),p,p.kind=='toggle')
 end
 if r.ImGui_IsItemHovered(ctx) then
  r.ImGui_SetTooltip(ctx,p.name..' : '..tostring(fmt or ''))
  local wheel=r.ImGui_GetMouseWheel(ctx)
  if wheel~=0 and not (ours and r.ImGui_IsItemActive(ctx)) then
   finishMapped();local a=targets(t,f,model,p,id);mappedDrag={targets=a}
   local choices=tonumber(p.choices);local v
   if choices and choices>1 then v=clamp(n+wheel/(choices-1),0,1)
   else v=Strip.nativePosition(pos+wheel*.01,p) end
   mappedWrite(a,v,p,p.kind=='toggle');finishMapped()
  end
 end
 if ours and r.ImGui_IsItemDeactivated(ctx) then finishMapped() end
end
local function moduleGR(t,item)
 if not item or not item.model then return nil end
 local m=item.model.meter
 if not r.TrackFX_GetEnabled(t,item.fx) then return 0 end
 local c=Strip.container(t);if c and not r.TrackFX_GetEnabled(t,c) then return 0 end
 if m.source=='host_named_config' then local ok,v=r.TrackFX_GetNamedConfigParm(t,item.fx,m.key);if ok then return tonumber(v) and math.abs(tonumber(v)) end
 elseif m.source=='parameter' then
  local id=r.TrackFX_GetParamFromIdent(t,item.fx,m.ident)
  if id>=0 then local _,n=r.TrackFX_GetParamName(t,item.fx,id);if n==m.name then local raw=r.TrackFX_GetParam(t,item.fx,id);if raw then return math.abs(raw) end end end
 end
end
local function grbar(t,item,w)
 local gr=moduleGR(t,item);if gr==nil then return end
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local dl=r.ImGui_GetWindowDrawList(ctx)
 r.ImGui_DrawList_AddRectFilled(dl,x,y,x+w,y+5,grBG)
 r.ImGui_DrawList_AddRectFilled(dl,x+w*(1-clamp(gr/24,0,1)),y,x+w,y+5,grInk)
 r.ImGui_Dummy(ctx,w,6)
 if r.ImGui_IsItemHovered(ctx) then r.ImGui_SetTooltip(ctx,('GR %.1f dB'):format(-gr)) end
end
local function setup(t)
 finishMapped();local ok,msg=Strip.setup(t);if not ok then r.MB(msg or 'Container setup failed.','Nuage Channel Settings',0) end
end
local function moduleCard(t,st,role,w,h)
 local item=st.slots[role];local f=item and item.fx
 local col=({[0]=C.gate,C.comp,C.tools or C.comp,C.sat,C.limit or C.sat,C.eq})[role]
 local pending
 local trackguid=r.GetTrackGUID(t)
 if colorbutton(Strip.labels[role]..'##heading',w,19,col) then end
 if st.container and not st.error and r.ImGui_BeginDragDropSource and r.ImGui_BeginDragDropSource(ctx) then
  r.ImGui_SetDragDropPayload(ctx,'REANUAGE_STRIP_ROLE',trackguid..':'..role)
  r.ImGui_Text(ctx,'Move '..Strip.labels[role]);r.ImGui_EndDragDropSource(ctx)
 end
 if st.container and not st.error and r.ImGui_BeginDragDropTarget and r.ImGui_BeginDragDropTarget(ctx) then
  local ok,payload=r.ImGui_AcceptDragDropPayload(ctx,'REANUAGE_STRIP_ROLE')
  if ok and payload then local id,from=payload:match('^(.*):(%d)$');if id==trackguid then pending={move=tonumber(from),to=role} end end
  r.ImGui_EndDragDropTarget(ctx)
 end
 local on=f and r.TrackFX_GetEnabled(t,f)
 local ep=f and role==5 and Strip.param(t,f,'EQ Enabled')
 if ep then on=on and r.TrackFX_GetParamNormalized(t,f,ep)>.5 end
 if colorbutton('In',math.max(22,w-26),18,on and col or C.empty) and f then
  if ep then r.TrackFX_SetParamNormalized(t,f,ep,on and 0 or 1);r.TrackFX_EndParamEdit(t,f,ep)
  else edit(t,'Strip bypass',function()r.TrackFX_SetEnabled(t,f,not on)end) end
 end
 same()
 if colorbutton(role==5 and 'e' or 'v',21,18,C.empty) then
  if role==5 then if f then r.TrackFX_Show(t,f,3) end
  elseif st.container and not st.error then r.ImGui_OpenPopup(ctx,'type') end
 end
 if role~=5 and r.ImGui_BeginPopup(ctx,'type') then
  if r.ImGui_Selectable(ctx,'No Module',not f) then pending={role=role} end
  for _,m in ipairs(Strip.models(role)) do if r.ImGui_Selectable(ctx,m.name,item and item.model and item.model.id==m.id or false) then pending={role=role,model=m} end end
  r.ImGui_EndPopup(ctx)
 end
 if not f then r.ImGui_TextWrapped(ctx,'No Module');return pending end
 if role==5 then
  -- EQ's detailed graph and four bands remain available in EQ view.
  local p=parameters(t,f)
  for _,band in ipairs(bandnames) do param(t,f,p,band..' Enabled',w,C.eq,true,band) end
  return pending
 end
 local model=item.model;if not model then return pending end
 if colorbutton(model.name..'##editor',w,19,C.empty) then r.TrackFX_Show(t,f,3) end
 if r.ImGui_IsItemHovered(ctx) then r.ImGui_SetTooltip(ctx,model.name..' — Open plug-in') end
 -- Unsupported third-party transfer functions are not invented.
 local layout=model.layout
 if not layout or layout.rows<1 then return pending end
 local swrows=0
 for row=1,layout.rows do local cells=layout.knobs[row] or {};local n=0
  for c=1,2 do n=math.max(n,#(layout.switches[cells[c] or ''] or {})) end;swrows=swrows+n
 end
 grbar(t,item,w)
 local _,available=r.ImGui_GetContentRegionAvail(ctx)
 local kh=math.max(39,math.min(58,math.floor((available-swrows*18-12-layout.rows*2)/layout.rows)))
 local cw=math.max(18,(w-2)/2)
 r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_ItemSpacing(),2,1)
 for row=1,layout.rows do
  local cells=layout.knobs[row] or {};local maxsw=0
  for c=1,2 do maxsw=math.max(maxsw,#(layout.switches[cells[c] or ''] or {})) end
  for c=1,2 do
   if c==2 then r.ImGui_SameLine(ctx,0,2) end
   r.ImGui_BeginGroup(ctx)
   local key=cells[c];local p=key and model.params[key]
   if p then mappedKnob(t,f,model,p,cw,kh,col) else r.ImGui_Dummy(ctx,cw,kh) end
   local switches=layout.switches[key or ''] or {}
   for k=1,maxsw do local sw=model.params[switches[k] or '']
    if sw then mappedSwitch(t,f,model,sw,cw,17,col) else r.ImGui_Dummy(ctx,cw,17) end
   end
   r.ImGui_EndGroup(ctx)
  end
 end
 r.ImGui_PopStyleVar(ctx)
 return pending
end
local function center(t,w,h)
 local aw=r.ImGui_GetContentRegionAvail(ctx)
 if colorbutton('Channel Strip',aw*.48,25,strip and C.panel or rackBG) then strip=true end;same();if colorbutton('Equalizer / PRE',aw*.48,25,not strip and C.panel or rackBG) then strip=false end
 local st=Strip.resolve(t);local f=eqfx(t);local p=parameters(t,f);local pf=prefx(t);local pp=parameters(t,pf)
 -- Keep the EQ graph visible above the strip, not swapped out with it.
 eqgraph(t,f,p,aw-2,strip and 68 or math.max(125,h-280))
 if st.container then
  if colorbutton('Strip In',72,21,r.TrackFX_GetEnabled(t,st.container) and C.comp or C.empty) then edit(t,'Container bypass',function()r.TrackFX_SetEnabled(t,st.container,not r.TrackFX_GetEnabled(t,st.container))end) end
  same();if colorbutton('Open Strip',80,21,C.empty) then r.TrackFX_Show(t,st.container,3) end
 elseif not legacyfx(t) then
  if colorbutton('Create Strip Container',150,21,C.comp) then setup(t);return end
 end
 if st.error then r.ImGui_TextWrapped(ctx,st.error..' — container editing disabled.');return end
 if strip then
  if not st.container then
   local lf=legacyfx(t)
   if lf then local lp=parameters(t,lf);local mw=math.floor((aw-16)/5)
    for j,m in ipairs(modules) do if j>1 then r.ImGui_SameLine(ctx,0,4) end;local vis=r.ImGui_BeginChild(ctx,'legacy'..j,mw,0);if vis then stripcard(t,lf,lp,j,m,mw,360) end;r.ImGui_EndChild(ctx) end
   else r.ImGui_TextWrapped(ctx,'Create the container to edit and reorder the current modules.') end
   return
  end
  local mw=math.floor((aw-10)/6);local pending
  for j,role in ipairs(st.order) do
   if j>1 then r.ImGui_SameLine(ctx,0,2) end
   r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_WindowPadding(),2,2)
   local vis=r.ImGui_BeginChild(ctx,'mod'..role,mw,0)
   if vis then local a=moduleCard(t,st,role,math.max(24,mw-5),h);if a then pending=a end end
   r.ImGui_EndChild(ctx);r.ImGui_PopStyleVar(ctx)
  end
  if pending then
   finishMapped();local ok,msg
   if pending.move~=nil then ok,msg=Strip.move(t,pending.move,pending.to) else ok,msg=Strip.replace(t,pending.role,pending.model) end
   if not ok then r.MB(msg or 'Strip edit failed.','Nuage Channel Settings',0) end
  end
  return
 end
 if f then param(t,f,p,'EQ Enabled',100,C.eq,true);same();if r.ImGui_Button(ctx,'Open EQ') then r.TrackFX_Show(t,f,3) end end
 if pf then same();if r.ImGui_Button(ctx,'Open PRE') then r.TrackFX_Show(t,pf,3) end end
 local avail=r.ImGui_GetContentRegionAvail(ctx);local bw=math.floor((avail-4*4)/5)
 for j=0,4 do
  if j>0 then r.ImGui_SameLine(ctx,0,4) end
  local vis=r.ImGui_BeginChild(ctx,'band'..j,bw,0)
  if vis then
   local width=bw-8
   if j==0 then
    param(t,pf,pp,'Pre Enabled',width,C.eq,true,'PRE')
    for _,cut in ipairs({'High','Low'}) do
     local n='Pre '..cut..' Cut'
     param(t,pf,pp,n..' Enabled',width,C.filter,true,cut..' Cut')
     param(t,pf,pp,n,width,C.filter)
     param(t,pf,pp,n..' Slope',width,C.filter,false,'Slope',{'6 dB/Oct','12 dB/Oct','24 dB/Oct','36 dB/Oct','48 dB/Oct'})
    end
    param(t,pf,pp,'Pre Gain',width,C.gain);param(t,pf,pp,'Pre Polarity Invert',width,C.gain,true,'Polarity')
   else
    local n=bandnames[j];param(t,f,p,n..' Enabled',width,C.eq,true,n)
    param(t,f,p,n..' Gain',width,C.eq);param(t,f,p,n..' Frequency',width,C.eq);param(t,f,p,n..' Q',width,C.eq)
    if j==1 or j==4 then param(t,f,p,n..' Type',width,C.eq,false,nil,j==1 and {'Bell','Low Shelf','Low Cut'} or {'Bell','High Shelf','High Cut'}) end
   end
  end
  r.ImGui_EndChild(ctx)
 end
end
local function channel(t,w,h)
 r.ImGui_SetNextItemWidth(ctx,w-16);local ch,v=r.ImGui_SliderDouble(ctx,'##pan',get(t,'D_PAN'),-1,1,'Pan %.2f');if ch then r.SetTrackUIPan(t,v,false,false,3) end
 toggle(t,'B_MUTE','M',w*.4,0xd6b34aff);same();toggle(t,'I_SOLO','S',w*.4,0xc54d4dff)
 local x,y=r.ImGui_GetCursorScreenPos(ctx);local mh=math.max(150,h-175);local dl=r.ImGui_GetWindowDrawList(ctx);local fw=23;local n=math.min(16,math.max(1,get(t,'I_NCHAN')));local mw=(w-fw-42)/n;local function yy(d)return y+(12-math.max(-72,math.min(12,d)))/84*mh end
 r.ImGui_DrawList_AddRectFilled(dl,x+9,y,x+15,y+mh,C.dark);local vd=db(get(t,'D_VOL'));local fy=yy(vd);r.ImGui_DrawList_AddRectFilled(dl,x,fy-9,x+fw,fy+9,t==r.GetMasterTrack(0) and C.output or (get(t,'I_FOLDERDEPTH')>0 and C.group or C.audio),2);r.ImGui_DrawList_AddLine(dl,x,fy,x+fw,fy,C.dark,1)
 r.ImGui_InvisibleButton(ctx,'fader',fw,mh);if r.ImGui_IsItemActive(ctx) then local _,my=r.ImGui_GetMousePos(ctx);r.SetTrackUIVolume(t,amp(math.max(-72,math.min(12,12-(my-y)/mh*84))),false,false,3) end;if r.ImGui_IsItemHovered(ctx) and r.ImGui_IsMouseDoubleClicked(ctx,0) then r.SetTrackUIVolume(t,1,false,true,3) end;if r.ImGui_IsItemDeactivated(ctx) then r.SetTrackUIVolume(t,get(t,'D_VOL'),false,true,3) end
 for i=0,n-1 do local xx=x+fw+27+i*mw;local peak=db(r.Track_GetPeakInfo(t,i));r.ImGui_DrawList_AddRectFilled(dl,xx,y,xx+mw-1,y+mh,C.dark);local start=math.max(0,math.min(1,(3-peak)/63));local steps=64
 if peak>-60 and mw>1 then
 for k=0,steps-1 do local a=math.max(start,k/steps);local b=(k+1)/steps;if b>a then
 local mid=(a+b)*.5;local c=metercolor(mid);r.ImGui_DrawList_AddRectFilled(dl,xx,y+a*mh,xx+mw-1,y+b*mh,c) end end
 end end
 for _,d in ipairs({3,0,-12,-24,-48,-60}) do r.ImGui_DrawList_AddText(dl,x+fw+2,y+(3-d)/63*mh-6,C.text,tostring(d)) end
 local gr=moduleGR(t,Strip.resolve(t).slots[1]);if gr then local gx=x+w-9;r.ImGui_DrawList_AddRectFilled(dl,gx,y,gx+5,y+mh,grBG);r.ImGui_DrawList_AddRectFilled(dl,gx,y,gx+5,y+mh*clamp(gr/24,0,1),grInk) end
 r.ImGui_Text(ctx,string.format('%.2f dB',vd));local mode=get(t,'I_AUTOMODE');if colorbutton('R',w*.4,24,mode>0 and 0x4a9658ff or C.empty) then set(t,'I_AUTOMODE',mode>0 and 0 or 1) end;same();if colorbutton('W',w*.4,24,mode>=2 and 0xb74b4bff or C.empty) then set(t,'I_AUTOMODE',mode>=2 and 1 or 3) end
 if t~=r.GetMasterTrack(0) then toggle(t,'I_RECMON','Mon',w*.4,0xc48c37ff);same();toggle(t,'I_RECARM','Rec',w*.4,0xc54d4dff) end
 local tc=r.GetTrackColor(t);local cc=C.empty;if tc~=0 then local rr,gg,bb=r.ColorFromNative(tc);cc=(rr<<24)|(gg<<16)|(bb<<8)|255 end;colorbutton(name(t),w-16,27,cc)
end
local function loop()
 refreshTheme()
 if r.GetExtState('ReaNuage_Channel_Settings','FocusRequest')=='1' then
  r.DeleteExtState('ReaNuage_Channel_Settings','FocusRequest',false)
  if r.ImGui_SetNextWindowFocus then r.ImGui_SetNextWindowFocus(ctx) end
 end
 local t=r.GetSelectedTrack2(0,0,false);local title='Channel Settings : '..(t and name(t) or 'No channel')..'###NuageChannelSettings'
 r.ImGui_SetNextWindowSize(ctx,WINDOW_W,WINDOW_H,r.ImGui_Cond_Always());r.ImGui_PushStyleColor(ctx,r.ImGui_Col_WindowBg(),C.bg);r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ChildBg(),C.panel);r.ImGui_PushStyleColor(ctx,r.ImGui_Col_Border(),C.border);r.ImGui_PushStyleColor(ctx,r.ImGui_Col_FrameBg(),C.dark);r.ImGui_PushStyleColor(ctx,r.ImGui_Col_Text(),C.text)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_Header(),rackBG)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_Button(),slotBG)
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ButtonHovered(),blend(slotBG,C.border,.45))
 r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ButtonActive(),blend(slotBG,C.border,.7))
 r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_FrameRounding(),2)
 r.ImGui_PushStyleVar(ctx,r.ImGui_StyleVar_FrameBorderSize(),1)
 local visible,open=r.ImGui_Begin(ctx,title,true,r.ImGui_WindowFlags_NoResize() | r.ImGui_WindowFlags_NoCollapse() | r.ImGui_WindowFlags_NoDocking());if visible then
 if mappedDrag and (not r.ImGui_IsMouseDown(ctx,0) or mappedDrag.t~=t or not strip) then finishMapped() end
 if t then
 local idx=get(t,'IP_TRACKNUMBER');if r.ImGui_Button(ctx,'<') then local p=idx>1 and r.GetTrack(0,idx-2) or nil;if p then r.SetOnlyTrackSelected(p) end end;same();if r.ImGui_Button(ctx,'>') then local p=r.GetTrack(0,math.max(0,idx));if p then r.SetOnlyTrackSelected(p) end end;same();r.ImGui_Text(ctx,name(t));same();if t~=r.GetMasterTrack(0) then toggle(t,'B_MAINSEND','Parent / Master',125,C.direct) end
 r.ImGui_Dummy(ctx,0,10);local _,h=r.ImGui_GetContentRegionAvail(ctx);local widths={195,592,195,195,120};local funcs={insertpanel,center,function(a,b,c)sendpanel(a,b,c,false)end,function(a,b,c)sendpanel(a,b,c,true)end,channel};for j,fn in ipairs(funcs) do if j>1 then r.ImGui_SameLine(ctx,0,5) end;local isRack=j==1 or j==3 or j==4;if isRack then r.ImGui_PushStyleColor(ctx,r.ImGui_Col_ChildBg(),rackBG) end;local childVisible=r.ImGui_BeginChild(ctx,'panel'..j,widths[j],h,(r.ImGui_ChildFlags_Borders and r.ImGui_ChildFlags_Borders() or (r.ImGui_ChildFlags_Border and r.ImGui_ChildFlags_Border() or true)));if childVisible then fn(t,widths[j],h);r.ImGui_Dummy(ctx,0,0) end;r.ImGui_EndChild(ctx);if isRack then r.ImGui_PopStyleColor(ctx) end end
 else r.ImGui_Text(ctx,'Select a track to edit its channel settings.') end;r.ImGui_Dummy(ctx,0,0);r.ImGui_End(ctx) end;r.ImGui_PopStyleVar(ctx,2);r.ImGui_PopStyleColor(ctx,9);if open then r.defer(loop) end
end
loop()
