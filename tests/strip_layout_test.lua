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
