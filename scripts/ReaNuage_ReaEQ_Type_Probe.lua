-- Read-only ReaEQ type probe. Select a track containing ReaNuage EQ.
local r=reaper
local t=r.GetSelectedTrack(0,0)
if not t then return end
local lines={}
local function log(x) lines[#lines+1]=x end
local function scan(f)
 local ok,n=r.TrackFX_GetNamedConfigParm(t,f,'renamed_name')
 if ok and n=='ReaNuage EQ' then
  log('FX '..f..' '..n)
  for b=0,5 do
   local a,c=r.TrackFX_GetNamedConfigParm(t,f,'BANDTYPE'..b)
   local e,v=r.TrackFX_GetNamedConfigParm(t,f,'BANDENABLED'..b)
   log(('band %d config=%s enabled=%s'):format(b+1,tostring(c),tostring(v)))
  end
  for p=0,r.TrackFX_GetNumParams(t,f)-1 do
   local yes,ty,ord,pt,norm=r.TrackFX_GetEQParam(t,f,p)
   local _,name=r.TrackFX_GetParamName(t,f,p,'')
   log(('param %d %s ok=%s type=%s ordinal=%s paramtype=%s'):format(p,name,tostring(yes),tostring(ty),tostring(ord),tostring(pt)))
  end
 end
 local a,c=r.TrackFX_GetNamedConfigParm(t,f,'container_count')
 if a then for j=0,tonumber(c)-1 do local k,v=r.TrackFX_GetNamedConfigParm(t,f,'container_item.'..j);if k then scan(tonumber(v)) end end end
end
for f=0,r.TrackFX_GetCount(t)-1 do scan(f) end
local output=table.concat(lines,'\n')..'\n'
r.ShowConsoleMsg(output)
local file=io.open(r.GetResourcePath()..'/ReaNuage_ReaEQ_Type_Probe.txt','w')
if file then file:write(output);file:close() end
