// Included after existing route menu, Q-Link and undo helpers.
static void openStripMenu(int panel,int strip,int role){
  closeRouteMenu();auto tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  if(!routeValid(tr)||role<0||role>=5)return;
  if(channelStripFX(tr)>=0){routeNotice("Legacy strip present; use a separate modular test track");return;}
  if(g_stripModels.empty()){routeNotice("Install Channel Strip.xml and reload maps");return;}
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.slot=role;m.rack=RackStrip;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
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
  int sameRole=0;for(int i=0;i<apiFXCount(tr);++i){int mi=stripModelIndex(tr,i);if(mi>=0&&g_stripModels[mi].role==role)++sameRole;}
  if(sameRole>(old>=0?1:0))return false;
  if(!wanted){
    // No Module unassigns and bypasses rather than destroying automation.
    // Existing effect stays accessible in the native FX chain.
    if(old>=0)apiFXSetEnabled(tr,old,false);
    bool ok=stripSave(tr,role,"none");g_stripCache.erase(tr);return ok;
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
  redrawNuageRacks();
}
