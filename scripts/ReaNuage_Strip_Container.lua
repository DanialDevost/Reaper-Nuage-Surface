-- ReaNuage: shared native FX-container model (REAPER 7.06+)
local r=reaper
local M={name='ReaNuage Channel Strip',default={0,1,5,2,3,4},labels={[0]='Gate','Comp','Tools','Sat','Limit','EQ'}}
local key='P_EXT:ReaNuage_StripOrder'
local rolekey=function(n)return 'P_EXT:ReaNuage_Module_'..n end
local function config(t,f,k) local ok,v=r.TrackFX_GetNamedConfigParm(t,f,k);if ok then return v end end
local function getext(t,k) local _,v=r.GetSetMediaTrackInfo_String(t,k,'',false);return v or '' end
local function setext(t,k,v) return r.GetSetMediaTrackInfo_String(t,k,v,true) end
local function copy(a)local b={} for i,v in ipairs(a) do b[i]=v end return b end
local function decode(v)return (v:gsub('&lt;','<'):gsub('&gt;','>'):gsub('&quot;','"'):gsub('&apos;',"'"):gsub('&amp;','&')) end
local function attrs(s)local a={} for k,v in s:gmatch('([%w_]+)="([^"]*)"') do a[k]=decode(v) end return a end
local function guid(t,f)return r.TrackFX_GetFXGUID(t,f) end
local function guidhex(t,f)
  local a,b,c,d,e=(guid(t,f) or ''):lower():match('^{?(%x%x%x%x%x%x%x%x)%-(%x%x%x%x)%-(%x%x%x%x)%-(%x%x%x%x)%-(%x%x%x%x%x%x%x%x%x%x%x%x)}?$')
  if not a then return '' end
  local function reversebytes(v)local out='' for i=1,#v,2 do out=v:sub(i,i+1)..out end return out end
  return reversebytes(a)..reversebytes(b)..reversebytes(c)..d..e
end
local function writeorder(t,order)local a={} for i,v in ipairs(order) do a[i]=tostring(v) end return setext(t,key,table.concat(a)) end
local roles={GATE=0,COMP=1,TOOLS=2,SAT=3,LIMIT=4}
local models={}
function M.reload()
  local file=io.open(r.GetResourcePath()..'/ReaNuage/Maps/Channel Strip.xml','rb')
  if not file then return false end
  local xml=file:read('*a');file:close();local out={}
  for tag,body in xml:gmatch('<Module%s+([^>]+)>(.-)</Module>') do
    local m=attrs(tag);m.role=roles[m.role];m.params={};m.controls={};m.layout={rows=0,knobs={},switches={}}
    if m.role~=nil and m.identitySuffix and m.originalName then
      local pblock=body:match('<Parameters>(.-)</Parameters>') or ''
      for p in pblock:gmatch('<Parameter%s+([^>]+)') do local a=attrs(p);if a.id then m.params[a.id]=a end end
      local controls=body:match('<ChannelSettings[^>]*>(.-)</ChannelSettings>') or ''
      for p in controls:gmatch('<Knob%s+([^>]+)') do
        local a=attrs(p);local row,col=tonumber(a.row),tonumber(a.column)
        if m.params[a.param] and row and col and row>=1 and row<=32 and (col==1 or col==2) then
          m.controls[#m.controls+1]=m.params[a.param]
          m.layout.rows=math.max(m.layout.rows,row);m.layout.knobs[row]=m.layout.knobs[row] or {};m.layout.knobs[row][col]=a.param
        end
      end
      for p in controls:gmatch('<Switch%s+([^>]+)') do
        local a=attrs(p)
        if m.params[a.param] and m.params[a.anchor] then
          m.controls[#m.controls+1]=m.params[a.param]
          local sw=m.layout.switches[a.anchor] or {};sw[#sw+1]=a.param;m.layout.switches[a.anchor]=sw
        end
      end
      m.meter=attrs(body:match('<Meter%s+([^>]+)') or '')
      out[#out+1]=m
    end
  end
  if #out==0 then return false end;models=out;return true
end
M.reload()
local function clamp(x)return math.max(0,math.min(1,x)) end
function M.displayPosition(n,p)
  n=clamp(n);local curve=p and p.curve
  local step=tonumber(p and p.step) or .005
  if curve=='amplitude_db' or curve=='inverse_db' then
    local bottom=10^(((tonumber(p.floor) or -80)-(curve=='amplitude_db' and 20*math.log(2,10) or 0))/20)
    if n<bottom then return 0 end
    return clamp((step+20*math.log(n/bottom,10))/(-20*math.log(bottom,10)+step))
  elseif curve=='logarithmic' then
    local k=tonumber(p.range)/tonumber(p.offset);return clamp(math.log(1+n*k)/math.log(1+k))
  elseif curve=='ratio' then
    local k,maximum=tonumber(p.range),tonumber(p.finiteMax);if n>maximum*(1+1e-9) then return 1 end
    return clamp(math.log(1+n*k)/math.log(1+k*maximum)/(1+step))
  end
  return n
end
function M.nativePosition(x,p)
  x=clamp(x);local curve=p and p.curve
  local step=tonumber(p and p.step) or .005
  if curve=='amplitude_db' or curve=='inverse_db' then
    local bottom=10^(((tonumber(p.floor) or -80)-(curve=='amplitude_db' and 20*math.log(2,10) or 0))/20)
    local pos=x*(-20*math.log(bottom,10)+step)
    if pos<step*.5 then return 0 end
    return clamp(bottom*10^(math.max(0,pos-step)/20))
  elseif curve=='logarithmic' then
    local k=tonumber(p.range)/tonumber(p.offset);return clamp(((1+k)^x-1)/k)
  elseif curve=='ratio' then
    local k,maximum=tonumber(p.range),tonumber(p.finiteMax);local y=x*(1+step)
    if y>1+step*.5 then return 1 end
    return math.max(0,math.min(maximum,((1+k*maximum)^math.min(1,y)-1)/k))
  end
  return x
end
function M.mappedParam(t,f,p)
  if not f or not p or not r.TrackFX_GetParamFromIdent then return nil end
  local id=r.TrackFX_GetParamFromIdent(t,f,p.id)
  if not id or id<0 then return nil end
  local _,name=r.TrackFX_GetParamName(t,f,id)
  if name~=p.name then return nil end
  return id
end
function M.models(role)local out={} for _,m in ipairs(models) do if m.role==role then out[#out+1]=m end end return out end
local function param(t,f,name)
  for p=0,r.TrackFX_GetNumParams(t,f)-1 do local _,n=r.TrackFX_GetParamName(t,f,p);if n==name then return p end end
end
M.param=param
function M.isEQ(t,f)
  local n=(config(t,f,'original_name') or ''):lower()
  local id=(config(t,f,'fx_ident') or ''):lower()
  -- Match the native six-band ReaNuage EQ as well as older Channel EQ VST3s.
  -- Do not classify an arbitrary ReaEQ elsewhere in the chain.
  if config(t,f,'renamed_name')=='ReaNuage EQ' and n:find('reaeq',1,true) and (tonumber(config(t,f,'BANDTYPE5')) or -1)>=0 then return true end
  return (n=='vst3: channel eq (independent audio tools)' or n=='channel eq' or n=='channel eq (independent audio tools)' or id:find('channel eq.vst3',1,true)) and param(t,f,'EQ Enabled')~=nil and param(t,f,'Low Frequency')~=nil and param(t,f,'Pre Enabled')==nil
end
function M.isPre(t,f)
  local n=(config(t,f,'original_name') or ''):lower()
  local id=(config(t,f,'fx_ident') or ''):lower()
  return (n=='vst3: channel pre (independent audio tools)' or n=='channel pre' or n=='channel pre (independent audio tools)' or id:find('channel pre.vst3',1,true)) and param(t,f,'Pre Enabled')~=nil and param(t,f,'Pre Gain')~=nil
end
function M.classify(t,f)
  if M.isEQ(t,f) then return 5 end
  local id=(config(t,f,'fx_ident') or ''):lower()
  for _,m in ipairs(models) do
    local suffix=m.identitySuffix:lower()
    if id:sub(-#suffix)==suffix then
      local n=#id-#suffix
      if n==0 or id:sub(n,n)=='/' or id:sub(n,n)=='\\' then return m.role,m end
    end
  end
end
function M.container(t)
  local found
  for f=0,r.TrackFX_GetCount(t)-1 do
    if config(t,f,'renamed_name')==M.name and tonumber(config(t,f,'container_count')) then
      if found~=nil then return nil,'Duplicate strip containers' end;found=f
    end
  end
  return found
end
function M.children(t,c)
  local n=tonumber(config(t,c,'container_count'));if not n or n<0 or n>1024 then return nil end
  local a={} for j=0,n-1 do local f=tonumber(config(t,c,'container_item.'..j));if not f then return nil end;a[#a+1]=f end return a
end
local function address(t,c,i)return 0x2000000+(i+1)*(r.TrackFX_GetCount(t)+1)+c+1 end
function M.resolve(t)
  local c,err=M.container(t);local order=copy(M.default);local saved=getext(t,key)
  if #saved==6 and saved:match('^[0-5]+$') then local seen={} for i=1,6 do seen[saved:sub(i,i)]=true end;local n=0 for _ in pairs(seen) do n=n+1 end;if n==6 then for i=1,6 do order[i]=tonumber(saved:sub(i,i)) end end end
  local state={container=c,order=order,slots={},children={},error=err}
  if c==nil then return state end
  local children=M.children(t,c);if not children then state.error='Cannot resolve container children';return state end
  state.children=children
  local actual,present,byrole,ordered={},{},{},{}
  for _,f in ipairs(children) do
    local role,m=M.classify(t,f)
    if role==nil then state.error='Unknown or duplicate strip child'
    else
      local item={fx=f,model=m,guid=guid(t,f),role=role}
      ordered[#ordered+1]=item
      local list=byrole[role] or {};list[#list+1]=item;byrole[role]=list
    end
    if tonumber(config(t,f,'parallel') or '0')>0 then state.error='Parallel child: serial editing blocked' end
  end
  -- Unique children in a managed container are authoritative. A template
  -- or duplicated track may contain regenerated FX GUIDs and stale P_EXT
  -- assignments. Keep ambiguous/unknown children protected from edits.
  for role,list in pairs(byrole) do
    if #list==1 then state.slots[role]=list[1]
    else
      state.error='Unknown or duplicate strip child'
      if role==5 then state.slots[role]=list[1]
      else
        local saved=getext(t,rolekey(role));local chosen,matches=nil,0
        if saved~='' then for _,item in ipairs(list) do
          if guidhex(t,item.fx)==saved then chosen=item;matches=matches+1 end
        end end
        if matches==1 then state.slots[role]=chosen end
      end
    end
  end
  for _,item in ipairs(ordered) do
    local role=item.role
    if state.slots[role]==item and not present[role] then
      present[role]=true;actual[#actual+1]=role
    end
  end
  local j=1 for i,role in ipairs(order) do if present[role] then order[i]=actual[j];j=j+1 end end
  return state
end
local function transaction(t,desc,fn)
  -- Move/replace is an explicit edit, including while transport is running.
  -- Preserve the host undo block and validated rollback on failed mutations.
  local ok,chunk=r.GetTrackStateChunk(t,'',false);if not ok or chunk=='' then return false,'Track snapshot unavailable' end
  r.Undo_BeginBlock2(0);r.PreventUIRefresh(1)
  local ran,success,msg=pcall(fn)
  if not ran or not success then
    if not r.SetTrackStateChunk(t,chunk,false) then msg='Rollback failed; undo immediately' end
  end
  r.PreventUIRefresh(-1);r.Undo_EndBlock2(0,desc,-1);r.TrackList_AdjustWindows(false);r.UpdateArrange()
  return ran and success,msg or (not ran and tostring(success) or nil)
end
function M.move(t,from,to)
  if from==to then return true end
  local st=M.resolve(t);if not st.container or st.error then return false,st.error or 'Create strip container first' end
  local a,b for i,role in ipairs(st.order) do if role==from then a=i elseif role==to then b=i end end
  if not a or not b then return false,'Invalid module role' end
  local order=copy(st.order);table.remove(order,a);table.insert(order,b,from)
  return transaction(t,'ReaNuage reorder channel strip',function()
    local target={} for _,role in ipairs(order) do if st.slots[role] then target[#target+1]=st.slots[role].guid end end
    if #target~=#st.children then return false,'Unknown container child' end
    for i,g in ipairs(target) do
      local children=M.children(t,st.container);if not children or #children~=#target then return false,'Container changed' end
      if guid(t,children[i])~=g then
        local j=i+1 while j<=#children and guid(t,children[j])~=g do j=j+1 end
        if j>#children then return false,'FX identity lost' end
        r.TrackFX_CopyToTrack(t,children[j],t,children[i],true)
        children=M.children(t,st.container)
        if not children or #children~=#target or guid(t,children[i])~=g then return false,'Move not verified' end
      end
    end
    return writeorder(t,order),'Could not save strip order'
  end)
end
local function addChild(t,c,pos,name)
  local old=M.children(t,c);if not old then return nil end
  local before={} for _,f in ipairs(old) do before[guid(t,f)]=true end
  local count=r.TrackFX_GetCount(t)
  local result=r.TrackFX_AddByName(t,name,false,-1000-address(t,c,pos))
  local new=M.children(t,c)
  if result<0 or r.TrackFX_GetCount(t)~=count or not new or #new~=#old+1 then return nil end
  local f=new[pos+1];if not f or before[guid(t,f)] then return nil end
  return f
end
function M.replace(t,role,model)
  if role==5 or role<0 or role>4 then return false,'EQ is a fixed processor' end
  local st=M.resolve(t);if not st.container or st.error then return false,st.error or 'Create strip container first' end
  if model and model.role~=role then return false,'Wrong module role' end
  if model and tonumber(config(t,st.container,'container_nch') or '0')~=2 then return false,'Manual replacement required for multichannel pin routing' end
  local old=st.slots[role]
  if old and model and old.model and old.model.id==model.id then return true end
  return transaction(t,'ReaNuage select strip module',function()
    if not writeorder(t,st.order) then return false,'Could not save order' end
    if not model then
      if old and not r.TrackFX_Delete(t,old.fx) then return false,'Delete failed' end
      return setext(t,rolekey(role),''),'Could not clear role'
    end
    local pos=0;for _,v in ipairs(st.order) do if v==role then break end;if st.slots[v] then pos=pos+1 end end
    local on=old and r.TrackFX_GetEnabled(t,old.fx) or false
    local new=addChild(t,st.container,pos,model.originalName);if not new then return false,'FX installation or insertion failed' end
    r.TrackFX_SetEnabled(t,new,false)
    local newGuid=guid(t,new);local role2,m=M.classify(t,new)
    if role2~=role or not m or m.id~=model.id then return false,'Inserted FX identity mismatch' end
    for _,p in ipairs(model.controls) do
      local id=r.TrackFX_GetParamFromIdent(t,new,p.id);if id<0 then return false,'Parameter map mismatch' end
      local _,pn=r.TrackFX_GetParamName(t,new,id);if pn~=p.name then return false,'Parameter name mismatch' end
    end
    local _,ins,outs=r.TrackFX_GetIOSize(t,new);if ins<2 or outs<2 then return false,'FX I/O mismatch' end
    if old then
      local children=M.children(t,st.container)
      if not children or guid(t,children[pos+2])~=old.guid or not r.TrackFX_Delete(t,children[pos+2]) then return false,'Old FX changed' end
    end
    local children=M.children(t,st.container);local f=children and children[pos+1]
    if not f or guid(t,f)~=newGuid then return false,'Replacement position changed' end
    if not setext(t,rolekey(role),guidhex(t,f)) then return false,'Could not save module identity' end
    r.TrackFX_SetEnabled(t,f,on);return true
  end)
end
-- Explicit setup: migrate contiguous existing serial stereo processors only.
-- Existing order is preserved (no unintended change to a mix).
function M.setup(t)
  if not r.TrackFX_GetNamedConfigParm or not r.TrackFX_CopyToTrack then return false,'REAPER 7.06+ required' end
  local c,err=M.container(t);if err then return false,err end
  if c~=nil then return true,'Existing container' end
  if r.GetMediaTrackInfo_Value(t,'I_NCHAN')~=2 then return false,'Multichannel track: create and wire container manually' end
  if #models==0 then return false,'Channel Strip.xml missing' end
  local items,seen,pre={},{}
  for f=0,r.TrackFX_GetCount(t)-1 do
    if M.isPre(t,f) then pre=f end
    if param(t,f,'Noise Gate Enabled') and param(t,f,'Standard Comp Enabled') then return false,'Legacy combined strip: not converted' end
    if param(t,f,'EQ Enabled') and param(t,f,'Pre Enabled') then return false,'Legacy combined EQ/PRE: not converted' end
    local role=M.classify(t,f)
    if role~=nil then
      if seen[role] or tonumber(config(t,f,'parallel') or '0')>0 then return false,'Duplicate or parallel module' end
      seen[role]=true;items[#items+1]={fx=f,role=role,guid=guid(t,f)}
    end
  end
  for i=2,#items do if items[i].fx~=items[i-1].fx+1 then return false,'Managed FX are not contiguous; no unrelated FX will be crossed' end end
  if #items>0 and pre and pre>=items[1].fx then return false,'PRE must precede the strip' end
  -- Initial chain migration is different from editing an existing strip.
  if r.GetPlayState()~=0 then return false,'Stop playback before creating a strip container' end
  return transaction(t,'ReaNuage create channel strip container',function()
    local pos=#items>0 and items[1].fx or (pre and pre+1 or 0)
    if not pre then
      local f=r.TrackFX_AddByName(t,'VST3: Channel Pre (Independent Audio Tools)',false,-1000-pos)
      if f~=pos or not M.isPre(t,f) then return false,'Channel Pre VST3 missing' end
      pos=pos+1
    end
    local c=r.TrackFX_AddByName(t,'Container',false,-1000-pos)
    if c~=pos or tonumber(config(t,c,'container_count'))~=0 or not r.TrackFX_SetNamedConfigParm(t,c,'renamed_name',M.name) then return false,'Container creation failed' end
    local cg=guid(t,c)
    local function root(g)for i=0,r.TrackFX_GetCount(t)-1 do if guid(t,i)==g then return i end end end
    for _,item in ipairs(items) do
      c=root(cg);local f=root(item.guid);local ch=c and M.children(t,c)
      if not c or not f or not ch then return false,'FX identity changed' end
      r.TrackFX_CopyToTrack(t,f,t,address(t,c,#ch),true)
      c=root(cg);ch=c and M.children(t,c)
      if not ch or not ch[#ch] or guid(t,ch[#ch])~=item.guid then return false,'Move into container not verified' end
    end
    c=root(cg);if not c then return false,'Container missing' end
    -- Existing processing keeps its signal order. Fresh modules use default.
    local order=copy(M.default)
    if #items>0 then local j=1 for i,role in ipairs(order) do if seen[role] then order[i]=items[j].role;j=j+1 end end end
    if not writeorder(t,order) then return false,'Order metadata failed' end
    -- EQ is always present. On fresh strips, install default available module
    -- models in default order; new dynamics are bypassed by default.
    for _,role in ipairs(order) do
      if not seen[role] and (role==5 or #items==0) then
        local model=M.models(role)[1]
        local name=role==5 and 'VST3: Channel EQ (Independent Audio Tools)' or (model and model.originalName)
        if name then
          local st=M.resolve(t);if st.error then return false,st.error end
          local at=0 for _,v in ipairs(order) do if v==role then break end;if st.slots[v] then at=at+1 end end
          -- Optional unavailable third-party defaults stay empty; only attempt
          -- exact installed names to avoid accidental fallback substitutions.
          local installed=role==5
          if not installed and r.EnumInstalledFX then local i=0 while true do local ok,n=r.EnumInstalledFX(i);if not ok then break end;if n==name then installed=true;break end;i=i+1 end end
          if installed then
            local f=addChild(t,c,at,name);if not f then return false,'Failed to insert '..name end
            local rr,mm=M.classify(t,f)
            if rr~=role or (role<5 and (not mm or mm.id~=model.id)) then return false,'FX identity mismatch' end
            if role<5 then r.TrackFX_SetEnabled(t,f,false);if not setext(t,rolekey(role),guidhex(t,f)) then return false,'Role metadata failed' end end
          end
        end
      end
    end
    local st=M.resolve(t);if st.error or not st.slots[5] then return false,st.error or 'EQ not found' end
    for role,item in pairs(st.slots) do if role<5 and not setext(t,rolekey(role),guidhex(t,item.fx)) then return false,'Role metadata failed' end end
    return true
  end)
end
return M
