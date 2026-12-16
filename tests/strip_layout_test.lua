-- Lua contract smoke test: shared layout and nonlinear response.
-- A mocked resource path is enough to load the actual distributed XML.
local path=assert(arg[1],'resource path required')
reaper={GetResourcePath=function()return path end}
local M=dofile('scripts/ReaNuage_Strip_Container.lua')
local count=0
for role=0,4 do
 for _,m in ipairs(M.models(role)) do
  count=count+1
  assert(m.layout.rows>0)
  for row,cols in pairs(m.layout.knobs) do
   assert(row<=m.layout.rows)
   for col,id in pairs(cols) do assert((col==1 or col==2) and m.params[id]) end
  end
  for anchor,switches in pairs(m.layout.switches) do
   assert(m.params[anchor])
   for _,id in ipairs(switches) do assert(m.params[id] and m.params[id].kind=='toggle') end
  end
  for _,p in pairs(m.params) do
   local previous=-1
   for i=0,100 do
    local x=M.displayPosition(i/100,p)
    assert(x>=previous-1e-9 and x>=0 and x<=1)
    previous=x
    local n=M.nativePosition(x,p)
    assert(n>=0 and n<=1)
    if x>0 and x<1 then assert(math.abs(n-i/100)<1e-7) end
   end
  end
 end
end
assert(count==10,'expected all ten shipped mappings')
local comp=M.models(1)[1]
assert(comp.id=='reacomp')
assert(comp.layout.rows==6)
assert(comp.layout.knobs[3][1]==nil)
assert(comp.layout.knobs[3][2]=='11:_Wet')
assert(comp.layout.switches['3:_Release'][1]=='16:_Auto_Release')
assert(comp.layout.switches['11:_Wet'][1]=='15:_Auto_Make_Up_Gain')
assert(comp.layout.switches['7:_Hipass'][1]=='12:_Filter_Preview')
print('Shared Lua module layout and response validation passed')

-- Actual container order, stale template GUIDs and native ReaEQ classification.
-- Addresses change with position just like REAPER's encoded child addresses.
local base=0x2000000
local function addr(i)return base+2*i+1 end
local function index(f)return (f-base-1)//2 end
local nextguid=0
local function make(role,model)
  nextguid=nextguid+1
  return {role=role,model=model,guid=string.format('{%08x-0000-0000-0000-000000000000}',nextguid),on=true}
end
local function model(role)return M.models(role)[1] end
local chain={make(3,model(3)),make(5),make(0,model(0)),make(4,model(4)),make(1,model(1)),make(2,model(2))}
local ext={P_EXT_unused=''}
ext['P_EXT:ReaNuage_StripOrder']='015234'
for i=0,4 do ext['P_EXT:ReaNuage_Module_'..i]=string.rep('f',32) end
local function child(f)return chain[index(f)] end
local playstate=1
local undo=0
reaper.TrackFX_GetCount=function()return 1 end
reaper.TrackFX_GetNamedConfigParm=function(_,f,k)
  if f==0 then
    if k=='renamed_name' then return true,M.name end
    if k=='container_count' then return true,tostring(#chain) end
    if k=='container_nch' then return true,'2' end
    local i=k:match('^container_item%.(%d+)$');if i then return true,tostring(addr(tonumber(i)+1)) end
    return false,''
  end
  local item=assert(child(f),'bad child address')
  if k=='parallel' then return true,item.parallel and '1' or '0' end
  if item.role==5 then
    if k=='renamed_name' then return true,'ReaNuage EQ' end
    if k=='original_name' then return true,'VST: ReaEQ (Cockos)' end
    if k=='BANDTYPE5' then return true,'3' end
    if k=='fx_ident' then return true,'reaeq.dll' end
  elseif item.model then
    if k=='fx_ident' then return true,item.model.identitySuffix end
    if k=='original_name' then return true,item.model.originalName end
  end
  return false,''
end
reaper.GetSetMediaTrackInfo_String=function(_,k,v,set)if set then ext[k]=v end;return true,ext[k] or '' end
reaper.TrackFX_GetFXGUID=function(_,f)return assert(child(f)).guid end
reaper.GetPlayState=function()return playstate end
reaper.GetTrackStateChunk=function()return true,'snapshot' end
reaper.SetTrackStateChunk=function()error('unexpected rollback') end
reaper.Undo_BeginBlock2=function()undo=undo+1 end
reaper.Undo_EndBlock2=function()undo=undo-1 end
reaper.PreventUIRefresh=function()end
reaper.TrackList_AdjustWindows=function()end
reaper.UpdateArrange=function()end
reaper.TrackFX_CopyToTrack=function(_,f,_,dst,move)assert(move);table.insert(chain,index(dst),table.remove(chain,index(f))) end
reaper.TrackFX_Delete=function(_,f)table.remove(chain,index(f));return true end
reaper.TrackFX_AddByName=function(_,name,_,instantiate)
  local f=-instantiate-1000
  for role=0,4 do for _,m in ipairs(M.models(role)) do
    if m.originalName==name then table.insert(chain,index(f),make(role,m));return f end
  end end
  return -1
end
reaper.TrackFX_GetEnabled=function(_,f)return child(f).on end
reaper.TrackFX_SetEnabled=function(_,f,on)child(f).on=on;return true end
reaper.TrackFX_GetParamFromIdent=function(_,f,id)
  for i,p in ipairs(child(f).model.controls) do if p.id==id then return i-1 end end return -1
end
reaper.TrackFX_GetParamName=function(_,f,p)return true,child(f).model.controls[p+1].name end
reaper.TrackFX_GetNumParams=function(_,f)return child(f).model and #child(f).model.controls or 0 end
reaper.TrackFX_GetIOSize=function()return 0,2,2 end
local function order(st)return table.concat(st.order) end
local t={}
local st=M.resolve(t)
assert(not st.error and order(st)=='350412' and st.slots[5].fx==addr(2),'physical order must override stale metadata including native EQ')
assert(st.slots[1].guid==chain[5].guid,'stale module GUID must not hide unique child')
assert(M.move(t,5,2),'reorder while playing')
st=M.resolve(t)
assert(order(st)=='304125' and st.slots[5].fx==addr(6),'native EQ moves in the physical chain')
playstate=5 -- recording and playing
local alternative=M.models(1)[2];assert(alternative and alternative.id~='reacomp')
local previous=st.slots[1].guid
assert(M.replace(t,1,alternative),'replace while recording')
st=M.resolve(t)
assert(order(st)=='304125' and st.slots[1].guid~=previous and st.slots[1].model.id==alternative.id and chain[4].on)
assert(M.replace(t,0,nil),'remove while recording')
st=M.resolve(t)
assert(order(st)=='304125' and not st.slots[0] and #chain==5,'empty role retains its saved position')
assert(M.replace(t,0,model(0)),'add while recording')
st=M.resolve(t)
assert(order(st)=='304125' and st.slots[0] and #chain==6 and not chain[2].on)
chain[#chain+1]=make(1,model(1))
st=M.resolve(t)
assert(st.error and not M.move(t,1,2),'duplicate child remains protected')
assert(not M.replace(t,1,alternative),'replacement with duplicate child remains protected')
table.remove(chain)
chain[1].parallel=true
assert(M.resolve(t).error and not M.move(t,3,2),'parallel child remains protected')
assert(undo==0)
print('Strip order, template identity, native EQ, live edits and structural guards passed')
