// Included after existing route menu, Q-Link and undo helpers.
static void openStripMenu(int panel,int strip,int role){
  closeRouteMenu();auto tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  if(!routeValid(tr)||role<0||role>=5)return;
  if(channelStripFX(tr)>=0){routeNotice("Legacy strip present; use a separate modular test track");return;}
  if(g_stripModels.empty()){routeNotice("Install Channel Strip.xml and reload maps");return;}
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.slot=role;m.rack=RackStrip;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
  m.stripProject=wheelProject();m.stripTrack.set(tr);
  const int target=stripModuleFX(tr,role);if(target>=0)m.stripTargetGuid=stripGuid(tr,target);
  m.options.push_back({"No Module",-1,nullptr});
  auto current=stripModel(tr,role);
  for(int i=0;i<(int)g_stripModels.size();++i)if(g_stripModels[i].role==role){
    if(current==&g_stripModels[i])m.selected=(int)m.options.size();
    m.options.push_back({g_stripModels[i].name,i,nullptr,g_stripModels[i].id});
  }
  g_routeMenu=std::move(m);redrawNuageRacks();
}
static bool selectStripOne(MediaTrack* tr,int role,const std::string& id){
  if(!routeValid(tr)||channelStripFX(tr)>=0||!apiFXCount||!apiFXAdd||!apiFXDelete||!apiFXGUID||!apiFXSetEnabled||!apiTrackString)return false;
  g_stripCache.erase(tr);auto c=stripResolved(tr);int old=c.fx[role];
  const StripXML::Model* wanted=nullptr;
  if(!id.empty()){for(auto& m:g_stripModels)if(m.role==role&&m.id==id)wanted=&m;if(!wanted)return false;}
  if(c.container>=0){
    const auto before=stripChildren(tr,c.container);
    int sameRole=0;for(int f:before){int m=stripModelIndex(tr,f);if(m>=0&&g_stripModels[m].role==role)++sameRole;}
    if(sameRole>(old>=0?1:0))return false;
    // Native FX mutations run synchronously on the host/UI thread. Allow
    // playback and recording; keep all identity and channel-routing checks.
    if(!wanted){
      if(!stripSaveOrder(tr,c.order))return false;
      if(old>=0&&!apiFXDelete(tr,old))return false;
      const bool ok=stripSave(tr,role,"");g_stripCache.erase(tr);return ok;
    }
    if(old>=0&&c.model[role]>=0&&g_stripModels[c.model[role]].id==id)return stripSave(tr,role,stripGuid(tr,old));
    // Avoid changing unverified pin routing when replacing a multichannel FX.
    const int nch=stripConfigInt(tr,c.container,"container_nch");
    if(nch<1||nch>2){routeNotice("Replace multichannel container modules manually until pin routing is verified");return false;}
    int pos=0;
    if(old>=0){auto i=std::find(before.begin(),before.end(),old);if(i==before.end())return false;pos=int(i-before.begin());}
    else{
      for(int m:c.order){if(m==role)break;const int f=stripRoleFX(tr,m);if(std::find(before.begin(),before.end(),f)!=before.end())++pos;}
    }
    const std::string oldGuid=old>=0?stripGuid(tr,old):"";
    const bool on=old>=0&&(!apiFXGetEnabled||apiFXGetEnabled(tr,old));
    std::vector<std::string> guids;for(int f:before)guids.push_back(stripGuid(tr,f));
    const int rootCount=apiFXCount(tr);
    const int result=apiFXAdd(tr,wanted->original.c_str(),false,-1000-stripChildAddress(tr,c.container,pos));
    auto after=stripChildren(tr,c.container);
    if(after.size()!=before.size()+1||apiFXCount(tr)!=rootCount){
      if(apiFXCount(tr)==rootCount+1&&result>=0&&result<apiFXCount(tr)&&stripModelIndex(tr,result)>=0)apiFXDelete(tr,result);
      g_stripCache.erase(tr);routeNotice("Container insertion failed; check FX chain or undo");return false;
    }
    int added=-1;for(int f:after)if(std::find(guids.begin(),guids.end(),stripGuid(tr,f))==guids.end()){if(added>=0)return false;added=f;}
    if(added<0)return false;
    apiFXSetEnabled(tr,added,false);
    const std::string newGuid=stripGuid(tr,added);
    const int mi=stripModelIndex(tr,added);int ins=0,outs=0;
    bool ok=pos<(int)after.size()&&after[pos]==added&&!newGuid.empty()&&mi>=0&&g_stripModels[mi].id==id&&apiFXIOSize&&apiFXIOSize(tr,added,&ins,&outs)>=0&&ins>=nch&&outs>=nch;
    if(ok)for(auto& p:wanted->in)if(stripParam(tr,added,wanted->param(p))<0)ok=false;
    if(ok&&old>=0)ok=pos+1<(int)after.size()&&stripGuid(tr,after[pos+1])==oldGuid;
    if(!ok||!stripSave(tr,role,newGuid)){apiFXDelete(tr,added);g_stripCache.erase(tr);routeNotice("Container module validation failed");return false;}
    if(old>=0&&!apiFXDelete(tr,after[pos+1])){stripSave(tr,role,oldGuid);apiFXDelete(tr,added);g_stripCache.erase(tr);return false;}
    after=stripChildren(tr,c.container);
    if(pos>=(int)after.size()||stripGuid(tr,after[pos])!=newGuid){g_stripCache.erase(tr);return false;}
    apiFXSetEnabled(tr,after[pos],on);stripSaveOrder(tr,c.order);g_stripCache.erase(tr);return true;
  }
  int sameRole=0;for(int i=0;i<apiFXCount(tr);++i){int mi=stripModelIndex(tr,i);if(mi>=0&&g_stripModels[mi].role==role)++sameRole;}
  if(sameRole>(old>=0?1:0))return false;
  if(!wanted){
    // Explicit No Module removes the assigned instance in the undo block.
    // Never remove ambiguous or unassigned FX.
    if(old>=0&&!apiFXDelete(tr,old))return false;
    bool ok=stripSave(tr,role,"");g_stripCache.erase(tr);return ok;
  }
  if(old>=0&&c.model[role]>=0&&g_stripModels[c.model[role]].id==id)return stripSave(tr,role,stripGuid(tr,old));
  const int pan=surroundPanFX(tr);
  int nch=pan>=0?nuagePanInputCount(tr,pan):(apiGetVal?(int)apiGetVal(tr,"I_NCHAN"):-1);
  if(nch<1)return false;
  if(old>=0&&nch>2){routeNotice("Replace multichannel modules manually until pin routing is verified");return false;}
  const int count=apiFXCount(tr);
  int pos=old>=0?old:pan>=0?pan:count;
  if(old<0)for(int m=role+1;m<5;++m)if(c.fx[m]>=0)pos=std::min(pos,c.fx[m]);
  const std::string oldGuid=old>=0?stripGuid(tr,old):"";
  const bool on=old>=0?(!apiFXGetEnabled||apiFXGetEnabled(tr,old)):false;
  int added=apiFXAdd(tr,wanted->original.c_str(),false,-1000-pos);
  if(added<0||apiFXCount(tr)!=count+1)return false;
  apiFXSetEnabled(tr,added,false);
  std::string newGuid=stripGuid(tr,added);int mi=stripModelIndex(tr,added),ins=0,outs=0;
  bool ok=added==pos&&!newGuid.empty()&&mi>=0&&g_stripModels[mi].id==id;
  if(ok&&nch>2)ok=apiFXIOSize&&apiFXIOSize(tr,added,&ins,&outs)>=0&&ins>=nch&&outs>=nch;
  if(ok)for(auto& p:wanted->in)if(stripParam(tr,added,wanted->param(p))<0)ok=false;
  if(ok&&old>=0)ok=old+1<apiFXCount(tr)&&stripGuid(tr,old+1)==oldGuid;
  if(!ok){apiFXDelete(tr,added);g_stripCache.erase(tr);routeNotice("Module identity, parameter or I/O check failed");return false;}
  if(!stripSave(tr,role,newGuid)){apiFXDelete(tr,added);g_stripCache.erase(tr);return false;}
  if(old>=0&&!apiFXDelete(tr,old+1)){stripSave(tr,role,oldGuid);apiFXDelete(tr,added);g_stripCache.erase(tr);return false;}
  apiFXSetEnabled(tr,added,on);g_stripCache.erase(tr);return true;
}
static void selectStrip(MediaTrack* tr,int role,const std::string& id){
  if(role<0||role>=5||!routeValid(tr))return;
  const auto peers=qStructuralTargets(tr);if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  const auto original=stripModel(tr,role);const std::string originalID=original?original->id:"";
  if(selectStripOne(tr,role,id)){
    int done=1,skipped=0;for(auto* t:peers){auto p=stripModel(t,role);if(p&&p->id!=originalID&&p->id!=id){++skipped;continue;}if(selectStripOne(t,role,id))++done;else ++skipped;}
    qStructuralNotice("strip modules",done,skipped);
  }else routeNotice("Module selection blocked: check legacy strip, duplicate FX, installation or channel routing");
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage select strip module",-1);
  clearGRCache();redrawNuageRacks();
}

static bool reorderStrip(MediaTrack* tr,int from,int to){
  if(!routeValid(tr)||from==to||from<0||from>5||to<0||to>5||!apiFXCopy||!apiUndoBegin||!apiUndoEnd||!apiTrackString)return false;
  // REAPER's native FX move preserves the actual processor instance/GUID.
  g_stripCache.erase(tr);const auto c=stripResolved(tr);if(c.container<0){routeNotice("Create a ReaNuage Channel Strip container first");return false;}
  auto order=c.order;auto start=std::find(order.begin(),order.end(),from),end=std::find(order.begin(),order.end(),to);
  if(start==order.end()||end==order.end())return false;
  if(start<end)std::rotate(start,start+1,end+1);else std::rotate(end,start,start+1);
  auto children=stripChildren(tr,c.container);std::vector<std::string> desired;
  for(int role:order){
    int f=stripRoleFX(tr,role);
    if(std::find(children.begin(),children.end(),f)!=children.end()){
      if(stripConfigInt(tr,f,"parallel")>0){routeNotice("Parallel strip children cannot be reordered");return false;}
      auto guid=stripGuid(tr,f);if(guid.empty())return false;desired.push_back(guid);
    }
  }
  if(desired.size()!=children.size()){routeNotice("Unknown or duplicate container child; reorder blocked");return false;}
  apiUndoBegin(nullptr);bool ok=true;
  for(size_t i=0;i<desired.size();++i){
    children=stripChildren(tr,c.container);
    if(children.size()!=desired.size()){ok=false;break;}
    if(stripGuid(tr,children[i])==desired[i])continue;
    size_t j=i+1;while(j<children.size()&&stripGuid(tr,children[j])!=desired[i])++j;
    if(j==children.size()){ok=false;break;}
    apiFXCopy(tr,children[j],tr,children[i],true);
    children=stripChildren(tr,c.container);
    if(children.size()!=desired.size()||stripGuid(tr,children[i])!=desired[i]){ok=false;break;}
  }
  if(ok)ok=stripSaveOrder(tr,order);
  apiUndoEnd(nullptr,"ReaNuage reorder channel strip",-1);
  g_stripCache.erase(tr);clearGRCache();redrawNuageRacks();
  if(!ok)routeNotice("Strip move not verified; undo the operation before continuing");
  return ok;
}
