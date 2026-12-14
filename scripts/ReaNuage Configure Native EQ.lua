-- Configure a dedicated six-band ReaEQ on selected tracks.
-- Never modify existing unmarked ReaEQ instances.
local r=reaper
r.Undo_BeginBlock()
for i=0,r.CountSelectedTracks(0)-1 do
 local tr=r.GetSelectedTrack(0,i)
 local fx=-1
 for j=0,r.TrackFX_GetCount(tr)-1 do
  local ok,n=r.TrackFX_GetNamedConfigParm(tr,j,"renamed_name")
  if ok and n=="ReaNuage EQ" then fx=j break end
 end
 if fx<0 then
  fx=r.TrackFX_AddByName(tr,"ReaEQ (Cockos)",false,-1)
  if fx>=0 then
   local types={1,2,2,4,0,5}
   local hz={100,500,2000,10000,20,20000}
   local success=true
   for b=0,5 do
    success=r.TrackFX_SetNamedConfigParm(tr,fx,"BANDTYPE"..b,tostring(types[b+1])) and success
    success=r.TrackFX_SetNamedConfigParm(tr,fx,"BANDENABLED"..b,"0") and success
   end
   for b=0,5 do
    local ordinal=0
    for k=0,b-1 do if types[k+1]==types[b+1] then ordinal=ordinal+1 end end
    success=r.TrackFX_SetEQParam(tr,fx,types[b+1],ordinal,0,hz[b+1],false) and success
   end
   if success then r.TrackFX_SetNamedConfigParm(tr,fx,"renamed_name","ReaNuage EQ")
   else r.TrackFX_Delete(tr,fx);r.ShowConsoleMsg("Could not configure six bands; add bands 5/6 manually and rename ReaEQ to ReaNuage EQ.\n") end
  end
 end
end
r.Undo_EndBlock("Configure ReaNuage EQ",-1)
