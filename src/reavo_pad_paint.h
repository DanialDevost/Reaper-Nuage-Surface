// A distinct ReaVo visual design. No Fairlight artwork is loaded or distributed.
// Runs through the exact same Direct2D/GDI rendering pipeline as MasterMFD.
static void padPaint(HDC dc){
 const COLORREF bg=rgb(15,24,30),panel=rgb(28,41,49),edge=rgb(48,65,76),ink=rgb(225,235,239),dim=rgb(138,160,172),accent=rgb(76,188,188);
 rect(dc,0,0,800,480,bg);rect(dc,3,36,794,34,panel);
 const auto g=ReaVoPadLayout::graph;rect(dc,g.x,g.y,g.w,g.h,panel);
 MediaTrack* tr=selected();const bool ready=routeValid(tr);
 if(ready){
  RenderCacheScope cache;
  if(sub==1||sub==7){label(dc,sub==7?"INPUT FILTERS":"EQUALIZER",14,111,380,20,12,ink,false,true);paintNuageEQGraph(dc,tr,channelEQFX(tr),14,132,380,148,sub==7);}
  else if(sub==5||sub==0){
   if(sub==0){label(dc,"INPUT  /  "+nuageInputRoute(tr),14,111,380,24,12,ink,false,true);}
   else label(dc,"POSITION",14,111,380,18,12,ink,false,true);
   if(surroundPanFX(tr)>=0){paintChannelPanView(dc,tr,2,14,128,186,160,false,ink);paintChannelPanView(dc,tr,2,206,128,186,160,true,ink);}
   else paintNativePanInstrument(dc,tr,14,135,380,143,false,ink);
  }else if(sub==2){const int mod=std::clamp(processingPage,0,4);
   label(dc,stripTitle(tr,mod),14,111,306,22,13,ink,false,true);
   paintStripBody(dc,tr,-1,-1,mod,14,136,380,142,panel,ink,false,dynAlt||isAltHeld());
  }else if(sub==3||sub==4){
   label(dc,"AUXILIARIES",14,111,380,21,12,ink,false,true);
   const int count=sub==3?8:4;for(int i=0;i<count;++i){const int logical=(sub==3?0:8)+i,send=nuageRouteSend(tr,logical),x=16+i*(376/count),w=376/count-6;
    const auto p=sendRead(tr,logical,false);rect(dc,x,139,w,116,bg);if(auxSendValid(tr,send)){int len=(int)std::lround(clamp01(p.norm)*110);rect(dc,x+3,252-len,w-6,len,auxValue(tr,send,"B_MUTE",1)<.5?accent:edge);}
    label(dc,"A"+std::to_string(logical+1),x,258,w,19,11,dim,true);}
  }else if(sub==6&&padPluginFX(tr)>=0){
   label(dc,insertName(tr,padPluginFX(tr)),14,132,380,48,21,ink,false,true);
   label(dc,"Parameter page "+std::to_string(padPluginPage+1)+" / "+std::to_string(padPluginMap.size()),14,186,380,30,14,dim,false,true);
   label(dc,"Drag controls or use the mouse wheel",14,220,380,32,12,dim);
  }else{label(dc,"INSERT CHAIN",14,111,380,22,12,ink,false,true);for(int i=0;i<8;++i){int slot=processingPage*8+i,fx=insertFX(tr,slot);label(dc,std::to_string(slot+1)+"   "+insertName(tr,fx),14+(i/4)*190,137+(i%4)*34,185,28,12,fx>=0?ink:dim);}}
  masterMeter(dc,tr,ReaVoPadLayout::meter.x,ReaVoPadLayout::meter.y,ReaVoPadLayout::meter.w,ReaVoPadLayout::meter.h);
 }else label(dc,"Select a REAPER track to control it",g.x,g.y,g.w,g.h,16,dim,true);
 for(const auto& c:cells){
  const auto b=bindings.find(c.action);const bool parameter=c.y>=294&&c.h==58;
  const bool enabled=c.action!=0;const bool hasBinding=b!=bindings.end()&&valid(b->second);
  const COLORREF face=c.on?mixColor(panel,c.color,.55):panel;
  rect(dc,c.x,c.y,c.w,c.h,face);line(dc,c.x,c.y+c.h-1,c.x+c.w,c.y+c.h-1,edge);
  if(c.on)rect(dc,c.x,c.y,c.w,3,c.color);
  if(parameter){
   const bool continuous=hasBinding&&!b->second.sw&&b->second.kind!=BInsert;
   const int tx=c.x+(continuous?54:6),tw=c.w-(continuous?60:12);
   if(continuous){const double n=clamp01(norm(b->second));const int cx=c.x+27,cy=c.y+29;
    if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addEllipse((float)cx,(float)cy,20.f,bg,edge,2.f);}else{auto oldPen=SelectObject(dc,cachedPen(edge,2));auto oldBrush=SelectObject(dc,cachedBrush(bg));Ellipse(dc,cx-20,cy-20,cx+20,cy+20);SelectObject(dc,oldBrush);SelectObject(dc,oldPen);}
    const double a=(135.+270.*n)*3.141592653589793/180.;line(dc,cx,cy,cx+(int)std::lround(15*std::cos(a)),cy+(int)std::lround(15*std::sin(a)),accent,3);
   }
   label(dc,c.name,tx,c.y+5,tw,19,12,dim,false,true);label(dc,c.value,tx,c.y+24,tw,28,17,enabled?ink:dim,false,true);
  }else if(!c.value.empty()){
   const bool title=c.y==75;
   label(dc,c.name,c.x+4,c.y+2,c.w-8,14,11,dim,false,true);
   label(dc,c.value,c.x+4,c.y+15,c.w-8,c.h-15,title?13:11,ink,false,true);
  }else label(dc,c.name,c.x+3,c.y,c.w-6,c.h,c.y<39?10:12,enabled?ink:dim,true,true);
 }
 if(!pickerOpen()&&!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0){rect(dc,12,253,706,32,rgb(49,39,27));label(dc,g_routeNotice,16,253,698,32,12,rgb(255,205,132),true);}
 paintPicker(dc);
}
