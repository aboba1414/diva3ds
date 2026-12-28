// Only compiled in a dedicated model inspection build. Never touch player saves.
static void audit_models(FILE *log) {
  static uint16_t blank[400*240];
  static const int menus[]={-2,-3,-4,-5,-6,-1,-10,-11};
  for(int j=-8;j<g.songs && aptMainLoop();j++){
    int id=j<0?menus[j+8]:g.pv[j];
    if(j>=0){
      g.sel=j;g.diff=1;
      if(!load_chart(&g,root)){fprintf(log,"missing chart %d\n",id);continue;}
    }
    if(!renderer_set_pv(root,id,NULL,log)){fprintf(log,"missing scene %d\n",id);continue;}
    renderer_set_result_rank(id==-10?4:0);
    renderer_set_pose(id==-10?2:id==-11?3:id<=-2?1:0);
    static const int fail_ms[]={0,450,920,1300,1650,2200,2800};
    for(int sample=0;sample<(id==-11?7:id>0 && id!=97?2:1);sample++){
      int t=id==-11?fail_ms[sample]*1000:id<0?2200000:(sample?42100000:12500000);
      if(id>0){
        for(int tries=0;tries<80;tries++,t+=250000){
          dsc_state_at(&g.chart,t,&g.pv_state);
          if(!g.pv_state.hidden || id==97)break;
        }
      }
      for(int f=0;f<4;f++)renderer_draw(t*.000001f,id>0?&g.pv_state:NULL,blank,true);
      svcSleepThread(70000000LL);
      fprintf(log,"capture %d %d t=%d\n",id,sample,t);
      fflush(log);
      svcSleepThread(420000000LL);
    }
  }
  fprintf(log,"audit complete\n");fflush(log);
}
