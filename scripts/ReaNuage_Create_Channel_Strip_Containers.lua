-- @description ReaNuage: Create channel strip containers on selected tracks
-- @version 1.0
local r=reaper
local dir=({r.get_action_context()})[2]:match('^(.*[\\/])')
local M=dofile(dir..'ReaNuage_Strip_Container.lua')
local tracks={} for i=0,r.CountSelectedTracks2(0,false)-1 do tracks[#tracks+1]=r.GetSelectedTrack2(0,i,false) end
if #tracks==0 then r.MB('Select tracks first.','ReaNuage',0);return end
if r.GetPlayState()~=0 then r.MB('Stop playback before creating containers.','ReaNuage',0);return end
local done,errors=0,{}
for _,t in ipairs(tracks) do local ok,err=M.setup(t);if ok then done=done+1 else local _,n=r.GetTrackName(t);errors[#errors+1]=n..': '..(err or 'Validation failed') end end
r.MB(('Container ready on %d / %d track(s).'):format(done,#tracks)..(#errors>0 and '\n\nSkipped:\n'..table.concat(errors,'\n') or ''),'ReaNuage',0)
