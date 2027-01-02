#include "crumbs.h"
#include <time.h>
#include <algorithm>
#include <math.h>
#include <sys/stat.h>
#include <stdlib.h>
#include "../native-render-opt/native_render.h"
#include "../native-render-opt/native_gpu.h"
#include "widecomp.h"
#include <nitro.h>
#include <simulator/g3_handler.h>
#include <simulator/g3_draw.h>
#include <cstdio>
#include <malloc.h>
extern "C" void PSPNativeMemLog(const char*,...);
extern "C" int P3DS_CfgInt(const char*,int);
extern "C" unsigned PSPNativeVramPageGen[];
extern "C" { extern volatile int P3DS_MmMap,P3DS_MmX,P3DS_MmZ,P3DS_MmCx,P3DS_MmCy,P3DS_MmType,P3DS_MmMain,P3DS_MmSec;extern volatile unsigned P3DS_MmTick;extern char P3DS_MmName[24]; }
extern "C" { extern volatile unsigned P3DS_TileKeys;extern volatile int P3DS_TileOn,P3DS_TileCur;int P3DS_StripOn; volatile int P3DS_BmOn,P3DS_BmBlock,P3DS_CatchMask; /* CatchMask: the battle Y screen (or the moment after it closes) owns the buttons and touch screen, the game gets none */ /* run 142: BmBlock = the game's own Start menu is alive in the field and not ours to use: no touch, no A/B/D-pad reach it */ extern volatile int P3DS_StartReq,P3DS_InjectFrames;extern volatile unsigned P3DS_InjectKeys,P3DS_StartMenuTick,P3DS_StartAvail;extern volatile int P3DS_StartClose,P3DS_StartPrompt,P3DS_StartIdle; extern volatile int P3DS_PanelPartyWant,P3DS_PanelPartyOn; extern volatile int P3DS_PanelDest[4], P3DS_PanelSrcHeight, P3DS_PanelGearTooltip; }
static unsigned P3DS_Perf3Worst;extern "C" int P3DS_CurMap;extern "C" void P3DS_ZoneInfo(int*,int*,int*,unsigned*),P3DS_RomSpikeFiles(char*,unsigned),P3DS_RomSpikeReset(void);extern "C" const char*P3DS_AreaName(int);

/* run 76 hunt_counter / shiny_suite (ported from Platinum run 88): wild encounters per species in sdmc:/3ds/soulsilver3ds/hunt.txt
   (never the save; hunt.c). Counted once per wild battle when the command menu first opens (P3DS_CatchInfo snapshot);
   [18] = the game's own Pokemon_IsShiny on the foe. shiny_suite: chime + toast + top-screen flash (drawShinyFlash) on a shiny. */
#include "hunt.h"
#include "ribbons.h"
#include "tracker.h"
#include "achievements.h"
#include "tasks.h" /* daily tasks row (kTasksItem): P3DS_TasksMode / P3DS_TasksSetOn; menuGet/menuSet come before ss3ds_pgmap.h includes it (issue #629) */
#include "ss3ds_mobilepc.h"
#include "ss3ds_slot2.h"
#include "celebrate.h"
static int P3DS_HuntCount(int sp){return P3DS_HuntGet(sp)->enc;}
extern "C" volatile int P3DS_CatchInfo[20];extern "C" int P3DS_InField,P3DS_InBattle;/* InBattle: defined ss3ds_glue.c; needed by huntTick (above the wide_battle extern below) */
extern "C" volatile int P3DS_MenuOpen;extern "C" void P3DS_Toast(const char*);
extern "C" volatile int P3DS_ResetSeen; /* run 53 (main3ds.c) */
#define PSPNativeMemLogC PSPNativeMemLog
#include <cstring>
#include <array>
static constexpr auto alphaTo5=[](){std::array<u32,256>a{};for(unsigned i=0;i<256;i++)a[i]=((i*31+127)/255)<<24;return a;}();
/* run 57: compositor output buffers in linear (GPU-readable) memory so the present can DMA them straight into the
   scale textures (gpu_swizzle=1, gpuscale.c) instead of a CPU byte-swap pass per screen. */
extern "C" void* linearMemAlign(size_t size, size_t alignment);
static u32 (*raw)[256*256];static u32 (*&display)[256*256]=raw;static u32*rawR;
static void allocBufs(){if(raw)return;void*p=linearMemAlign(3*256*256*4,0x80);const bool lin=p!=nullptr;if(!p)p=memalign(64,3*256*256*4);memset(p,0,3*256*256*4);
 raw=(u32(*)[256*256])p;rawR=(u32*)p+2*256*256;PSPNativeMemLog("[2D] compositor buffers in %s memory",lin?"linear":"heap");}
static GPU2D::Unit engineA(0),engineB(1);static GPU2D::SoftRenderer renderer,rendererB;
/* Engine B (sub screen) composites on a core-2 worker in parallel with engine A on the main thread (New 3DS). */
extern "C" {
}
extern "C" {
#include <3ds/types.h>
#include <3ds/svc.h>
#include <3ds/synchronization.h>
#include <3ds/thread.h>
#include <3ds/services/apt.h>
#include <3ds/allocator/linear.h>
}
extern __thread u32*P3DS_3DSrc;
static GPU2D::Unit engineA2(0);static GPU2D::SoftRenderer rendererR;
/* issue #484 FOE DEEPER (stereo_2d=4, see P3DS_BattleSideExtra): the CPU right eye switches the back BG to bdLow from line bdSplit down */
static const int kBattleSplitY=128; /* foe platform ends ~y120, yours starts ~y140 (HGSS singles and doubles) */
extern "C" int P3DS_BattleRowExtra(int y,int sd);
static int bdMask,bdSplit,bdSd;static u16 bdG[4],bdMine[4],bdD[4];
/* run 50 split_top=1 (config, default 1 since run 57): MONO only. Engine A (top screen) lines 96..191 are composited on the core-2
   worker (own Unit copy + own renderer) while the main thread does lines 0..95. The copy is fast-forwarded through
   lines 0..95 without drawing (windows, affine BG reference points, BG/OBJ mosaic counters: same steps melonDS's
   skipped-line path uses). Stereo already keeps both cores busy (left eye main, right eye worker), so no split there.
   Expected: -3..-5 ms per mono frame when the top screen is the critical path. */
static GPU2D::Unit engineAS(0);static GPU2D::SoftRenderer rendererS;static volatile bool bSplit,line0Done;static int splitCfg=-1;static unsigned splitN;
static void dryLine(GPU2D::Unit&u,unsigned line){
 if(line==0){u.OBJMosaicY=0;u.OBJMosaicYCount=0;}
 u.CheckWindows(line);
 if(!(u.DispCnt&(1<<7))){const u32 m=u.DispCnt&7;
  if((u.DispCnt&0x0800)&&m>=1&&m<=5){u.BGXRefInternal[1]+=u.BGRotB[1];u.BGYRefInternal[1]+=u.BGRotD[1];}
  if((u.DispCnt&0x0400)&&(m==2||m==4||m==5||m==6)){u.BGXRefInternal[0]+=u.BGRotB[0];u.BGYRefInternal[0]+=u.BGRotD[0];}
  if(u.BGMosaicY>=u.BGMosaicYMax){u.BGMosaicY=0;u.BGMosaicYMax=u.BGMosaicSize[1];}else u.BGMosaicY++;}
 u.UpdateMosaicCounters(line);}static u32*volatile bRightSrc;
static LightEvent bStart,bDone;static Thread bThread;static volatile bool bQuit;static int bMode=-1;
/* run 38: stereo_c1=1 (default). In stereo the core-2 worker had engine B AND the right eye in series (~2x9 ms) while
   the main thread did engine A (~9 ms) then waited: composite 18.6 ms vs 9.6 mono (log_run37). Now, in stereo only,
   engine B runs on a core-1 (syscore) thread (APT_SetAppCpuTimeLimit(core1_limit, default 80)), so the three ~9 ms
   jobs run on three cores. Falls back to the old split if the thread can't be created. stereo_c1=0 = old behaviour. */
static volatile bool bGpuFrame,bGpuVerify;static u32*bGpuCheck;static int gpuBV=-1;
static int gpuBCfg(){if(gpuBV<0){gpuBV=P3DS_CfgInt("gpu_compose_b",1);if(gpuBV<0||gpuBV>2)gpuBV=0;PSPNativeMemLog("[GCB] gpu_compose_b=%d (0 CPU, 1 GPU, 2 pixel check)",gpuBV);}return gpuBV;}
static volatile bool bSkipB;static LightEvent c1Start,c1Done;static Thread c1Thread;static int c1Mode=-1;
/* run 40: bottom_skip=1 (default). Engine B (sub screen, never 3D) is recomposed only when one of its inputs changed:
   regs 0x1000-0x106F, sub palettes, sub OAM, sub BG/OBJ VRAM, sub ext palettes (pspoke's BottomSame/SaveBottom
   snapshot compare). The compare runs on whichever thread composes engine B (core-2 worker), off the main thread.
   Invalidated when POWCNT (enable / screen swap) changes. Saves ~9 ms of core-2 time in stereo, where the worker also
   composes the right eye. bottom_skip=0 = always recompose. */
// Engine B jobs run serially; the main thread reads the draw totals after the existing completion waits.
static u64 bScanTicks;
static unsigned bScanFrames;
static void drawEngineB();
static void c1Worker(void*){P3DS_ThreadGuard("c1worker");for(;;){LightEvent_Wait(&c1Start);if(bQuit)break;drawEngineB();LightEvent_Signal(&c1Done);}}
static bool c1Ready(){if(c1Mode<0){c1Mode=0;int on=0,lim=80;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f)){if(sscanf(l,"stereo_c1=%d",&x)==1)on=x!=0;if(sscanf(l,"core1_limit=%d",&x)==1)lim=x;}fclose(f);}
  if(lim<10)lim=10;if(lim>80)lim=80;
  if(on){Result r=APT_SetAppCpuTimeLimit(lim);LightEvent_Init(&c1Start,RESET_ONESHOT);LightEvent_Init(&c1Done,RESET_ONESHOT);
   if(R_SUCCEEDED(r))c1Thread=threadCreate(c1Worker,nullptr,0x10000,0x2F,1,false);c1Mode=c1Thread?1:0;
   PSPNativeMemLog("[2D] stereo_c1: engine B on core 1 in stereo: %s (limit %d%%, rc %08lx)",c1Mode?"yes":"no",lim,(unsigned long)r);}
  else PSPNativeMemLog("[2D] stereo_c1=0: engine B stays on core 2 in stereo");}
 return c1Mode==1;}
/* run 41: steal_b=1 (default). In stereo the worker composes the right eye FIRST, then engine B only if the main
   thread (finished with engine A) has not already claimed it; the main thread claims engine B right after engine A.
   Whoever is free first takes it (atomic claim), so the bottom compare/compose no longer sits in front of the right
   eye on core 2. steal_b=0 = old order (B then right eye on the worker). */
static volatile int bClaim;static int stealCfg=-1;static unsigned stealMain,stealWorker;
static bool claimB(){return __atomic_exchange_n(&bClaim,1,__ATOMIC_ACQ_REL)==0;}
/* run 48 early_b=1 (default): engine B (bottom screen, never uses 3D) is started on the core-2 worker BEFORE the main
   thread blocks on the GPU 3D draw + readback (G3SIM_FlushDeferred), instead of after it. No game code runs between
   the two points, so it composes exactly the same state; it just overlaps the 4-8 ms GPU wait. The worker's later
   right-eye job then no longer has engine B queued in front of it. 0 = old order. */
static volatile bool bEarly;static LightEvent bEarlyDone;static int earlyCfg=-1;static unsigned earlyN;
struct P3DSMapEntR{unsigned short species;unsigned char lo,hi,pct,sec;};extern "C" volatile int P3DS_MapId,P3DS_MapEntN,P3DS_MapTod;extern "C" P3DSMapEntR P3DS_MapEnt[48];extern "C" unsigned*P3DS_MapIcons;extern "C" int P3DS_MapIconMem[48],P3DS_MapIconPal[48],P3DS_MapIconPalFile;extern "C" volatile int P3DS_MapGen;extern "C" int P3DS_IconLoad(int,const int*,const int*,int,uint32_t*);
extern "C" void P3DS_Crumb(const char*,void*);
/* run 65 boot-freeze fix: the early-B and the frame job both signal the ONESHOT bStart; when both signals land before
   the worker wakes they collapse into one, the worker runs only the early part and the main thread waits for bDone
   forever ("game stalled ... main last: b-wait"). A pending-work counter makes the hand-off lossless. */
static volatile int bPend;
static void bPost(){__atomic_add_fetch(&bPend,1,__ATOMIC_SEQ_CST);LightEvent_Signal(&bStart);}
/* frame-0 stall fix (friend's console, log-4): the worker never consumed a job on a skip-intro soft-reset boot and main waited bDone forever.
   The job body is shared so main can run it inline when the worker has taken nothing. */
/* H-blank scroll wave (unk_02014A08: water/surf battle intro and other wavy effects). On the DS the game H-blank-DMAs one
   value per screen line into an engine A BG register (BG0HOFS/VOFS at 0x04000010). __wrap_MI_HBlankDmaCopy32/16
   (main3ds.c) records the line table instead of copying to the DS address (runs 939/940 crashed there); each CPU
   composite pass writes that line's value into the unit before drawing the line, exactly as the DMA would. Snapshot
   per frame so the split/right-eye workers read a stable copy. While it runs the GPU compositor (whole-frame
   registers) is skipped and the CPU path draws the frame. */
extern "C" volatile const void*P3DS_HbSrc;extern "C" volatile unsigned P3DS_HbReg,P3DS_HbUnit,P3DS_HbSeq;
static u32 hbVal[192];static unsigned hbReg,hbUnit;static bool hbOn;
static void hbSnap(){static unsigned lastSeq,idle,logN;const unsigned seq=P3DS_HbSeq;if(seq!=lastSeq){lastSeq=seq;idle=0;}else if(idle<255)idle++;
 const u8*src=(const u8*)P3DS_HbSrc;const unsigned reg=P3DS_HbReg,unit=P3DS_HbUnit;
 /* re-armed every game VBlank while the wave runs; MI_StopDma clears the source when the effect ends */
 hbOn=src&&seq&&idle<4&&(unit==2||unit==4)&&reg>=8&&reg+unit<=0x58;if(!hbOn)return;hbReg=reg;hbUnit=unit;
 for(unsigned y=0;y<192;y++){const unsigned k=y?y-1:0;hbVal[y]=unit==4?*(const u32*)(src+4*k):*(const u16*)(src+2*k);} /* the DMA for line y-1's H-blank feeds line y */
 if(logN<3&&idle==0){logN++;PSPNativeMemLog("[HBLANK] wave on engine A reg %03x (%u bytes a line), lines 0/96/191 = %08x %08x %08x",reg,unit,(unsigned)hbVal[0],(unsigned)hbVal[96],(unsigned)hbVal[191]);}}
static inline void hbLine(GPU2D::Unit&u,unsigned line){if(!hbOn)return;const u32 v=hbVal[line];
 if(hbUnit==2)u.Write16(hbReg,(u16)v);
 else if(hbReg==0x28||hbReg==0x2c||hbReg==0x38||hbReg==0x3c)u.Write32(hbReg,v);
 else{u.Write16(hbReg,(u16)v);u.Write16(hbReg+2,(u16)(v>>16));}}
static void engineBFrameJob(){
  const bool steal=stealCfg==1&&bRightSrc;
  if(!bSkipB&&!steal)drawEngineB();
  if(bRightSrc){/* stereo: right-eye top screen = engine A again (snapshot copy) with the right-eye 3D layer */
   P3DS_3DSrc=bRightSrc;rendererR.SetFramebuffer(rawR,rawR);
   for(unsigned line=0;line<192;line++){hbLine(engineA2,line);if(bdMask)for(int i=1;i<4;i++)if(bdMask&(1<<i)){const u16 cur=engineA2.BGXPos[i];if(cur!=bdMine[i])bdG[i]=cur;/* the game wrote a new scroll (HBlank effects): keep it, add our depth */ const u16 m=(u16)((bdG[i]-bdD[i]-P3DS_BattleRowExtra((int)line,bdSd))&0x1FF);engineA2.BGXPos[i]=m;bdMine[i]=m;}
    engineA2.CheckWindows(line);rendererR.DrawSprites(line,&engineA2);rendererR.DrawScanline(line,&engineA2);}
   P3DS_3DSrc=nullptr;}
  if(!bSkipB&&steal&&claimB()){stealWorker++;drawEngineB();}
  if(bSplit){for(unsigned line=0;line<96;line++)dryLine(engineAS,line);
   while(!line0Done)svcSleepThread(20000); /* main's line 0 made the shared flat VRAM views coherent */
   rendererS.SetFramebuffer(raw[0],raw[1]);
   for(unsigned line=96;line<192;line++){hbLine(engineAS,line);engineAS.CheckWindows(line);rendererS.DrawSprites(line,&engineAS);rendererS.DrawScanline(line,&engineAS);}
   bSplit=false;}}
static void engineBWorker(void*){P3DS_ThreadGuard("engineB");P3DS_Crumb("w-start",0);for(;;){
  /* take one pending job; CAS so main can reclaim (exchange to 0) jobs the worker never took */
  bool got=false;while(!bQuit){int v=__atomic_load_n(&bPend,__ATOMIC_SEQ_CST);if(v>0){if(__atomic_compare_exchange_n(&bPend,&v,v-1,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST)){got=true;break;}}else LightEvent_Wait(&bStart);}
  if(!got||bQuit)break;P3DS_Crumb(bEarly?"w-early":"w-job",0);
  if(bEarly){drawEngineB();bEarly=false;P3DS_Crumb("w-early-sig",0);LightEvent_Signal(&bEarlyDone);continue;}
  engineBFrameJob();
  P3DS_Crumb("w-done-sig",0);LightEvent_Signal(&bDone);}}
/* Wait for the frame job. If nothing is signalled for 150 ms AND the worker has taken none of this frame's `posted` jobs,
   reclaim them and run them inline (stale-signal safe: the worker never ran them, so it signals nothing), then keep engine B
   inline for the rest of this boot. Returns true when reclaimed (early job already done too). */
static bool bWaitDone(bool excl,int posted,bool&earlyB){
  u64 t=svcGetSystemTick();
  for(;;){
   if(excl){if(LightEvent_TryWait(&bDone))return false;}
   else if(!LightEvent_WaitTimeout(&bDone,10000000LL))return false;
   if(svcGetSystemTick()-t<150000ULL*268ULL)continue;
   int n=__atomic_exchange_n(&bPend,0,__ATOMIC_SEQ_CST);
   if(n==posted){PSPNativeMemLog("[2D] engine B worker took no job in 150 ms: reclaimed %d, engine B inline from now on",n);P3DS_Crumb("b-reclaim",0);
    if(earlyB){drawEngineB();bEarly=false;earlyB=false;}
    engineBFrameJob();bMode=0;return true;}
   if(n>0){__atomic_add_fetch(&bPend,n,__ATOMIC_SEQ_CST);LightEvent_Signal(&bStart);}
   t=svcGetSystemTick();}}
static bool engineBAsync(){if(bMode<0){{FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");int x;char l[64];if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"async2d=%d",&x)==1&&!x)bMode=0;fclose(f);}if(!bMode){PSPNativeMemLog("[2D] async2d=0: engine B inline");return false;}}LightEvent_Init(&bStart,RESET_ONESHOT);LightEvent_Init(&bDone,RESET_ONESHOT);
  LightEvent_Init(&bEarlyDone,RESET_ONESHOT);bThread=threadCreate(engineBWorker,nullptr,0x10000,0x2F,2,false);bMode=bThread?1:0;PSPNativeMemLog("[2D] engine B worker on core 2: %s",bMode?"yes":"no (inline)");}
 return bMode==1;}

static bool initialized=false,openFrame=false;static unsigned frames=0,lastDraw=0,previousPower=~0u,grace=0;
static unsigned inputKeys=0,oldKeys=0;static int mode=0,oldMode=0,down=0,oldDown=0,x=128,y=96,oldX=128,oldY=96;
static unsigned bindUs=0,drawUs=0,convertUs=0;
static unsigned displayOffset=0,lastReadbackUs=0,last2DUs=0;
extern "C" void PSPNativeG3Release();
extern "C" unsigned char PSPNative_GfxRegisters[];
static unsigned reg16(unsigned off){return *(volatile u16*)(PSPNative_GfxRegisters+off);}
/* 2026-11-04 (Nathan: wide view must look right all the time): DS windows (WIN0/WIN1, engine A) hide layers in parts of the screen
   (battle intro wipes, the black band under a battle intro, transition effects). The side strips ignored them, so they kept
   showing the scene where the picture's edge was black. Layer mask (bits 0-3 BG, 4 OBJ, 5 effects) the DS uses at the screen edge
   pixel (x 0 or 255) of row y; 0x3F when no window is on. The OBJ window needs sprite pixels and is not followed. */
static unsigned winAt(int x,int y){const unsigned dc=*(volatile u32*)PSPNative_GfxRegisters;if(!(dc&0x6000))return 0x3F;
 auto in=[](int v,int a,int b){return a<=b?(v>=a&&v<b):(v>=a||v<b);};
 const unsigned h0=reg16(0x40),h1=reg16(0x42),v0=reg16(0x44),v1=reg16(0x46),wi=reg16(0x48),wo=reg16(0x4A);
 if((dc&0x2000)&&in(y,(int)(v0>>8),(int)(v0&255))&&in(x,(int)(h0>>8),(int)(h0&255)))return wi&63;
 if((dc&0x4000)&&in(y,(int)(v1>>8),(int)(v1&255))&&in(x,(int)(h1>>8),(int)(h1&255)))return (wi>>8)&63;
 return wo&63;}
static unsigned winEdge(int y,int side){return winAt(side?255:0,y);}
static unsigned winStripN,winStripRows;
static unsigned reg32(unsigned off){return *(volatile u32*)(PSPNative_GfxRegisters+off);}
#include "../native-render-opt/bottom_cache.h"
extern "C" { volatile unsigned P3DS_SceneGen; int P3DS_LandFast; }
/* run 121: dropped saveJohtoChrome (stale 256x192 snapshot with short DEX/PKMN alts; panel uses live ppChrome + bottom_hd) */
/* ss3ds run 17: BLINV = bottomCache.valid=false + a generation bump, so the JOHTO/tiles overlay image (blCache) is redrawn only when something it shows changed */
static unsigned blGen,blLine;static bool blSameFrame;
#define BLINV (bottomCache.valid=false,blGen++,blLine=__LINE__)
extern "C" volatile unsigned P3DS_DexNavGen; /* ss3ds_dexnav.h (hook 0313): the finder card redraws when the search or chain changes */
/* fps_tweaks >= 2 (2026-10-27): the Bottom menu covered the whole bottom screen last frame (it paints all 256x192 of it),
   so engine B's picture would be thrown away: drawEngineB skips the compose and forces a full one on the next shown frame */
static volatile bool bHideB;static unsigned pfBHid;
/* 2026-11-04 (Nathan: screen swaps must be clean): engine B's buffer still holds the Bottom menu picture when its compose was
   skipped (bHideB). When the game swaps the screens (POWCNT bit 15, e.g. opening the Pokedex from a tile) on such a frame, that
   stale menu picture was shown on the TOP screen for a frame, at full brightness in the middle of the fade. */
static volatile bool bStale;static unsigned bStaleShown;
static bool gBmGapOnly;
static int bSkipCfg=-1;static volatile unsigned bPower;static unsigned bLastPower=~0u;static unsigned bSkips,bDraws;volatile int P3DS_BottomReused;
#include "title_layers.h"
extern "C" int P3DS_InTitle;
extern "C" int P3DS_InPokewalker;
static int titleCleanCfg();
extern "C" {extern int P3DS_TitleWideRequested,P3DS_GcTitleWideValid;extern u32 P3DS_GcTitleStrips[];}
static u32 titleCanvas[320*192],titleStrips[64*192];static volatile bool titleWideValid;
static int titleCompose(bool wide){return SS3DS_Title2D(PSPNative_GfxRegisters+0x1000,GPU::VRAMFlat_BBG,(const uint16_t*)(GPU::Palette+1024),(uint32_t*)titleCanvas,wide);}
static void titleCopyWide(){for(unsigned y=0;y<192;y++){
 memcpy(display[1]+y*256,titleCanvas+y*320+32,256*4);
 for(unsigned x=0;x<32;x++){titleStrips[y*64+x]=__builtin_bswap32(titleCanvas[y*320+x]);titleStrips[y*64+32+x]=__builtin_bswap32(titleCanvas[y*320+288+x]);}}
 titleWideValid=true;bottomCache.valid=false;
}
static void drawEngineB(){
 if(bGpuFrame){bottomCache.valid=false;bStale=false;P3DS_BottomReused=0;return;}

  if(bSkipCfg<0){bSkipCfg=1;/* run 47: default 1 again (+ bottom_refresh) */FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"bottom_skip=%d",&x)==1)bSkipCfg=x!=0;fclose(f);}PSPNativeMemLog("[2D] bottom_skip=%d",bSkipCfg);}
  unsigned pw=bPower;if(pw!=bLastPower){bottomCache.valid=false;bLastPower=pw;}
  {static unsigned dnG;const unsigned g=P3DS_DexNavGen;if(g!=dnG){dnG=g;BLINV;}} /* DexNav search card (0313) */
  /* run 47: bottom_skip back to 1 (run 46 data: skips off cost +8.1 ms composite in stereo field, 27.4 -> 21.9 fps)
     plus bottom_refresh=N (default 8): after any scene change (ApplicationManager_New: battle start, menus, Poketch
     apps...), a VRAMCNT bank remap or an engine-A DISPCNT change, engine B is fully recomposed for N frames without
     the compare, so a transition can never leave a stale bottom image (the run 45 battle-start glitch). */
  {static int refCfg=-1;static u32 lastSig[4];static int force;
   if(refCfg<0){refCfg=8;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"bottom_refresh=%d",&x)==1)refCfg=x<0?0:x;fclose(f);}PSPNativeMemLog("[2D] bottom_refresh=%d",refCfg);}
   extern volatile unsigned P3DS_SceneGen;u32 sig[4]={P3DS_SceneGen,reg32(0x240),reg32(0x244)&0xFFFF,reg32(0)};
   if(memcmp(sig,lastSig,sizeof sig)){memcpy(lastSig,sig,sizeof sig);force=refCfg;}
   if(force>0){force--;bottomCache.valid=false;}}
  // SoulSilver stamps all VRAM pages at VBlank. During the field Save prompt,
  // BottomSame can compare the actual Engine B inputs instead of treating
  // that stamp as a change. Keep the conservative invalidation elsewhere.
  const bool savePrompt = P3DS_InField && P3DS_StartPrompt && (pw & 0x8000) &&
                          !P3DS_MenuOpen && !P3DS_PanelPartyWant && !P3DS_PanelPartyOn;
  static bool wasSavePrompt;
  if(savePrompt != wasSavePrompt) {
   bottomCache.valid = false;
   wasSavePrompt = savePrompt;
  }
  {static unsigned lastG;unsigned g=0,gp=0;
   for(unsigned pg=0x40;pg<0x80;pg++)if(PSPNativeVramPageGen[pg]>g){g=PSPNativeVramPageGen[pg];gp=pg;}
   for(unsigned pg=0x98;pg<0xA4;pg++)if(PSPNativeVramPageGen[pg]>g){g=PSPNativeVramPageGen[pg];gp=pg;}
   if(g!=lastG){lastG=g;if(!savePrompt&&bottomCache.valid&&P3DS_CfgInt("bottom_vramgen",1)){bottomCache.valid=false;static int n;if(n<20){n++;PSPNativeMemLog("[2D] bottom changed by VRAM page %u",gp);}}}}
  if(bHideB){bottomCache.valid=false;P3DS_BottomReused=0;pfBHid++;bStale=true;return;}
  const int titleMode=P3DS_InTitle?titleCleanCfg():0;
  if(titleMode<2&&bSkipCfg&&!bGpuVerify&&BottomSame(pw)){bSkips++;P3DS_BottomReused=1;return;}
  P3DS_BottomReused=0;bDraws++;bStale=false;
  if(titleMode==2){u64 t=svcGetSystemTick();int ok=titleCompose(true);if(ok){titleCopyWide();static u64 ticks;static unsigned n;ticks+=svcGetSystemTick()-t;if(++n%300==0)PSPNativeMemLog("[TITLE2D] wide frames=%u mean=%u us",n,(unsigned)(ticks/268/n));return;}}
  const u64 scanStart = svcGetSystemTick();
  rendererB.SetFramebuffer(raw[0],raw[1]);
  for(unsigned line=0;line<192;line++){engineB.CheckWindows(line);rendererB.DrawSprites(line,&engineB);rendererB.DrawScanline(line,&engineB);}
  bScanTicks += svcGetSystemTick() - scanStart;
  ++bScanFrames;
  if(bSkipCfg)SaveBottom(pw);}
/* run 34: comp_excl=1 (opt-in, default 0). DS worker threads / the alarm thread run on the game core; with a higher
   priority (or while the main thread blocked on engine B) they could write VRAM/OAM/palettes/BG regs MID-COMPOSITE,
   so rows composited before the write showed the old state ("top rows late", intro video + logo orbs). During the
   composite the main thread is raised above every other core-0 thread and spins (no block) on engine B. */
static int compExcl(){static int v=-1;if(v<0){v=0;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"comp_excl=%d",&x)==1)v=x!=0;fclose(f);}PSPNativeMemLog("[2D] comp_excl=%d",v);}return v;}
static unsigned midWrites,midChecks;
static u32 stateHash(){u32 h=2166136261u;const u32*p=(const u32*)s_HW_OAM;for(int i=0;i<256;i++)h=(h^p[i])*16777619u;p=(const u32*)s_HW_DB_OAM;for(int i=0;i<256;i++)h=(h^p[i])*16777619u;
 p=(const u32*)s_HW_BG_PLTT;for(int i=0;i<128;i++)h=(h^p[i])*16777619u;p=(const u32*)s_HW_DB_BG_PLTT;for(int i=0;i<128;i++)h=(h^p[i])*16777619u;
 p=(const u32*)PSPNative_GfxRegisters;for(int i=0;i<0x58/4;i++)h=(h^p[i]^p[i+0x400])*16777619u;return h;}
/* fps60_hold: 1 when sprites, 2D scroll, or background tiles changed since the previous call.
   The first call counts as movement so a just-enabled hold does not repeat a stale frame. */
extern "C" int P3DS_FpsSceneMoved(void) {
 u32 h=2166136261u;const u32*oam=(const u32*)s_HW_OAM;for(int i=0;i<256;i++)h=(h^oam[i])*16777619u;
 const u32*r=(const u32*)PSPNative_GfxRegisters;for(int i=0x10/4;i<0x40/4;i++)h=(h^r[i])*16777619u;
 const u8*bg=GPU::VRAMFlat_ABG;if(bg)for(unsigned i=0;i<256*1024;i+=128)h=(h^bg[i])*16777619u;
 static u32 prev;static int have;int moved=!have||h!=prev;have=1;prev=h;return moved;
}
/* run 59 gpu_compose stage 0: ANALYZER ONLY (gpu_compose=1). Before writing a PICA 2D compositor, measure which DS 2D
   features real frames use, per engine, so the GPU path can start with the common case and fall back to melonDS
   for the rest. Register/OAM reads only (no pixel work); logs one [GPUC] line per engine every 300 frames.
   gpu_compose=0 (default): not even called. Nothing is drawn differently in either setting. */
static int gcCfgV=-1;
extern "C" int P3DS_GpuComposeCfg(void){if(gcCfgV<0){gcCfgV=P3DS_CfgInt("gpu_compose",2);/* run 61: default 2 (hardware-confirmed by the user, run-60 parity 0 px) */if(gcCfgV<0||gcCfgV>3)gcCfgV=2;PSPNativeMemLog("[GPUC] gpu_compose=%d (1 = analyzer, 2 = GPU compositor on simple frames, 3 = verify)",gcCfgV);}return gcCfgV;}
extern "C" void P3DS_SetGpuComposeCfg(int v){gcCfgV=v;}
enum{GC_DM,GC_AFFBG,GC_WIN,GC_ALPHA,GC_BRIGHT,GC_MOSAIC,GC_BG8,GC_EXTPAL,GC_OBJAFF,GC_OBJSEMI,GC_OBJWIN,GC_OBJBMP,GC_CAP,GC_MBRIGHT,GC_N};
static const char*const gcName[GC_N]={"dispmode","affineBG","window","alpha","brighten/darken","mosaic","bg8bpp","extpal","objAffine","objSemi","objWin","objBmp","capture","masterBright"};
static void gcAnalyze(unsigned e,bool field){
 static unsigned frames[2],simple[2],cnt[2][GC_N],fieldF[2],fieldS[2];static u64 tk[2];
 const unsigned b=e?0x1000:0;const u32 dc=reg32(b);const unsigned mode=dc&7,dm=(dc>>16)&3;u32 f=0;const u64 t0=svcGetSystemTick();
 if(dm!=1)f|=1u<<GC_DM;
 for(int i=0;i<4;i++){if(!(dc&(0x100u<<i)))continue;const unsigned c=reg16(b+8+i*2);
  if(i==0&&!e&&(dc&8))continue; /* BG0 = 3D */
  const bool text=i<2||mode==0||(i==2&&mode==1);if(!text)f|=1u<<GC_AFFBG;
  if((c&0x40)&&(reg16(b+0x4C)&0xFF))f|=1u<<GC_MOSAIC;if(text&&(c&0x80)){f|=1u<<GC_BG8;if(dc&(1u<<30))f|=1u<<GC_EXTPAL;}}
 if(dc&0xE000)f|=1u<<GC_WIN;
 {const unsigned bl=reg16(b+0x50),eff=(bl>>6)&3;if(eff==1)f|=1u<<GC_ALPHA;else if(eff)f|=1u<<GC_BRIGHT;}
 if(reg16(b+0x6c)&0x1F&&(reg16(b+0x6c)>>14))f|=1u<<GC_MBRIGHT;
 if(!e&&(reg32(0x64)&0x80000000u))f|=1u<<GC_CAP;
 if(dc&0x1000){const u16*o=(const u16*)(e?s_HW_DB_OAM:s_HW_OAM);for(int i=0;i<128;i++){const u16 a0=o[i*4];if((a0&0x300)==0x200)continue;
   if(a0&0x100)f|=1u<<GC_OBJAFF;const unsigned m=(a0>>10)&3;if(m==1)f|=1u<<GC_OBJSEMI;else if(m==2)f|=1u<<GC_OBJWIN;else if(m==3)f|=1u<<GC_OBJBMP;if((a0&0x1000)&&(reg16(b+0x4C)>>8))f|=1u<<GC_MOSAIC;}}
 frames[e]++;if(field)fieldF[e]++;
 /* "simple" = what a first GPU path can do: text BGs (4/8bpp, ext pal), plain/affine-free OBJs, 3D BG0, brightness
    fades (BLDY + master brightness) - no windows, no alpha blend, no mosaic, no affine/bitmap, normal display. */
 const u32 hard=f&~((1u<<GC_BRIGHT)|(1u<<GC_MBRIGHT)|(1u<<GC_BG8)|(1u<<GC_EXTPAL));
 if(!hard){simple[e]++;if(field)fieldS[e]++;}
 for(int k=0;k<GC_N;k++)if(f&(1u<<k))cnt[e][k]++;
 tk[e]+=svcGetSystemTick()-t0;
 if(frames[e]>=300){char buf[400];int n=snprintf(buf,sizeof buf,"[GPUC] eng%c %u frames: simple %u%% (field %u/%u simple) | uses:",e?'B':'A',frames[e],simple[e]*100/frames[e],fieldS[e],fieldF[e]);
  for(int k=0;k<GC_N;k++)if(cnt[e][k])n+=snprintf(buf+n,sizeof buf-n," %s %u%%",gcName[k],cnt[e][k]*100/frames[e]);
  snprintf(buf+n,sizeof buf-n," | cost %.1f us/frame",(double)tk[e]/frames[e]/268.123);PSPNativeMemLog("%s",buf);
  frames[e]=simple[e]=fieldF[e]=fieldS[e]=0;tk[e]=0;memset(cnt[e],0,sizeof cnt[e]);}
}
/* run 60 gpu_compose=2/3: GPU compositor (platform/gpucomp.c) for engine A on simple frames; 3 = verify (melonDS output is
   shown, the GPU result is composed too and compared pixel by pixel, [GPUC] verify log, first mismatch dumped). */
extern "C" {void G3G_DirectResolve(void);void G3G_DirectResolveWhy(int);void G3G_DirectStrips(void);int G3G_DirectPending(void);int G3G_DirectCfg(void);void G3G_SetDirect(int);int P3DS_GcEligible(const u8*,const u16*);int P3DS_GcComposeA(const u8*,const u8*,const u8*,const u16*,const u16*,const u16*,const u32*,u32*,void* = nullptr,void** = nullptr,unsigned* = nullptr);
 extern unsigned P3DS_GcBlendOn,P3DS_GcFxFrames,P3DS_GcBlendFrames,P3DS_GcBlendRej;extern unsigned P3DS_GcWalkUs,P3DS_GcConvUs,P3DS_GcOutUs,P3DS_GcQuads,P3DS_GcDecoded,P3DS_GcResets,P3DS_GcCpuUs,P3DS_GcGpuUs;}
extern "C" void P3DS_GcRejLog(void);
extern "C" {extern unsigned P3DS_GcB3Frames,P3DS_GcBeginUs,P3DS_GcEndUs,P3DS_GcSyncUs,P3DS_GcMbFrames,P3DS_GpBeginUs,P3DS_GpTearUs,P3DS_GpFenceIdleUs,P3DS_GpEndUs,P3DS_GpUpUs,P3DS_GpDrawUs,P3DS_GpStripUs,P3DS_FeN;extern unsigned long long P3DS_FeTicks;extern volatile unsigned long long P3DS_VblIdleTicks;int P3DS_FpsTweaks(void);int P3DS_FpsTweakRow(void);void P3DS_GcEye(int,int);void P3DS_GcFinish(void);void P3DS_SetFpsTweaks(int);}
/* [PERF4] (2026-10-27 fps thread) per-second sums of the frame's stages, in ticks (pfT) or us (pfU) */
enum{PF_IDLE,PF_GCL,PF_GCR,PF_CPUA,PF_BWAIT,PF_C1WAIT,PF_EARLYBWAIT,PF_OVL,PF_BMENU,PF_PRESENT,PF_WPREP,PF_DRAWS,PF_DSTRIP,PF_N};static u64 pfT[PF_N];
enum{PU_LB,PU_LE,PU_LS,PU_RB,PU_RE,PU_RS,PU_PB,PU_PT,PU_PE,PU_UP,PU_DR,PU_ST,PU_N};static u64 pfU[PU_N];static unsigned pfR,pfBlRep;
static unsigned gcFrames,gcUsed,gcInel,gcFail,gcVer,gcVerOk,gcVerBad;static u64 gcW,gcC,gcO,gcBadPx,gcCpu,gcGpu,gcDec,gcQ;static unsigned gcReason[16];
static u64 gcBadBig;static u32*gcScratch;static unsigned gcMenuF,gcMenuOK,gcMenuW64[4],gcMenuOn[4];extern "C" int P3DS_InField;
static bool gcCompose(u32*out,void* mid3d=nullptr,void** midOut=nullptr,unsigned* midUs=nullptr){const int r=P3DS_GcComposeA((const u8*)PSPNative_GfxRegisters,GPU::VRAMFlat_ABG,GPU::VRAMFlat_AOBJ,(const u16*)GPU::Palette,(const u16*)(GPU::Palette+512),(const u16*)GPU::OAM,GPU3D::NativeFrame,out,mid3d,midOut,midUs);
 if(r){gcW+=P3DS_GcWalkUs;gcC+=P3DS_GcConvUs;gcO+=P3DS_GcOutUs;gcCpu+=P3DS_GcCpuUs;gcGpu+=P3DS_GcGpuUs;gcDec+=P3DS_GcDecoded;gcQ+=P3DS_GcQuads;}else gcFail++;return r!=0;}
extern "C" {extern unsigned P3DS_GcDeferN,P3DS_GcResolveN;}
static void gcLog(){if(gcFrames<300)return;const unsigned u=(gcUsed+gcVer)?(gcUsed+gcVer):1;
 PSPNativeMemLog("[GPUC] direct screen: last %u frames: %u eye pictures went to the screen straight from the GPU, %u were fetched back for the CPU (overlay, hold, capture)",gcFrames,P3DS_GcDeferN>P3DS_GcResolveN?P3DS_GcDeferN-P3DS_GcResolveN:0,P3DS_GcResolveN);P3DS_GcDeferN=P3DS_GcResolveN=0;
 PSPNativeMemLog("[GPUC] %u frames: GPU-composed %u, ineligible %u (reasons dm %u fb %u win %u 3dofs %u affbg %u bgmos %u extpal %u blend %u mbright %u cap %u objaff %u objmode %u objmos %u objext %u), failed %u | per composed frame: cpu %u us (walk %u, 3D tex %u, out %u), gpu+wait %u us, decoded %u tiles, %u quads, cache resets %u",
  gcFrames,gcUsed,gcInel,gcReason[0],gcReason[1],gcReason[2],gcReason[3],gcReason[4],gcReason[5],gcReason[6],gcReason[7],gcReason[8],gcReason[9],gcReason[10],gcReason[11],gcReason[12],gcReason[13],gcFail,(unsigned)(gcCpu/u),(unsigned)(gcW/u),(unsigned)(gcC/u),(unsigned)(gcO/u),(unsigned)(gcGpu/u),(unsigned)(gcDec/u),(unsigned)(gcQ/u),P3DS_GcResets);
 if(gcMenuF)PSPNativeMemLog("[GPUC] non-field frames %u, GPU-eligible %u | text BG on/64-wide: BG0 %u/%u BG1 %u/%u BG2 %u/%u BG3 %u/%u",gcMenuF,gcMenuOK,gcMenuOn[0],gcMenuW64[0],gcMenuOn[1],gcMenuW64[1],gcMenuOn[2],gcMenuW64[2],gcMenuOn[3],gcMenuW64[3]);
 P3DS_GcRejLog();
 if(P3DS_GcBlendOn)PSPNativeMemLog("[GPUC] gpu_blend: GPU-composed frames with alpha blend %u, with brightness fade %u, rejected (blend not exactly representable) %u; verify px off by >4: %llu",P3DS_GcBlendFrames,P3DS_GcFxFrames,P3DS_GcBlendRej,(unsigned long long)gcBadBig);
 if(gcVer)PSPNativeMemLog("[GPUC] verify: %u frames compared, %u identical, %u differ, %llu px differ in total",gcVer,gcVerOk,gcVerBad,(unsigned long long)gcBadPx);
 gcMenuF=gcMenuOK=0;memset(gcMenuW64,0,sizeof gcMenuW64);memset(gcMenuOn,0,sizeof gcMenuOn);gcFrames=gcUsed=gcInel=gcFail=gcVer=gcVerOk=gcVerBad=0;gcBadBig=0;P3DS_GcBlendFrames=P3DS_GcFxFrames=P3DS_GcBlendRej=0;gcW=gcC=gcO=gcBadPx=gcCpu=gcGpu=gcDec=gcQ=0;memset(gcReason,0,sizeof gcReason);}
/* stage 2 groundwork (log only): outside the field, how many top-screen frames are GPU-eligible and how wide their
   text BG maps are (64-tile maps hold real content beyond the 256-px window -> candidates for native 400-px menus) */
static int gcEligible(){const int r=P3DS_GcEligible((const u8*)PSPNative_GfxRegisters,(const u16*)GPU::OAM);if(r){gcInel++;for(int k=0;k<16;k++)if(r&(1<<k)){gcReason[k]++;break;}}
 if(!P3DS_InField){gcMenuF++;if(!r){gcMenuOK++;const u32 dc=reg32(0);for(int i=0;i<4;i++)if(dc&(0x100u<<i)&&!(i==0&&(dc&8))){gcMenuOn[i]++;if(reg16(8+i*2)&0x4000)gcMenuW64[i]++;}}}
 return r==0;}
static void bindRegisters(GPU2D::Unit&u,unsigned base){
 u.Write32(0,reg32(base));
 for(unsigned off=8;off<=0x54;off+=2){
  if(off==0x28||off==0x2c||off==0x38||off==0x3c){u.Write32(off,reg32(base+off));off+=2;}
  else u.Write16(off,reg16(base+off));
 }
 u.Write16(0x6c,reg16(base+0x6c));
}
static void syncExtPalette(u8 *dst, const u8 *src, size_t size, bool &wasMapped) {
 if (src) memcpy(dst, src, size);
 else if (wasMapped) memset(dst, 0, size);
 wasMapped = src != nullptr;
}
static void mapExtPalettes() {
 // These flat palettes start zero-filled. Only an unmapped span that
 // previously had a source needs clearing.
 static bool bgALowMapped, bgAHighMapped, objAMapped, bgBMapped, objBMapped;
 constexpr size_t bgHalfSize = sizeof(GPU::VRAMFlat_ABGExtPal) / 2;
 const u8 *bgA[2] = {};
 const u8 *objA = nullptr;
 if ((*(volatile u8 *)(PSPNative_GfxRegisters + 0x244) & 0x87) == 0x84) {
  bgA[0] = s_HW_LCDC_VRAM + 0x80000;
  bgA[1] = bgA[0] + bgHalfSize;
 }
 // Bank F overlays E, and G overlays both when targeting the same span.
 for (unsigned i = 0; i < 2; ++i) {
  const unsigned c = *(volatile u8 *)(PSPNative_GfxRegisters + 0x245 + i);
  const u8 *src = s_HW_LCDC_VRAM + 0x90000 + i * 0x4000;
  if ((c & 0x87) == 0x84) bgA[(c >> 3) & 1] = src;
  if ((c & 0x87) == 0x85) objA = src;
 }
 const unsigned h = *(volatile u8 *)(PSPNative_GfxRegisters + 0x248);
 const unsigned i = *(volatile u8 *)(PSPNative_GfxRegisters + 0x249);
 const u8 *bgB = (h & 0x87) == 0x82 ? s_HW_LCDC_VRAM + 0x98000 : nullptr;
 const u8 *objB = (i & 0x87) == 0x83 ? s_HW_LCDC_VRAM + 0xA0000 : nullptr;
 syncExtPalette(GPU::VRAMFlat_ABGExtPal, bgA[0], bgHalfSize, bgALowMapped);
 syncExtPalette(GPU::VRAMFlat_ABGExtPal + bgHalfSize, bgA[1], bgHalfSize, bgAHighMapped);
 syncExtPalette(GPU::VRAMFlat_AOBJExtPal, objA, sizeof(GPU::VRAMFlat_AOBJExtPal), objAMapped);
 syncExtPalette(GPU::VRAMFlat_BBGExtPal, bgB, sizeof(GPU::VRAMFlat_BBGExtPal), bgBMapped);
 syncExtPalette(GPU::VRAMFlat_BOBJExtPal, objB, sizeof(GPU::VRAMFlat_BOBJExtPal), objBMapped);
}
static void mapMemory(){
 memcpy(GPU::Palette,s_HW_BG_PLTT,512);memcpy(GPU::Palette+512,s_HW_OBJ_PLTT,512);
 memcpy(GPU::Palette+1024,s_HW_DB_BG_PLTT,512);memcpy(GPU::Palette+1536,s_HW_DB_OBJ_PLTT,512);
 memcpy(GPU::OAM,s_HW_OAM,1024);memcpy(GPU::OAM+1024,s_HW_DB_OAM,1024);
 GPU::VRAMMap_LCDC=0;for(unsigned i=0;i<4;i++){GPU::VRAM[i]=s_HW_LCDC_VRAM+i*0x20000;if((*(volatile u8*)(PSPNative_GfxRegisters+0x240+i)&0x87)==0x80)GPU::VRAMMap_LCDC|=1u<<i;}
 mapExtPalettes();
}
#include "../native-render-opt/top_cache.h"
/* ---- platinum3ds present path: melonDS software 2D -> 3DS framebuffers (no GPU yet). ---- */
extern "C" int P3DS_ConsoleOnBottom(void);
extern "C" void P3DS_GameFramePresented(void);
extern "C" void PSPNativeRenderSetInput(unsigned keys,int touchMode,int touchDown,int tx,int ty){inputKeys=keys;mode=touchMode;down=touchDown;x=tx;y=ty;}
extern "C" unsigned PSPNativeRenderLastDrawMask(){return lastDraw;}
extern "C" unsigned PSPNativeRenderFrameCount(){return frames;}
#include <3ds.h>
static volatile u64 shinyAt;
/* 2026-11-04 direct screen (gc_direct, Display tab, default ON; SPEEDUPS.md stage 2): a GPU-composed mono field frame stays on the
   GPU (gpucomp.c P3DS_GcDeferOut) and the screen scaler samples it, so the readback, the CPU colour pass and the re-upload are
   skipped. Every CPU reader or writer of that picture calls topTouch() first, which fetches the pixels exactly as before; the
   field hold for the party panel is fetched only when the panel needs it (holdSync). */
extern "C" {extern int P3DS_GcDeferOut;u32*P3DS_GcResolveOut(void);int P3DS_GcResolveTo(u32*);void P3DS_GcDrop(void);void*P3DS_GcPendTex(const u32*);extern unsigned P3DS_GcDeferN,P3DS_GcResolveN;extern unsigned char P3DS_GpTextMask[8][64];extern int P3DS_GpTextOn;}
static u32*gHoldBuf;static int gHoldLazy,gDfDec;static unsigned gTouchN;
static void topTouch(){u32*o=P3DS_GcResolveOut();if(o){gTouchN++;if(gHoldLazy&&gHoldBuf){memcpy(gHoldBuf,o,256*192*4);gHoldLazy=0;}}}
static void holdSync(){if(gHoldLazy){if(gHoldBuf)P3DS_GcResolveTo(gHoldBuf);gHoldLazy=0;}}
extern "C" void P3DS_TopTouch(void){topTouch();}
static int gcDirectV=-1;static int gcDirectCfg(){if(gcDirectV<0){gcDirectV=P3DS_CfgInt("gc_direct",1)!=0;PSPNativeMemLog("[GPUC] gc_direct=%d (GPU-composed field frames go to the screen without a CPU round trip)",gcDirectV);}return gcDirectV;}
static unsigned shinyPulse(unsigned ms){const unsigned ph=ms%300;return ph<150?ph*6/150:(300-ph)*6/150;} /* 0..6 of 16 */
static void drawShinyFlash(u32*img,u64 now){/* 0.9 s white pulses + twinkling sparkles where the wild foe stands */
 if(!shinyAt)return;const unsigned ms=(unsigned)((now-shinyAt)/CPU_TICKS_PER_MSEC);if(ms>900)return;topTouch();
 const unsigned a=shinyPulse(ms);
 if(a)for(int i=0;i<256*192;i++){u32 d=img[i];img[i]=(d&0xFF000000u)|((((d&255)*(16-a))+255*a)>>4)|(((((d>>8)&255)*(16-a)+255*a)>>4)<<8)|(((((d>>16)&255)*(16-a)+255*a)>>4)<<16);}
 static const signed char sx[7]={-22,14,26,-8,4,-28,20},sy[7]={-18,-26,6,10,-34,0,22};
 for(int k=0;k<7;k++){const int on=((int)ms/90+k)%3;if(!on)continue;const int cx=188+sx[k],cy=62+sy[k],r=on==1?2:4;
  for(int d=-r;d<=r;d++){const int pts[2][2]={{cx+d,cy},{cx,cy+d}};for(auto&p:pts)if(p[0]>=0&&p[0]<256&&p[1]>=0&&p[1]<192)img[p[1]*256+p[0]]=(img[p[1]*256+p[0]]&0xFF000000u)|0x00A0F8FFu;}}}
static void huntTick(){static bool armed=true;
 /* Wild battles only: gift/starter path already counted via P3DS_HuntGift (0292). Without InBattle, leaving the
    field for ChooseStarter re-fired HuntEncounter on whatever CatchInfo the last HuntGift wrote (Totodile 158 = 2x). */
 P3DS_HuntFrame(P3DS_MenuOpen);
 if(P3DS_InField){if(!armed){armed=true;P3DS_CatchInfo[0]=0;}return;}
 if(!armed||!P3DS_CatchInfo[0]||!P3DS_InBattle)return;armed=false;if(!P3DS_HuntCounting())return;int sp=P3DS_CatchInfo[1];if(sp<=0||sp>=494)return;
 const bool shiny=P3DS_CatchInfo[18]!=0;P3DS_HuntEncounter(sp,shiny);
 if(shiny)P3DS_AchUnlock(ACH_SHINY);/* achievements: first shiny encounter */
 if(shiny&&P3DS_HuntOn()){shinyAt=svcGetSystemTick();P3DS_HuntChime();if(!P3DS_CfgInt("catch_overlay",0))P3DS_Toast("SHINY POKEMON!");}}
extern "C" void G3SIM_DrawCleanUp();
extern "C" void G3SIM_FlushDeferred();
extern "C" void P3DS_RomCachePump(void);static inline void P3DS_RomCachePumpC(){P3DS_RomCachePump();}
extern "C" void P3DS_G3BeginFrame(void);
extern "C" void G3SIM_FlushArray();
static void blit(u8 *fb, unsigned fbw, const u32 *src) {
 /* 3DS framebuffers are 240-tall columns, rotated; centre the 256x192 DS screen. */
 unsigned ox = (fbw - 256) / 2, oy = (240 - 192) / 2;
 for (unsigned x = 0; x < 256; x++) {
  u8 *col = fb + ((ox + x) * 240 + (239 - oy)) * 3;
  for (unsigned y = 0; y < 192; y++) { u32 c = src[y * 256 + x]; u8 *p = col - y * 3; p[0] = (u8)(c >> 16); p[1] = (u8)(c >> 8); p[2] = (u8)c; }
 }
}
/* Scaled bilinear blit: output W x H at (ox,oy), 8-bit weights from per-axis tables (cheap). */
static void blitScaled(u8 *fb, unsigned fbw, const u32 *src, unsigned W, unsigned H) {
 unsigned ox = (fbw - W) / 2, oy = (240 - H) / 2;
 static unsigned short yi[240]; static u8 yw[240]; static unsigned lastH;
 if (lastH != H) { lastH = H; for (unsigned y = 0; y < H; y++) { int f = (int)(((y * 2 + 1) * 192 * 128) / H) - 128; if (f < 0) f = 0; unsigned i = f >> 8; if (i >= 191) { i = 190; f = 191 << 8; } yi[y] = i; yw[y] = f - (i << 8) > 255 ? 255 : f - (i << 8); } }
 for (unsigned x = 0; x < W; x++) {
  int fx = (int)(((x * 2 + 1) * 256 * 128) / W) - 128; if (fx < 0) fx = 0; unsigned xi = fx >> 8; unsigned wx = fx & 255; if (xi >= 255) { xi = 254; wx = 255; }
  u8 *col = fb + ((ox + x) * 240 + (239 - oy)) * 3;
  for (unsigned y = 0; y < H; y++) {
   const u32 *r0 = src + yi[y] * 256 + xi, *r1 = r0 + 256; unsigned wy = yw[y];
   u32 a = r0[0], b = r0[1], c = r1[0], d = r1[1]; u8 *p = col - y * 3;
   for (int k = 0; k < 3; k++) { unsigned sh = (2 - k) * 8;
    unsigned t = (((a >> sh) & 255) * (256 - wx) + ((b >> sh) & 255) * wx) >> 8, u = (((c >> sh) & 255) * (256 - wx) + ((d >> sh) & 255) * wx) >> 8;
    p[k] = (u8)((t * (256 - wy) + u * wy) >> 8); }
  }
 }
}
extern "C" int P3DS_ScaleMode(void);
extern "C" int P3DS_GpuInit(void);
extern "C" void P3DS_GpuPresent(const u32*,const u32*,int,int,const u32*,int nativeField=0,int fixedScreens=0);
extern "C" const u32*P3DS_AppBase;
/* How the last game frame filled the top screen: the settings and online screens keep the same picture behind them (Native wide). */
static int gTopField,gTopFixed;
/* Stereo (slider): the 3D layer (NativeFrame) is shifted per eye before compositing engine A, so the 3D scene
   sits behind the screen while 2D BG/OBJ stay at screen depth. Left eye: 3D content moved left by d. */
/* Debug: hold L+R and press X to dump the 3D layer and both composited screens as BMPs to sdmc:/3ds/soulsilver3ds/. */
/* run 61 debug: stereo_fake=N (1..100) pretends the 3D slider is at N% (emulator tests of the stereo paths; Azahar
   reports 0). Default 0 = the real slider. */
/* 3D slider deadzone (ported from the Black 2 port, "3D on with the slider down"): the lowest notch can read a few percent on
   hardware, which switched stereo on. On needs >= 0.08, off at <= 0.03 (hysteresis); in between the strength is re-mapped from the
   deadzone so the picture does not jump. Slider fully down = exactly flat. */
static float p3dsSliderDz(float raw){static bool on=false;if(on){if(raw<=0.03f)on=false;}else if(raw>=0.08f){on=true;PSPNativeMemLog("[STEREO] on (slider %.2f)",(double)raw);}
 if(!on)return 0.0f;float s=(raw-0.03f)/0.97f;return s<0.0f?0.0f:s>1.0f?1.0f:s;}
static float p3dsSlider(){static int v=-1;if(v<0){v=P3DS_CfgInt("stereo_fake",0);if(v<0||v>100)v=0;if(v)PSPNativeMemLog("[STEREO] stereo_fake=%d",v);}if(v)return v/100.0f;return p3dsSliderDz(osGet3DSliderState());}
static void dumpBmp(const char*path,const u32*px,bool six){FILE*f=fopen(path,"wb");if(!f)return;
 unsigned char h[54]={'B','M'};unsigned sz=54+256*192*3;memcpy(h+2,&sz,4);h[10]=54;h[14]=40;int w=256,hh=192;memcpy(h+18,&w,4);memcpy(h+22,&hh,4);h[26]=1;h[28]=24;fwrite(h,1,54,f);
 for(int y=191;y>=0;y--)for(int x=0;x<256;x++){u32 c=px[y*256+x];unsigned r=c&(six?63:255),g=(c>>8)&(six?63:255),b=(c>>16)&(six?63:255);if(six){r<<=2;g<<=2;b<<=2;}unsigned char o[3]={(unsigned char)b,(unsigned char)g,(unsigned char)r};fwrite(o,1,3,f);}
 fclose(f);}
/* ---- FPS overlay (L+R+START toggles; on by default) + 1 s summary line ---- */
static const unsigned short kFont[16]={0x7B6F,0x2C97,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,0x7BEF,0x7BCF,0,0x01C0,0x0400,0x0000,0,0};/* 0-9, '-'(11) '.'(12) ' '(13): 3x5 bitmaps, bit14 = top-left */
static void drawText(u32*img,int x,int y,const char*t){
 for(;*t;t++,x+=4){int g=*t>='0'&&*t<='9'?*t-'0':*t=='.'?12:*t=='-'?11:13;
  for(int yy=-1;yy<6;yy++)for(int xx=-1;xx<4;xx++){int px=x+xx,py=y+yy;if(px<0||px>255||py<0||py>191)continue;
   bool on=yy>=0&&yy<5&&xx>=0&&xx<3&&((kFont[g]>>(14-(yy*3+xx)))&1);img[py*256+px]=on?0x00FFFFFFu:0x00000000u;}}}
/* ---- run 44 save indicator (save_anim=1 default, 0 off): SD writes are instant, so the port shows its own
   "SAVING" box with a spinner in the top screen's bottom-right corner for at least save_minms (default 1500) after
   the first backup write (and 300 ms after the last), then "SAVED!" for 0.8 s. Pure overlay: the game's save
   timing is not changed. Original 3x5 glyphs drawn at 2x. */
static volatile u64 saveFirst,saveLast;static int saveAnim=-1,saveMinMs=1500;
static volatile int saveSeq,saveYN=-1;static int saveSeqCfg=2;
/* run 48 save_seq=2 (default): while the save sequence is open and the game's yes/no menu is up, the port draws its
   own YES/NO box over the game's (DS x 192..255, y 96..143), showing the game's own cursor (Menu_GetCursorPos read
   each frame in ScriptContext_WaitForYesNoResult). Input and the menu logic are the game's. 1 = run 47 behaviour. */
static volatile u64 seqAct;extern "C" int P3DS_InField;
extern "C" void P3DS_SaveYesNo(int cur){saveYN=cur;seqAct=svcGetSystemTick();}
static void saveCfg(){
 if(saveAnim<0){saveAnim=2;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f)){if(sscanf(l,"save_anim=%d",&x)==1)saveAnim=x<0?0:x>2?2:x;if(sscanf(l,"save_minms=%d",&x)==1&&x>=0&&x<=10000)saveMinMs=x;if(sscanf(l,"save_seq=%d",&x)==1)saveSeqCfg=x<0?0:x>2?2:x;}fclose(f);}PSPNativeMemLog("[SAVE] save_anim=%d save_minms=%d save_seq=%d",saveAnim,saveMinMs,saveSeqCfg);}}
/* run 47 save_seq=1 (default, with save_anim=2): the port box takes over the WHOLE field save sequence: from the game's
   OpenSaveInfo (script "Would you like to save?") until CloseSaveInfo, the message window area shows only our box:
   "SAVE?" while the yes/no menu is up (the menu itself stays visible), "SAVING" + spinner during the write (min
   save_minms), then "SAVED!" until the game closes the save info. Answering NO closes it at once; a save error drops
   the box so the game's error text is visible. Hooks only mark state; the game's save code is untouched. */
static volatile int seqRaw;static volatile u64 seqRawT; /* run 51: raw save-box state for zone_prefetch (independent of save_seq/save_anim) */
extern "C" int P3DS_SaveActive(void){u64 now=svcGetSystemTick();const u64 ms=CPU_TICKS_PER_MSEC;
 return (seqRaw&&now-seqRawT<(u64)(60000*ms))||(saveLast&&now-saveLast<(u64)(10000*ms));}
extern "C" void P3DS_SaveSeq(int on){seqRaw=on==1;seqRawT=svcGetSystemTick();saveCfg();if(on==1)saveFirst=0;saveYN=-1;seqAct=svcGetSystemTick();saveSeq=saveSeqCfg&&saveAnim==2?on:0;PSPNativeMemLog("[SAVE] seq %s",on==1?"open":on==0?"close":"error");}
extern "C" void P3DS_SaveWriteNotify(unsigned len){(void)len;u64 now=svcGetSystemTick();saveCfg();
 if(!saveFirst||now-saveLast>(u64)(3000*CPU_TICKS_PER_MSEC))saveFirst=now;saveLast=now;}
static const struct{char c;unsigned short b;}kLet[]={{'S',0x79CF},{'A',0x2BED},{'V',0x5B6A},{'I',0x7497},{'N',0x6B6D},{'G',0x396B},{'E',0x79A7},{'D',0x6B6E},{'!',0x2482},{'?',0x7282},{'H',0x5BED},{'R',0x6BAD},{'P',0x6BA4},{'O',0x7B6F},{'F',0x79A4},{'W',0x5B7D},{'L',0x4927},{'C',0x3923},{'T',0x7492},{'X',0x5AAD},{'M',0x5FED},{'U',0x5B6F},{'K',0x5BAD},{'Y',0x5A92},{'/',0x12A4},{':',0x0410},{'-',0x01C0},{'.',0x0002},{'B',0x6BAE},{'>',0x4454},{'Z',0x72A7},{'<',0x1511},{'(',0x2922},{')',0x224A},{'+',0x05D0},{'J',0x126A},{'Q',0x2B73},{',',0x0014},{'\'',0x2400}};
static void drawBig(u32*img,int x,int y,const char*t,u32 col){for(;*t;t++,x+=8){unsigned short b=0;for(auto&k:kLet)if(k.c==*t)b=k.b;if(*t>='0'&&*t<='9')b=kFont[*t-'0'];
  for(int yy=0;yy<10;yy++)for(int xx=0;xx<6;xx++){if(!((b>>(14-((yy/2)*3+xx/2)))&1))continue;int px=x+xx,py=y+yy;if(px>=0&&px<256&&py>=0&&py<192)img[py*256+px]=col;}}}
static void drawTiny(u32*img,int x,int y,const char*t,u32 col){for(;*t;t++,x+=4){unsigned short b=0;for(auto&k:kLet)if(k.c==*t)b=k.b;if(*t>='0'&&*t<='9')b=kFont[*t-'0'];
  for(int r=0;r<5;r++)for(int c=0;c<3;c++){if(!((b>>(14-(r*3+c)))&1))continue;int px=x+c,py=y+r;if(px>=0&&px<256&&py>=0&&py<192)img[py*256+px]=col;}}}
/* run 64 (item 4): port UI in the game's own font + message-box frame (both read from the user's ROM at boot by
   p3ds_gamefont.c); ui_gamefont=0 or a missing ROM file -> the old port font. */
extern "C" int P3DS_GameFontReady(void);extern "C" int P3DS_GameFontWidth(int,const char*);
extern "C" int P3DS_GameFontDraw(u32*,int,int,int,int,int,const char*,u32,u32,int,int);
extern "C" int P3DS_GameBoxReady(void);extern "C" void P3DS_GameBoxDraw(u32*,int,int,int,int,int,int,int);
static int uiGF=-1;static bool useGF(){if(uiGF<0){uiGF=P3DS_CfgInt("ui_gamefont",1)!=0;PSPNativeMemLog("[UI] ui_gamefont=%d (font %d box %d)",uiGF,P3DS_GameFontReady(),P3DS_GameBoxReady());}return uiGF&&P3DS_GameFontReady()&&P3DS_GameBoxReady();}
static const u32 kMsgFg=0x00505858u,kMsgSh=0x00B8B8A8u;
/* Wrap at the last whole word that fits. Split an oversized word only
   when it cannot fit on an empty line. Both fonts use the same bounds. */
static int gfWrap(const char*t,int maxw,char out[][64],int nl,bool gameFont=true){
 int n=0;
 while(n<nl){
  while(*t==' ')t++;
  if(!*t)break;
  int best=0,i=0,width=0;
  for(;t[i]&&i<63;i++){
   const char glyph[2]={t[i],0};
   int advance=gameFont?P3DS_GameFontWidth(1,glyph):8;
   width+=advance>0?advance:3;
   if(width>maxw)break;
   if(t[i+1]==' '||!t[i+1])best=i+1;
  }
  if(!best)best=i?i:1;
  memcpy(out[n],t,best);out[n][best]=0;n++;t+=best;
 }
 return n;
}
static void toUpper(char*d,const char*s,int n){int i=0;for(;s[i]&&i<n-1;i++)d[i]=(s[i]>='a'&&s[i]<='z')?s[i]-32:s[i];d[i]=0;}
/* Short hotkey notices and longer field events share the same box. */
static void prettyLab(char*d,const char*s,int n);
static char toastText[96];
static volatile u64 toastAt;
extern "C" void P3DS_Toast(const char*t){
 snprintf(toastText,sizeof toastText,"%s",t);
 toastAt=toastText[0]?svcGetSystemTick():0;
 PSPNativeMemLog("[TOAST] %s",toastText);
}
/* run 76 dw_debris=1 (default 0): Distortion World void, 2D layer drawn over the field picture: 18 slow-drifting
   debris flecks at 3 parallax depths + 6 near-camera dust motes. Deterministic seed, capped counts, alpha-blended
   (dark violet / grey), per-eye shift by depth so it sits behind/in front in stereo. Visual only. */
extern "C" int P3DS_CurMap,P3DS_InField,P3DS_StereoShiftNow(void);
static void drawTodTint(u32*img){/* run 76 tod_tint: soft evening/night tint on the DS picture outdoors (off by default) */
 extern int P3DS_MapOutdoor;if(!P3DS_InField||!P3DS_MapOutdoor)return;if(!P3DS_CfgInt("tod_tint",0))return;
 static const int ch[5]={0,7,12,18,22};int ct=P3DS_CfgInt("cheat_time",0);int h;if(ct>0&&ct<5)h=ch[ct];else{time_t t=time(nullptr);struct tm*lt=localtime(&t);h=lt?lt->tm_hour:12;}
 u32 col;int a;if(h>=17&&h<20){col=0x003060E0u;a=2;}else if(h>=20||h<4){col=0x00801810u;a=3;}else if(h<7){col=0x00A07090u;a=1;}else return;topTouch();
 const unsigned cr=(col&255)*a,cg=((col>>8)&255)*a,cb=((col>>16)&255)*a,ia=16-a;
 for(int i=0;i<256*192;i++){u32 d=img[i];img[i]=(d&0xFF000000u)|(((d&255)*ia+cr)>>4)|(((((d>>8)&255)*ia+cg)>>4)<<8)|(((((d>>16)&255)*ia+cb)>>4)<<16);}}
static void drawDwDebris(u32*img,int eye){
 if(!P3DS_InField||P3DS_CurMap<573||P3DS_CurMap>583)return;if(!P3DS_CfgInt("dw_debris",0))return;topTouch();
 static float px[24],py[24];static bool init;if(!init){init=true;u32 r=0x5EED1234u;for(int i=0;i<24;i++){r=r*1664525u+1013904223u;px[i]=(float)(r>>8&255);r=r*1664525u+1013904223u;py[i]=(float)((r>>8)%192);}}
 static unsigned lastF=~0u;if(eye==0&&lastF!=frames){lastF=frames;for(int i=0;i<24;i++){const int L=i<18?i%3:3;const float sp=0.05f+0.06f*L;px[i]+=sp*((i&1)?1.0f:-0.6f);py[i]-=sp*0.7f;
   if(px[i]<-4)px[i]+=264;if(px[i]>260)px[i]-=264;if(py[i]<-4)py[i]+=200;}}
 const int sd=P3DS_StereoShiftNow();
 for(int i=0;i<24;i++){const int L=i<18?i%3:3;const int sz=L==3?3:1+L/2;const int par=eye?-(sd*(L-1))/2:(sd*(L-1))/2;
  const int x0=(int)px[i]+par,y0=(int)py[i];const u32 col=L==3?0x00C0B0B8u:(i%5==0?0x00603850u:0x00403038u);const int a=L==3?5:8;/* alpha /16 */
  for(int y=y0;y<y0+sz;y++)for(int x=x0;x<x0+sz+(L==0);x++){if(x<0||x>255||y<0||y>191)continue;u32&d=img[y*256+x];
   unsigned r=((d&255)*(16-a)+(col&255)*a)/16,g=(((d>>8)&255)*(16-a)+((col>>8)&255)*a)/16,b=(((d>>16)&255)*(16-a)+((col>>16)&255)*a)/16;d=(d&0xFF000000u)|r|(g<<8)|(b<<16);}}}
/* achievements (achievements.c): 360-style toast on the top screen's bottom edge; the queue is advanced by eye 0 */
extern "C" int P3DS_GameFontWidth34(int,const char*);extern "C" int P3DS_GameFontDraw34(u32*,int,int,int,int,int,const char*,u32,int);
/* 2026-11-05 (Nathan: "make these look even more Xbox 360 like, they are still a bit blocky"): the toast is drawn at the final
   400x240 resolution into the native top overlay (gpuscale.c topOvDraw), not into the DS picture that gets stretched 1.25x:
   anti-aliased pill (4x4 coverage) with a glossy dark gradient and soft rim, round gold coin, game-font text 1:1. Both eyes show
   it at screen depth. Falls back to the DS-picture toast below when the overlay buffer or the game font is missing. */
extern "C" u32*P3DS_TopOvBufGet(void);extern "C" volatile int P3DS_TopOvOn,P3DS_TopOvDirty;extern "C" int P3DS_TopOvX,P3DS_TopOvY,P3DS_TopOvW,P3DS_TopOvH;
extern "C" int P3DS_GameFontWidth(int,const char*);extern "C" int P3DS_GameFontDraw(u32*,int,int,int,int,int,const char*,u32,u32,int,int);
static bool drawAchToastHD(const char*l1in,const char*l2,int sl){
 if(!P3DS_GameFontReady())return false;u32*ob=P3DS_TopOvBufGet();if(!ob)return false;
 static char key[100];static int lastSl=-1;char k2[100];snprintf(k2,sizeof k2,"%s|%s",l1in,l2);
 char l1[48],sc[12]="";snprintf(l1,sizeof l1,"%s",l1in);{char*tb=strchr(l1,'\t');if(tb){*tb=0;snprintf(sc,sizeof sc,"%s",tb+1);}}
 const int fw1=P3DS_GameFontWidth34(1,l1),fw2=P3DS_GameFontWidth(1,l2)+(sc[0]?P3DS_GameFontWidth(1,sc)+8:0);
 const int H=36,R=H/2,coin=13,tx=R+2*coin-4;int W=tx+(fw1>fw2?fw1:fw2)+R;if(W<200)W=200;if(W>380)W=380;
 if(strcmp(k2,key)||P3DS_TopOvW!=W){snprintf(key,sizeof key,"%s",k2);
  static u32 cv[64*512];memset(cv,0,sizeof cv);   /* canvas: r|g<<8|b<<16|a<<24 */
  auto blend=[&](int x,int y,int r,int g,int b,int a){if(x<0||x>=W||y<0||y>=H||a<=0)return;u32&d=cv[y*512+x];const int da=d>>24;
   const int oa=a+da*(255-a)/255;if(!oa)return;const int rr=(r*a+(d&255)*da*(255-a)/255)/oa,gg=(g*a+((d>>8)&255)*da*(255-a)/255)/oa,bb=(b*a+((d>>16)&255)*da*(255-a)/255)/oa;
   d=(u32)rr|((u32)gg<<8)|((u32)bb<<16)|((u32)oa<<24);};
  /* pill coverage (4x4) and rim */
  auto inPill=[&](float x,float y,float r){const float cx=x<R?R:x>W-R?W-R:x,dx=x-cx,dy=y-R;return dx*dx+dy*dy<=r*r;};
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){int c=0,ci=0;for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++){const float fx=x+(sx+0.5f)/4,fy=y+(sy+0.5f)/4;if(inPill(fx,fy,R))c++;if(inPill(fx,fy,R-1.6f))ci++;}
   if(!c)continue;const float t=(float)y/(H-1);int r=(int)(58-40*t),g=(int)(60-40*t),b=(int)(64-40*t);if(y<H/2){r+=14;g+=14;b+=14;}   /* gloss on the upper half */
   blend(x,y,r,g,b,ci*235/16);if(c>ci)blend(x,y,150,155,160,(c-ci)*230/16);}
  /* gold coin with a highlight, anti-aliased */
  const float ccx=R+3.0f,ccy=R;for(int y=0;y<H;y++)for(int x=0;x<(int)(ccx+coin+2);x++){int c=0;float hl=0;for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++){const float fx=x+(sx+0.5f)/4-ccx,fy=y+(sy+0.5f)/4-ccy;if(fx*fx+fy*fy<=coin*coin)c++;}
   if(!c)continue;const float fx=x+0.5f-ccx,fy=y+0.5f-ccy,d=sqrtf(fx*fx+fy*fy)/coin;hl=fy<0?(-fy/coin)*0.5f:0;const bool ring=d>0.78f;
   int r=ring?196:(int)(236+19*hl),g=ring?150:(int)(182+50*hl),b=ring?40:(int)(52+60*hl);blend(x,y,r>255?255:r,g>255?255:g,b>255?255:b,c*255/16);}
  P3DS_GameFontDraw34(cv,512,W,H,(int)ccx-3,(int)ccy-6,"G",0xFF0A3A5Au,1);
  /* text: small grey title, then the score in gold and the name in white, 1:1 game font */
  P3DS_GameFontDraw34(cv,512,W,H,tx,4,l1,0xFFC8C8C8u,1);
  int x2=tx;if(sc[0]){x2+=P3DS_GameFontDraw(cv,512,W,H,x2,16,sc,0xFF40D6FFu,0,1,1)+8;}
  P3DS_GameFontDraw(cv,512,W,H,x2,16,l2,0xFFFFFFFFu,0,1,1);
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){const u32 c=cv[y*512+x];ob[y*512+x]=((c&255)<<24)|(((c>>8)&255)<<16)|(((c>>16)&255)<<8)|(c>>24);}
  P3DS_TopOvW=W;P3DS_TopOvH=H;P3DS_TopOvDirty=1;}
 (void)lastSl;P3DS_TopOvX=(400-W)/2;P3DS_TopOvY=240-((H+6)*sl/16);P3DS_TopOvOn=1;return true;}
/* 2026-11-06 (Nathan: no cursor on the Mystery Gift menu): the game prints its list cursor as a text character into the list window,
   and on some lists (Mystery Gift) that never shows up. SS3DS_ListMenuProcessInput (ss3ds_glue.c, patch 0227) records the list the game
   is running; when that list's cursor spot in the finished top picture is still blank (nothing of the game's own cursor there), a
   smooth full-resolution arrow is drawn on it in the native top overlay. Lists whose own cursor shows are left alone. */
extern "C" volatile struct{unsigned frame;unsigned char bgId,left,top,width,height,cursorX,upY,kind;unsigned short pos,above,total,shown;unsigned char font,padding;}P3DS_ListMenuNow;
extern "C" u32*P3DS_TopOv2BufGet(void);extern "C" volatile int P3DS_TopOv2On,P3DS_TopOv2Dirty;extern "C" int P3DS_TopOv2X,P3DS_TopOv2Y,P3DS_TopOv2W,P3DS_TopOv2H;
extern "C" unsigned PSPNativeRenderFrameCount(void);extern "C" void P3DS_TopOvInit(void);
__attribute__((noinline)) static void drawListCursor(const u32*img){
 static bool pre;if(!pre){pre=true;P3DS_TopOvInit();}   /* buffers and textures at the first frame, never while a screen is loading (they crashed the game thread) */
 const unsigned fr=PSPNativeRenderFrameCount();if(!P3DS_ListMenuNow.frame||fr>P3DS_ListMenuNow.frame+3||fr+3<P3DS_ListMenuNow.frame)return;
 if(P3DS_ListMenuNow.kind!=0||P3DS_ListMenuNow.bgId>3||P3DS_ListMenuNow.total==0||P3DS_ListMenuNow.height<2)return;
 const int rowH=16+P3DS_ListMenuNow.padding,bx=P3DS_ListMenuNow.left*8+P3DS_ListMenuNow.cursorX,by=P3DS_ListMenuNow.top*8+P3DS_ListMenuNow.upY+P3DS_ListMenuNow.above*rowH;
 if(bx<0||by<0||bx+7>256||by+16>192)return;
 /* the game's own cursor is there when this 7x16 spot holds ink: more than a few pixels that differ from the corner (window fill) */
 const u32 fill=img[by*256+bx];int ink=0;for(int y=by;y<by+16;y++)for(int x=bx;x<bx+7;x++)if((img[y*256+x]&0xFFFFFF)!=(fill&0xFFFFFF))ink++;
 if(ink>4)return;
 u32*ob=P3DS_TopOv2BufGet();if(!ob)return;
 static bool made;if(!made){made=true;memset(ob,0,64*32*4);const int W=10,H=18;   /* right-pointing triangle, 4x4 coverage, dark with a soft edge */
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){int c=0;for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++){const float fx=x+(sx+0.5f)/4,fy=y+(sy+0.5f)/4;const float ty=fy-H*0.5f;const float lim=(fx-1.0f)*(H*0.5f-2.0f)/(W-3.0f);   /* half height shrinks toward the tip */
    if(fx>=1.0f&&fx<=W-2.0f&&ty<=((W-2.0f-fx)/(W-3.0f))*(H*0.5f-2.0f)+0*lim&&ty>=-((W-2.0f-fx)/(W-3.0f))*(H*0.5f-2.0f))c++;}
   if(c)ob[y*64+x]=(0x30u<<24)|(0x30u<<16)|(0x30u<<8)|(unsigned)(c*255/16);}   /* R<<24|G<<16|B<<8|A */
  P3DS_TopOv2Dirty=1;}
 P3DS_TopOv2W=10;P3DS_TopOv2H=18;P3DS_TopOv2X=bx;P3DS_TopOv2Y=by;P3DS_TopOv2On=1;}
static void drawAchToast(u32*img,int eye){char l1[48],l2[48];int sl=0;if(!P3DS_AchToastNow(l1,sizeof l1,l2,sizeof l2,&sl,eye))return;
 if(eye==0&&drawAchToastHD(l1,l2,sl))return;if(eye==1&&P3DS_TopOvOn)return;topTouch();
 /* Xbox 360 style, small: dark pill, green rim, round gold badge, tiny green title + score, name in the game font (3/4 size, lower case works) */
 const bool gf=P3DS_GameFontReady();char sc[12]="";{char*tb=strchr(l1,'\t');if(tb){*tb=0;snprintf(sc,sizeof sc,"%s",tb+1);}}
 for(char*p=l1;*p;p++)if(*p>='a'&&*p<='z')*p-=32;
 if(!gf)for(char*p=l2;*p;p++)if(*p>='a'&&*p<='z')*p-=32;
 const int nw=gf?P3DS_GameFontWidth34(1,l2):(int)strlen(l2)*4,tw=(int)strlen(l1)*4+(sc[0]?(int)strlen(sc)*4+8:0);
 int bw=26+(nw>tw?nw:tw)+8;if(bw<120)bw=120;if(bw>230)bw=230;
 const int bh=24,by=192-(bh*sl/16)-4,bx=(256-bw)/2;
 auto C=[](int r,int g,int b){return (u32)(r|(g<<8)|(b<<16));};
 auto put=[&](int x,int y,u32 c){if(x>=0&&x<256&&y>=0&&y<192)img[y*256+x]=c;};
 const int rr=bh/2;
 for(int y=by;y<by+bh;y++)for(int x=bx;x<bx+bw;x++){
  int dx=x<bx+rr?bx+rr-x:x>bx+bw-1-rr?x-(bx+bw-1-rr):0,dy=y-(by+rr);if(dx*dx+dy*dy>rr*rr)continue; /* full pill */
  const bool edge=dx*dx+dy*dy>(rr-1)*(rr-1)||y==by||y==by+bh-1;
  put(x,y,edge?C(70,180,80):(C(18,22,28)+(unsigned)(((y-by)*8/bh)*0x00010101u)));}
 const int cxm=bx+rr+1,cym=by+rr,R=9;
 for(int y=-R;y<=R;y++)for(int x=-R;x<=R;x++){const int d=x*x+y*y;if(d>R*R)continue;put(cxm+x,cym+y,d>(R-1)*(R-1)?C(200,160,48):(y<0?C(250,220,100):C(232,178,50)));}
 drawTiny(img,cxm-1,cym-2,"G",C(70,45,10));
 const int tx=bx+rr+R+5;
 drawTiny(img,tx,by+4,l1,C(112,224,112));
 if(sc[0])drawTiny(img,bx+bw-rr-(int)strlen(sc)*4,by+4,sc,C(255,214,64));
 if(gf)P3DS_GameFontDraw34(img,256,256,192,tx,by+9,l2,0x00FFFFFFu,1);else drawTiny(img,tx,by+12,l2,0x00FFFFFFu);}
static void drawToast(u32*img,u64 now){
 const u64 start=toastAt;
 if(!start||now-start>3000ULL*CPU_TICKS_PER_MSEC)return;
 if(now-start>1500ULL*CPU_TICKS_PER_MSEC&&strlen(toastText)<=23)return;
 const bool gameFont=useGF();
 char text[sizeof toastText],lines[8][64];
 if(gameFont)prettyLab(text,toastText,sizeof text);
 else toUpper(text,toastText,sizeof text);
 const int limit=gameFont?208:224;
 const int n=gfWrap(text,limit,lines,8,gameFont);
 if(!n)return;
 auto width=[gameFont](const char*s){return gameFont?P3DS_GameFontWidth(1,s):(int)strlen(s)*8;};
 // Balance two-line events so a final word need not sit on its own.
 if(n==2){
  int best=limit+1,split=0;
  const int len=(int)strlen(text);
  for(int i=1;i<len-1&&i<64;i++){
   if(text[i]!=' '||len-i-1>=64)continue;
   text[i]=0;
   int left=width(text),right=width(text+i+1);
   text[i]=' ';
   int widest=left>right?left:right;
   if(widest<best){best=widest;split=i;}
  }
  if(split){
   text[split]=0;
   memcpy(lines[0],text,split+1);
   memcpy(lines[1],text+split+1,len-split);
  }
 }
 int widths[8],tw=0;
 for(int i=0;i<n;i++){
  widths[i]=width(lines[i]);
  if(widths[i]>tw)tw=widths[i];
 }
 topTouch();
 // Leave room for the field location banner or FPS counter. The frame adds
 // 16 pixels on the left and 24 on the right of its tile-aligned interior.
 const int by=P3DS_InField&&!P3DS_InBattle?32:8;
 if(gameFont){
  const int iw=(tw+15)&~7,bx=(256-iw-40)/2+16;
  P3DS_GameBoxDraw(img,256,256,192,bx,by+8,iw,16*n);
  for(int i=0;i<n;i++)
   P3DS_GameFontDraw(img,256,256,192,bx+(iw-widths[i])/2,by+8+i*16,lines[i],kMsgFg,kMsgSh,1,1);
  return;
 }
 const int bw=tw+12,bh=20+14*(n-1),bx=128-bw/2;
 for(int y=by;y<by+bh;y++)for(int x=bx;x<bx+bw;x++){
  bool edge=y<by+2||y>=by+bh-2||x<bx+2||x>=bx+bw-2;
  img[y*256+x]=edge?0x00F0F0F0u:0x00602814u;
 }
 for(int i=0;i<n;i++)drawBig(img,128-widths[i]/2,by+5+i*14,lines[i],0x00FFFFFFu);
}
/* run 61 follower_talk: port overlay text box (HGSS-style "<NAME> IS HAPPY..."), bottom of the top screen, drawn
   after the frame is composed (like the toast) -> no game state, no script, no save. Word-wrapped, 2 lines max. */
static char folText[100];static volatile u64 folAt;static volatile int folMs;
static int folSlotV=-1,folTalkV=-1;
extern "C" int P3DS_FollowerSlotCfg(void){if(folSlotV<0){folSlotV=P3DS_CfgInt("follower_slot",0);if(folSlotV<0||folSlotV>6)folSlotV=0;PSPNativeMemLog("[FOL] follower_slot=%d (0 = lead)",folSlotV);}return folSlotV;}
extern "C" int P3DS_FollowerTalkCfg(void){if(folTalkV<0){folTalkV=P3DS_CfgInt("follower_talk",0)!=0;PSPNativeMemLog("[FOL] follower_talk=%d",folTalkV);}return folTalkV;}
extern "C" void P3DS_FolSay(const char*t,int ms){snprintf(folText,sizeof folText,"%s",t);folMs=ms;folAt=t[0]?svcGetSystemTick():0;}
/* summary_ivs=1 (default 0 in SoulSilver): on the Pokemon summary screen, Y toggles a read-only IV / EV box over the ability
   text (order HP/Atk/Def/SpA/SpD/Spe). Values copied by the summary screen; nothing is written to the Pokemon. */
extern "C" volatile int P3DS_SumIV[6],P3DS_SumEV[6],P3DS_SumAlive;extern "C" volatile int P3DS_SumOpen;volatile int P3DS_SumOpen;static int sumShow;
static int sumIvCfg(void);static void drawSumIV(u32*img,int eye=0){int cfg=sumIvCfg();
 static int alive;if(img&&!eye){ /* 2026-12-16 (Platinum sweep): count down once per frame, not once per eye */if(P3DS_SumAlive>0){alive=P3DS_SumAlive--;}else alive=0;P3DS_SumOpen=alive>0;}
 {static int la;if((alive>0)!=la){la=alive>0;PSPNativeMemLog("[UI] summary skills page %d",la);}}
 if(!cfg||!alive){sumShow=0;return;}
 {static u32 prevK;u32 k=hidKeysHeld();if((k&KEY_Y)&&!(prevK&KEY_Y)&&!(k&(KEY_L|KEY_R))){sumShow^=1;PSPNativeMemLog("[UI] summary IV/EV box %d",sumShow);}prevK=k;}
 if(!sumShow||!P3DS_GameBoxReady())return;topTouch();
 char a[64],b[64];snprintf(a,sizeof a,"IV %d/%d/%d/%d/%d/%d",P3DS_SumIV[0],P3DS_SumIV[1],P3DS_SumIV[2],P3DS_SumIV[3],P3DS_SumIV[4],P3DS_SumIV[5]);
 snprintf(b,sizeof b,"EV %d/%d/%d/%d/%d/%d",P3DS_SumEV[0],P3DS_SumEV[1],P3DS_SumEV[2],P3DS_SumEV[3],P3DS_SumEV[4],P3DS_SumEV[5]);
 P3DS_GameBoxDraw(img,256,256,192,16,152,216,32);P3DS_GameFontDraw(img,256,256,192,18,152,a,kMsgFg,kMsgSh,1,1);P3DS_GameFontDraw(img,256,256,192,18,168,b,kMsgFg,kMsgSh,1,1);}
/* Seasonal events: on the summary screen of the recorded gift Pokemon only, the plain light panel behind the 3D Pokemon gets the event picture (tools/xmas_art/make_summary.py)
   and a small tree badge. Only pixels that are exactly the panel's own colour are replaced, so the name, level, item, ball, shiny mark, every text and the 3D Pokemon stay
   in front. Port-side only: nothing is written to the Pokemon. */
#include "xmas.h"
#include "ss3ds_xmas_sum.h"
#define SS3DS_VAL_SUM
#include "ss3ds_val_art.h"
#undef SS3DS_VAL_SUM
#define SS3DS_EAS_SUM
#include "ss3ds_eas_art.h"
#undef SS3DS_EAS_SUM
#define SS3DS_HAL_SUM
#include "ss3ds_hal_art.h"
#undef SS3DS_HAL_SUM
extern "C" volatile int P3DS_SumGift; /* 0 = not a gift, else 1 + the event it came from (EV_* in xmas.h) */
static const struct{const uint16_t*pal;const uint8_t*rle;const uint16_t*badge;}kEvSum[EV_COUNT]={{kXsPal,kXsRle,kXbPix},{kVsPal,kVsRle,kVbPix},{kEasSumPal,kEasSumRle,kEasBadge},{kHalSumPal,kHalSumRle,kHalBadge},{kXsPal,kXsRle,kXbPix}};
static u32 xsConv(u16 c){unsigned r=c&31,g=(c>>5)&31,b=(c>>10)&31;return 0xFF000000u|((b<<3|b>>2)<<16)|((g<<3|g>>2)<<8)|(r<<3|r>>2);}
static void drawSumXmas(u32*img,int eye=0){(void)eye;const int gev=P3DS_SumGift-1;if(!img||!P3DS_SumOpen||gev<0||gev>=EV_COUNT)return;const auto&art=kEvSum[gev];
 const int xx=184,yy=48,bx=236,by=50;
 const u32 panel=img[(yy+kXsH/2)*256+xx+2]; /* the panel's own colour, taken from the screen */
 static int lg;if(!lg){lg=1;PSPNativeMemLog("[XMAS] summary panel colour %08x",(unsigned)panel);}
 u32 pal[kXsColours];for(int i=0;i<kXsColours;i++)pal[i]=xsConv(art.pal[i]);
 const uint8_t*r=art.rle;
 for(int y=0;y<kXsH;y++){int x=0;while(*r){int n=*r++,c=*r++;for(int k=0;k<n;k++,x++){int X=xx+x,Y=yy+y;if(X<0||X>=256||Y<0||Y>=192)continue;if(img[Y*256+X]==panel)img[Y*256+X]=pal[c];}}r++;}
 for(int y=0;y<kXbH;y++)for(int x=0;x<kXbW;x++){u16 c=art.badge[y*kXbW+x];if(c&0x8000)continue;int X=bx+x,Y=by+y;if(X<0||X>=256||Y<0||Y>=192)continue;img[Y*256+X]=xsConv(c);}} /* the badge sits on the picture, which is already drawn */
extern "C" volatile int P3DS_PromptOpen,P3DS_PromptSel;extern "C" char P3DS_PromptText[64];
static void drawPrompt(u32*img){if(P3DS_PromptOpen!=1||!P3DS_GameBoxReady())return;topTouch(); /* run 64 repel_prompt box */
 P3DS_GameBoxDraw(img,256,256,192,16,152,216,32);P3DS_GameFontDraw(img,256,256,192,18,152,P3DS_PromptText,kMsgFg,kMsgSh,1,1);
 const int ix=192,iy=104,iw=40,ih=32;P3DS_GameBoxDraw(img,256,256,192,ix,iy,iw,ih);
 P3DS_GameFontDraw(img,256,256,192,ix+10,iy,"Yes",kMsgFg,kMsgSh,1,1);P3DS_GameFontDraw(img,256,256,192,ix+10,iy+16,"No",kMsgFg,kMsgSh,1,1);
 {int cy=iy+8+(P3DS_PromptSel?16:0);for(int r=0;r<7;r++){int h=r<4?r:6-r;for(int c=0;c<=h;c++)img[(cy+r-3+4)*256+ix+3+c]=kMsgFg;}}}
/* run 71 follower_emotes: HGSS emote bubble (fuki_* art from the user's SoulSilver ROM, SD file emotes.bin made by
   followers/extract_emotes.py) over the follower's head while it talks. Position = the follower's projected head top
   (p3ds_follower.h, every frame). Short pop-in, then a 2-frame bob. Missing file -> no bubble. */
static u32 emTex[14][32*32];static int emN=-1;static volatile int emIdx=-1,emX,emY;static volatile u64 emAt;static volatile int emMs;
static void emLoad(){emN=0;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/emotes.bin","rb");if(!f){PSPNativeMemLog("[FOL] emotes.bin missing: no bubbles");return;}
 char h[8];u32 n=0;if(fread(h,1,8,f)==8&&!memcmp(h,"P3EM",4)){memcpy(&n,h+4,4);if(n>14)n=14;
  for(u32 i=0;i<n;i++){u8 b[12+512+32];if(fread(b,1,sizeof b,f)!=sizeof b)break;const u16*pl=(const u16*)(b+524);
   for(int k=0;k<1024;k++){u8 v=b[12+k/2];unsigned ci=(k&1)?v>>4:v&15;if(!ci){emTex[i][k]=0;continue;}u16 c=pl[ci];u32 r=c&31,g=(c>>5)&31,bb=(c>>10)&31;
    emTex[i][k]=(((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((bb<<3)|(bb>>2))<<8)|0xFF;}emN=(int)i+1;}}
 fclose(f);PSPNativeMemLog("[FOL] emotes.bin: %d bubbles",emN);}
extern "C" void P3DS_FolEmote(int i,int ms){if(emN<0)emLoad();emIdx=i;emMs=ms;emAt=svcGetSystemTick();PSPNativeMemLog("[FOL] emote %d",i);}
extern "C" void P3DS_FolEmoteAt(int x,int y){emX=x;emY=y;}
static void drawFolEmote(u32*img,u64 now){if(emIdx<0||emIdx>=emN||!emAt)return;const u64 el=(now-emAt)/CPU_TICKS_PER_MSEC;if(el>(u64)emMs||!P3DS_InField){emAt=0;return;}topTouch();
 const u32*t=emTex[emIdx];int sc=el<120?(int)(el*16/120)+1:16;if(sc>16)sc=16;const int bob=el>=120&&((el/250)&1)?1:0;
 const int w=32*sc/16,x0=emX-w/2,y0=emY-w+10-bob;
 for(int y=0;y<w;y++){const int yy=y0+y;if(yy<0||yy>=192)continue;const u32*row=t+(y*16/sc)*32;
  for(int x=0;x<w;x++){const int xx=x0+x;if(xx<0||xx>=256)continue;const u32 c=row[x*16/sc];if(c)img[yy*256+xx]=c;}}}
static void drawFolTalk(u32*img,u64 now){if(!folAt||!folText[0]||now-folAt>(u64)folMs*CPU_TICKS_PER_MSEC)return;
 if(!P3DS_InField){folAt=0;return;}topTouch();
 if(useGF()){char ln[2][64];int n=gfWrap(folText,208,ln,2);/* the game's field message window: tiles (2,19) 27x4 -> interior 16,152 216x32 */
  P3DS_GameBoxDraw(img,256,256,192,16,152,216,32);for(int i=0;i<n;i++)P3DS_GameFontDraw(img,256,256,192,18,152+i*16,ln[i],kMsgFg,kMsgSh,1,1);return;}
 char up[100];toUpper(up,folText,sizeof up);const char*folTextU=up;
 char l1[32],l2[32];l1[0]=l2[0]=0;{const int W=27;const char*t=folTextU;int n=(int)strlen(t),cut=n;if(n>W){cut=W;while(cut>0&&t[cut]!=' ')cut--;if(!cut)cut=W;}
  snprintf(l1,sizeof l1,"%.*s",cut,t);const char*r=t+cut;while(*r==' ')r++;snprintf(l2,sizeof l2,"%.27s",r);}
 const int bx=8,by=146,bw=240,bh=42;
 for(int y=by;y<by+bh;y++)for(int x=bx;x<bx+bw;x++){bool e=y<by+2||y>=by+bh-2||x<bx+2||x>=bx+bw-2;bool e2=!e&&(y<by+3||y>=by+bh-3||x<bx+3||x>=bx+bw-3);img[y*256+x]=e?0x00483828u:e2?0x00B0A8A0u:0x00F8F8F8u;}
 drawBig(img,bx+10,by+8,l1,0x00403830u);if(l2[0])drawBig(img,bx+10,by+24,l2,0x00403830u);}
/* run 64 credits_splash=1 (default): boot credits drawn by the port over the first game frames (the game is still
   loading / black then, so no wait is added): credits page (patch by, Claude, pspoke, pret, Platinum port) in the game's own
   font (read from the user's ROM; port font fallback), splash_ms (default 3000) incl. fades, A skips. ROM untouched. */
static int splashCfg=-1,splashMs=3000;static u64 splashT0,splashEnd;static bool splashDone;
static u32 scaleCol(u32 c,int a){return ((((c&255)*a)>>8)&255)|(((((c>>8)&255)*a)>>8)<<8)|(((((c>>16)&255)*a)>>8)<<16);}
extern "C" volatile int P3DS_SkipIntro; /* ss3ds 0071 (main3ds.c) */
static bool splashActive(u64 now){if(splashDone)return false;
 if(splashCfg<0){splashCfg=P3DS_CfgInt("credits_splash",1)!=0&&!P3DS_SkipIntro;/* no credits splash on a skip-intro reset */splashMs=P3DS_CfgInt("splash_ms",3000);if(splashMs<300)splashMs=300;if(splashMs>5000)splashMs=5000;PSPNativeMemLog("[SPLASH] credits_splash=%d splash_ms=%d font=%d",splashCfg,splashMs,P3DS_GameFontReady());}
 if(!splashCfg){splashDone=true;return false;}
 const u64 ms=CPU_TICKS_PER_MSEC;if(!splashT0){splashT0=now;splashEnd=now+(u64)splashMs*ms;}
 if(!(splashEnd-now<(u64)250*ms)&&(hidKeysHeld()&KEY_A)){splashEnd=now+(u64)250*ms;PSPNativeMemLog("[SPLASH] skipped (A)");}
 if(now>=splashEnd){splashDone=true;PSPNativeMemLog("[SPLASH] done after %u ms",(unsigned)((now-splashT0)/ms));return false;}return true;}
static void drawSplash(u32*img,u64 now){topTouch();const u64 ms=CPU_TICKS_PER_MSEC;int in=(int)((now-splashT0)/ms),out=(int)((splashEnd-now)/ms);
 int a=256;if(in<300)a=in*256/300;if(out<250&&out*256/250<a)a=out*256/250;if(a<0)a=0;
 for(int i=0;i<256*192;i++)img[i]=0;
 /* run 65: credits page. {text, gameFont, fallback (<=32 chars, uppercase 8px font), bright}; "" = gap */
 struct CL{const char*t,*f;bool bright;};
 static const CL L[]={{"Patch by","PATCH BY",false},{"Unown Collectables & 3DS Homebrew Dev","UNOWN COLLECTABLES & 3DS DEV",true},{"","",false},
  {"Built with Claude (Anthropic)","BUILT WITH CLAUDE",true},{"Based on pspoke by IbrahimIrfan","PSPOKE BY IBRAHIMIRFAN",false},{"pret/pokeheartgold decompilation","PRET/POKEHEARTGOLD",false},{"Platinum 3DS port: GabeSud0 & more","PLATINUM 3DS PORT: GABESUD0",false}};
 const int n=(int)(sizeof L/sizeof L[0]);const bool gf=P3DS_GameFontReady();int y=192/2-(n*16)/2;
 for(int i=0;i<n;i++,y+=16){const CL&c=L[i];if(!c.t[0])continue;
  const u32 fg=scaleCol(c.bright?0x00F8F8F8u:0x00B8B0A8u,a);
  if(gf){int w=P3DS_GameFontWidth(1,c.t);P3DS_GameFontDraw(img,256,256,192,128-w/2,y,c.t,fg,c.bright?scaleCol(0x00505050u,a):0,1,1);}
  else drawBig(img,128-(int)strlen(c.f)*4,y,c.f,fg);}}
static void drawSaveBox(u32*img,u64 now){
 /* run 50 fail-safe: the takeover box only while it is clearly the field save sequence. Leaving the overworld, or 20 s
    with no yes/no menu frame and no save write (a script path that never closes the save info), drops it so the
    game's own windows are visible again. */
 if(saveSeq==1){u64 last=seqAct>saveLast?seqAct:saveLast;
  if(!P3DS_InField||now-last>(u64)(20000*CPU_TICKS_PER_MSEC)){saveSeq=0;saveYN=-1;PSPNativeMemLog("[SAVE] seq fail-safe: box dropped (field %d)",P3DS_InField);}}
 const bool seq=saveSeq==1;
 if(saveAnim<=0||(!saveFirst&&!seq))return;
 const u64 ms=CPU_TICKS_PER_MSEC;u64 endSaving=saveFirst+(u64)saveMinMs*ms;if(saveLast+300*ms>endSaving)endSaving=saveLast+300*ms;
 if(saveFirst&&!seq&&now>endSaving+800*ms){saveFirst=0;return;}topTouch();
 const bool asking=seq&&!saveFirst;const bool saving=!asking&&now<endSaving;
 if(saveAnim==2&&(seq||P3DS_InField)){/* run 50: outside the overworld only the small corner overlay. run 46 save_anim=2 (default): cover the game's own message window area (bottom of the top screen,
    DS y 144..187) with the port box, so the game's short "Saving..." box is replaced by our animation; the game's
    flow/state is untouched (its "saved the game" message is revealed when our box ends). */
  if(useGF()){/* run 64: the game's message window + font (same place as the game's field message box) */
   P3DS_GameBoxDraw(img,256,256,192,16,152,216,32);
   const char*t=asking?"Would you like to save the game?":saving?"Saving...":"Your progress has been saved!";
   int tw=P3DS_GameFontDraw(img,256,256,192,18,152,t,kMsgFg,kMsgSh,1,1);
   if(saving){static const signed char dx[8]={0,3,4,3,0,-3,-4,-3},dy[8]={-4,-3,0,3,4,3,0,-3};unsigned ph=(unsigned)((now/ms)/90)%8;int cx=18+tw+10,cy=152+7;
    for(int i=0;i<8;i++){u32 c=i==(int)ph?0x003030FFu:((i+1)%8==(int)ph?0x002020A0u:0x00A0A0A0u);for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)img[(cy+dy[i]+yy)*256+cx+dx[i]+xx]=c;}}
   if(seq&&saveSeqCfg==2&&saveYN>=0){const int ix=200,iy=104,iw=32,ih=32;P3DS_GameBoxDraw(img,256,256,192,ix,iy,iw,ih);
    P3DS_GameFontDraw(img,256,256,192,ix+10,iy,"Yes",kMsgFg,kMsgSh,1,1);P3DS_GameFontDraw(img,256,256,192,ix+10,iy+16,"No",kMsgFg,kMsgSh,1,1);
    int cy=iy+(saveYN==0?4:20);for(int k=0;k<4;k++)for(int yy=k;yy<8-k;yy++)img[(cy+yy)*256+ix+k]=kMsgFg;}
   return;}
  const int bx=4,by=144,bw=248,bh=44;
  for(int y=by;y<by+bh;y++)for(int x=bx;x<bx+bw;x++){bool edge=y==by||y==by+bh-1||x==bx||x==bx+bw-1||y==by+1||y==by+bh-2||x==bx+1||x==bx+bw-2;img[y*256+x]=edge?0x00F0F0F0u:0x00602814u;}
  const char*t=asking?"SAVE?":saving?"SAVING":"SAVED!";const int tw=(int)strlen(t)*8,tx=128-(tw+(saving?18:0))/2,ty=by+17;
  drawBig(img,tx,ty,t,asking||saving?0x00FFFFFFu:0x0060FF60u);
  if(seq&&saveSeqCfg==2&&saveYN>=0){const int yx=192,yy=96,yw=64,yh=48;
   for(int y=yy;y<yy+yh;y++)for(int x=yx;x<yx+yw;x++){bool edge=y==yy||y==yy+yh-1||x==yx||x==yx+yw-1||y==yy+1||y==yy+yh-2||x==yx+1||x==yx+yw-2;img[y*256+x]=edge?0x00F0F0F0u:0x00602814u;}
   drawBig(img,yx+20,yy+10,"YES",saveYN==0?0x00FFFFFFu:0x00909090u);drawBig(img,yx+20,yy+27,"NO",saveYN==1?0x00FFFFFFu:0x00909090u);
   drawBig(img,yx+8,yy+(saveYN==0?10:27),">",0x0040C0FFu);}
  if(saving){static const signed char dx[8]={0,3,4,3,0,-3,-4,-3},dy[8]={-4,-3,0,3,4,3,0,-3};unsigned ph=(unsigned)((now/ms)/90)%8;int cx=tx+tw+10,cy=ty+4;
   for(int i=0;i<8;i++){u32 c=i==(int)ph?0x003030FFu:((i+1)%8==(int)ph?0x002020A0u:0x00808080u);
    for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)img[(cy+dy[i]+yy)*256+cx+dx[i]+xx]=c;}}
  return;}
 if(useGF()){const char*t=saving?"Saving...":"Saved!";int tw=P3DS_GameFontWidth(1,t),iw=((tw+(saving?14:0))+7)&~7;int ix=256-24-iw-2;/* run 64: game frame + font */
  P3DS_GameBoxDraw(img,256,256,192,ix,168,iw,16);P3DS_GameFontDraw(img,256,256,192,ix,168,t,kMsgFg,kMsgSh,1,1);
  if(saving){static const signed char dx[8]={0,3,4,3,0,-3,-4,-3},dy[8]={-4,-3,0,3,4,3,0,-3};unsigned ph=(unsigned)((now/ms)/90)%8;int cx=ix+tw+8,cy=168+7;
   for(int i=0;i<8;i++){u32 c=i==(int)ph?0x003030FFu:((i+1)%8==(int)ph?0x002020A0u:0x00A0A0A0u);for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)img[(cy+dy[i]+yy)*256+cx+dx[i]+xx]=c;}}
  return;}
 const int bw=saving?70:56,bh=16,bx=252-bw,by=172;
 for(int y=by;y<by+bh;y++)for(int x=bx;x<bx+bw;x++){bool edge=y==by||y==by+bh-1||x==bx||x==bx+bw-1;img[y*256+x]=edge?0x00F0F0F0u:0x00602814u;}
 if(saving){drawBig(img,bx+4,by+3,"SAVING",0x00FFFFFFu);
  static const signed char dx[8]={0,3,4,3,0,-3,-4,-3},dy[8]={-4,-3,0,3,4,3,0,-3};unsigned ph=(unsigned)((now/ms)/90)%8;int cx=bx+bw-9,cy=by+8;
  for(int i=0;i<8;i++){u32 c=i==(int)ph?0x003030FFu:((i+1)%8==(int)ph?0x002020A0u:0x00808080u);/* red head (R low byte) + trail */
   for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)img[(cy+dy[i]+yy)*256+cx+dx[i]+xx]=c;}}
 else drawBig(img,bx+4,by+3,"SAVED!",0x0060FF60u);}
static bool fpsOn=false;static unsigned fpsShown=0,msShown=0;static int wideCfg=-1;/* run 55: file scope (settings menu) */
extern "C" { extern unsigned P3DS_UploadUs, G3G_ConvUs; }
static unsigned secUp,secConv;static u64 tPrevEnd,secStart;static unsigned secFrames,secG3,secComp,secGpu,secGame,secTris,secG3G;
extern "C" { int G3G_Hi(void); unsigned G3G_LastUs(void); }
extern "C" unsigned P3DS_G3LastUs(void);extern "C" unsigned P3DS_G3LastTris(void);
static u32 stereoL[256*192] __attribute__((aligned(64)));
static void shift3D(int dx){ /* dx>0 moves content right; vacated pixels transparent */
 u32*f=GPU3D::NativeFrame;
 for(unsigned y=0;y<192;y++){u32*r=f+y*256;
  if(dx>0){memmove(r+dx,r,(256-dx)*4);memset(r,0,dx*4);}else{memmove(r,r-dx,(256+dx)*4);memset(r+256+dx,0,(-dx)*4);}}
}
/* run 54 wide_fx=1 (default; only while wide view draws strips): the side strips are made to match the CENTRE'S OWN
   final picture of the same frame instead of guessing from registers.
   (a) brightness/fade/blend: a robust per-channel fit centre = k*3D + b over the 32 px next to each edge (all rows,
       outliers like text boxes / menus / sprites trimmed in 2 passes) is applied to the strips: master brightness,
       BLDY fades, uniform alpha overlays (fog/flash tint), white/black screens all follow exactly, no timing guess.
   (b) wipes / door / warp / battle bars: per row and side, when the centre's edge band is black but the 3D is not,
       that strip row is black too.
   (c) full-screen 2D take-over (capture swirls, 2D screens over the field): fit inliers < 35% -> strips black.
   (d) weather/overlays (rain, snow, sand, fog texture, flash circle edge): the centre's own 2D-over-3D difference is
       tiled into the strips with the DS 256 px wrap (left strip <- columns 224..255, right strip <- 0..31): the BG
       layers really repeat every 256 px, sprite weather is spread evenly. Rows where that band is mostly covered by
       an opaque panel (text box / menu) are skipped. Off (0): run 52 register fade (wide_fadefix). */
static int wideFxReal; /* 2026-12-16 (Platinum sweep 2026-12-15): 1/2 only when the real wide_fx pass ran this frame (the edge fill also sets P3DS_WideFxOn) */
extern "C" { int P3DS_WideFxOn; u32 P3DS_WideFxBuf[2][64*192]; extern int G3G_Wide,G3G_StripValid; extern u32 G3G_Strip[2][64*192]; extern int P3DS_InField; }
extern "C" int P3DS_WideFxCfg(void);static int wideFxCfg(){return P3DS_WideFxCfg();}
static int wideFxV=-1;extern "C" int P3DS_WideFxCfg(void){int&v=wideFxV;if(v<0){v=0;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"wide_fx=%d",&x)==1)v=x!=0;fclose(f);}PSPNativeMemLog("[WIDE] wide_fx=%d",v);}return v;}
static inline void px8T(u32 t,int*o){int r=t&63,g=(t>>8)&63,b=(t>>16)&63;o[0]=(r<<2)|(r>>4);o[1]=(g<<2)|(g>>4);o[2]=(b<<2)|(b>>4);}
static inline void px8C(u32 c,int*o){o[0]=c&255;o[1]=(c>>8)&255;o[2]=(c>>16)&255;}
/* robust per-channel fit C = k*T + b over the edge band(s) in sideMask (1 = left 0..31, 2 = right 224..255) */
static void wideFit(const u32*C,const u32*T,int sideMask,float*k,float*b,int*inlO,int*totO){
 k[0]=k[1]=k[2]=1;b[0]=b[1]=b[2]=0;int inl=0,tot=0;
 static const int thr[5]={0,128,80,48,28};/* run 55: shrinking outlier threshold (one 28 cut after a biased first fit dropped everything) */
 for(int pass=0;pass<5;pass++){double sT[3]={0},sC[3]={0},sTT[3]={0},sTC[3]={0};int n=0;inl=0;tot=0;
  for(int y=0;y<192;y+=2)for(int side=0;side<2;side++){if(!(sideMask&(1<<side)))continue;const int x0=side?224:0;
   for(int x=x0+(y&2?1:0);x<x0+32;x+=2){u32 t=T[y*256+x];if((t>>24)==0)continue;int tv[3],cv[3];px8T(t,tv);px8C(C[y*256+x],cv);tot++;
    if(pass){int r=0;for(int c=0;c<3;c++){int d=cv[c]-(int)(k[c]*tv[c]+b[c]);if(d<0)d=-d;if(d>r)r=d;}if(r>=thr[pass])continue;}
    inl++;n++;for(int c=0;c<3;c++){sT[c]+=tv[c];sC[c]+=cv[c];sTT[c]+=tv[c]*tv[c];sTC[c]+=tv[c]*cv[c];}}}
  if(n<32)break;
  for(int c=0;c<3;c++){double mT=sT[c]/n,mC=sC[c]/n,vT=sTT[c]/n-mT*mT,cv=sTC[c]/n-mT*mC;
   if(vT<16){k[c]=1;b[c]=(float)(mC-mT);}else{k[c]=(float)(cv/vT);if(k[c]<0)k[c]=0;if(k[c]>1.15f)k[c]=1.15f;b[c]=(float)(mC-k[c]*mT);}}}
 *inlO=inl;*totO=tot;}
static void wideFx(const u32*C,const u32*T,int eyes){
 static int take;static unsigned stN,stTake,stBlackRows,stResRows;
 float k[3],b[3];int inl=0,tot=0;
 /* run 55: fit each side alone; a panel covering one edge band (start menu) must not decide the strips. If the two
    sides agree, fit both together; otherwise use the side that is closer to "unchanged" (higher k, better inliers). */
 {float kL[3],bL[3],kR[3],bR[3];int iL,tL,iR,tR;wideFit(C,T,1,kL,bL,&iL,&tL);wideFit(C,T,2,kR,bR,&iR,&tR);
  float dk=0,db=0;for(int c=0;c<3;c++){dk+=fabsf(kL[c]-kR[c]);db+=fabsf(bL[c]-bR[c]);}
  if(tL<32||tR<32||(dk<0.75f&&db<120.0f)){wideFit(C,T,3,k,b,&inl,&tot);}
  else{float sL=(kL[0]+kL[1]+kL[2])+(tL?3.0f*iL/tL:0),sR=(kR[0]+kR[1]+kR[2])+(tR?3.0f*iR/tR:0);
   if(sL>=sR){memcpy(k,kL,sizeof k);memcpy(b,bL,sizeof b);inl=iL;tot=tL;}else{memcpy(k,kR,sizeof k);memcpy(b,bR,sizeof b);inl=iR;tot=tR;}}}
 if(tot>=64){const int q=inl*100/tot;if(!take&&q<35)take=1;else if(take&&q>50)take=0;}
 stN++;if(take)stTake++;
 for(int e=0;e<eyes;e++){const u32*S=G3G_Strip[e];u32*O=P3DS_WideFxBuf[e];
  if(take){for(int i=0;i<64*192;i++)O[i]=0x000000FFu;continue;}
  for(int y=0;y<192;y++)for(int side=0;side<2;side++){
   /* (b) black row test on the ADJACENT band */
   const int ax=side?224:0;int nb=0,nv=0;
   for(int x=ax;x<ax+32;x++){u32 t=T[y*256+x];if((t>>24)==0)continue;int tv[3],cv[3];px8T(t,tv);px8C(C[y*256+x],cv);
    int pm=0;for(int c=0;c<3;c++){int pv=(int)(k[c]*tv[c]+b[c]);if(pv>pm)pm=pv;}if(pm<40)continue;nv++;if(cv[0]<12&&cv[1]<12&&cv[2]<12)nb++;}
   u32*o=O+y*64+side*32;const u32*sp=S+y*64+side*32;
   if(nv>=8&&nb*4>=nv*3){for(int i=0;i<32;i++)o[i]=0x000000FFu;if(!e)stBlackRows++;continue;}
   /* (d) residual band with the 256 px wrap */
   const int wx=side?0:224;int res[32][3];int cov=0;bool any=false;
   for(int i=0;i<32;i++){u32 t=T[y*256+wx+i];int cv[3];px8C(C[y*256+wx+i],cv);
    if((t>>24)==0){res[i][0]=res[i][1]=res[i][2]=0;continue;}int tv[3];px8T(t,tv);int m=0;
    for(int c=0;c<3;c++){int d=cv[c]-(int)(k[c]*tv[c]+b[c]);if(d>-7&&d<7)d=0;res[i][c]=d;if(d<0)d=-d;if(d>m)m=d;}if(m>=28)cov++;if(m)any=true;}
   const bool useRes=any&&cov*2<32;if(useRes&&!e)stResRows++;
   for(int i=0;i<32;i++){u32 c=sp[i];int v[3]={(int)(c>>24),(int)((c>>16)&255),(int)((c>>8)&255)};
    for(int ch=0;ch<3;ch++){int x=(int)(k[ch]*v[ch]+b[ch]+0.5f);if(useRes)x+=res[i][ch];v[ch]=x<0?0:x>255?255:x;}
    o[i]=((u32)v[0]<<24)|((u32)v[1]<<16)|((u32)v[2]<<8)|0xFF;}}}
 if(stN>=600){PSPNativeMemLog("[WIDE] wide_fx 600 frames: takeover %u, black strip rows %u, overlay rows %u; last k %.2f %.2f %.2f b %.0f %.0f %.0f",stTake,stBlackRows,stResRows,k[0],k[1],k[2],b[0],b[1],b[2]);stN=stTake=stBlackRows=stResRows=0;}
}
/* run 61 wide_haze (see gpuscale.c): fit C = k*T + b for an alpha-blended 2D haze layer over the 3D (BLDCNT effect 1,
   BG0 2nd target, a BG1-3 1st target). k = EVB/16 exactly; b = per-channel median of C - k*T over 192 sparse samples
   of the two 32-px edge bands (rows step 4, x step 8; sprites/text boxes are outliers the median ignores). */
extern "C" { extern int P3DS_HazeOn; extern unsigned P3DS_HazeK,P3DS_HazeB; }
static void wideHaze(const u32*C,const u32*T){
 const unsigned bc=reg16(0x50),ba=reg16(0x52);static unsigned n,on,usAcc;static unsigned lastBc,lastBa;
 if(++n%600==0){PSPNativeMemLog("[WIDE] wide_haze: %u of 600 strip frames hazed, avg %u us | BLDCNT %04x BLDALPHA %04x",on,on?usAcc/on:0,lastBc,lastBa);on=0;usAcc=0;}
 lastBc=bc;lastBa=ba;
 if(((bc>>6)&3)!=1||!(bc&0x100)||!(bc&0x0E))return;
 topTouch();
 G3G_DirectResolveWhy(6);/* gpu_direct3d: the haze fit samples the centre 3D pixels (T) on the CPU */
 const u64 t0=svcGetSystemTick();
 unsigned evb=(ba>>8)&31;if(evb>16)evb=16;const int k16=(int)evb;
 static short res[3][192];int m=0;
 for(int y=2;y<192&&m<192;y+=4)for(int side=0;side<2;side++)for(int x=(side?224:0)+((y>>2)&1)*4;x<(side?256:32)&&m<192;x+=8){u32 t=T[y*256+x];if(!(t>>24))continue;int tv[3],cv[3];px8T(t,tv);px8C(C[y*256+x],cv);
  for(int c=0;c<3;c++)res[c][m]=(short)(cv[c]-((k16*tv[c])>>4));m++;}
 if(m<24)return;
 int b[3];for(int c=0;c<3;c++){std::nth_element(res[c],res[c]+m/2,res[c]+m);b[c]=res[c][m/2];if(b[c]<0)b[c]=0;if(b[c]>255)b[c]=255;}
 if(k16>=16&&b[0]<3&&b[1]<3&&b[2]<3)return;
 const unsigned kk=k16>=16?255:(unsigned)(k16*16);
 P3DS_HazeK=0xFF000000u|(kk<<16)|(kk<<8)|kk;P3DS_HazeB=0xFF000000u|((unsigned)b[2]<<16)|((unsigned)b[1]<<8)|(unsigned)b[0];P3DS_HazeOn=1;on++;
 usAcc+=(unsigned)((svcGetSystemTick()-t0)/CPU_TICKS_PER_USEC);}
/* run 70 wide_weather=1 (default; only while wide-view field strips are drawn): weather particles (snow, rain, ...) are
   2D OBJs the DS clips at the screen edge, so the strips had none. Small OBJs (<=32x32, normal/semi-transparent, not
   affine) are drawn into P3DS_WeatherObj (64x192, alpha 0 = nothing): the part really past the edge as is, plus the
   particles of the opposite 32-px edge band moved by one screen width (the game wraps its particles over 256 px, so
   this is exactly where the next particle of the field would be). No mirror/blur; gpuscale strips() overlays it. */
extern "C" { u32 P3DS_WeatherObj[64*192]; int P3DS_WeatherOn; }
static int wideWeatherCfg(){static int v=-1;if(v<0){v=P3DS_CfgInt("wide_weather",1)!=0;PSPNativeMemLog("[WIDE] wide_weather=%d",v);}return v;}
/* A single transparent overlay shared by the two eyes and both phases.
   Keep the 3D pass untouched. The y origin includes eight texture padding rows. */
struct NativeEdges {
 u32 *tex;
 bool dirty;
 void put(int x,int y,u32 rgba){
  if(!dirty){memset(tex,0,512*256*sizeof(*tex));dirty=true;}
  unsigned u=x+72,v=255-(y+32);
  unsigned m=(u&1)|((v&1)<<1)|((u&2)<<1)|((v&2)<<2)|((u&4)<<2)|((v&4)<<3);
  tex[((v>>3)*64+(u>>3))*64+m]=rgba;
 }
};
static void wideWeather(NativeEdges*edges=nullptr){
 const u8*R=(const u8*)PSPNative_GfxRegisters;const u32 dc=*(const u32*)R;P3DS_WeatherOn=0;if(!(dc&0x1000))return;
 const u16*o=(const u16*)GPU::OAM;const u8*vr=GPU::VRAMFlat_AOBJ;const u16*pal=(const u16*)(GPU::Palette+512);
 static const u8 SW[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}},SH[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};
 // Test visibility before wrapping. The field hides unused objects at
 // y=192, sometimes keeping the last droplet's X, tile and palette. Adding
 // 192 to their signed y (-64) would stamp them back at screen y=152.
 // Count only drawable particles when deciding whether a group is weather.
 u8 visible[128]={};
 for(int i=0;i<128;i++){
  const u16 a0=o[i*4],a1=o[i*4+1];
  const unsigned sh=a0>>14,size=a1>>14;
  if((a0&0xb00)||sh==3)continue; // affine, disabled, window or bitmap
  const int w=SW[sh][size],h=SH[sh][size];
  if(w>32||h>32)continue;
  const int x=a1&511,y=a0&255;
  // Coordinates near 512/256 are negative and can straddle the left/top.
  if((x>=256&&x+w<=512)||(y>=192&&y+h<=256))continue;
  visible[i]=1;
 }
 bool any=false;
 for(int i=127;i>=0;i--){
  if(!visible[i])continue;
  const u16 a0=o[i*4],a1=o[i*4+1],a2=o[i*4+2];
  const unsigned sh=a0>>14;
  const int w=SW[sh][a1>>14],h=SH[sh][a1>>14];
  int x=a1&511;if(x>=256)x-=512;int y=a0&255;if(y>=192)y-=256;
  const bool b8=(a0&0x2000)!=0,hf=(a1&0x1000)!=0,vf=(a1&0x2000)!=0;
  const unsigned tn=a2&0x3FF,pb=a2>>12;const bool oneD=(dc&0x10)!=0;const unsigned bnd=oneD?(32u<<((dc>>20)&3)):32;
  /* run 73: weather particles come in groups (same palette, shape/size and nearby tiles, >= 4 OBJs); a lone sprite (menu cursor, emote)
     is not weather and is never copied */
  {int same=0;for(int j=0;j<128&&same<4;j++){if(!visible[j])continue;const u16 b0=o[j*4],b2=o[j*4+2];const u16 b1=o[j*4+1];int td=(int)(b2&0x3FF)-(int)(a2&0x3FF);if((b2>>12)==(a2>>12)&&(b0>>14)==(a0>>14)&&(b1>>14)==(a1>>14)&&td<=16&&td>=-16)same++;}if(same<4)continue;}
  for(int pass=0;pass<3;pass++){int sx=x+(pass==1?-256:pass==2?256:0);  /* strip coords: DS x -32..-1 -> 0..31, 256..287 -> 32..63 */
   if(!edges&&(sx+w<=-32||sx>=288||(sx>=0&&sx+w<=256)))continue;
   if(edges&&(sx+w<=-72||sx>=328))continue;
   for(int dy=edges?-192:0;dy<=(edges?192:0);dy+=192){
    const int sy=y+dy;
    if(sy+h<=-24||sy>=216)continue;
   for(int py=0;py<h;py++){const int yy=sy+py;if(yy<(edges?-24:0)||yy>=(edges?216:192))continue;const int ty=vf?h-1-py:py;
    for(int px=0;px<w;px++){const int xx=sx+px;int col=0;
     if(edges){if(xx< -72||xx>=328||(xx>=0&&xx<256&&yy>=0&&yy<192))continue;}
     else if(xx<0&&xx>=-32)col=xx+32;else if(xx>=256&&xx<288)col=xx-224;else continue;
     const int tx=hf?w-1-px:px;unsigned addr;
     if(oneD)addr=tn*bnd+((ty>>3)*(w>>3)+(tx>>3))*(b8?64:32);else addr=(tn+(ty>>3)*32+(tx>>3)*(b8?2:1))*32;
     unsigned ci;if(b8)ci=vr[(addr+(ty&7)*8+(tx&7))&0x3FFFF];else{const u8 b=vr[(addr+(ty&7)*4+((tx&7)>>1))&0x3FFFF];ci=(tx&1)?b>>4:b&15;}
     if(!ci)continue;const u16 cc=pal[b8?ci:pb*16+ci];const u32 r=cc&31,g=(cc>>5)&31,b=(cc>>10)&31;
     const u32 rgba=(((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((b<<3)|(b>>2))<<8)|0xFF;
     if(edges)edges->put(xx,yy,rgba);else P3DS_WeatherObj[yy*64+col]=rgba;
     any=true;}}}}}
 if(!edges)P3DS_WeatherOn=any;}
static void wideWeatherRun(){memset(P3DS_WeatherObj,0,sizeof P3DS_WeatherObj);wideWeather();}
/* run 55 wide_fill=1 (default; only with wideview on, 1.25x mode): every screen WITHOUT real wide 3D strips (battles,
   title, bag/party/Pokedex/summary menus, field screens whose 3D is off) fills the side areas with the centre
   picture's own edge colour where that edge is plain, else black (2026-12-01; it was a mirrored, blurred copy of the edge,
   see wideFill). Built from the same frame's final picture, so fades/flashes follow; nothing is stretched. 0 = black bars. */
extern "C" { u32 P3DS_WideFillBuf[64*192]; int P3DS_CfgInt(const char*,int); extern int P3DS_InIntroMovie; }
static int wideFillCfg(){static int v=-1;if(v<0){v=P3DS_CfgInt("wide_fill",1)!=0; /* 2026-11-05 default 1 (Nathan: the whole game wide) */PSPNativeMemLog("[WIDE] wide_fill=%d",v);}return v&&!P3DS_InIntroMovie;} /* 2026-11-18: never in the intro movie (Nathan: the blurred edges looked wrong); its sides stay dark */
extern "C" int P3DS_WideEdgeClamp; /* ss3ds_widescreens.c: this screen continues its own edge column sideways (no mirror, no blur) */
/* 2026-12-01 wide audit (Nathan: nothing doubled or mismatched): the mirrored, blurred copy of the picture edge is gone. It showed
   panels, icons and text a second time beside the screen (Pokeathlon event record, Alph puzzle, mailbox, Union Room, GTS...) and
   darkened plain colours (Pal Pad, Vs. Recorder). Each side of a screen without a wide layout now either continues the picture's own
   edge colour row by row, when that edge is plain (the 4 outermost pixels of a row are one colour on nearly every row: plain fills,
   vertical gradients, frames running down the edge), or stays black. Never a copy of the picture. The choice has hysteresis
   (on at >= 183 plain rows, off below 170) so an animated edge cannot make a side flicker; it is logged once per screen and side. */
extern "C" const char*P3DS_WideScreenName;
static void wideFill(const u32*C){static bool clampOn[2];static const char*lastNm;static int lastLog[2]={-1,-1};
 if(lastNm!=P3DS_WideScreenName){lastNm=P3DS_WideScreenName;lastLog[0]=lastLog[1]=-1;}
 for(int side=0;side<2;side++){int plain=0;
  for(int y=0;y<192;y++){const u32*r=C+y*256+(side?252:0);const u32 c=r[0]&0xFFFFFFu;plain+=(r[1]&0xFFFFFFu)==c&&(r[2]&0xFFFFFFu)==c&&(r[3]&0xFFFFFFu)==c;}
  if(plain>=183)clampOn[side]=true;else if(plain<170)clampOn[side]=false;
  const bool clamp=P3DS_WideEdgeClamp||clampOn[side];
  if(lastLog[side]!=(int)clamp){lastLog[side]=clamp;PSPNativeMemLog("[WIDE] plain sides: %s %s side %s (%d of 192 rows plain at the edge)",P3DS_WideScreenName&&*P3DS_WideScreenName?P3DS_WideScreenName:"unnamed",side?"right":"left",clamp?"continues the edge colour":"black",plain);}
  for(int y=0;y<192;y++){u32 c=0xFFu;if(clamp){const u32 q=C[y*256+(side?255:0)];c=((q&255)<<24)|(((q>>8)&255)<<16)|(((q>>16)&255)<<8)|0xFFu;}
   for(int i=0;i<32;i++)P3DS_WideFillBuf[y*64+side*32+i]=c;}}
}
/* run 21: wide Pokedex / PC strips without mirroring or blur (only things that continue cleanly are extended).
   The background is rebuilt, not copied: the frame's most common colour, plus grid lines when one colour forms
   evenly spaced full lines (e.g. the Pokedex grid paper, every 40 px both ways). Per row and side: if the picture's
   8 edge pixels match that background, the strip shows the background (panels such as the text box just end at the
   edge); otherwise, if one colour fills >= 75% of the row (the red header band), the strip continues that colour;
   otherwise the background. Recomputed only when the picture changes. */
/* 2026-12-22: the grid paper goes on through the Native wide margins too (gpuscale.c paperLines). Line phases are DS x mod P / y mod Q;
   Y0 = the first row from which everything below is paper on that side. */
extern "C" {extern int P3DS_InWideKind,P3DS_PaperOn,P3DS_PaperP,P3DS_PaperQ,P3DS_PaperY0[2];extern unsigned long long P3DS_PaperV,P3DS_PaperH;extern u32 P3DS_PaperLine;}
static u32 wtBuf[64*192];static int wtPaper;static void wideTile(const u32*C){P3DS_PaperOn=wtPaper;
 {static u32 lastH=1;u32 h=2166136261u;for(int k=0;k<256*192;k+=7)h=(h^C[k])*16777619u;if(h==lastH){memcpy(P3DS_WideFillBuf,wtBuf,sizeof wtBuf);return;}lastH=h;}
 P3DS_PaperOn=wtPaper=0;
 enum{NT=12};u32 tc[NT];int nt=0;
 {static u32 col[96];static unsigned n[96];int k=0;for(int i=0;i<256*192;i+=3){const u32 c=C[i]&0xFFFFFF;int j=0;while(j<k&&col[j]!=c)j++;if(j<k)n[j]++;else if(k<96){col[k]=c;n[k]=1;k++;}}
  for(;nt<NT;nt++){int b=-1;for(int j=0;j<k;j++)if(n[j]&&(b<0||n[j]>n[b]))b=j;if(b<0)break;tc[nt]=col[b];n[b]=0;}}
 if(!nt)return;u32 dom=tc[0];
 static u16 cp[NT][256],rp[NT][192];memset(cp,0,sizeof cp);memset(rp,0,sizeof rp);
 for(int y=0;y<192;y++)for(int x=0;x<256;x++){const u32 c=C[y*256+x]&0xFFFFFF;for(int k=1;k<nt;k++)if(c==tc[k]){cp[k][x]++;rp[k][y]++;break;}}
 /* evenly spaced isolated peaks of one colour = grid lines; returns the spacing and the line phases */
 u32 lineC=dom;int P=1,Q=1;u64 vph=0,hph=0;int bestN=0;
 auto peaks=[&](const u16*pr,int len,int*pk)->int{int n=0;for(int j=2;j<len-2&&n<32;j++){int m=pr[j-2]>pr[j+2]?pr[j-2]:pr[j+2];if(pr[j]>=12&&pr[j]>2*m)pk[n++]=j;}return n;};
 for(int k=1;k<nt;k++){int px[32],py[32];const int nx=peaks(cp[k],256,px),ny=peaks(rp[k],192,py);if(nx<3)continue;
  int d=999;for(int i=1;i<nx;i++)if(px[i]-px[i-1]>=4&&px[i]-px[i-1]<d)d=px[i]-px[i-1];if(d>64)continue;bool ok=true;for(int i=1;i<nx;i++)ok&=(px[i]-px[i-1])%d==0;if(!ok||nx<=bestN)continue;
  bestN=nx;lineC=tc[k];P=d;vph=0;for(int i=0;i<nx;i++)vph|=1ull<<(px[i]%d);
  Q=1;hph=0;if(ny>=2){int e=999;for(int i=1;i<ny;i++)if(py[i]-py[i-1]>=4&&py[i]-py[i-1]<e)e=py[i]-py[i-1];bool o2=e<=64;for(int i=1;i<ny&&o2;i++)o2=(py[i]-py[i-1])%e==0;if(o2){Q=e;for(int i=0;i<ny;i++)hph|=1ull<<(py[i]%e);}}}
 /* A page whose panels hide most of the grid (AREA: one free line) shows too few lines to measure. Every Pokedex page has the same paper:
    lines every 40 px, at x 27 and y 4. Accept it when a colour sits on those lines and almost nowhere else (full-width bands aside). */
 if(!bestN&&P3DS_InWideKind==2)for(int k=1;k<nt&&!bestN;k++){int hit=0,all=0;
  for(int y=0;y<192;y++){if(rp[k][y]>=128)continue;all+=rp[k][y];if(y%40==4)hit+=rp[k][y];else for(int x=27;x<256;x+=40)hit+=(C[y*256+x]&0xFFFFFF)==tc[k];}
  if(hit>=100&&hit*10>=all*7){bestN=1;lineC=tc[k];P=Q=40;vph=1ull<<27;hph=1ull<<4;}}
 /* the paper is what lies beside its upright lines, even when a big panel (a map) has more pixels of one colour */
 if(P>1){u32 v=dom;int n=0;for(int y=0;y<192;y++)for(int x=1;x<255;x++)if(((vph>>(x%P))&1)&&(C[y*256+x]&0xFFFFFF)==lineC)for(int d=-1;d<2;d+=2){const u32 c=C[y*256+x+d]&0xFFFFFF;if(c==lineC)continue;if(!n)v=c;n+=c==v?1:-1;}dom=v;}
 {static int lp=-1,lq=-1;if(P!=lp||Q!=lq){lp=P;lq=Q;PSPNativeMemLog("[WIDE] tiled strips: grid %d x %d (line colour %06x, background %06x)",P,Q,(unsigned)lineC,(unsigned)dom);}}
 auto bg=[&](int x,int y)->u32{const int fx=((x%P)+P)%P,fy=((y%Q)+Q)%Q;return (P>1&&((vph>>fx)&1))||(Q>1&&((hph>>fy)&1))?lineC:dom;};
 int paper0[2]={0,0};
 for(int y=0;y<192;y++){const u32*r=C+y*256;
  u32 rm=0;unsigned rn=0;{u32 col[24];unsigned n[24];int k=0;for(int x=0;x<256;x++){const u32 c=r[x]&0xFFFFFF;int j=0;while(j<k&&col[j]!=c)j++;if(j<k)n[j]++;else if(k<24){col[k]=c;n[k]=1;k++;}}for(int j=0;j<k;j++)if(n[j]>rn){rn=n[j];rm=col[j];}}
  const u32 e0=r[0]&0xFFFFFF;const bool band=e0!=dom&&e0!=bg(0,y)&&(r[1]&0xFFFFFF)==e0&&(r[254]&0xFFFFFF)==e0&&(r[255]&0xFFFFFF)==e0; /* one colour at both ends: a full-width band (a header's edge or shadow) */
  for(int side=0;side<2;side++){
   bool end=true;for(int i=0;i<2;i++){const u32 c=r[side?254+i:i]&0xFFFFFF;end&=c!=dom&&c!=lineC;} /* the band itself reaches the edge (no background beyond a panel) */
   const bool row=rn*4>=256*3&&rm!=dom&&end; /* a panel on the background colour: background */
   if(row||band)paper0[side]=y+1;
   for(int i=0;i<32;i++){const int x=side?256+i:-32+i;const u32 c=row?rm:band?e0:bg(x,y);wtBuf[y*64+side*32+i]=((c&255)<<24)|(((c>>8)&255)<<16)|(((c>>16)&255)<<8)|0xFF;}}}
 if(P>1&&Q>1&&P<=64&&Q<=64){P3DS_PaperP=P;P3DS_PaperQ=Q;P3DS_PaperV=vph;P3DS_PaperH=hph;P3DS_PaperLine=lineC;P3DS_PaperY0[0]=paper0[0];P3DS_PaperY0[1]=paper0[1];P3DS_PaperOn=wtPaper=1;}
 memcpy(P3DS_WideFillBuf,wtBuf,sizeof wtBuf);}
/* ss3ds: default 0. SoulSilver's intro movie, summary screens and title put panels and 3D at the screen edges, so
   the continued background strips showed cut-off panels and mismatched pieces; outside the overworld the DS picture
   is shown as is. run 65 wide_menus=1 (only with wideview on, 1.25x mode, engine A on top, frames WITHOUT wide 3D strips:
   menus, battles, title): the side areas show what the DS 2D engine itself would draw at DS x -32..-1 / 256..287 -
   a small CPU BG renderer reads the same VRAM / palettes / scroll registers. Per BG layer: 64-tile-wide maps (real
   content past the edge) are drawn as is; 32-wide maps only when the strip would show something that really
   continues: the map is horizontally periodic (tiled pattern backgrounds) or the wrapped-in columns are empty.
   Other layers are left out of the strips (a panel touching the edge just ends there). Nothing visible -> backdrop.
   No mirroring, no blur, no stretching; fades come from gpuscale strips() (wide_fadefix). OBJs are not drawn in the
   strips. 0 = old behaviour (black bars, or wide_fill=1). */
static int wideMenusV=-1;extern "C" int P3DS_WideMenusCfg(void){if(wideMenusV<0){wideMenusV=P3DS_CfgInt("wide_menus",0)!=0;PSPNativeMemLog("[WIDE] wide_menus=%d (outside the overworld: 0 = DS picture with side bars, 1 = continued backgrounds)",wideMenusV);}return wideMenusV;}
/* ss3ds wide_battle (Settings > Display > Wide battles, default 0): while a battle runs (P3DS_InBattle, set by
   ss3ds_glue.c from the battle overlay manager) the side areas continue the battle background with the same cheap
   wideNative() strips wide_menus uses (cached by a hash of the registers/edge tiles; no wide FX). The centre keeps
   the native DS picture, so the HP boxes and Pokemon stay where the game puts them. */
extern "C" int P3DS_InBattle;
static int wideBattleV=-1;static int wideBattleCfg(){if(wideBattleV<0){wideBattleV=P3DS_CfgInt("wide_battle",0)!=0;PSPNativeMemLog("[WIDE] wide_battle=%d",wideBattleV);}return wideBattleV;}
/* ss3ds wide_menu_screens (Settings > Display > Wide party/bag, default 0): like wide_battle but for the party menu, bag
   and Pokemon summary only (P3DS_InWideMenu, set by ss3ds_glue.c from the overlay manager templates). Same wideNative()
   strips, no Wide FX; the title, intro movie and other 2D screens keep the DS picture with bars (wide_menus=1 widens
   those too, but cut off panels there). */
extern "C" int P3DS_InWideMenu;
extern "C" int P3DS_InWideKind;
static int wideDexV=-1,widePcV=-1,bottomHdV=-1;
static int wideDexCfg(){if(wideDexV<0){wideDexV=P3DS_CfgInt("wide_pokedex",0)!=0;PSPNativeMemLog("[WIDE] wide_pokedex=%d",wideDexV);}return wideDexV;}
static int widePcCfg(){if(widePcV<0){widePcV=P3DS_CfgInt("wide_pc",0)!=0;PSPNativeMemLog("[WIDE] wide_pc=%d",widePcV);}return widePcV;}
static int bottomHdCfg(){bottomHdV=1;return 1;} /* run 151 (Nathan): the sharp column is the only one; the bottom_hd toggle and the old stretched column look are gone */
/* 2026-11-18 sharp_text (Settings > Display "Sharp text", default ON; row 90, the old bottom_hd slot): panel and settings text at 320x240 (ss3ds_sharptext.h) */
static int sharpTextV=-1;static bool sharpTextCfg(){if(sharpTextV<0){sharpTextV=P3DS_CfgInt("sharp_text",1)!=0;PSPNativeMemLog("[TEXT] sharp_text=%d",sharpTextV);}return sharpTextV!=0;}
static void sharpTextSet(int v);
static int sharpGameV=-1;static bool sharpGameCfg(){if(sharpGameV<0){sharpGameV=P3DS_CfgInt("sharp_game_text",1)!=0;PSPNativeMemLog("[GTEXT] sharp_game_text=%d (game text windows on both screens at the 3DS resolution)",sharpGameV);}return sharpGameV!=0;}
extern "C" int P3DS_SharpGameTextCfg(void){return sharpGameCfg()?1:0;}
extern "C" const unsigned char*P3DS_GtVram(int eng){return eng?GPU::VRAMFlat_BBG:GPU::VRAMFlat_ABG;}
extern "C" unsigned char*P3DS_GtObjVram(int eng){return (unsigned char*)(eng?GPU::VRAMFlat_BOBJ:GPU::VRAMFlat_AOBJ);}
/* sharp game text (ss3ds_gametext.c): which screens show the live engine picture (bit 0 top, bit 1 bottom), the wide layout of the top */
extern "C" {extern volatile unsigned P3DS_GtScreensNow;extern const WcPlan*volatile P3DS_GtWidePlan;extern volatile int P3DS_GtWideEng;void P3DS_GtSync(unsigned);void P3DS_GtObjRestore(void);}
static unsigned gtOkPrev;
static int wideScreensV=-1;static int wideScreensCfg(){if(wideScreensV<0){wideScreensV=P3DS_CfgInt("wide_menu_screens",0)!=0;PSPNativeMemLog("[WIDE] wide_menu_screens=%d (party, bag, summary)",wideScreensV);}return wideScreensV;}
/* ss3ds wide_boxes (Settings > Wide > Wide HP boxes, default 0): the Platinum port's battle layout. The game hook (pspoke patch
   0100, battle_hp_bar.c) moves the player's HP box 32 px right and the enemy's 32 px left via P3DS_WideBoxExtra(); the wide
   native pass draws the side strips as for wide_battle, and the sprites that reach into a strip (widecomp.c
   WC_ComposeObjStrips, only the lines they cover) are drawn on top of them. Needs wide view + 1.25x scale. */
static int wideBoxV=-1;static int wideBoxCfg(){if(wideBoxV<0){wideBoxV=P3DS_CfgInt("wide_boxes",0)!=0;PSPNativeMemLog("[WIDE] wide_boxes=%d (Platinum-style HP boxes at the screen edges)",wideBoxV);}return wideBoxV;}
extern "C" int P3DS_BattleOyCfg(void);static int bbNow();static int nativeAllNow();
/* 2026-12-24 Battle layout NATIVE with Native wide ALL: 72 px, so the plates keep their size and their open end meets the 400 px screen's
   edge as it meets the 256 px one on a DS (Nathan: "make them back to normal size and move them out to our new bounds just like if
   the real devs had this hardware"). The plate's parts past the 3D side strips come from WC_ComposeObjOuter (wideBoxOverlay). */
static int wbExtraLast=-1;
extern "C" int P3DS_WideBoxExtra(void){const int e=(P3DS_InBattle?bbNow()&&nativeAllNow():P3DS_BattleOyCfg()>0)?72:(wideBoxCfg()&&wideCfg>0&&P3DS_ScaleMode()==1)?32:0;if(e!=wbExtraLast){wbExtraLast=e;PSPNativeMemLog("[WIDE] HP box offset for new battles: %d px (wide_boxes=%d wide=%d scale=%d%s)",e,wideBoxV,wideCfg,P3DS_ScaleMode(),e==72?", Battle layout NATIVE: plates at the screen edges":"");}return e;}
extern "C" {extern u32 P3DS_BattleEdge[2][192];extern int P3DS_BattleEdgeOn;} /* gpuscale.c: the backdrop's own colour at the outer end of each strip row */
static u32 wnEdge[2][192];static u8 wnPlat[2][192];
/* battle_area in Native wide (2026-12-22): rows whose strip shows the battle area picture (BG3), for gpuscale.c to draw the picture in the
   margins beyond them too. wnCapL: the outer 8 strip pixels show it; wnCapM: which of the 32 strip pixels show it (LIVE draws its
   moving picture over those, 2026-12-24: whole rows only left the still picture beside the HP boxes, run 1162's shade steps).
   Exported per frame after the HP-box overlay, which takes its pixels out (P3DS_WnCapRow / P3DS_WnCapMask, on while P3DS_WnCapOn). */
static u8 wnCapL[2][192];static u32 wnCapM[2][192];static void wnCapExport();
extern "C" {u8 P3DS_WnCapRow[2][192];u32 P3DS_WnCapMask[2][192];int P3DS_WnCapOn;}
static void battleGround(int);static void battleEdges();static void shinySides(u64);
static int wnOverlayDirty; /* the HP-box overlay drew into P3DS_WideFillBuf last frame: wideNative must redraw (a reused strip kept the old sprite pixels stuck on the side) */
/* Battle layout NATIVE: the HP plates' parts beyond the side strips (DS x -72..-33 and 288..327), drawn by gpuscale.c over the margins */
extern "C" { extern u32*P3DS_PlateBuf;extern volatile int P3DS_PlateOn,P3DS_PlateDirty;u32*P3DS_PlateBufGet(void);u32*P3DS_PlateBandGet(void); }
static unsigned plateFrames;
static void plateOuter(const u8*R,const WcSrc*ws,bool reuse){
 const bool on=P3DS_InBattle&&wbExtraLast==72;WC_WrapFix=on;
 if(!on){P3DS_PlateOn=0;return;}
 (void)reuse; /* recomposed every frame: the foe plates' top above the picture (band) is not in the strip hash */
 u32*b=P3DS_PlateBufGet(),*bd=P3DS_PlateBandGet();if(!b||!bd){P3DS_PlateOn=0;return;}
 memset(b,0,128*256*4);memset(bd,0,512*64*4);const int n=WC_ComposeObjOuter(R,ws,b,bd);P3DS_PlateDirty=1;P3DS_PlateOn=n>0;
 if(n&&!plateFrames++)PSPNativeMemLog("[BATTLE] Battle layout NATIVE: HP plates drawn out to the screen edges (%d px past the strips)",n);}
static void wideBoxOverlay(){wnOverlayDirty=0;WC_WrapFix=P3DS_InBattle&&wbExtraLast==72; /* before the hash: it changes which sprites reach the strips */static WcPlan plan;static u32 st[64*192];static unsigned nF,nL,nPx;
 const u8*R=(const u8*)PSPNative_GfxRegisters;
 WC_Plan(&plan,R,nullptr,0);const int why=WC_Check(&plan,R,GPU3D::NativeFrame!=nullptr);
 {static int lastWhy=-2;if(why!=lastWhy){lastWhy=why;PSPNativeMemLog("[WIDE] HP box overlay: screen %s (WC_Check %d, DISPCNT %08X)",why?"not drawable, strips as wide_battle":"drawable",why,*(const u32*)R);}}
 if(why){if(why==1)P3DS_PlateOn=0;return;} /* a frame this compose cannot draw keeps last frame's plates (no flicker), a blank screen none */
 const WcSrc ws={GPU::VRAMFlat_ABG,GPU::VRAMFlat_AOBJ,GPU::VRAMFlat_ABGExtPal,GPU::VRAMFlat_AOBJExtPal,(const u16*)GPU::Palette,(const u16*)(GPU::Palette+512),(const u16*)GPU::OAM,GPU3D::NativeFrame};
 /* fps_tweaks >= 5 (run 33 log: this compose cost 10-14 ms a frame in stereo battles, wide prep 12.5 ms vs 1 ms with the boxes off): the HP boxes change only when
    HP, text or a window changes, so when every input of the compose (2D registers, OAM, both palettes, BG and OBJ VRAM) hashes to last frame's value the previous result is reused. */
 static unsigned hLast,hHit,hMiss;static int nLast=-1;static u64 hUs;int n;bool reuse=false;unsigned h=0;
 if(P3DS_FpsTweaks()>=5){const u64 th=svcGetSystemTick();h=2166136261u;
  auto hs=[&](const void*q,unsigned bytes){const u32*w=(const u32*)q;for(unsigned i=0;i<bytes/4;i++)h=(h^w[i])*16777619u;};
  /* run 62: only the sprites that reach into the strips count (WC_StripHash); the old all-OAM/palette/VRAM hash missed on every attack-animation frame */
  (void)hs;h=WC_StripHash(R,&ws);hUs+=(svcGetSystemTick()-th)/CPU_TICKS_PER_USEC;
  reuse=nLast>=0&&h==hLast&&((hHit+hMiss)&7)!=7;}  /* a full recompose at least every 8th frame bounds anything the hash does not cover (BG VRAM) */
 if(reuse){n=nLast;hHit++;}else{memset(st,0,sizeof st);n=WC_ComposeObjStrips(&plan,R,&ws,st);if(P3DS_FpsTweaks()>=5){nLast=n;hLast=h;hMiss++;}}
 plateOuter(R,&ws,reuse);
 if(P3DS_FpsTweaks()>=5&&(hHit+hMiss)%600==0&&(hHit+hMiss)){PSPNativeMemLog("[WIDE] HP box cache (level 5): reused %u, recomposed %u, hash %u us per frame",hHit,hMiss,(unsigned)(hUs/(hHit+hMiss)));}
 if(!n)return;
 unsigned px=0;for(int i=0;i<64*192;i++)if((st[i]&255)==255){P3DS_WideFillBuf[i]=st[i];px++;}
 wnOverlayDirty=px>0;nF++;nL+=n;nPx+=px;if(nF==1||nF%600==0){PSPNativeMemLog("[WIDE] HP box overlay: %u frames, last %d lines, %u strip px (avg lines %u, px %u)",nF,n,px,nL/nF,nPx/nF);}}
static unsigned wnUs,wnN,wnLay[5];
/* 2026-11-04 (Nathan: wide view must look right all the time): the black blocks of the battle-intro wipe (and other black 2D covers)
   are a BG layer in front of the 3D, so the 3D side strips kept showing the scene next to a black picture edge. True when the topmost
   opaque text-BG pixel in front of BG0 at the picture's edge pixel (x 0 / 255) of row y is black. */
/* topmost opaque text-BG pixel at the picture's edge (x 0 / 255) of row y among layers with priority < maxPrio (BG0 skipped when it
   is the 3D layer); returns its layer and RGB555 colour, -1 when none */
static int bgAt(int x,int y,int maxPrio,u16*colOut){
 const u32 dc=*(volatile u32*)PSPNative_GfxRegisters;const unsigned mode=dc&7;if(mode>5)return -1;const unsigned wm=winAt(x,y);
 for(int pr=0;pr<maxPrio;pr++)for(int i=0;i<4;i++){if(!(dc&(0x100u<<i))||!((wm>>i)&1)||(i==0&&(dc&8)))continue;const bool text=i<2||mode==0||(i==2&&mode==1);if(!text)continue;
  const unsigned c=reg16(8+i*2);if((int)(c&3)!=pr)continue;
  const bool bpp8=(c&0x80)!=0;const int w=(c>>14)&1?64:32,h=(c>>14)&2?64:32;
  const unsigned charb=((c>>2)&15)*0x4000+((dc>>24)&7)*0x10000,mapb=((c>>8)&31)*0x800+((dc>>27)&7)*0x10000;
  const unsigned px=(unsigned)(x+(int)(reg16(0x10+i*4)&0x1FF))&(unsigned)(w*8-1),py=(unsigned)(y+(int)(reg16(0x12+i*4)&0x1FF))&(unsigned)(h*8-1);
  const unsigned tx=px>>3,ty=py>>3,ma=(mapb+((tx>>5)+(ty>>5)*(unsigned)(w>>5))*0x800+((ty&31)*32+(tx&31))*2)&0x7FFFF;
  const u16 me=*(const u16*)(GPU::VRAMFlat_ABG+ma);unsigned fx=px&7,fy=py&7;if(me&0x400)fx=7-fx;if(me&0x800)fy=7-fy;
  const u8*t=GPU::VRAMFlat_ABG+((charb+(me&0x3FF)*(bpp8?64:32)+fy*(bpp8?8:4))&0x7FFFF);unsigned ci;if(bpp8)ci=t[fx];else{const u8 b=t[fx>>1];ci=(fx&1)?b>>4:b&15;}
  if(!ci)continue;
  const int ext=(bpp8&&(dc&(1u<<30)))?((i<2&&(c&0x2000))?i+2:i):-1;
  *colOut=ext>=0?*(const u16*)(GPU::VRAMFlat_ABGExtPal+ext*0x2000+((me>>12)*256+ci)*2):((const u16*)GPU::Palette)[bpp8?ci:((me>>12)*16+ci)];
  return i;}
 return -1;}
/* 2026-11-04 (Nathan: wide view must look right all the time): the black blocks of the battle-intro wipe (and other black 2D covers)
   are a BG layer in front of the 3D, so the 3D side strips kept showing the scene next to a black picture edge. True when the topmost
   opaque text-BG pixel in front of BG0 at the picture's edge pixel (x 0 / 255) of row y is black. */
static int edgeBgTop(int y,int side,int maxPrio,u16*colOut){return bgAt(side?255:0,y,maxPrio,colOut);}
static bool edgeBgBlack(int y,int side){
 const u32 dc=*(volatile u32*)PSPNative_GfxRegisters;if(!(dc&8))return false;const int p0=(int)(reg16(8)&3);if(!p0)return false;
 u16 col;return edgeBgTop(y,side,p0,&col)>=0&&(col&0x7FFF)==0;}
/* Extend each covered DS edge pixel outwards, including all four corners.
   Called once after FrameBegin, when the GPU has released the overlay. */
extern "C" int P3DS_NativeEdges(u32*tex,int fading){
 NativeEdges out={tex,false};
 if(!fading&&wideWeatherCfg())wideWeather(&out);
 const unsigned dc=reg32(0);
 const int priority=reg16(8)&3;
 if((dc&0x6000)||(priority&&(dc&0xe00))){
  const u16 bp=*(const u16*)GPU::Palette;
  auto expand=[](unsigned c){c&=31;return (c<<3)|(c>>2);};
  const u32 backdrop=(expand(bp)<<24)|(expand(bp>>5)<<16)|(expand(bp>>10)<<8)|255;
  auto cover=[&](int x,int y)->u32{
   if(!(winAt(x,y)&1))return backdrop;
   u16 col;
   if(priority&&bgAt(x,y,priority,&col)>=0&&!(col&0x7fff))return 255;
   return 0;
  };
  for(int side=0;side<2;side++){
   for(int y=-24;y<216;y++){
    u32 c=cover(side?255:0,y<0?0:y>=192?191:y);
    if(c)for(int x=0;x<72;x++)out.put((side?256:-72)+x,y,c);
   }
   for(int x=0;x<256;x++){
    u32 c=cover(x,side?191:0);
    if(c)for(int y=0;y<24;y++)out.put(x,(side?192:-24)+y,c);
   }
  }
 }
 return out.dirty;
}
/* battle_area (gpucomp.c) */
extern "C" {extern int P3DS_GcCapShown,P3DS_GcCapDx,P3DS_GcCapStripOk;extern unsigned P3DS_GcCapGen;extern u32 P3DS_GcCapStrip[64*192];void P3DS_GcCapCount(int);int P3DS_BaCamGrabNow(void);int P3DS_BaCamHolding(void);void P3DS_BaCamGrabCpu(const u32*,const u32*);int P3DS_GcCamGrabNative(void);void P3DS_GcCapCpuFrame(const u8*,const u8*);}
static u8 wnUnres[64*192];static u32 wnClean[64*192];static int wnCleanOk;static unsigned wnRestores;static void wideNative(){const u64 t0=svcGetSystemTick();
 const bool capW=P3DS_GcCapShown&&P3DS_GcCapStripOk;  /* battle_area: the centre shows the battle area picture on BG3, so the strips do too */
 const u8*R=(const u8*)PSPNative_GfxRegisters;const u32 dc=*(const u32*)R;const unsigned mode=dc&7;
 const u8*vram=GPU::VRAMFlat_ABG;const u16*pal=(const u16*)GPU::Palette;const u8*ext=GPU::VRAMFlat_ABGExtPal;
 struct L{int on,prio,bpp8,w,h,extSlot,clamp;unsigned charb,mapb,hofs,vofs;u8 per[64][2];u8 src[64][2];};static L Ly[4];int order[4],no=0;
 auto ent=[&](const L&l,unsigned tx,unsigned ty)->u16{tx&=l.w-1;ty&=l.h-1;const unsigned ma=(l.mapb+((tx>>5)+(ty>>5)*(l.w>>5))*0x800+((ty&31)*32+(tx&31))*2)&0x7FFFF;return *(const u16*)(vram+ma);};
 for(int i=0;i<4;i++){L&l=Ly[i];l.on=0;l.clamp=0;if(!(dc&(0x100u<<i)))continue;if(i==0&&(dc&8))continue;
  const bool text=i<2||mode==0||(i==2&&mode==1);if(!text||mode>5)continue;
  const u16 c=*(const u16*)(R+8+i*2);l.prio=c&3;l.bpp8=(c&0x80)!=0;l.w=(c>>14)&1?64:32;l.h=(c>>14)&2?64:32;
  l.charb=((c>>2)&15)*0x4000+((dc>>24)&7)*0x10000;l.mapb=((c>>8)&31)*0x800+((dc>>27)&7)*0x10000;
  l.hofs=*(const u16*)(R+0x10+i*4)&0x1FF;l.vofs=*(const u16*)(R+0x12+i*4)&0x1FF;
  /* run 73 shake hold: a layer whose horizontal scroll reverses direction (attack screen shake, ~2-8 px back and
     forth) keeps its last steady scroll in the strips, so they stay still instead of jittering; real scrolls
     (same direction twice) and changes > 24 px follow at once, and a value held 6 frames becomes the steady one. */
  {static unsigned st[4],last[4],hold[4];static int pd[4];int d=(int)((l.hofs-last[i])&0x1FF);if(d>=256)d-=512;
   if(!d){if(++hold[i]>=6)st[i]=l.hofs;}else{hold[i]=0;int dd=(int)((l.hofs-st[i])&0x1FF);if(dd>=256)dd-=512;
    if((d>0)==(pd[i]>0)||dd>24||dd<-24)st[i]=l.hofs;pd[i]=d;}
   last[i]=l.hofs;l.hofs=st[i];}
  l.extSlot=(l.bpp8&&(dc&(1u<<30)))?((i<2&&(c&0x2000))?i+2:i):-1;
  if(l.w==32){/* per visible tile row and side: the period (1, 2 or 4 tiles) of the map entries at that screen edge,
     0 = not periodic there (layer left out of that row's strip). The strip repeats those edge tiles. */
   const unsigned E0=l.hofs>>3,E1=(l.hofs+255)>>3;int any=0;
   for(unsigned r=0;r<25;r++){const unsigned ty=(l.vofs>>3)+r;
    for(int side=0;side<2;side++){int got=0;for(int pp=1;pp<=4&&!got;pp<<=1){bool ok=true;
      for(int k=0;k<pp&&ok;k++){if(side==0){if(ent(l,E0+k,ty)!=ent(l,E0+k+pp,ty))ok=false;}else{if(ent(l,E1-k,ty)!=ent(l,E1-k-pp,ty))ok=false;}}
      if(ok)got=pp;}
     l.per[r][side]=(u8)got;l.src[r][side]=(u8)r;any|=got;}}
   /* run 18 (wide_pokedex / wide_pc / wide_menu_screens on HGSS screens): their backgrounds are pictures, not repeating
      tiles, so no edge is periodic and the strips stayed black. Such a layer is kept in "clamp" mode: each row repeats
      the layer's outermost screen pixel (x 0 / 255), continuing the background's colours outwards. Menu screens only. */
   if(!any){if(!(P3DS_InWideKind>0&&!P3DS_InBattle)&&!(capW&&i==3))continue;l.clamp=3;for(int r=0;r<64;r++){l.per[r][0]=l.per[r][1]=1;l.src[r][0]=l.src[r][1]=(u8)r;}}}
  l.on=1;}
 for(int pr=0;pr<4;pr++)for(int i=0;i<4;i++)if(Ly[i].on&&Ly[i].prio==pr)order[no++]=i;
 /* run 73: only the back-most layer (the screen's background) continues into the strips; 32-wide front layers
    (panels, number rows, list boxes) touching the edge were repeated as rows of '0's / cut-off panels. 64-wide
    layers have real content there and stay. */
 {int k=0;for(int oi=0;oi<no;oi++){const L&l=Ly[order[oi]];if(oi==no-1||(l.w==64&&!P3DS_InBattle))order[k++]=order[oi];}no=k;} /* battle: a 64-wide front layer (trainer picture sliding in/out) showed its wrapped copies in the strips */
 {static int lk=-1;if(lk!=P3DS_InWideKind){lk=P3DS_InWideKind;PSPNativeMemLog("[WIDE] strips for screen kind %d: %d layer(s)%s, mode %u dispcnt %08x",lk,no,no&&Ly[order[no-1]].clamp?" (back layer clamped)":"",mode,(unsigned)dc);}}
 wnLay[no]++;
 /* the back-most layer (the screen's background) also fills rows where a panel touches the edge: those rows borrow
    the nearest row whose edge is periodic, so the background continues behind the panels instead of a black gap */
 if(no&&Ly[order[no-1]].w==32){L&b=Ly[order[no-1]];for(int side=0;side<2;side++)for(int r=0;r<25;r++)if(!b.per[r][side]){
   for(int d=1;d<25;d++){int a=r-d,c2=r+d;if(a>=0&&b.per[a][side]&&b.src[a][side]==a){b.per[r][side]=b.per[a][side];b.src[r][side]=(u8)a;break;}
    if(c2<25&&b.per[c2][side]&&b.src[c2][side]==c2){b.per[r][side]=b.per[c2][side];b.src[r][side]=(u8)c2;break;}}}}
 /* run 18: a side of the back layer with no periodic row at all (HGSS menu screens: a panel runs off that edge) is clamped
    like a non-periodic layer above, menu screens only */
 if(no&&Ly[order[no-1]].w==32&&P3DS_InWideKind>0&&!P3DS_InBattle){L&b=Ly[order[no-1]];for(int side=0;side<2;side++){bool any=false;for(int r=0;r<25;r++)any|=b.per[r][side]!=0;
  if(!any){b.clamp|=1<<side;for(int r=0;r<25;r++){b.per[r][side]=1;b.src[r][side]=(u8)r;}}}}
 /* skip the redraw when nothing the strips use changed: registers, palette, the edge map entries and their tiles */
 {u32 h=2166136261u;auto H=[&](u32 v){h=(h^v)*16777619u;};H(dc);for(unsigned k=0x40;k<0x4C;k+=2)H(reg16(k));if(P3DS_InBattle)for(int y=0;y<192;y++)for(int sd=0;sd<2;sd++){u16 ec=0;const int tl=edgeBgTop(y,sd,4,&ec);H((u32)(tl+1)|((u32)ec<<8));} /* the black front-layer rows above */for(int k=0;k<0x20;k+=4)H(*(const u32*)(R+8+k));H(*(const u32*)(R+0x50));H(*(const u32*)(R+0x54));H(capW?P3DS_GcCapGen+1:0);
  {const u32*pp32=(const u32*)pal;for(int k=0;k<128;k++)H(pp32[k]);}
  for(int oi=0;oi<no;oi++){const L&l=Ly[order[oi]];if(l.extSlot>=0){const u32*e=(const u32*)(ext+l.extSlot*0x2000);for(int k=0;k<2048;k++)H(e[k]);}
   const unsigned E0=l.hofs>>3,E1=(l.hofs+255)>>3;
   for(unsigned r=0;r<25;r++)for(int side=0;side<2;side++){int pp=l.w==32?l.per[r][side]:5;if(!pp)continue;H(pp|(l.w==32?l.src[r][side]<<8:0));
    const unsigned ty=(l.vofs>>3)+(l.w==32?l.src[r][side]:r);
    for(int k=0;k<pp;k++){unsigned mc=l.w==32?(side?E1-k:E0+k):(side?E1+1+k:E0-1-k);u16 me=ent(l,mc,ty);H(me);
     const u32*t=(const u32*)(vram+((l.charb+(me&0x3FF)*(l.bpp8?64:32))&0x7FFFF));for(int q=0;q<(l.bpp8?16:8);q++)H(t[q]);}}}
  /* 2026-11-04 (solid-30 fps thread): same inputs but the HP-box overlay drew over last frame's strips: put back the copy kept
     from the draw that had this hash (what a redraw would give) instead of redrawing (~3 ms a frame in wide battles) */
  static u32 lastH;static unsigned skips;if(h==lastH&&wnOverlayDirty&&wnCleanOk){memcpy(P3DS_WideFillBuf,wnClean,sizeof wnClean);wnRestores++;wnOverlayDirty=0;}
  if(h==lastH&&!wnOverlayDirty){skips++;wnUs+=(unsigned)((svcGetSystemTick()-t0)/CPU_TICKS_PER_USEC);if(++wnN==600){PSPNativeMemLog("[WIDE] wide_menus avg %u us/frame (%u of 600 reused, %u of them restored under the HP boxes)",wnUs/600,skips,wnRestores);wnUs=wnN=skips=wnRestores=0;}return;}lastH=h;wnCleanOk=0;}
 static u32 lutBg[256];for(int k=0;k<256;k++){u16 cc=pal[k];u32 r=cc&31,g=(cc>>5)&31,b=(cc>>10)&31;lutBg[k]=(((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((b<<3)|(b>>2))<<8)|0xFF;}
 const u32 bd=lutBg[0];
 /* BLDCNT brighten / darken (effect 2/3, BLDY) on the 1st-target layers / backdrop, like the centre. A fade that targets
    BG0 is applied to the whole strip by gpuscale strips() instead (wide_fadefix), so it is not done twice. */
 const u16 bc=*(const u16*)(R+0x50);unsigned bY=*(const u16*)(R+0x54)&31;if(bY>16)bY=16;const int bEff=(!(bc&1)&&((bc>>6)&3)>=2&&bY)?(int)((bc>>6)&3):0;
 memset(wnPlat,0,sizeof wnPlat);
 for(int y=0;y<192;y++)for(int side=0;side<2;side++){u32*o=P3DS_WideFillBuf+y*64+side*32;u32 done=0;const int x0=side?256:-32;u8 lay[32];wnCapL[side][y]=0;wnCapM[side][y]=0;
  const unsigned wmE=winEdge(y,side);
  /* 2026-11-04: a black front layer at the picture's edge (battle intro band, black frames) continues into the strip row, like
     the field strips (edgeBgBlack); only the back-most layer is drawn into the strips otherwise */
  if(P3DS_InBattle&&no){u16 ec;const int tl=edgeBgTop(y,side,4,&ec);if(tl>=0&&tl!=order[no-1]&&(ec&0x7FFF)==0){for(int xi=0;xi<32;xi++){o[xi]=0x000000FFu;wnUnres[y*64+side*32+xi]=0;}continue;}}
  for(int oi=0;oi<no&&done!=0xFFFFFFFFu;oi++){const L&l=Ly[order[oi]];if(!((wmE>>order[oi])&1))continue;
   if(capW&&order[oi]==3){const u32*cs=P3DS_GcCapStrip+y*64+side*32;for(int xi=0;xi<32;xi++)if(!(done&(1u<<xi))){o[xi]=cs[xi];done|=1u<<xi;lay[xi]=3;}continue;}
   const unsigned py=(unsigned)(y+l.vofs)&(l.h*8-1);const unsigned wm=l.w*8-1;
   int pp=0;const int E0=(int)(l.hofs>>3),E1=(int)((l.hofs+255)>>3);
   unsigned pyU=py;if(l.w==32){const unsigned r=((unsigned)(y+(l.vofs&7)))>>3;pp=r<25?l.per[r][side]:0;if(!pp)continue;pyU=((((l.vofs>>3)+l.src[r][side])*8)+(py&7))&(l.h*8-1);}
   u16 me=0;const u8*trow=0;int hf=0;int lastT=0x7FFFFFFF;
   for(int xi=0;xi<32;xi++){if(done&(1u<<xi))continue;const int lx=((l.clamp>>side)&1)?(side?255:0)+(int)l.hofs:x0+xi+(int)l.hofs;const int t=lx>>3;
    if(t!=lastT){lastT=t;unsigned mc;
     if(!pp||((l.clamp>>side)&1))mc=(unsigned)t;else if(side==0){int d=(t-E0)%pp;if(d<0)d+=pp;mc=(unsigned)(E0+d);}else{const int b0=E1-pp+1;int d=(t-b0)%pp;if(d<0)d+=pp;mc=(unsigned)(b0+d);}
     me=ent(l,mc,pyU>>3);unsigned fy=pyU&7;if(me&0x800)fy=7-fy;hf=(me&0x400)!=0;
     trow=vram+((l.charb+(me&0x3FF)*(l.bpp8?64:32)+fy*(l.bpp8?8:4))&0x7FFFF);}
    unsigned fx=(unsigned)lx&7;if(hf)fx=7-fx;unsigned ci;if(l.bpp8)ci=trow[fx];else{u8 b=trow[fx>>1];ci=(fx&1)?b>>4:b&15;}
    (void)wm;if(!ci)continue;
    if(l.bpp8&&(me&0x3FF)>=608&&ci>=0x71&&ci<=0x7F&&(side?xi>=24:xi<8)&&order[oi]==3)wnPlat[side][y]=1;
    if(l.extSlot>=0){u16 cc=*(const u16*)(ext+l.extSlot*0x2000+((me>>12)*256+ci)*2);u32 r=cc&31,g=(cc>>5)&31,b=(cc>>10)&31;o[xi]=(((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((b<<3)|(b>>2))<<8)|0xFF;}
    else o[xi]=lutBg[l.bpp8?ci:((me>>12)*16+ci)];
    done|=1u<<xi;lay[xi]=(u8)order[oi];}}
  for(int xi=0;xi<32;xi++){wnUnres[y*64+side*32+xi]=!(done&(1u<<xi));if(!(done&(1u<<xi))){o[xi]=bd;lay[xi]=5;}}
  if(capW){int lo=1;u32 m=0;for(int xi=0;xi<32;xi++){if(lay[xi]!=3){if(side?xi>=24:xi<8)lo=0;}else m|=1u<<xi;}wnCapL[side][y]=(u8)lo;wnCapM[side][y]=m;}
  if(bEff){for(int xi=0;xi<32;xi++)if(bc&(1u<<lay[xi])){u32 c=o[xi];unsigned r=c>>24,g=(c>>16)&255,b=(c>>8)&255;
    if(bEff==2){r+=(255-r)*bY/16;g+=(255-g)*bY/16;b+=(255-b)*bY/16;}else{r-=r*bY/16;g-=g*bY/16;b-=b*bY/16;}o[xi]=(r<<24)|(g<<16)|(b<<8)|0xFF;}}}
 if(P3DS_InBattle){if(no&&!capW)battleGround(order[no-1]);battleEdges();}
 memcpy(wnClean,P3DS_WideFillBuf,sizeof wnClean);wnCleanOk=1;
 wnUs+=(unsigned)((svcGetSystemTick()-t0)/CPU_TICKS_PER_USEC);if(++wnN==600){PSPNativeMemLog("[WIDE] wide_menus avg %u us/frame | layers in strips 0:%u 1:%u 2:%u 3:%u 4:%u",wnUs/600,wnLay[0],wnLay[1],wnLay[2],wnLay[3],wnLay[4]);wnUs=wnN=0;memset(wnLay,0,sizeof wnLay);}
}
/* 2026-12-22: the game's battle art (BG3) stops at DS line 160, behind the text box. Beside the box nothing covered the lines below,
   so both sides (and the band under the picture in Native wide) were black. Carry the last ground lines down in one flat colour, the
   same on both sides. Only while another layer (the text box) covers the end of the picture: with no box the centre is black there too. */
/* 2026-12-22: the shiny flash (drawShinyFlash) only whitened the 256 px picture; its sides stayed dark, so the flash was a box. */
static void shinySides(u64 now){
 if(!shinyAt||!P3DS_InBattle)return;const unsigned ms=(unsigned)((now-shinyAt)/CPU_TICKS_PER_MSEC);if(ms>900)return;
 const unsigned a=shinyPulse(ms);if(!a)return;
 auto white=[a](u32 c){u32 o=255;for(int k=8;k<32;k+=8)o|=((((c>>k)&255)*(16-a)+255*a)>>4)<<k;return o;};
 for(int i=0;i<2*192;i++)P3DS_BattleEdge[0][i]=white(P3DS_BattleEdge[0][i]);
 for(int i=0;i<64*192;i++)P3DS_WideFillBuf[i]=white(P3DS_WideFillBuf[i]);
 wnOverlayDirty=1; /* the next frame starts from the kept copy again */
 P3DS_WnCapOn=0; /* battle_area margins: the flash whitens the strips and their margins (gpuscale.c), not the picture */
}
static void wnCapExport(){
 /* Battle layout NATIVE: the plates reach past the strips and are drawn over the margins (plateDraw), so a plate in the strip's outer
    columns no longer stops the margin from showing the place behind it */
 const int plates=P3DS_InBattle&&wbExtraLast==72;
 for(int side=0;side<2;side++)for(int y=0;y<192;y++){const u32*a=P3DS_WideFillBuf+y*64+side*32,*c=wnClean+y*64+side*32;int lo=1,full=1;
  u32 same=0;for(int xi=0;xi<32;xi++){if(a[xi]!=c[xi]){full=0;if(side?xi>=24:xi<8)lo=0;}else same|=1u<<xi;}(void)full;
  if(plates)lo=1;
  P3DS_WnCapRow[side][y]=(u8)(wnCleanOk&&wnCapL[side][y]&&lo);P3DS_WnCapMask[side][y]=wnCleanOk?wnCapM[side][y]&same:0u;}
 P3DS_WnCapOn=1;
}
/* The colour the Native wide margins continue on the corners without an HP box. The game paints the platforms into BG3 (tiles 608 and up,
   256-colour index 0x71-0x7F, as gpucomp.c knows them): rows where one reaches the end of the strip take the nearest row without. */
static void battleEdges(){
 for(int side=0;side<2;side++){
  for(int y=0;y<192;y++){const u32*p=P3DS_WideFillBuf+y*64+(side?48:0);unsigned r=0,g=0,b=0;for(int x=0;x<16;x++){r+=p[x]>>24;g+=(p[x]>>16)&255;b+=(p[x]>>8)&255;}
   wnEdge[side][y]=((r/16)<<24)|((g/16)<<16)|((b/16)<<8)|255u;}
  for(int y=0;y<192;y++)if(wnPlat[side][y])for(int d=1;d<192;d++){const int up=y-d,dn=y+d;
   if(dn<192&&!wnPlat[side][dn]){wnEdge[side][y]=wnEdge[side][dn];break;}if(up>=0&&!wnPlat[side][up]){wnEdge[side][y]=wnEdge[side][up];break;}}}
}
static void battleGround(int art){
 int y0=192;while(y0>0){bool open=true;for(int x=0;x<64&&open;x++)open=wnUnres[(y0-1)*64+x]!=0;if(!open)break;y0--;}
 if(y0<144||y0>=192)return;
 for(int side=0;side<2;side++){u16 c;const int l=edgeBgTop(176,side,4,&c);if(l<0||l==art)return;}
 unsigned r=0,g=0,b=0;const u32*src=P3DS_WideFillBuf+(y0-4)*64;
 for(int i=0;i<4*64;i++){r+=src[i]>>24;g+=(src[i]>>16)&255;b+=(src[i]>>8)&255;}
 const u32 c=((r/256)<<24)|((g/256)<<16)|((b/256)<<8)|255u;
 for(int i=y0*64;i<192*64;i++)P3DS_WideFillBuf[i]=c;
}
/* run 57 stereo_strength (menu "3D STRENGTH"): 0 = 1x (original, 6 DS px per eye at full slider), 1 = 1.5x, 2 = 2x.
   Scales the per-vertex parallax of the whole 3D world (overworld billboards/NPCs are 3D, so they follow) and the
   stereo_2d battle BG offsets. Zero cost (one multiply per frame). */
static int stereoStr=-1;
/* run 61 stereo_2d: 1 = run-55 battle BG depth (prio 3 = 2x shift, prio 2 = 1.5x: up to 12 DS px between the eyes at
   full slider, far more than the battle Pokemon's own 3D disparity -> the Pokemon looked doubled against its
   background/platform); 2 (default) = gentle (prio 3 = 0.5x, prio 2 = 0.25x); 0 = flat 2D. */
extern "C" int P3DS_BattleDepthLock(void);
static int stereo2dV=-1;static int stereo2dCfg(){if(stereo2dV<0){stereo2dV=P3DS_CfgInt("stereo_2d",3);if(stereo2dV<0||stereo2dV>4)stereo2dV=3;PSPNativeMemLog("[STEREO] stereo_2d=%d (0 flat, 1 strong/run55, 2 gentle, 3 gentle+lock, 4 foe deeper)",stereo2dV);}return stereo2dV;}
/* run 61 gpu_compose_stereo=1 (default; only with gpu_compose=2): with the 3D slider up, overworld frames that are
   GPU-eligible are composed on the GPU for BOTH eyes (left with the left 3D layer, right with the right one; 2D layers
   identical, as on the CPU path in the field). Before, stereo always took the CPU path (~17 ms -> 25 fps). */
extern "C" int P3DS_BattleDepthLock(void){return P3DS_InBattle&&stereo2dCfg()>=3;}
/* 2026-11-18 issue #484 stereo_2d=4 FOE DEEPER (menu BATTLE 3D DEPTH, default stays 3): like GENTLE+LOCK, plus the foe's side
   sits further into the screen and yours nearer. Extra right-eye shift in DS px (left eye stays 0, as the lock): 3D quads get
   +e on the foe's side (screen x right of centre) and -e on yours, sliding smoothly in between (lunges, intro slide-ins); the
   back BG (priority 3) rows above kBattleSplitY (sky + foe's platform) get +e and the rows below (your platform) -e, so each Pokemon stays
   on its platform. e = (sd+1)/3: 2 px at full slider (foe 5 px, yours 1 px; GENTLE+LOCK has both at 3). */
extern "C" int P3DS_BattleSideExtra(int sd){return (P3DS_InBattle&&stereo2dCfg()==4&&sd>0)?(sd+1)/3:0;}
/* #589: FOE DEEPER as a ground plane, anchored on the HGSS battle layout (pret/pokeheartgold): after the intro the game bakes both
   platforms into BG3 (BattleSystem_SetBackground), so backdrop + platforms are ONE layer and only a per-row depth can separate them.
   Pokepic centres (ov07_022377F4 minus the 256 px slide-in): foe (176,50) -> feet ~y90-100, yours (80,112) -> feet ~y150-160;
   platform OBJ centres (ov12_0226E100): foe (176,88), yours (80,136).
   Total right-eye depth at the default strength (sd 6, full slider; scales with sd), + = into the screen:
     backdrop y<=48: 8 | foe's feet y~96: 5 | your feet y~160: 1 | bottom: 0.  HUD/text BGs and OBJ (HP boxes) stay at 0.
   So the backdrop sits 3 px behind the foe, the foe is 4 px deeper than yours (the #484 ask), and each Pokemon takes the depth of
   the row its feet are on (g3soft parSideOf): it stands ON its platform while the ground behind its body is deeper (#589 1-3).
   Returned as the extra over the GENTLE+LOCK base (sd+1)/2, per 8 px row block so CPU per-line and GPU per-tile-row BGs match. */
extern "C" int P3DS_BattleRowExtra(int y,int sd){if(!(P3DS_InBattle&&stereo2dCfg()==4&&sd>0))return 0;
 static const float ky[5]={0,48,96,160,192},kp[5]={8,8,5,1,0};
 float yc=(float)((y&~7)+4);if(yc<0)yc=0;if(yc>192)yc=192;int k=0;while(k<3&&yc>ky[k+1])k++;
 const float p=kp[k]+(kp[k+1]-kp[k])*(yc-ky[k])/(ky[k+1]-ky[k]);
 return (int)lrintf(p*(float)sd*(1.0f/6.0f))-(sd+1)/2;}
extern "C" {extern int P3DS_GcRowSd;extern int P3DS_GcRowOn[4];}
static int gcStNfV=-1;static int gcStNfCfg(){if(gcStNfV<0){gcStNfV=P3DS_CfgInt("gpu_compose_stereo_nf",1)!=0;PSPNativeMemLog("[GPUC] gpu_compose_stereo_nf=%d (battles/menus with the 3D slider on: GPU-compose both eyes; 0 = CPU, ~14-22 ms)",gcStNfV);}return gcStNfV;}
static int gcStereoV=-1;static int gcStereoCfg(){if(gcStereoV<0){gcStereoV=P3DS_CfgInt("gpu_compose_stereo",1)!=0;PSPNativeMemLog("[GPUC] gpu_compose_stereo=%d",gcStereoV);}return gcStereoV;}
/* run 76 dw_depth (Video tab, default 2 = moderate): in the Distortion World the 3D separation ramps up over ~1.5 s
   on entry (and back on exit): 0 off, 1 = x1.25, 2 = x1.5, 3 = x2. Only the stereo strength changes. */
extern "C" int P3DS_CurMap,P3DS_InField;static inline bool p3dsInDW(){return P3DS_InField&&P3DS_CurMap>=573&&P3DS_CurMap<=583;}
/* run 77 dw_roll=1 (default 0): on a Distortion World map change (new gravity plane) a ~400 ms damped tilt (row shear of
   the DS picture, both eyes) plus a small depth pulse. Off = no work at all. */
static u64 dwRollT;static int dwRollMap=-1,dwRollDir=1;
static float dwRollEnv(){if(!P3DS_CfgInt("dw_roll",0))return 0.0f;const int m=(P3DS_InField&&P3DS_CurMap>=573&&P3DS_CurMap<=583)?P3DS_CurMap:-1;
 if(m!=dwRollMap){if(m>=0&&dwRollMap>=0){dwRollT=svcGetSystemTick();dwRollDir=m>dwRollMap?1:-1;PSPNativeMemLog("[DW] camera roll %d -> %d",dwRollMap,m);}dwRollMap=m;}
 if(!dwRollT)return 0.0f;const float ms=(float)((svcGetSystemTick()-dwRollT)/CPU_TICKS_PER_MSEC);if(ms>400.0f){dwRollT=0;return 0.0f;}
 return expf(-ms/140.0f)*cosf(ms*(6.2831853f/400.0f));}
static void drawDwRoll(u32*img){const float e=dwRollEnv();if(e>-0.01f&&e<0.01f)return;topTouch();const float k=0.07f*e*dwRollDir;u32 row[256];
 for(int y=0;y<192;y++){const int sh=(int)(k*(y-96));if(!sh)continue;u32*r=img+y*256;memcpy(row,r,sizeof row);for(int x=0;x<256;x++){int sx=x-sh;sx=sx<0?0:sx>255?255:sx;r[x]=row[sx];}}}
static float P3DS_DwDepth(){static float f=1.0f;static u32 lastF=~0u;if(lastF==frames)return f;lastF=frames;
 static const float mul[4]={1.0f,1.25f,1.5f,2.0f};int c=P3DS_CfgInt("dw_depth",2);if(c<0||c>3)c=2;const float t=p3dsInDW()?mul[c]:1.0f;
 const float st=(mul[3]-1.0f)/45.0f;if(f<t)f=f+st>t?t:f+st;else if(f>t)f=f-st<t?t:f-st;{const float e=dwRollEnv();if(e>0.0f)return f*(1.0f+0.3f*e);}return f;}
static int stereoShiftF(int mode){ if(!mode)return 0; if(stereoStr<0){stereoStr=P3DS_CfgInt("stereo_strength",0);if(stereoStr<0||stereoStr>2)stereoStr=0;PSPNativeMemLog("[STEREO] stereo_strength=%d",stereoStr);}
 float s=p3dsSlider()*P3DS_DwDepth(); return (int)(s*6.0f*(stereoStr==2?2.0f:stereoStr==1?1.5f:1.0f)+0.5f); }
extern "C" u32 *P3DS_G3RightEye(void);
extern "C" unsigned long long P3DS_TickNow(void){return svcGetSystemTick();}
extern "C" {
 int P3DS_NativeWide;
 extern int G3G_NativeEyes, G3G_FieldHold;
}
static int nativeWideCfg(){
 static bool loaded;
 if(!loaded){loaded=true;const int v=P3DS_CfgInt("native_wide",0);
  P3DS_NativeWide=v==2?2:v!=0;
  PSPNativeMemLog("[NATIVE] native_wide=%d",P3DS_NativeWide);}
 return P3DS_NativeWide;
}
/* Battle layout (2026-12-24, row 108, key battle_boxes: 0 DS default, 1 NATIVE). Nathan: "the 'what should gyarados do' thing could be
   tucked more to the bottom", then "make them back to normal size and move them out to our new bounds just like if the real devs had
   this hardware". NATIVE, read when a battle starts, with Native wide ALL (the fixed 1x top):
   - the battle's whole 256x192 is placed 24 rows lower on the 400x240 screen (gpuscale.c gOy), so the message box sits on the bottom
     edge and the 48 rows above show the place (or the margin colour). Everything in the battle moves together (Pokemon, effects,
     balls, trainers, plates, frames the CPU draws), so the box still covers the flat bottom of your Pokemon's back sprite (464 of the
     game's 478 back sprites end in a straight cut there) and aimed effects still meet their targets. The box keeps its size: it
     touches the screen's edge, a shorter one would only leave a sliver of the place under it.
   - the HP plates keep the game's size and move 72 px outwards (P3DS_WideBoxExtra, hook 0100), so their open end meets the 400 px
     screen's edge as it meets the 256 px one on a DS; the slide in and out and the damage shake follow (they are relative to the
     plate's place). Their part past the 3D side strips is drawn by WC_ComposeObjOuter (wideBoxOverlay, gpuscale.c plateDraw).
   - the two Pokemon stay where the game puts them: the move effects aim at those points.
   P3DS_BattleOy: 24 while the battle's own screen is up (not its child screens such as naming or the Pokedex entry, not the settings);
   P3DS_BattleOyCfg: what the next battle will use (battlearea.c builds the camera picture and aims it before the battle starts). */
extern "C" {int P3DS_BattleOvlTop;} /* ss3ds_glue.c: the newest overlay manager is the battle's */
static int battleBoxV=-1;static int battleBoxCfg(){if(battleBoxV<0){battleBoxV=P3DS_CfgInt("battle_boxes",0)!=0;PSPNativeMemLog("[BATTLE] battle_boxes=%d (1 = Battle layout NATIVE: battle 24 rows lower in Native wide ALL, HP plates at the screen edges)",battleBoxV);}return battleBoxV;}
static int bbLatch=-1;static int bbLastIn;
static int bbNow(){
 if(P3DS_InBattle&&!bbLastIn){bbLatch=battleBoxCfg();PSPNativeMemLog("[BATTLE] layout this battle: %s%s",bbLatch?"NATIVE":"DS",bbLatch&&!(nativeWideCfg()==2&&wideCfg>0&&P3DS_ScaleMode()==1)?" (Native wide ALL is off: DS layout)":"");}
 bbLastIn=P3DS_InBattle;return P3DS_InBattle?(bbLatch>0):battleBoxCfg();}
static int nativeAllNow(){return nativeWideCfg()==2&&wideCfg>0&&P3DS_ScaleMode()==1;}
extern "C" int P3DS_BattleOyCfg(void){return battleBoxCfg()&&nativeAllNow()?24:0;}
/* hook 0346 (battle_hp_bar.c, party_gauge.c, g2d_culling.c): how many rows the foe side stands higher in the battle with Battle
   layout NATIVE (Nathan: "in a single battle there is no reason it cant be in the real corner no ?"). 24 cancel the battle's own
   24 rows down; the rest puts each in the 240-row screen's top left corner. The game's sprite renderer skips a sprite group lying
   wholly outside the DS picture (g2d_culling.c sub_02025C98), so the hook also lets the top screen's test reach 48 rows above it
   (P3DS_BattleCullUp) while this layout is on; the part above is drawn by WC_ComposeObjOuter's band (DS rows -48..-1).
   kind 0 singles plate: 67 (its rows, about 23..59 on a DS, become -44..-8: about 4 rows from the screen's top edge);
   kind 1 doubles plates: 48 (the upper plate keeps the DS's own 3-row gap, the lower one the same distance below it);
   kind 2 party arrow/balls, singles row: 67, beside the plate; kind 3 doubles rows: 48.
   Without the culling part (its hook part failed, so P3DS_BattleCullUp was never asked) the lifts stay where nothing is skipped:
   48, 32, 48, 14. */
static int cullHookSeen;
extern "C" int P3DS_BattleCullUp(void){cullHookSeen=1;return P3DS_InBattle&&bbNow()&&nativeAllNow()?48:0;}
extern "C" int P3DS_BattleFoeLift(int kind){
 static const int kLift[4]={67,48,67,48},kSafe[4]={48,32,48,14};
 const int on=(P3DS_InBattle?bbNow():battleBoxCfg())&&nativeAllNow();const int u=on&&kind>=0&&kind<4?(cullHookSeen?kLift:kSafe)[kind]:0;
 static int lu[4]={-1,-1,-1,-1};if(kind>=0&&kind<4&&u!=lu[kind]){lu[kind]=u;PSPNativeMemLog("[BATTLE] foe side %s lifted %d rows (hook 0346%s)",kind==0?"plate":kind==1?"doubles plates":kind==2?"party balls":"doubles party balls",u,cullHookSeen?"":", culling part missing: safe heights");}
 return u;}
extern "C" int P3DS_BattleOy(void){
 const int s=bbNow();if(!P3DS_InBattle||!s||!P3DS_BattleOvlTop||P3DS_MenuOpen)return 0;
 return nativeAllNow()?24:0;}
static int bottom1xV=-1;
static int bottom1xCfg(){
 if(bottom1xV<0){
  bottom1xV=P3DS_CfgInt("bottom_1x",0)==1;
  PSPNativeMemLog("[NATIVE] bottom_1x=%d",bottom1xV);
 }
 return bottom1xV;
}
// Bit 0 selects the fixed 1x top. Bit 1 selects the centred DS touch
// surface. Port panels already render their controls at 320x240.
static int nativeScreenMask(int topMode,int wide,int scale,int field,int bottom1x,int panel){
 const int top=topMode==2&&wide>0&&scale==1&&!field;
 const int bottom=bottom1x&&scale!=0&&!panel;
 return top|(bottom<<1);
}
extern "C" { int P3DS_InField; int P3DS_WideCull; extern int G3G_Wide,G3G_StripValid; extern u32 G3G_Strip[2][64*192]; extern const u32 *P3DS_WideStrip[2]; }
extern "C" unsigned long long P3DS_SpkRomTicks,P3DS_SpkTexTicks,P3DS_SpkGetTexTicks;extern "C" unsigned P3DS_SpkRomBlocks,P3DS_SpkTexN;
/* per-vertex parallax amount for g3soft at frame start (DS px per eye); 0 = mono */
extern "C" int P3DS_StereoShiftNow(void){return ((reg16(0x304)&0x8000)&&(reg16(0x304)&2))?stereoShiftF(P3DS_ScaleMode()):0;}
static int stereoShift(int mode){ if(!mode)return 0; float s=p3dsSlider(); return (int)(s*4.0f+0.5f); }
/* run 38: mode-0 leftovers. After GPU-scaled modes (1/2): (a) gfxSet3D stayed on (gpuscale enabled it for stereo) and
   mode 0 never writes the RIGHT-eye framebuffer, so one eye kept showing the old scaled frame (= "eyes at two sizes"
   and "old larger frame behind the 1:1 image"); (b) citro3d's last queued transfer + swap could still land after the
   switch. Now on entering mode 0: wait for the citro3d queue, force 3D off, clear every top (L+R) and bottom buffer
   (both double-buffer halves); and in mode 0 the border around the 256x192 image is cleared every frame
   (mode0_border=1, default; cost ~0.1 ms). */
extern "C" void P3DS_GpuQuiesce(void);
static int mode0Border=-1;
static void clearBorder(u8 *fb, unsigned fbw){unsigned ox=(fbw-256)/2,oy=(240-192)/2;
 memset(fb,0,ox*240*3);memset(fb+(ox+256)*240*3,0,(fbw-ox-256)*240*3);
 for(unsigned x=ox;x<ox+256;x++){u8*c=fb+x*240*3;memset(c,0,oy*3);memset(c+(oy+192)*3,0,(240-oy-192)*3);}}
static void clearAllFbs(){for(int k=0;k<2;k++){
  u8*t=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL);memset(t,0,400*240*3);
  u8*r=gfxGetFramebuffer(GFX_TOP,GFX_RIGHT,NULL,NULL);if(r&&r!=t)memset(r,0,400*240*3);
  u8*b=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL);memset(b,0,320*240*3);
  gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();}}
static void present(gfxScreen_t scr, unsigned fbw, const u32 *src, int mode) {
 static int lastMode[2] = {-1, -1}, clearLeft[2]; int i = scr == GFX_TOP ? 0 : 1;
 int key = P3DS_ScaleMode() * 4 + mode; /* clear both fbs when the GPU-scaled mode is left too */
 if (lastMode[i] != key) { if (i == 0) { P3DS_GpuQuiesce(); clearAllFbs(); } lastMode[i] = key; clearLeft[i] = 2; }
 if (mode0Border < 0) { mode0Border = 1; FILE *f = fopen("sdmc:/3ds/soulsilver3ds/config.txt", "r"); char l[64]; int x; if (f) { while (fgets(l, sizeof l, f)) if (sscanf(l, "mode0_border=%d", &x) == 1) mode0Border = x != 0; fclose(f); } PSPNativeMemLog("[3DS] mode0_border=%d", mode0Border); }
 u8 *fb = gfxGetFramebuffer(scr, GFX_LEFT, NULL, NULL);
 if (clearLeft[i]) { clearLeft[i]--; memset(fb, 0, fbw * 240 * 3); }
 else if (mode == 0 && mode0Border) clearBorder(fb, fbw);
 if (mode == 0) blit(fb, fbw, src);
 else if (mode == 2 && scr == GFX_TOP) blitScaled(fb, fbw, src, 400, 240);
 else blitScaled(fb, fbw, src, 320, 240);
}
extern "C" int PSPNativeRenderInit(){
 if(initialized)return 0;frames=0;BLINV;topCache.valid=false;previousPower=~0u;grace=0;engineA.Reset();engineB.Reset();
 initialized=true;return 0;
}
/* ---- run 55 settings menu: L+R+Y (menu_combo=1, default; 0 = off). Pauses the game (the game thread waits here
   inside Present), draws a native-size box over the last top-screen picture, D-pad/circle pad up/down = item,
   left/right/A = change, B / START / L+R+Y = close. Changes apply on close and are written to config.txt. ---- */
extern "C" { void P3DS_SetScaleMode(int); void P3DS_SetCstickMode(int); int P3DS_CstickMode(void); void P3DS_CfgWrite(const char*,int);
 int P3DS_CfgInt(const char*,int); void P3DS_SetLogLevel(int); int P3DS_LogLevel(void); extern int P3DS_CtlZr,P3DS_CtlZl,P3DS_CtlCp; volatile int P3DS_MenuOpen; }
static int menuCfg(){static int v=-1;if(v<0){v=P3DS_CfgInt("menu_combo",1)!=0;PSPNativeMemLog("[MENU] menu_combo=%d",v);}return v;}
static void menuBox(u32*img,int x0,int y0,int x1,int y1,u32 fill,u32 edge){for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){if(x<0||x>255||y<0||y>191)continue;bool e=y<y0+2||y>=y1-2||x<x0+2||x>=x1-2;img[y*256+x]=e?edge:fill;}}
/* run 57: table-driven, scrolling (10 rows visible). Values are indexes into lab[]. */
extern "C" { int P3DS_GpuSwizzle(void); void P3DS_SetGpuSwizzle(int); int G3G_FastConv(void); void G3G_SetFastConv(int); int P3DS_CamZoom(void); void P3DS_SetCamZoom(int); int P3DS_FollowerCfg(void); void P3DS_SetFollowerCfg(int); }
/* run 61 menu_audio=1 (default): the music/sound driver keeps running while the menu is open (the game is still
   paused: only PSPNativeSoundAdvance, the same pump the game frame calls, with the real elapsed time). 0 = frozen. */
static int menuAudioV=-1;static int menuAudioCfg(){if(menuAudioV<0){menuAudioV=P3DS_CfgInt("menu_audio",1)!=0;PSPNativeMemLog("[MENU] menu_audio=%d",menuAudioV);}return menuAudioV;}
extern "C" void PSPNativeSoundAdvance(unsigned elapsedMicroseconds);
extern "C" { int P3DS_WideHazeCfg(void); void P3DS_SetWideHazeCfg(int); }
/* run 64 fast_text=0 (default off) / 2..4: characters per frame for the game's text printer (text.c; stops at
   every wait/prompt so nothing is skipped). Gameplay tab of the settings app. */
/* run 64 reusable_tms=1 (default on when the key is absent): 1 = teaching a TM does not use it up (party_menu callbacks.c TeachMove). */
static int reuseTmV=-1;extern "C" int P3DS_ReusableTMsCfg(void){if(reuseTmV<0){reuseTmV=P3DS_CfgInt("reusable_tms",0)!=0;PSPNativeMemLog("[ITEM] reusable_tms=%d",reuseTmV);}return reuseTmV;}
/* run 64 Cheats tab: cheat_no_encounters=0 (default off): walking in grass / caves / surfing never starts a random
   wild battle (overlay006 wild_encounters.c returns "no encounter" before rolling). Nothing is written to the save. */
extern "C" void P3DS_Use(const char*);static int noEncV=-1;extern "C" int P3DS_CheatNoEncCfg(void){if(noEncV<0){noEncV=P3DS_CfgInt("cheat_no_encounters",0)!=0;PSPNativeMemLog("[CHEAT] cheat_no_encounters=%d",noEncV);}return noEncV;}
static int repPV=-1;static int repelPrompt(void){if(repPV<0){repPV=P3DS_CfgInt("repel_prompt",0)!=0;PSPNativeMemLog("[REPEL] repel_prompt=%d",repPV);}return repPV;}
/* called by the game (patch 0040) each time the "use another Repel?" question would be asked: one [REPEL] line per event */
extern "C" int P3DS_RepelPromptCfg(void){const int v=repelPrompt();PSPNativeMemLog("[REPEL] repel check: prompt %s",v?"asked":"skipped (repel_prompt=0)");return v;}
/* ss3ds gameplay toggles read by the game source (pspoke patch 0040, patches/soulsilver/gameplay.patch). hm_free is a generic
   row (hm_free, index 50) so it follows the Settings app live; cheat_no_encounters skips the land / surf / fishing / Rock Smash
   checks, logging the first skipped check and every 25th after it. */
static int genGet(int g);enum{kHmFreeItem=50};
extern "C" int P3DS_UnionGuardCfg(void){return 0;} /* guard retired 2026-10-29: the Union Room works (run 59); union_guard in config.txt is ignored, no menu row */
extern "C" int P3DS_MenuGreyUnsupportedCfg(void){static int logged;int v=P3DS_CfgInt("menu_grey_unsupported",1)!=0;if(!logged){logged=1;PSPNativeMemLog("[MENU] menu_grey_unsupported=%d",v);}return v;}
extern "C" int P3DS_HmFreeCfg(void){static int last=-1;int v=genGet(kHmFreeItem-33)!=0;if(v!=last){last=v;PSPNativeMemLog("[HM] hm_free=%d",v);}return v;}
extern "C" int P3DS_NoEncSuppress(void){static unsigned n;if(!P3DS_CheatNoEncCfg())return 0;P3DS_Use("no_wild_battle_skips");if(n++%25==0)PSPNativeMemLog("[CHEAT] no wild encounters: skipped %u random encounter checks",n);return 1;}
static int sumIvV=-1;static int sumIvCfg(void){if(sumIvV<0){sumIvV=P3DS_CfgInt("summary_ivs",0)!=0;PSPNativeMemLog("[SUMMARY] summary_ivs=%d",sumIvV);}return sumIvV;}extern "C" int P3DS_SummaryIvsCfg(void){return sumIvCfg();}
/* ss3ds fast text (pspoke patch 0020, text.c RenderFontFast): characters printed per frame while a text box is
   printing. Menu index 0..3 = OFF / 2X / 4X / INSTANT <-> fast_text 0 / 2 / 4 / 64. Never skips a wait or prompt. */
static const int kFastTextN[4]={0,2,4,64};
static int fastTextIdx(int n){return n<2?0:n<=2?1:n<=4?2:3;}
static int fastTextV=-1;extern "C" int P3DS_FastTextCfg(void){if(fastTextV<0){fastTextV=P3DS_CfgInt("fast_text",0);fastTextV=kFastTextN[fastTextIdx(fastTextV)];PSPNativeMemLog("[TEXT] fast_text=%d",fastTextV);}return fastTextV;}
extern "C" int P3DS_TextCharsPerFrame(void){int n=P3DS_FastTextCfg();return n<1?1:n;}
struct MItem{const char*name;const char*key;int n;const char*lab[7];};
static const MItem mItems[]={
 {"FPS COUNTER","fps_counter",2,{"OFF","ON"}},{"WIDE VIEW","wideview",2,{"OFF","ON"}},{"NATIVE WIDE","native_wide",3,{"OFF","FIELD","ALL"}},
 {"C-STICK","cstick_mode",2,{"OFF","ON"}},{"ZL RUN TOGGLE","zl_run",2,{"OFF","ON"}},{"ZR = ITEM (Y)","zr_item",2,{"OFF","ON"}},
 {"CIRCLE PAD DPAD","cpad_dpad",2,{"OFF","ON"}},{"WIDE FX (SLOW)","wide_fx",2,{"OFF","ON"}},{"LOG DETAIL","log_level",2,{"SHORT","FULL"}},
 {"CAMERA ZOOM","cam_zoom",5,{"-2","-1","0","+1","+2"}},
 {"3D STRENGTH","stereo_strength",3,{"1X","1.5X","2X"}},
 {"FAST UPLOAD","gpu_swizzle",2,{"OFF","ON"}},{"FAST 3D CONVERT","fast_conv",2,{"OFF","ON"}},{"SPLIT TOP (MONO)","split_top",2,{"OFF","ON"}},
 {"FOLLOWING POKEMON","follower",2,{"OFF","ON"}},
 {"GPU COMPOSE","gpu_compose",4,{"OFF","ANALYZE","GPU","VERIFY"}},
 {"FOLLOWER SLOT","follower_slot",7,{"LEAD","1","2","3","4","5","6"}},{"FOLLOWER TALK","follower_talk",2,{"OFF","ON"}},
 {"MENU MUSIC","menu_audio",2,{"OFF","ON"}},{"GPU COMPOSE 3D","gpu_compose_stereo",2,{"OFF","ON"}},
 {"BATTLE 3D DEPTH","stereo_2d",5,{"FLAT","STRONG","GENTLE","GENTLE+LOCK","FOE DEEPER"}},{"WIDE HAZE","wide_haze",2,{"OFF","ON"}},
 {"FAST TEXT","fast_text",4,{"OFF","2X","4X","INSTANT"}},
 {"REUSABLE TMS","reusable_tms",2,{"OFF","ON"}},
 {"NO WILD ENCOUNTERS","cheat_no_encounters",2,{"OFF","ON"}},{"REPEL PROMPT","repel_prompt",2,{"OFF","ON"}},{"IV/EV ON SUMMARY","summary_ivs",2,{"OFF","ON"}},
 /* run 67 cheats 27.. (P3DS_Cheat(i-27)), all default OFF */
 {"INFINITE MONEY","cheat_money",2,{"OFF","ON"}},{"ALWAYS CATCH","cheat_catch",2,{"OFF","ON"}},{"SHINY WILD","cheat_shiny",2,{"OFF","ON"}},
 {"FAST EGGS","cheat_eggs",2,{"OFF","ON"}},{"EXP BOOST","cheat_exp",3,{"OFF","2X","3X"}},{"RARE CANDY 99","cheat_candy",2,{"OFF","ON"}},
 /* run 74: 33.. generic config rows (value = label index; log_max_kb mapped). Most apply after a restart. */
 {"STAND UP TREES","battle_trees",2,{"OFF","ON"}},{"GLOBAL TERMINAL","global_terminal",2,{"OFF","ON"}},{"LAST BALL","last_ball",2,{"OFF","ON"}},{"PARTY EXP","exp_share_all",3,{"OFF","FULL","HALF"}},{"FOLLOWER_EMOTES","follower_emotes",2,{"OFF","ON"}},{"CATCH SWAP","catch_swap",2,{"OFF","ON"}},{"FOLLOWER_IDLE","follower_idle",2,{"OFF","ON"}},{"FOLLOWER_GAP","follower_gap",2,{"OFF","ON"}},{"FOLLOWER_BEHIND","follower_behind",2,{"OFF","ON"}},{"WIDE_WEATHER","wide_weather",2,{"OFF","ON"}},{"WIDE_EDGEFILL","wide_edgefill",2,{"OFF","ON"}},{"WIDE_MENUS","wide_menus",2,{"OFF","ON"}},{"WIDE_FILL","wide_fill",2,{"OFF","ON"}},{"WILD_VIS","wild_vis",2,{"OFF","ON"}},{"WILD_VIS_MAX","wild_vis_max",5,{"0","1","2","3","4"}},{"WILD_VIS_REPLACE","wild_vis_replace",2,{"OFF","ON"}},{"WILD_VIS_TEST","wild_vis_test",2,{"OFF","ON"}},{"HM_FREE","hm_free",2,{"OFF","ON"}},{"SAVE_BACKUP","save_backup",2,{"OFF","ON"}},{"LOG_MAX_KB","log_max_kb",4,{"OFF","512 KB","1 MB","2 MB"}},{"CHEAT_PP","cheat_pp",2,{"OFF","ON"}},{"CHEAT_SPEED","cheat_speed",2,{"OFF","ON"}},{"CHEAT_WALK_WALLS","cheat_walk_walls",2,{"OFF","ON"}},{"CHEAT_TIME","cheat_time",5,{"OFF","MORNING","DAY","EVENING","NIGHT"}},{"CATCH_OVERLAY","catch_overlay",2,{"OFF","ON"}},{"BATTLE_ANIM_SPEED","battle_anim_speed",3,{"OFF","SKIP MOVES","SKIP + FAST HP"}},{"DW_DEPTH","dw_depth",4,{"OFF","SUBTLE","MODERATE","STRONG"}},{"DW_DEBRIS","dw_debris",2,{"OFF","ON"}},{"DW_UNEASE","dw_unease",2,{"OFF","ON"}},{"DW_CRY","dw_cry",2,{"OFF","ON"}},{"HUNT_COUNTER","hunt_counter",2,{"OFF","ON"}},{"TOD_TINT","tod_tint",2,{"OFF","ON"}},{"ITEM_PING","item_ping",2,{"OFF","ON"}},{"TOUCH_MENU","touch_menu",2,{"OFF","ON"}},{"DW_ROLL","dw_roll",2,{"OFF","ON"}},{"BOTTOM_STRIP","bottom_strip",2,{"OFF","ON"}},{"TEXT_HOLD_B","text_hold_b",2,{"OFF","ON"}},{"TEXT_AUTO","text_auto",2,{"OFF","ON"}},{"3D_FRAME_REUSE","g3_reuse",2,{"OFF","ON"}},
 /* 72: gpu_blend (gpucomp.c), default ON, no longer shown in a tab; gpu_blend=0 in config.txt turns it off */
 {"GPU BLEND","gpu_blend",2,{"OFF","ON"}},
 /* 73: menu_button (ss3ds), bottom-screen button that opens the settings app; Controls tab */
 {"MENU BUTTON","menu_button",3,{"OFF","LEFT","RIGHT"}},
 /* 74: wide_battle (see wideBattleCfg) */
 {"WIDE BATTLES","wide_battle",2,{"OFF","ON"}},
 /* 75: was W-BUFFER DEPTH (retired, in no tab; g3_wmode is still read from config.txt only, g3gpu.c); 2026-12-16 reused for
    Weather look (weather_fx, hook 0319): NEW = soft rainbow and shaped seasonal particles, CLASSIC = the 0305/0261 look. LOOK tab, default NEW */
 {"WEATHER LOOK","weather_fx",2,{"CLASSIC","NEW"}},
 /* 76: bottom_menu (ss3ds 0060), Start-menu tiles on the bottom screen in the overworld; Controls tab; default OFF */
 {"BOTTOM MENU","bottom_menu",2,{"OFF","ON"}},
 /* 77: was the retired CPU 3D W-frames row (g3_wcpu); since 2026-12-15 gpu_b_alpha (gpucomp.c), Battle tab; default ON */
 {"BATTLE MENU ON GPU","gpu_b_alpha",2,{"OFF","ON"}},
 /* 78, 79: ss3ds 0071 shiny-hunt reset helpers (psp_ctru.c / main3ds.c read config.txt live); Battle tab; default OFF */
 {"SELECT RESET","select_reset",2,{"OFF","ON"}},{"SKIP INTRO ON RESET","reset_skip_intro",2,{"OFF","ON"}},
 /* 80: wide_menu_screens (ss3ds), party / bag / Pokemon summary only; Display tab; default OFF */
 {"WIDE PARTY/BAG","wide_menu_screens",2,{"OFF","ON"}},
 /* 81: g3_smooth (2026-10-26, Lugia thread), 3D tab, default OFF since 2026-11-14 (2x title ran 19-22 fps, Nathan never wanted a hi-res Lugia): title (W-buffer) 3D drawn at 2x and box-downscaled = smooth edges */
 {"SMOOTH TITLE 3D","g3_smooth",2,{"OFF","ON"}},
 /* 82: retired 2026-10-28 (bottom_map: the old INFO/WORLD/LOCAL panels are gone); row kept so the indices stay put; in no tab; config.txt key is ignored */
 /* 82: was BOTTOM MAP (bottom_map, retired, in no tab); 2026-12-08 reused for the DexNav search toggle (hook 0313, ss3ds_dexnav.h) */
 {"DEXNAV SEARCH","dexnav",2,{"OFF","ON"}},
 /* 83: retired 2026-10-28 (bottom_layout: the 4x2 Bottom menu is deleted, JOHTO is the only layout); row kept so the indices stay put; in no tab; config.txt key is ignored */
 /* 83: was BOTTOM LAYOUT (bottom_layout, retired, in no tab); 2026-12-16 reused for Wild mix (hook 0320: Hoenn and Sinnoh Pokemon in the wild), PLAY tab, default OFF */
 {"WILD MIX","wild_mix",2,{"OFF","ON"}},
 /* 84: pg_kanto (run 16), JOHTO map: Kanto hidden until you have been to a Kanto place (like the real Pokegear after the S.S. Aqua), or always shown; Controls tab; default GATED */
 {"KANTO ON MAP","pg_kanto",2,{"GATED","ALWAYS"}},
 /* 85-87 (2026-10-26 audio cleanup, psp_ctru.c mixer, all live): Volume = audio_gain 4..10 (100% = 7, the default) on the System tab;
    Audio limiter (audio_limiter, default ON) and Audio stall fade (audio_stallfade, default ON) on the Debug tab until tested */
 {"VOLUME","audio_gain",7,{"55","70","85","100","115","130","145"}},
 {"AUDIO STYLE","audio_limiter",4,{"OFF","CLEAN","LIGHT","DS RAW"}},{"AUDIO STALL FADE","audio_stallfade",2,{"OFF","ON"}},
 /* 88 (run 17): gpu_compose_stereo_nf, GPU-compose both eyes in battles/menus with the 3D slider on (log: composite 14-22 ms on the CPU); Debug tab until tested */
 {"GPU COMPOSE 3D MENUS","gpu_compose_stereo_nf",2,{"OFF","ON"}},
 /* 89 (2026-10-26 fps thread): gpu_direct3d, the 3D layer stays on the GPU (no readback / convert / upload) when the GPU compositor takes the frame; Debug tab, default OFF until tested */
 {"GPU 3D DIRECT","gpu_direct3d",2,{"OFF","ON"}},
 /* 90-92: 90 was bottom_hd (run 18; the sharp column is the only one since run 151), now sharp_text (2026-11-18, Display tab, default ON:
    the Bottom menu panel and settings text at 320x240, ss3ds_sharptext.h); wide_pokedex / wide_pc (Wide tab, default OFF) */
 {"SHARP TEXT","sharp_text",2,{"OFF","ON"}},{"WIDE POKEDEX","wide_pokedex",2,{"OFF","ON"}},{"WIDE PC BOXES","wide_pc",2,{"OFF","ON"}},
 /* 93: was WIRELESS (retired 2026-11-20: wireless is automatic, wm_uds.c, key ignored). 2026-12-17 reused for 3D look (stereo_look, g3soft.cpp
    stLatch): CLASSIC = the old field depth curve, DEEP = true depth with the nearest things at the screen, POP = the player at the screen and the
    foreground in front of it. Field only (battles keep their depth lock). LOOK tab, default CLASSIC. */
 {"3D LOOK","stereo_look",3,{"CLASSIC","DEEP","POP"}},
 /* 94 (2026-10-27 fps thread): fps_tweaks (gpuscale.c P3DS_FpsTweaks), cumulative levels: lean GPU flush, + hidden bottom skip /
    blink cache, + GPU master-brightness fades, + 3D blend, + CPU trims (level 5); Debug tab, default OFF until tested; [PERF4] shows the stage times either way */
 {"SPEED TWEAKS","fps_tweaks",7,{"OFF","BOTTOM","+FADES","+3D BLEND","+TRIM","+OVERLAP","+PARALLEL"}},
 /* 95 (2026-10-27): wide_boxes, Platinum-style battle layout (HP boxes at the screen edges); Wide tab, default OFF until tested */
 {"WIDE HP BOXES","wide_boxes",2,{"OFF","ON"}},
 /* 96 (2026-10-27): dc_flush_skip (dcskip.c), ignore the game's own DC_FlushRange calls (Platinum run 102); Debug tab, default OFF until tested */
 {"SKIP GAME CACHE FLUSHES","dc_flush_skip",2,{"OFF","ON"}},
 /* 97..101 (2026-10-27): visible wild Pokemon (game hook 0110 in fieldmap.c / encounter_check.c), Play tab, default OFF until tested */
 {"VISIBLE WILD POKEMON","wild_vis",2,{"OFF","ON"}},{"VISIBLE WILD COUNT","wild_vis_count",6,{"1","2","3","4","5","6"}},
 {"VISIBLE SHINY SPARKLE","wild_vis_shiny",2,{"OFF","ON"}},{"ONLY VISIBLE BATTLE","wild_vis_replace",2,{"OFF","ON"}},
 {"VISIBLE WILD CRIES","wild_vis_cries",2,{"OFF","ON"}},
 /* 102 (2026-10-27): fog_hole (g3gpu.c), Dark Cave / Flash light circle: translucent no-fog polygons clear the 3D fog like the DS; 3D tab, default ON until tested */
 {"CAVE LIGHT FIX","fog_hole",2,{"OFF","ON"}},
 /* 103..105 (2026-10-27, Platinum shiny suite port): shiny_suite (hunt.c counters + hunt page on the Y foe info screen + shiny alert),
    shiny_rate (hook 0113: wild shiny odds), battery_warn; Battle tab, default OFF until tested */
 {"SHINY HUNT SUITE","shiny_suite",2,{"OFF","ON"}},{"SHINY ODDS","shiny_rate",4,{"1/8192","1/4096","1/2048","1/1024"}},{"LOW BATTERY WARNING","battery_warn",2,{"OFF","ON"}},
 /* 106, 107 (2026-10-27, Muse brief): ribbon_check (ribbons.c, X on the summary screen, read-only), celebrations (celebrate.c, birthday + holiday particles); Battle tab, default OFF until tested */
 {"RIBBON CHECKLIST (X)","ribbon_check",2,{"OFF","ON"}},{"SPECIAL DATE EFFECTS","celebrations",2,{"OFF","ON"}},
 /* 108: was UNION ROOM GUARD (union_guard, hook 0117; retired 2026-10-29, the Union Room works, key ignored). 2026-12-24 reused for Battle boxes
    (battle_boxes, DEBUG tab, default DS): NATIVE lays the battle out for the 400x240 screen (see battleBoxCfg) */
 {"BATTLE LAYOUT","battle_boxes",2,{"DS","NATIVE"}},
 /* 109 (2026-10-28): save_export, an action row (never stored): A turns it to EXPORT, closing the app copies the validated save to export/ on the SD; Setup tab */
 {"EXPORT SAVE","save_export",2,{"A: EXPORT","EXPORT ON CLOSE"}},
 /* 110 (2026-10-28, hook 0119): tracker, default OFF until tested: roaming Pokemon + Day-Care egg odds on the JOHTO bottom map (tracker.c); Play tab */
 {"ROAMER + BREEDING TRACKER","tracker",2,{"OFF","ON"}},{"MOVE TYPE HINT","type_hint",2,{"OFF","ON"}},
 /* 112: pg_extras controls the Johto tabs and how Phone and Radio open. */
 {"POKEGEAR TABS","pg_extras",3,{"OFF","ORIGINAL","PREVIEWS"}},
 /* 113, 114 (2026-10-28 QoL thread): pm_shortcuts (hook 0123: X = Move Reminder, Y = Move Tutor in the Pokemon menu; Play tab) and auto_run (run starts ON; Input tab); default OFF until tested */
 {"POKEMON MENU X/Y","pm_shortcuts",2,{"OFF","ON"}},{"AUTO RUN","auto_run",2,{"OFF","ON"}},
 /* 115 (2026-10-28): sprite_depth, default OFF until tested: overworld sprites (following Pokemon, NPCs, player) get one 3D parallax from their feet so they stand on the ground instead of leaning; 3D tab, remove once tested */
 {"SPRITE DEPTH","sprite_depth",2,{"OFF","ON"}},
 /* 116 (2026-10-28): bottom_bump, X steps a highlight over the Bottom menu tiles, A taps it, B drops it (run 49, replaces the wave); Controls tab, default ON until tested */
 {"X TILE CURSOR","bottom_bump",2,{"OFF","ON"}},
 /* 117 (2026-10-28, sharper picture thread): g3_sharp (g3gpu.c G3G_Begin), every 3D scene drawn at 2x and box-downscaled (4x supersampled edges), fog frames stay 1x; 3D tab, missing-key default FAST AUTO (3), remove once tested */
 {"SHARP 3D","g3_sharp",4,{"OFF","ON","FAST 3D","FAST AUTO"}},
 /* 118 (2026-10-29, achievements): ach_toasts, default ON: Xbox-style toast on unlock; the list works either way; Play tab */
 {"ACHIEVEMENT TOASTS","ach_toasts",2,{"OFF","ON"}},
 /* 119 (2026-11-02, hook 0197): menu_grey_unsupported, default ON: title/continue menu greys options that cannot work on 3DS
    (Connect to Wii, Nintendo WFC Settings, Wii Message Settings, Ranger, Migrate AGB); A/touch buzzes and does nothing.
    Continue / New Game / Mystery Gift / Pokewalker stay as-is. Setup tab. OFF = byte-identical to pre-0197. */
 {"GREY UNSUPPORTED MENU","menu_grey_unsupported",2,{"OFF","ON"}},
 /* 120 (run 120): panel_party, default OFF: PARTY tab opens the real Pokemon menu inside the JOHTO left panel with the
    field held on the top screen (GabeSud0 pokeplatinum-3ds design, HGSS-native). OFF = run 119 full-screen StartReq. */
 {"PARTY IN PANEL","panel_party",2,{"OFF","ON"}},
 /* 121 (run 145): panel_live, default OFF: PARTY / BAG tabs act with the world still running (hook 0207): tap two Pokemon to
    swap them, tap a medicine then a Pokemon to use it. Anything else opens the real menu (held frame) as before. */
 {"LIVE PARTY/BAG","panel_live",2,{"OFF","ON"}},
 /* 122 (run 146, hook 0208): dmg_check, default ON when the key is absent: Y foe screen gets a YOUR MOVES page (damage range per move, who moves first) */
 {"DAMAGE CHECK","dmg_check",2,{"OFF","ON"}},
 /* 123 (2026-11-03, hunt stats page): hunt_stats, default ON when the key is absent: ZR in the overworld opens a read-only stats page from hunt.txt (Battle tab) */
 {"HUNT STATS (ZR)","hunt_stats",2,{"OFF","ON"}},
 /* 124 (run 146): pg_find, default ON when the key is absent: tap a name on the JOHTO map's wild list and the map pins every place that Pokemon lives, with a morning/day/night filter (hook 0209 for the times). */
 {"POKEDEX FINDER","pg_find",2,{"OFF","ON"}},
 /* 125 (run 146, hook 0210): breed_tab, default ON when the key is absent: an EGGS tab on the Pokegear panel (Day-Care Pokemon, levels gained, egg chance and
    whether an egg is waiting, steps left on the eggs in the party). Read-only. Setup tab (the Input tab is full). */
 {"BREEDING TAB","breed_tab",2,{"OFF","ON"}},
 /* 126 (2026-11-04, solid-30 fps thread): g3_batchcull (g3soft.cpp BatchOff), default ON: raw 3D batches whose bounding box is
    wholly off screen are skipped before any vertex is transformed (same picture); 3D tab, remove once tested */
 {"OFF-SCREEN SKIP","g3_batchcull",2,{"OFF","ON"}},
 /* 127 (2026-11-04, solid-30 fps thread): gc_direct (gpucomp.c P3DS_GcDeferOut, gpuscale.c dirTop), default ON: GPU-composed mono field
    frames go to the screen without the readback / CPU colour pass / re-upload; Display tab, remove once tested */
 {"DIRECT SCREEN","gc_direct",2,{"OFF","ON"}},
 /* 128 (2026-11-05, hook 0217): wild_vis_alive, missing-key default ON + TOWNS (2): visible wild Pokemon are solid (the player cannot walk through one),
    A facing one or walking into one starts its battle, and some chase you (Scarlet/Violet style). Needs wild_vis. Battle tab; remove once tested.
    2026-11-06 (hook 0110 block v5): third value ON + TOWNS also fills towns and cities with ambient Pokemon (solid on land, no battles) */
 {"ALIVE WILD POKEMON","wild_vis_alive",3,{"OFF","ON","ON + TOWNS"}},
 /* 129 (2026-11-06, hook 0225): event_any_mon, default ON when the key is absent: the Ilex shrine (Spiky-eared Pichu, Celebi) and Arceus event scenes
    start with any Pichu/Pikachu/Raichu, Celebi or Arceus in the lead (no event metadata, no shiny needed). Play tab; remove once tested */
 {"EVENT MON W/O EVENT","event_any_mon",2,{"OFF","ON"}},
 /* 130 (2026-11-06, hook 0226): steady_music, default ON: walking past water/trees/waterfalls no longer fades the field music down and back up (the game's soundplates; Nathan: "gets loud af for a second"). Ambient sounds still play. Setup tab; remove once tested */
 {"STEADY MUSIC","steady_music",2,{"OFF","ON"}},
 /* 131 (2026-11-07, psp_ctru.c mixer): audio_even, default ON: slow loudness leveller + full-scale guard so area themes (route vs Goldenrod) and battle starts do not jump in volume or hard-clip. OFF = exact DS levels. Setup tab; remove once tested */
 {"EVEN LOUDNESS","audio_even",2,{"OFF","ON"}},
 /* 132 (2026-11-07, hook 0228): pg_flytap, default ON when the key is absent: a FLY chip on the JOHTO map's info card of an unlocked Fly point; tapping it starts the game's own Fly there (same checks as Pokemon > Fly). Input tab; remove once tested */
 {"TAP TO FLY","pg_flytap",2,{"OFF","ON"}},
 /* 133 (2026-11-07, hook 0229): contest_helper, default ON when the key is absent: Bug-Catching Contest card (minutes left, Sport Balls, caught Pokemon) on the Bottom menu panel. Input tab; remove once tested */
 {"CONTEST HELPER","contest_helper",2,{"OFF","ON"}},
 {"COMMAND SHORTCUT","g3_packets",2,{"OFF","ON"}},
 {"BOUNDS SHORTCUT","g3_fast_bounds",2,{"OFF","ON"}},
 {"SECOND SCREEN GPU","gpu_compose_b",3,{"OFF","ON","CHECK"}},
 {"AFFINE OBJECT GPU","gpu_obj_affine",2,{"OFF","ON"}},
 {"SECOND SCREEN FADES","gpu_b_fades",2,{"OFF","ON"}},
 {"TITLE LAYOUT","title_clean_sides",3,{"LEGACY","CLASSIC","WIDE"}},
 /* 140: map_zoom, default 1X. 2X is a closer Johto map. The -/+ chips on the map write the same key. */
 {"MAP ZOOM","map_zoom",2,{"1X","2X"}},
 /* 141: roamer_sprites, default ON when the key is absent. ON draws the ROM menu icon instead of the R/E/L letter. Tracker still decides who is shown. */
 {"ROAMER SPRITES","roamer_sprites",2,{"OFF","ON"}},
 {"AMBIENT WEATHER","ambient_weather",2,{"OFF","ON"}},
 {"POKEWALKER","pokewalker",2,{"OFF","ON"}},
 {"SEASONAL TREES","seasonal_trees",2,{"OFF","ON"}},
 {"GTS SERVER PICKER","gts_picker",2,{"OFF","ON"}},
 /* wide_layouts (2026-11-12): real wide layouts for 2D screens (wideapi.c + widecomp.c WC_Compose); experimental, default OFF */
 {"WIDE LAYOUTS","wide_layouts",2,{"OFF","ON"}},
 {"3D WORKER THREAD","g3_thread",3,{"OFF","ON","A/B TEST"}},
 /* fps60 (2026-11-15): in-between 3D frames in the overworld (g3gpu.c); experimental, default OFF */
 {"60 FPS FIELD","fps60",2,{"OFF","ON"}},
 /* fps60_pipe: wide copies no longer break the 3D command list between the two eyes. Same picture. Default OFF. */
 {"60 FPS PIPE","fps60_pipe",2,{"OFF","ON"}},
 {"60 FPS HOLD","fps60_hold",2,{"OFF","ON"}},
 {"60 FPS STRIPS","fps60_strips",2,{"OFF","ON"}},
 {"60 FPS VRAM","fps60_vram",2,{"OFF","ON"}},
 {"60 FPS BATTLE","fps60_battle",2,{"OFF","ON"}},
 /* g3_xfcache: reuse clip-space triangles for list-cache draws whose matrix did not change. Same picture. Default OFF. */
 {"3D TRANSFORM CACHE","g3_xfcache",2,{"OFF","ON"}},
 /* g3_prof: whole Begin→Flush window, one averaged [G3PROF] line every 60 3D frames. Default OFF. */
 {"3D PROFILE","g3_prof",2,{"OFF","ON"}},
 /* g3_wake: with g3_thread ON, wake the worker on every queued job (not every 6). Same picture. Default OFF. */
 {"3D WAKE EVERY JOB","g3_wake",2,{"OFF","ON"}},
 /* g3_fastxform: hoist clip matrix in the raw loop. Same picture. Default OFF. */
 {"3D FAST XFORM","g3_fastxform",2,{"OFF","ON"}},
 /* g3_thr_texfence: 0 depth-1, 1 pin, 2 DEEP (pin + TexCreate without idle wait). Default OFF. */
 {"3D TEX FENCE","g3_thr_texfence",3,{"OFF","ON","DEEP"}},
 /* g3_thr_texsafe: no in-place post-VBlank TexUpdate of gts already queued this frame. Default OFF. */
 {"3D TEX SAFE","g3_thr_texsafe",2,{"OFF","ON"}},
 /* g3_stereo_share: left-only TriClip2 + expand right after drain. Bit-identical. Default OFF. */
 {"3D STEREO SHARE","g3_stereo_share",2,{"OFF","ON"}},
 /* present_pace: NONBLOCK FrameBegin to cut 30fps snap when near 60. tearfree kept. Default OFF. */
 {"PRESENT PACE","present_pace",2,{"OFF","ON"}},
 /* g3_front_ov: wake every job + side-buffer postvblank decode during drain wait. Default OFF. */
 {"3D FRONT OVERLAP","g3_front_ov",2,{"OFF","ON"}},
 /* g3_stereo_gpu: with share, shader right eye from left vb (g3s); default V/shader untouched. Default OFF. */
 {"3D STEREO GPU","g3_stereo_gpu",2,{"OFF","ON"}},
 /* Next stereo wall cuts (default OFF): second raw worker, map xfcache, front prep without wake-every. */
 {"3D FRONT BG","g3_front_bg",2,{"OFF","ON"}},
 /* 2026-11-17 GPU diagnostic (g3gpu.c): per-pass GPU timing. Default OFF. */
 {"GPU PASS TIMING","g3_gputime",2,{"OFF","ON"}},
 /* 2026-11-18 (Nathan: tab swaps laggy): fast_tabs, default ON: going from one app tab (PARTY/BAG/PHONE/RADIO) to another picks the
    new app straight from the Start menu the game returns to, instead of closing it and opening it again. Input tab, remove once tested. */
 {"FAST TAB SWAP","fast_tabs",2,{"OFF","ON"}},
 /* 2026-11-18/19 sharp_game_text (ss3ds_gametext.c, patch 0289): the game's text windows on both screens at the 3DS resolution; Display tab, default ON */
 {"SHARP GAME TEXT","sharp_game_text",2,{"OFF","ON"}},
 /* 2026-11-22 mobile PC (hook 0293): party BOXES chip opens the game's box app (mode 2). Default OFF. Never writes the .sav. */
 {"MOBILE PC","mobile_pc",2,{"OFF","ON"}},
 /* 2026-12-17 (hook 0331): no Hall of Fame gate, so "Skip HoF gate" and "Preview unlock" are retired: rows kept so the indices stay put, in no tab, mobile_pc_dev is ignored */
 /* 2026-12-19 battle_camera (battlearea.c, hook 0341): the retired MOBILE PC DEV row (mobile_pc_dev was ignored since hook 0331). Default WIDE. */
 {"BATTLE CAMERA","battle_camera",3,{"CLOSE","WIDE","HIGH"}},
 /* 2026-12-17 battle_area (gpucomp.c): the retired "Preview unlock" row; the field's 3D stands in for the battle background. Default OFF.
    2026-12-19: ART removed (Nathan: "the art section all looks like shit scrap it"); a saved 2 reads as CAMERA. */
 /* 2026-12-22 LIVE (battle_area 3): the camera's 3D is kept and drawn again by the GPU in battle (g3gpu.c G3G_Live*, battlearea.c) */
 {"BATTLE AREA","battle_area",3,{"OFF","CAMERA","LIVE"}},
 /* 2026-11-22 visual Slot 2 prototype: GBA SLOT button on the continue menu. Default OFF. Never writes a save. */
 {"GBA SLOT","slot2",2,{"OFF","ON"}},
 /* 2026-11-25 Black 2 battle sprites (hook 0298, b2sprites.c): animated Black 2 / White 2 sprites for every battler, from
    sdmc b2sprites.bin made by the builder from the user's own ROM. Default OFF; read at the start of each battle. */
 {"B2 SPRITES","b2_sprites",2,{"OFF","ON"}},
 /* 2026-11-25 collapsible panels (ss3ds_minimap.h gBlSideHid/gBlTopHid): handle strip that slides the button column away and rolls
    the tab row up. Default ON (the panels start open, nothing changes until a handle is tapped); OFF = classic layout, no handles. */
 {"PANEL HANDLES","panel_handles",2,{"OFF","ON"}},
 /* 2026-12-08 town life (hooks 0309-0311 in the 0110 block): closed Poke Marts at night, walking-partner moods and finds, seasonal festivals. ALL by default; the options switch one part on alone. */
 {"TOWN LIFE","town_life",5,{"OFF","ALL","SHOPS","PARTNER","FESTIVALS"}},
 /* 2026-12-08 daily and weekly tasks (hook 0312, tasks.c): rotating goals shown on the achievements list, paid in bag items. Default ON. */
 {"DAILY TASKS","daily_tasks",4,{"OFF","ON","TEST","SYNC"}},
 {"BOTTOM SIZE","bottom_1x",2,{"FULL","1:1"}},
 {"TOWN SHOWERS","long_showers",2,{"SHORT","LONG"}},
 /* 2026-12-25 Christmas in Johto 2026 (hooks 0348/0349, xmas_bridge.c): the Goldenrod gift attendant, ornaments and the Pokegear tree. Default ON; date-gated (Dec 24 - Jan 1) for new gifts. Appended last: every MENU_N-k above moved up by one. */
 {"EVENTS","xmas",2,{"OFF","ON"}},
};
#define MENU_N ((int)(sizeof mItems/sizeof mItems[0]))
extern "C" {int P3DS_B2Cfg(void);void P3DS_B2SetCfg(int);}
extern "C" {void P3DS_PresentDeferSettle(void);int G3G_GpuTimeCfg(void);void G3G_SetGpuTime(int);void G3G_AbComposeWait(unsigned);}
extern "C" {int P3DS_GpuBlendCfg(void);void P3DS_SetGpuBlendCfg(int);}
enum{kXmasItem=MENU_N-1};enum{kGtsPickerItem=MENU_N-34,kWideLayItem=MENU_N-33,kG3ThrItem=MENU_N-32,kFps60Item=MENU_N-31,kFps60PipeItem=MENU_N-30,kFps60HoldItem=MENU_N-29,kFps60StripsItem=MENU_N-28,kFps60VramItem=MENU_N-27,kFps60AreaItem=MENU_N-26,kG3XfItem=MENU_N-25,kG3ProfItem=MENU_N-24,kG3WakeItem=MENU_N-23,kG3FastXfItem=MENU_N-22,kG3TexFenceItem=MENU_N-21,kG3TexSafeItem=MENU_N-20,kG3StereoShareItem=MENU_N-19,kPresentPaceItem=MENU_N-18,kG3FrontOvItem=MENU_N-17,kG3StereoGpuItem=MENU_N-16,kG3FrontBgItem=MENU_N-15,kGpuTimeItem=MENU_N-14,kFastTabsItem=MENU_N-13,kSharpGameItem=MENU_N-12,kMobilePcItem=MENU_N-11,kMobilePcDevItem=MENU_N-10,kMobilePcPreviewItem=MENU_N-9,kSlot2Item=MENU_N-8,kB2Item=MENU_N-7,kHandlesItem=MENU_N-6,kTownLifeItem=MENU_N-5,kTasksItem=MENU_N-4,kBottomSizeItem=MENU_N-3,kTownShowerItem=MENU_N-2};
extern "C" {int P3DS_G3ThreadCfg(void);void P3DS_SetG3Thread(int);int P3DS_G3XfCacheCfg(void);void P3DS_SetG3XfCache(int);int P3DS_G3ProfCfg(void);void P3DS_SetG3Prof(int);int P3DS_G3WakeCfg(void);void P3DS_SetG3Wake(int);int P3DS_G3ThrCheckCfg(void);void P3DS_SetG3ThrCheck(int);int P3DS_G3FastXformCfg(void);void P3DS_SetG3FastXform(int);int P3DS_G3TexFenceCfg(void);void P3DS_SetG3TexFence(int);int P3DS_G3TexSafeCfg(void);void P3DS_SetG3TexSafe(int);int P3DS_G3StereoShareCfg(void);void P3DS_SetG3StereoShare(int);int P3DS_PresentPaceCfg(void);void P3DS_SetPresentPace(int);int P3DS_G3FrontOvCfg(void);void P3DS_SetG3FrontOv(int);int P3DS_G3StereoGpuCfg(void);void P3DS_SetG3StereoGpu(int);int P3DS_G3FrontBgCfg(void);void P3DS_SetG3FrontBg(int);}
/* fps60 (g3gpu.c, gpucomp.c, gpuscale.c): in-between pictures for the overworld */
extern "C"{int P3DS_Fps60Scene(void);int P3DS_Fps60FieldCfg(void);int P3DS_Fps60BattleCfg(void);void P3DS_SetFps60Battle(int);int P3DS_Fps60Cfg(void);void P3DS_SetFps60(int);int P3DS_Fps60Active(void);void P3DS_Fps60Tick(unsigned,unsigned,unsigned,int,int,unsigned,unsigned);int G3G_MidReady(void);void*G3G_MidTex(int);int G3G_MidStrip(int,u32*);void G3G_SetFps60Pipe(int);void G3G_SetFps60Hold(int);void G3G_SetFps60Strips(int);void P3DS_SetFps60Vram(int);void P3DS_SetFps60Area(int);void P3DS_Fps60Area(unsigned,int);int G3G_FpsHold(void);
 u32*P3DS_GpuMidStripBuffer(int);int P3DS_GpuPresentMid(void*,void*,const u32*,const u32*,int,int);}
static int gWlDone; /* this frame's top picture and strips came from the wide layout compose (fades already in them) */
extern "C" {extern const char*P3DS_WideScreenName;extern int P3DS_WideShow[2];int P3DS_WideLayoutsOn(void);void P3DS_SetWideLayouts(int);int P3DS_WideGetParts(int,short*);}
enum{kGpuBlendItem=72};enum{kSharpItem=117};enum{kAchToastItem=118};enum{kMenuGreyItem=119};enum{kPanelPartyItem=120};enum{kPanelLiveItem=121};enum{kBreedItem=125};enum{kEventAnyItem=129};enum{kContestItem=133};enum{kSteadyItem=130};enum{kEvenItem=131};enum{kBatchCullItem=126};enum{kGcDirectItem=127};enum{kMenuBtnItem=73,kWideBattleItem=74,kWDepthItem=75,kBottomMenuItem=76,kWCpuItem=77,kSelectResetItem=78,kSkipIntroItem=79,kWideScreensItem=80,kSmoothItem=81,kBottomMapItem=82,kBottomLayoutItem=83,kPgKantoItem=84,kVolumeItem=85,kLimiterItem=86,kStallFadeItem=87,kGcNfItem=88,kDirectItem=89,kBottomHdItem=90,kWideDexItem=91,kWidePcItem=92,kWirelessItem=93,kFpsTweakItem=94,kWideBoxItem=95,kDcSkipItem=96,kWildVisItem=97,kWildLastItem=101,kFogHoleItem=102,kHuntItem=103,kRateItem=104,kBattItem=105,kRibbonItem=106,kCelebItem=107,kUnionGuardItem=108,kSaveExportItem=109,kTrackerItem=110,kHintItem=111,kPgExtrasItem=112,kPmItem=113,kAutoRunItem=114,kSprDepthItem=115,kBumpItem=116};enum{kHuntStatsItem=123};enum{kWildAliveItem=128};enum{kPgFindItem=124};enum{kFlyTapItem=132};enum{kMapZoomItem=140};enum{kRoamSprItem=141};static_assert(kBumpItem==116&&kSharpItem==117&&kAchToastItem==118&&kMenuGreyItem==119&&kPanelPartyItem==120&&kPanelLiveItem==121&&kMapZoomItem==140&&kRoamSprItem==141&&kHuntStatsItem==MENU_N-56&&kPgFindItem==MENU_N-55&&kBreedItem==MENU_N-54&&kBatchCullItem==MENU_N-53&&kGcDirectItem==MENU_N-52&&kWildAliveItem==MENU_N-51&&kEventAnyItem==MENU_N-50&&kSteadyItem==MENU_N-49&&kEvenItem==MENU_N-48&&kFlyTapItem==MENU_N-47&&kContestItem==MENU_N-46,"rows moved");static int pmV=-1;extern "C" int P3DS_PmShortcutsCfg(void){if(pmV<0){pmV=P3DS_CfgInt("pm_shortcuts",0)!=0;PSPNativeMemLog("[PMENU] pm_shortcuts=%d",pmV);}return pmV;}extern "C" {int P3DS_FogHoleCfg(void);void P3DS_SetFogHole(int);}
enum{kDexNavItem=82};static_assert(kDexNavItem==kBottomMapItem,"DexNav reuses the retired BOTTOM MAP row");
/* ss3ds 0320 wild_mix (default OFF): a few rare grass, cave, surf and Good/Super Rod slots get a Gen 3/4 Pokemon that fits the place
   (encounter_check.c SS3DS_WildMix). Read on the game thread each encounter table fill; the menu changes it live. Never the save. */
/* 34: was FOLLOWER_CRY (Platinum only, no reader, in no tab); 2026-12-29 reused for Global Terminal (hook 0370, ss3ds_gds.c), PLAY tab, default OFF */
enum{kTerminalItem=34};
/* 33: was FOLLOWER_AREA_TALK (Platinum only, no reader, in no tab); 2027-01-02 reused for Stand up trees (battle_trees, g3soft.cpp /
   treestand.c via battlearea.c), DEBUG tab, default ON: on the Battle area camera's frames the map's leaning tree panels stand up facing
   the camera. Read at each camera frame, so a change counts from the next battle. */
enum{kTreesItem=33};static int battleTreesV=-1;
extern "C" int P3DS_BattleTreesCfg(void){if(battleTreesV<0){battleTreesV=P3DS_CfgInt("battle_trees",1)!=0;PSPNativeMemLog("[BATTLEBG] battle_trees=%d (1 = Stand up trees: the map's leaning tree panels stand up facing the battle camera)",battleTreesV);}return battleTreesV;}
/* 35, 36, 38: were FOLLOWER_ITEMS, FOLLOWER_BALLPOP and FOLLOWER_FRIEND_TALK (Platinum only, no reader, in no tab); 2026-12-30 reused for
   Last ball (hook 0363, default ON), Party Exp. Share (0362, default OFF) and Catch swap (0364, default OFF), BATTLE tab. The game reads the
   keys live from the RAM copy of config.txt, so a change counts at once. */
enum{kLastBallItem=35,kExpAllItem=36,kCatchSwapItem=38};
enum{kWildMixItem=83};static_assert(kWildMixItem==kBottomLayoutItem,"Wild mix reuses the retired BOTTOM LAYOUT row");
static int wildMixV=-1;extern "C" int P3DS_WildMixCfg(void){if(wildMixV<0){wildMixV=P3DS_CfgInt("wild_mix",0)!=0;PSPNativeMemLog("[WILDMIX] wild_mix=%d",wildMixV);}return wildMixV;}
enum{kWeatherFxItem=75};static_assert(kWeatherFxItem==kWDepthItem,"Weather look reuses the retired W-BUFFER DEPTH row");
/* 0319 Weather look: read by the field hook (rainbow + seasonal particles) every frame they draw; live from the menu */
static int weatherFxV=-1;extern "C" int P3DS_WeatherFxCfg(void){if(weatherFxV<0){weatherFxV=P3DS_CfgInt("weather_fx",1)!=0;PSPNativeMemLog("[WEATHER] weather_fx=%d",weatherFxV);}return weatherFxV;}
enum{kStereoLookItem=93};static_assert(kStereoLookItem==kWirelessItem,"3D look reuses the retired WIRELESS row");
/* stereo_look 0 CLASSIC (default) / 1 DEEP / 2 POP: read by g3soft.cpp once per 3D frame (P3DS_G3BeginFrame); live from the menu */
static int stereoLookV=-1;extern "C" int P3DS_StereoLookCfg(void){if(stereoLookV<0){int v=P3DS_CfgInt("stereo_look",0);stereoLookV=v<0||v>2?0:v;PSPNativeMemLog("[STEREO] stereo_look=%d (0 CLASSIC, 1 DEEP, 2 POP)",stereoLookV);}return stereoLookV;}
enum{kBattleAreaItem=MENU_N-9};static_assert(kBattleAreaItem==kMobilePcPreviewItem,"Battle area reuses the retired PREVIEW MOBILE PC row");
/* battle_area 0 OFF (default) / 1 CAMERA: read by gpucomp.c every compose (field picture, battle background); live from the menu.
   2026-12-19: ART is gone, so a saved 2 (ART) reads as CAMERA. */
/* 2026-12-22: LIVE is saved as 3 (2 stays the old ART value, read as CAMERA); P3DS_BattleAreaCfg is 1 for CAMERA and LIVE alike */
static int battleAreaV=-1,battleLiveV=0;extern "C" int P3DS_BattleAreaCfg(void){if(battleAreaV<0){{const int v=P3DS_CfgInt("battle_area",0);battleAreaV=v==1||v==2||v==3?1:0;battleLiveV=v==3;}PSPNativeMemLog("[BATTLEBG] battle_area=%d%s",battleAreaV,battleLiveV?" (LIVE)":"");}return battleAreaV;}
extern "C" int P3DS_BattleLiveCfg(void){return P3DS_BattleAreaCfg()&&battleLiveV;}
/* battle_camera 0 CLOSE / 1 WIDE (default) / 2 HIGH: the CAMERA framing (battlearea.c kPose); live from the next battle */
enum{kBattleCameraItem=kMobilePcDevItem};
static int battleCamV=-1;extern "C" int P3DS_BattleCameraCfg(void){if(battleCamV<0){const int v=P3DS_CfgInt("battle_camera",1);battleCamV=v>=0&&v<=2?v:1;PSPNativeMemLog("[BATTLEBG] battle_camera=%d (0 CLOSE, 1 WIDE, 2 HIGH)",battleCamV);}return battleCamV;}
enum{kBAlphaItem=77};static_assert(kBAlphaItem==kWCpuItem,"Battle menu on GPU reuses the retired CPU 3D W-frames row");extern "C" {int P3DS_GcBAlphaCfg(void);void P3DS_GcBAlphaSet(int);} /* gpucomp.c gpu_b_alpha */extern "C" {int P3DS_DexNavCfg(void);void P3DS_DexNavSetCfg(int);void P3DS_DexNavTap(int);} /* ss3ds_dexnav.h (hook 0313) */
extern "C" {extern volatile int P3DS_AudioGainV,P3DS_AudioLimiterV,P3DS_AudioStallFadeV;void P3DS_SetAudioGain(int);void P3DS_SetAudioLimiter(int);void P3DS_SetAudioStallFade(int);}
static const int kVolGain[7]={4,5,6,7,8,9,10};
static int volIdx(){int g=P3DS_AudioGainV;if(g<0)g=P3DS_CfgInt("audio_gain",7);int b=0;for(int k=1;k<7;k++)if(abs(kVolGain[k]-g)<abs(kVolGain[b]-g))b=k;return b;}
/* ss3ds 0060 bottom_menu (default OFF): Start-menu tiles drawn over the overworld touch screen. A tap sets P3DS_StartReq and
   presses X for the game; the hook in the game's start_menu.c then picks that entry exactly like a touch on the real menu. */
static int pxOnV=-1;
static bool pxOn(){
 if(pxOnV<0){
  const int mode=P3DS_CfgInt("pg_extras",1);
  pxOnV=mode==2?2:mode!=0;
  PSPNativeMemLog("[PHONE] pg_extras=%d (0 off, 1 original Phone/Radio, 2 previews)",pxOnV);
 }
 return pxOnV!=0;
}
static bool pxNativeGear(int pane){return pxOn()&&pxOnV==1&&(pane==1||pane==2);}
static int townLifeV=-1;extern "C" int P3DS_TownLifeCfg(void){if(townLifeV<0){int v=P3DS_CfgInt("town_life",1);townLifeV=v<0?0:v>4?4:v;PSPNativeMemLog("[TOWNLIFE] town_life=%d (0 off, 1 all, 2 shops, 3 partner, 4 festivals)",townLifeV);}return townLifeV;}
static int handlesV=-1;static bool panelHandlesCfg(){if(handlesV<0){handlesV=P3DS_CfgInt("panel_handles",1)!=0;PSPNativeMemLog("[PANEL] panel_handles=%d (collapsible side column and tab row)",handlesV);}return handlesV!=0;}
static int fastTabsV=-1;static bool fastTabsCfg(){if(fastTabsV<0){fastTabsV=P3DS_CfgInt("fast_tabs",1)!=0;PSPNativeMemLog("[PANEL] fast_tabs=%d (app tab to app tab picks the new app from the open Start menu)",fastTabsV);}return fastTabsV!=0;}
static int evenV=-1;static bool evenCfg(){if(evenV<0){evenV=P3DS_CfgInt("audio_even",1)!=0;PSPNativeMemLog("[AUDIO] audio_even=%d (slow loudness leveller + full-scale guard)",evenV);}return evenV!=0;}
extern "C" int P3DS_EvenLoudnessCfg(void){return evenCfg()?1:0;}
static int steadyV=-1;static bool steadyCfg(){if(steadyV<0){steadyV=P3DS_CfgInt("steady_music",1)!=0;PSPNativeMemLog("[AUDIO] steady_music=%d (field music is not faded by soundplates, hook 0226)",steadyV);}return steadyV!=0;}
extern "C" int P3DS_SteadyMusicCfg(void){return steadyCfg()?1:0;}
static int evtV=-1;static bool evtCfg(){if(evtV<0){evtV=P3DS_CfgInt("event_any_mon",0)!=0;PSPNativeMemLog("[EVENT] event_any_mon=%d (event scenes trigger on species alone, hook 0225)",evtV);}return evtV!=0;}
extern "C" int P3DS_EventAnyCfg(void){static int last=-1;int v=evtCfg()?1:0;if(v!=last){last=v;PSPNativeMemLog("[EVENT] event_any_mon=%d",v);}return v;}
static int brOnV=-1;static bool brCfg(){if(brOnV<0){brOnV=P3DS_CfgInt("breed_tab",0)!=0;PSPNativeMemLog("[BREED] breed_tab=%d (EGGS tab on the Pokegear panel, hook 0210)",brOnV);}return brOnV!=0;}
static int pfyV=-1;static bool pgFlyCfg(){if(pfyV<0){pfyV=P3DS_CfgInt("pg_flytap",0)!=0;PSPNativeMemLog("[FLY] pg_flytap=%d (FLY chip on the JOHTO map card, hook 0228)",pfyV);}return pfyV!=0;}
static int pgZoomIdxV=-1;static int pgMapZoom(){if(pgZoomIdxV<0){int v=P3DS_CfgInt("map_zoom",0);pgZoomIdxV=v>=1?1:0;PSPNativeMemLog("[PGMAP] map_zoom=%d (%dx)",pgZoomIdxV,pgZoomIdxV?2:1);}return pgZoomIdxV?2:1;}
static int pgMapZoomIdx(){pgMapZoom();return pgZoomIdxV;}
static void sharpTextSet(int v){v=v!=0;if(sharpTextCfg()==(v!=0))return;sharpTextV=v;P3DS_CfgWrite("sharp_text",v);BLINV;PSPNativeMemLog("[TEXT] sharp_text -> %d (%s)",v,v?"panel and settings text at 320x240":"old stretched text");}
static void pgSetZoom(int idx){if(idx<0)idx=0;if(idx>1)idx=1;if(pgZoomIdxV<0)pgMapZoom();if(idx==pgZoomIdxV)return;const int from=pgZoomIdxV?2:1;pgZoomIdxV=idx;P3DS_CfgWrite("map_zoom",idx);BLINV;PSPNativeMemLog("[PGMAP] zoom %dx -> %dx",from,idx?2:1);}
static int pgRoamV=-1;static bool pgRoamSpr(){if(pgRoamV<0){pgRoamV=P3DS_CfgInt("roamer_sprites",0)!=0;PSPNativeMemLog("[TRACK] roamer_sprites=%d (0 keeps the letter)",pgRoamV);}return pgRoamV!=0;}
static void pgSetRoamSpr(int v){v=v!=0;if(pgRoamV<0)pgRoamSpr();if(v==pgRoamV)return;pgRoamV=v;P3DS_CfgWrite("roamer_sprites",v);BLINV;PSPNativeMemLog("[TRACK] roamer_sprites=%d from settings",v);}
extern "C" int P3DS_FlyCfg(void){return pgFlyCfg()?1:0;}
static int pfOnV=-1;static bool pgFindCfg(){if(pfOnV<0){pfOnV=P3DS_CfgInt("pg_find",0)!=0;PSPNativeMemLog("[FIND] pg_find=%d (tap a wild-list name on the JOHTO map to pin where it lives, hook 0209 times)",pfOnV);}return pfOnV!=0;}
static int plOnV=-1;static bool panelLiveCfg(){if(plOnV<0){plOnV=P3DS_CfgInt("panel_live",0)!=0;PSPNativeMemLog("[LIVE] panel_live=%d (PARTY/BAG tabs act with the world running, hook 0207)",plOnV);}return plOnV!=0;}
static int ppOnV=-1;static bool panelPartyCfg(){if(ppOnV<0){ppOnV=P3DS_CfgInt("panel_party",0)!=0;PSPNativeMemLog("[PANEL] panel_party=%d (PARTY tab opens Pokemon menu in the JOHTO panel)",ppOnV);}return ppOnV!=0;}
static int pkV=-1;static int pkCfg(){if(pkV<0){pkV=P3DS_CfgInt("pg_kanto",0)!=0;PSPNativeMemLog("[PGMAP] pg_kanto=%d (0 gated, 1 always)",pkV);}return pkV;}
/* ss3ds 0096: the field's touch-screen mode, published every field frame by the hook in field_system.c (FieldSystem_Main).
   0 = the game's normal touch menu (what the Bottom menu replaces). Anything else is the game using the touch screen itself:
   3 = hidden by a script, where HGSS shows the YES/NO buttons (nurse, NPC questions) and the starter Poke Balls; 1 = Start
   menu; 2 = shop; 4 = dowsing/item. The Bottom menu and the menu button stay off while it is not 0, so those screens are
   visible and touchable (Nathan 2026-10-27: Yes/No boxes and starter balls invisible under the JOHTO map). Updated once per frame. */
extern "C" { volatile int P3DS_SubMode=-1; volatile unsigned P3DS_SubTick; }
static bool subBusyV;static const unsigned kBusyTicks=12;
static void subBusyUpdate(){static unsigned lastTick,stale=999,fieldFrames;static int lastMode=-2;static bool warned;
 const unsigned t=P3DS_SubTick;static unsigned busyTicks,peak;
 const int m=P3DS_SubMode;
 if(t!=lastTick){const unsigned d=t-lastTick>8?8:t-lastTick;lastTick=t;stale=0;
  /* run 50 (Nathan: old Start menu visible ~4 frames after walking out a door): the log shows the field touch-screen mode jumping 0 -> 3 -> 0 across the zone change (a
     script/warp holds it for a few frames), which hid the tiles and showed the game's own touch menu. A real YES/NO or starter-ball screen stays up, so the tiles only give way
     once the mode has held for kBusyTicks field frames. */
  if(m>0&&P3DS_InField){busyTicks+=d;if(busyTicks>peak)peak=busyTicks;}
  else{if(peak)PSPNativeMemLog("[BMENU] touch-screen mode was non-zero for %u field frames (%s)",peak,peak<kBusyTicks?"tiles stayed up, no old menu flash":"tiles were hidden");busyTicks=0;peak=0;}}
 else if(stale<999)stale++;
 const bool fresh=stale<30;
 subBusyV=P3DS_InField&&fresh&&m>0&&busyTicks>=kBusyTicks;
 if(fresh&&m!=lastMode){PSPNativeMemLog("[BMENU] game touch screen mode %d -> %d (%s)",lastMode,m,m>0?"game's own touch screen: Bottom menu hidden":"normal touch menu: Bottom menu allowed");lastMode=m;}
 if(P3DS_InField&&!warned&&!t&&++fieldFrames>600){warned=true;PSPNativeMemLog("[BMENU] no touch-screen mode from the game after 600 field frames: hook 0096 is not in this build (the Bottom menu can cover YES/NO buttons)");}}
static int bumpV=-1;static int bumpCfg(){if(bumpV<0){bumpV=P3DS_CfgInt("bottom_bump",1)!=0;PSPNativeMemLog("[BMENU] bottom_bump=%d",bumpV);}return bumpV;}
static int bmV=-1;static int bmCfg(){if(bmV<0){bmV=P3DS_CfgInt("bottom_menu",1)!=0;PSPNativeMemLog("[BMENU] bottom_menu=%d",bmV);}return bmV;}
static int menuBtnV=-1;static int menuBtnCfg(){if(menuBtnV<0){menuBtnV=P3DS_CfgInt("menu_button",1);if(menuBtnV<0||menuBtnV>2)menuBtnV=1;PSPNativeMemLog("[BTN] menu_button=%d",menuBtnV);}return menuBtnV;}
static const char*const kCheatKey[6]={"cheat_money","cheat_catch","cheat_shiny","cheat_eggs","cheat_exp","cheat_candy"};static int cheatV[6]={-1,-1,-1,-1,-1,-1};
extern "C" int P3DS_Cheat(int k){if(k<0||k>5)return 0;if(cheatV[k]<0){int v=P3DS_CfgInt(kCheatKey[k],0);cheatV[k]=v<0||v>(k==4?2:1)?0:v;if(cheatV[k])PSPNativeMemLog("[CHEAT] %s=%d",kCheatKey[k],cheatV[k]);}return cheatV[k];}
/* run 18b: [11] = wide_menus default 0 (P3DS_WideMenusCfg), the row showed On while it was off */
static const int kGenDef[]={1,1,0,1,1,1,1,1,1,1,1,0,0,0,2,0,0,0,1,1024,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,1};static int genV[sizeof kGenDef/sizeof kGenDef[0]];static bool genInit;
static int genGet(int g){if(g<0||g>=(int)(sizeof kGenDef/sizeof kGenDef[0]))return 0;/* text_hold_b/text_auto rows have no default */if(!genInit){genInit=true;for(int k=0;k<(int)(sizeof kGenDef/sizeof kGenDef[0]);k++){int v=P3DS_CfgInt(mItems[33+k].key,kGenDef[k]);if(!strcmp(mItems[33+k].key,"log_max_kb"))v=v<=0?0:v<=512?1:v<=1024?2:3;if(v<0)v=0;if(v>=mItems[33+k].n)v=mItems[33+k].n-1;genV[k]=v;}}return genV[g];}
/* ss3ds text_hold_b / text_auto (generic rows 69 / 70, off by default): read by the game's render_text.c / scrcmd_c.c */
enum{kTextHoldBItem=69,kTextAutoItem=70};
extern "C" int P3DS_TextHoldBCfg(void){return genGet(kTextHoldBItem-33);}
extern "C" int P3DS_TextAutoCfg(void){return genGet(kTextAutoItem-33);}
/* g3_reuse (g3gpu.c, default ON): skip the 3D draw+readback when a small 3D frame is identical to the previous one */
enum{kG3ReuseItem=71};extern "C" int P3DS_G3ReuseCfg(void){return genGet(kG3ReuseItem-33);}
extern "C" {int P3DS_DcFlushSkipCfg(void);void P3DS_SetDcFlushSkip(int);}
/* ss3ds 0110 visible wild Pokemon rows 97..101: 0 on, 1 count-1 (1..6, default 2 at once), 2 shiny sparkle, 3 only visible battle, 4 cries (default ON).
   Live: the game hook (fieldmap.c / encounter_check.c) reads these every field frame. */
static int wildVisV[6]={-1,-1,-1,-1,-1,-1};static const int kWildVisDef[6]={0,2,0,0,1,0};static inline int wvItem(int k){return k==5?(int)kWildAliveItem:kWildVisItem+k;}static inline int wvIdx(int i){return i==kWildAliveItem?5:i-kWildVisItem;} /* config values (count is 1..4) */
extern "C" int P3DS_WildVisCfg(int k){if(k<0||k>5)return 0;if(wildVisV[k]<0){int v=P3DS_CfgInt(mItems[wvItem(k)].key,kWildVisDef[k]);if(k==1)v=v<1?0:v>6?5:v-1;wildVisV[k]=v<0?0:v>=mItems[wvItem(k)].n?mItems[wvItem(k)].n-1:v;}return wildVisV[k];}
extern "C" {int P3DS_SpriteDepthCfg(void);void P3DS_SetSpriteDepth(int);int P3DS_BatchCullCfg(void);void P3DS_SetBatchCull(int);}
extern "C" int P3DS_G3PacketCfg(void);extern "C" void P3DS_SetG3Packets(int);
extern "C" int P3DS_FastBoundsCfg(void);extern "C" void P3DS_SetFastBounds(int);
extern "C" int P3DS_GcBFadesCfg(void);
extern "C" void P3DS_GcBFadesSet(int);
extern "C" int P3DS_GcAffineCfg(void);
extern "C" void P3DS_GcAffineSet(int);
extern "C" int P3DS_InTitle;
static int titleCleanV=-1;
static int titleCleanCfg(){if(titleCleanV<0){titleCleanV=P3DS_CfgInt("title_clean_sides",2);if(titleCleanV<0||titleCleanV>2)titleCleanV=0;PSPNativeMemLog("[TITLE] title_clean_sides=%d",titleCleanV);}return titleCleanV;}
enum { kAmbientWeatherItem = 142, kPokewalkerItem = 143, kSeasonalTreesItem = 144 };
static int ambientWeatherV = -1;
extern "C" int P3DS_AmbientWeatherCfg(void) {
    if (ambientWeatherV < 0) ambientWeatherV = P3DS_CfgInt("ambient_weather", 0) > 0;
    return ambientWeatherV;
}
static int menuGet(int i){
 if(i==kTerminalItem)return P3DS_CfgInt(mItems[i].key,0)!=0;
 if(i==kTreesItem)return P3DS_BattleTreesCfg();
 if(i==kLastBallItem)return P3DS_CfgInt(mItems[i].key,1)!=0;
 if(i==kExpAllItem){const int v=P3DS_CfgInt(mItems[i].key,0);return v<0||v>2?1:v;}
 if(i==kCatchSwapItem)return P3DS_CfgInt(mItems[i].key,0)!=0;
 if(i==kXmasItem)return P3DS_CfgInt("xmas",1)!=0;
 if(i==kTownShowerItem)return P3DS_CfgInt(mItems[i].key,0)!=0;
 if(i==kBottomSizeItem)return bottom1xCfg();
 if(i==kDexNavItem)return P3DS_DexNavCfg();
 if(i==kWildMixItem)return P3DS_WildMixCfg();
 if(i==kWeatherFxItem)return P3DS_WeatherFxCfg();
 if(i==kStereoLookItem)return P3DS_StereoLookCfg();
 if(i==kBAlphaItem)return P3DS_GcBAlphaCfg();
 if(i==kB2Item)return P3DS_B2Cfg();
 if(i==kSlot2Item)return P3DS_Slot2Cfg();
 if(i==kMobilePcItem)return P3DS_MobilePcCfg();
 if(i==kBattleAreaItem)return P3DS_BattleAreaCfg()?(battleLiveV?2:1):0;
 if(i==kBattleCameraItem)return P3DS_BattleCameraCfg(); /* the retired MOBILE PC DEV row, Battle camera since 2026-12-19 */
 if(i==kGtsPickerItem)return P3DS_CfgInt("gts_picker",0)!=0;
 if(i==kFastTabsItem)return fastTabsCfg()?1:0;
 if(i==kHandlesItem)return panelHandlesCfg()?1:0;
 if(i==kTownLifeItem)return P3DS_TownLifeCfg();
 if(i==kTasksItem)return P3DS_TasksMode();
 if(i==kSharpGameItem)return sharpGameCfg()?1:0;
 if(i==kWideLayItem)return P3DS_WideLayoutsOn();
 if(i==kG3ThrItem)return P3DS_G3ThreadCfg();
 if(i==kFps60Item)return P3DS_Fps60FieldCfg()!=0;
 if(i==kFps60PipeItem)return P3DS_CfgInt("fps60_pipe",0)!=0;
 if(i==kFps60HoldItem)return P3DS_CfgInt("fps60_hold",0)!=0;
 if(i==kFps60StripsItem)return P3DS_CfgInt("fps60_strips",0)!=0;
 if(i==kFps60VramItem)return P3DS_CfgInt("fps60_vram",0)!=0;
 if(i==kFps60AreaItem)return P3DS_Fps60BattleCfg()!=0;
 if(i==kG3XfItem)return P3DS_G3XfCacheCfg();
 if(i==kG3ProfItem)return P3DS_G3ProfCfg();
 if(i==kG3WakeItem)return P3DS_G3WakeCfg();
 if(i==kG3FastXfItem)return P3DS_G3FastXformCfg();
 if(i==kG3TexFenceItem)return P3DS_G3TexFenceCfg();
 if(i==kG3TexSafeItem)return P3DS_G3TexSafeCfg();
 if(i==kG3StereoShareItem)return P3DS_G3StereoShareCfg();
 if(i==kPresentPaceItem)return P3DS_PresentPaceCfg();
 if(i==kG3FrontOvItem)return P3DS_G3FrontOvCfg();
 if(i==kG3StereoGpuItem)return P3DS_G3StereoGpuCfg();
 if(i==kG3FrontBgItem)return P3DS_G3FrontBgCfg();
 if(i==kGpuTimeItem)return G3G_GpuTimeCfg();
 if(i==kSeasonalTreesItem)return P3DS_CfgInt("seasonal_trees",0)!=0;
 if(i==kPokewalkerItem)return P3DS_CfgInt("pokewalker",0)!=0;
 if(i==kAmbientWeatherItem)return P3DS_AmbientWeatherCfg();if(i==kRoamSprItem)return pgRoamSpr()?1:0;if(i==kMapZoomItem)return pgMapZoomIdx();if(i==139)return titleCleanCfg();if(i==138)return P3DS_GcBFadesCfg();if(i==137)return P3DS_GcAffineCfg();if(i==136)return gpuBCfg();if(i==135)return P3DS_FastBoundsCfg();if(i==134)return P3DS_G3PacketCfg();if(i==kContestItem)return P3DS_ContestOn();if(i==kFlyTapItem)return pgFlyCfg()?1:0;if(i==kEvenItem)return evenCfg()?1:0;if(i==kSteadyItem)return steadyCfg()?1:0;if(i==kEventAnyItem)return evtCfg()?1:0;if(i==kGcDirectItem)return gcDirectCfg();if(i==kBatchCullItem)return P3DS_BatchCullCfg();if(i==kBreedItem)return brCfg();if(i==kPgFindItem)return pgFindCfg();if(i==kHuntStatsItem)return P3DS_CfgInt("hunt_stats",0)!=0;if(i==kPanelLiveItem)return panelLiveCfg();if(i==kAchToastItem)return P3DS_AchToastsOn()?1:0;if(i==kSharpItem){int v=P3DS_CfgInt("g3_sharp",0);return v<0?0:v>3?3:v;}if(i==kSprDepthItem)return P3DS_SpriteDepthCfg();if(i==kPmItem)return P3DS_PmShortcutsCfg();if(i==kAutoRunItem)return P3DS_CfgInt("auto_run",0)!=0;if(i==kPgExtrasItem){pxOn();return pxOnV;}if(i==kHintItem)return P3DS_CfgInt("type_hint",0)!=0;if(i==kTrackerItem)return P3DS_TrkOn();if(i==kRibbonItem)return P3DS_RibbonOn();if(i==kCelebItem)return P3DS_CelebOn();if(i==kHuntItem)return P3DS_HuntOn();if(i==kRateItem)return P3DS_HuntRateIdx();if(i==kBattItem)return P3DS_CfgInt("battery_warn",0)!=0;if(i==kFogHoleItem)return P3DS_FogHoleCfg();if((i>=kWildVisItem&&i<=kWildLastItem)||i==kWildAliveItem)return P3DS_WildVisCfg(wvIdx(i));if(i==kDcSkipItem)return P3DS_DcFlushSkipCfg();if(i==kWideBoxItem)return wideBoxCfg();if(i==kFpsTweakItem)return P3DS_FpsTweakRow();if(i==kUnionGuardItem)return battleBoxCfg();if(i==kPanelPartyItem)return panelPartyCfg();if(i==kMenuGreyItem)return P3DS_MenuGreyUnsupportedCfg();if(i==kBottomHdItem)return sharpTextCfg()?1:0;if(i==kWideDexItem)return wideDexCfg();if(i==kWidePcItem)return widePcCfg();if(i==kDirectItem)return G3G_DirectCfg();if(i==kGcNfItem)return gcStNfCfg();if(i==kVolumeItem)return volIdx();if(i==kLimiterItem){int a=P3DS_AudioLimiterV<0?P3DS_CfgInt("audio_limiter",3):P3DS_AudioLimiterV;return a<0?0:a>3?3:a;}if(i==kStallFadeItem)return P3DS_AudioStallFadeV<0?P3DS_CfgInt("audio_stallfade",0)!=0:P3DS_AudioStallFadeV;if(i==kSelectResetItem||i==kSkipIntroItem)return P3DS_CfgInt(mItems[i].key,0)!=0;if(i==kSmoothItem)return P3DS_CfgInt(mItems[i].key,1)!=0;if(i==kBumpItem)return bumpCfg();if(i==kWideScreensItem)return wideScreensCfg();if(i==kBottomMenuItem)return bmCfg();if(i==kPgKantoItem)return pkCfg();if(i==kWDepthItem||i==kBottomLayoutItem||i==kBottomMapItem)return 0;/* retired rows, in no tab */if(i==kWideBattleItem)return wideBattleCfg();if(i==kMenuBtnItem)return menuBtnCfg();if(i==kGpuBlendItem)return P3DS_GpuBlendCfg();if(i>=33)return genGet(i-33);if(i>=27)return P3DS_Cheat(i-27);switch(i){case 0:return fpsOn?1:0;case 1:return wideCfg>0?1:0;case 2:return nativeWideCfg();case 3:return P3DS_CstickMode()==2?1:0; /* ss3ds: 0 off, 1 = D-pad (mode 2) */
 case 4:return P3DS_CtlZl>0?1:0;case 5:return P3DS_CtlZr>0?1:0;case 6:return P3DS_CtlCp>0?1:0;case 7:return P3DS_WideFxCfg()?1:0;case 8:return P3DS_LogLevel()>=2?1:0;
 case 9:return P3DS_CamZoom()+2;case 10:return stereoStr<0?0:stereoStr;case 11:return P3DS_GpuSwizzle()?1:0;case 12:return G3G_FastConv()?1:0;case 13:return splitCfg>0?1:0;case 14:return P3DS_FollowerCfg()?1:0;case 15:return P3DS_GpuComposeCfg();
 case 16:return P3DS_FollowerSlotCfg();case 17:return P3DS_FollowerTalkCfg();case 18:return menuAudioCfg();case 19:return gcStereoCfg();case 20:return stereo2dCfg();case 21:return P3DS_WideHazeCfg();case 22:return fastTextIdx(P3DS_FastTextCfg());case 23:return P3DS_ReusableTMsCfg();case 24:return P3DS_CheatNoEncCfg();case 25:return repelPrompt();case 26:return sumIvCfg();}return 0;}
extern "C" int P3DS_SaveExport(void);
static void menuSet(int i,int v){
 if(i==kTerminalItem){P3DS_CfgWrite(mItems[i].key,v!=0);PSPNativeMemLog("[GDS] global_terminal=%d from settings",v!=0);return;}
 if(i==kTreesItem){battleTreesV=v!=0;P3DS_CfgWrite(mItems[i].key,battleTreesV);PSPNativeMemLog("[BATTLEBG] battle_trees=%d from settings (from the next battle)",battleTreesV);return;}
 if(i==kLastBallItem||i==kExpAllItem||i==kCatchSwapItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[%s] %s=%d from settings (live)",i==kLastBallItem?"BALL":i==kExpAllItem?"EXPALL":"SWAP",mItems[i].key,v);return;}
 if(i==kXmasItem){P3DS_CfgWrite("xmas",v);return;}
 if(i==kTownShowerItem){P3DS_CfgWrite(mItems[i].key,v);return;}
 if(i==kBottomSizeItem){
  bottom1xV=v==1;
  P3DS_CfgWrite(mItems[i].key,bottom1xV);
  BLINV;
  PSPNativeMemLog("[NATIVE] settings bottom_1x=%d",bottom1xV);
  return;
 }
 if(i==kDexNavItem){P3DS_DexNavSetCfg(v);BLINV;return;}
 if(i==kWildMixItem){wildMixV=v!=0;P3DS_CfgWrite(mItems[i].key,wildMixV);PSPNativeMemLog("[WILDMIX] wild_mix=%d from settings (live)",wildMixV);return;}
 if(i==kStereoLookItem){stereoLookV=v<0||v>2?0:v;P3DS_CfgWrite(mItems[i].key,stereoLookV);PSPNativeMemLog("[STEREO] stereo_look=%d from settings (live, next 3D frame)",stereoLookV);return;}
 if(i==kWeatherFxItem){weatherFxV=v!=0;P3DS_CfgWrite(mItems[i].key,weatherFxV);PSPNativeMemLog("[WEATHER] weather_fx=%d from settings (live)",weatherFxV);return;}
 if(i==kBAlphaItem){P3DS_GcBAlphaSet(v);P3DS_CfgWrite(mItems[i].key,v);return;}
 if(i==kB2Item){P3DS_B2SetCfg(v);BLINV;return;}
 if(i==kSlot2Item){P3DS_Slot2SetCfg(v);BLINV;return;}
 if(i==kMobilePcItem){P3DS_MobilePcSetCfg(v);BLINV;return;}
 if(i==kBattleAreaItem){battleAreaV=v==1||v==2?1:0;battleLiveV=v==2;P3DS_CfgWrite(mItems[i].key,battleLiveV?3:battleAreaV);PSPNativeMemLog("[BATTLEBG] battle_area=%d%s from settings (live from the next battle)",battleAreaV,battleLiveV?" (LIVE)":"");return;}
 if(i==kBattleCameraItem){battleCamV=v>=0&&v<=2?v:1;P3DS_CfgWrite(mItems[i].key,battleCamV);PSPNativeMemLog("[BATTLEBG] battle_camera=%d from settings (live from the next battle)",battleCamV);return;}
 if(i==kGtsPickerItem){P3DS_CfgWrite("gts_picker",v);return;}
 if(i==kSharpGameItem){sharpGameV=v!=0;P3DS_CfgWrite("sharp_game_text",sharpGameV);PSPNativeMemLog("[GTEXT] sharp_game_text=%d from settings (applies at once)",sharpGameV);return;}
 if(i==kTasksItem){P3DS_TasksSetOn(v);return;}
 if(i==kTownLifeItem){townLifeV=v<0?0:v>4?4:v;P3DS_CfgWrite("town_life",townLifeV);PSPNativeMemLog("[TOWNLIFE] town_life=%d from settings",townLifeV);return;}
 if(i==kHandlesItem){handlesV=v!=0;P3DS_CfgWrite("panel_handles",handlesV);PSPNativeMemLog("[PANEL] panel_handles=%d from settings",handlesV);BLINV;return;}
 if(i==kFastTabsItem){fastTabsV=v!=0;P3DS_CfgWrite("fast_tabs",fastTabsV);PSPNativeMemLog("[PANEL] fast_tabs=%d from settings",fastTabsV);return;}
 if(i==kG3ThrItem){P3DS_SetG3Thread(v);P3DS_CfgWrite("g3_thread",v);return;}
 if(i==kFps60Item){P3DS_SetFps60(v);P3DS_CfgWrite("fps60",v);return;}
 if(i==kFps60PipeItem){G3G_SetFps60Pipe(v);P3DS_CfgWrite("fps60_pipe",v);return;}
 if(i==kFps60HoldItem){G3G_SetFps60Hold(v);P3DS_CfgWrite("fps60_hold",v);return;}
 if(i==kFps60StripsItem){G3G_SetFps60Strips(v);P3DS_CfgWrite("fps60_strips",v);return;}
 if(i==kFps60VramItem){P3DS_SetFps60Vram(v);P3DS_CfgWrite("fps60_vram",v);return;}
 if(i==kFps60AreaItem){P3DS_SetFps60Battle(v);P3DS_CfgWrite("fps60_battle",v);return;}
 if(i==kG3XfItem){P3DS_SetG3XfCache(v);P3DS_CfgWrite("g3_xfcache",v);return;}
 if(i==kG3ProfItem){P3DS_SetG3Prof(v);P3DS_CfgWrite("g3_prof",v);return;}
 if(i==kG3WakeItem){P3DS_SetG3Wake(v);P3DS_CfgWrite("g3_wake",v);return;}
 if(i==kG3FastXfItem){P3DS_SetG3FastXform(v);P3DS_CfgWrite("g3_fastxform",v);return;}
 if(i==kG3TexFenceItem){P3DS_SetG3TexFence(v);P3DS_CfgWrite("g3_thr_texfence",v);return;}
 if(i==kG3TexSafeItem){P3DS_SetG3TexSafe(v);P3DS_CfgWrite("g3_thr_texsafe",v);return;}
 if(i==kG3StereoShareItem){P3DS_SetG3StereoShare(v);P3DS_CfgWrite("g3_stereo_share",v);return;}
 if(i==kPresentPaceItem){P3DS_SetPresentPace(v);P3DS_CfgWrite("present_pace",v);return;}
 if(i==kG3FrontOvItem){P3DS_SetG3FrontOv(v);P3DS_CfgWrite("g3_front_ov",v);return;}
 if(i==kG3StereoGpuItem){P3DS_SetG3StereoGpu(v);P3DS_CfgWrite("g3_stereo_gpu",v);return;}
 if(i==kG3FrontBgItem){P3DS_SetG3FrontBg(v);P3DS_CfgWrite("g3_front_bg",v);return;}
 if(i==kGpuTimeItem){G3G_SetGpuTime(v);P3DS_CfgWrite("g3_gputime",v);return;}
 if(i==kWideLayItem){P3DS_SetWideLayouts(v);P3DS_CfgWrite("wide_layouts",v);return;}
 if(i==kSeasonalTreesItem){P3DS_CfgWrite("seasonal_trees",v);return;}
 if(i==kPokewalkerItem){P3DS_CfgWrite("pokewalker",v);return;}
 if(i==kAmbientWeatherItem){
    ambientWeatherV=v;
    BLINV;
    P3DS_CfgWrite("ambient_weather",v);
    return;
 }
 if(i==kBottomHdItem){sharpTextSet(v);return;}if(i==kRoamSprItem){pgSetRoamSpr(v);return;}if(i==kMapZoomItem){pgSetZoom(v);return;}if(i==139){titleCleanV=v;P3DS_CfgWrite("title_clean_sides",v);return;}if(i==138){P3DS_GcBFadesSet(v);P3DS_CfgWrite("gpu_b_fades",v);return;}if(i==137){P3DS_GcAffineSet(v);P3DS_CfgWrite("gpu_obj_affine",v);return;}if(i==136){gpuBV=v;P3DS_CfgWrite("gpu_compose_b",v);PSPNativeMemLog("[GCB] gpu_compose_b=%d from settings",v);return;}if(i==135){P3DS_SetFastBounds(v);P3DS_CfgWrite("g3_fast_bounds",v);return;}if(i==134){P3DS_SetG3Packets(v);P3DS_CfgWrite("g3_packets",v);return;}if(i==kContestItem){P3DS_ContestSetOn(v);BLINV;return;}if(i==kFlyTapItem){pfyV=v!=0;P3DS_CfgWrite(mItems[i].key,v);BLINV;PSPNativeMemLog("[FLY] pg_flytap=%d from settings",v);return;}if(i==kEvenItem){evenV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[AUDIO] audio_even=%d from settings",v);return;}if(i==kSteadyItem){steadyV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[AUDIO] steady_music=%d from settings",v);return;}if(i==kEventAnyItem){evtV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[EVENT] event_any_mon=%d from settings",v);return;}if(i==kGcDirectItem){gcDirectV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[GPUC] gc_direct=%d from settings (live)",v);return;}if(i==kBatchCullItem){P3DS_SetBatchCull(v);P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[G3CULL] g3_batchcull=%d from settings (live)",v);return;}if(i==kBreedItem){brOnV=v!=0;P3DS_CfgWrite(mItems[i].key,v);BLINV;PSPNativeMemLog("[BREED] breed_tab=%d from settings",v);return;}if(i==kPgFindItem){pfOnV=v!=0;P3DS_CfgWrite(mItems[i].key,v);BLINV;PSPNativeMemLog("[FIND] pg_find=%d from settings",v);return;}if(i==kHuntStatsItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[HSTAT] hunt_stats=%d from settings",v);return;}if(i==kPanelLiveItem){plOnV=v!=0;P3DS_CfgWrite(mItems[i].key,v);BLINV;PSPNativeMemLog("[LIVE] panel_live=%d from settings",v);return;}if(i==kAchToastItem){P3DS_AchSetToasts(v);return;}if(i==kSharpItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[3DRES] g3_sharp=%d from settings (live, next 3D frame)",v);return;}if(i==kSprDepthItem){P3DS_SetSpriteDepth(v);P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[SPRDEPTH] sprite_depth=%d from settings (live)",v);return;}if(i==kPmItem){pmV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[PMENU] pm_shortcuts=%d from settings",v);return;}if(i==kAutoRunItem){extern volatile int P3DS_RunToggle;P3DS_RunToggle=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[RUN] auto_run=%d from settings (run toggle now %d)",v,P3DS_RunToggle);return;}if(i==kPgExtrasItem){pxOnV=v;BLINV;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[PHONE] pg_extras=%d from settings",v);return;}if(i==kHintItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[HINT] type_hint=%d from settings",v);return;}if(i==kTrackerItem){P3DS_TrkSetOn(v);BLINV;return;}if(i==kSaveExportItem){if(v)P3DS_SaveExport();return;}if(i==kRibbonItem){P3DS_RibbonSetOn(v);return;}if(i==kCelebItem){P3DS_CelebSetOn(v);return;}if(i==kHuntItem){P3DS_HuntSetOn(v);P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[HUNT] shiny_suite=%d from settings",v);return;}if(i==kRateItem){P3DS_HuntSetRate(v);P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[HUNT] shiny_rate=%d (1 in %d) from settings",v,P3DS_HuntRateOdds());return;}if(i==kBattItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BATTERY] battery_warn=%d from settings",v);return;}if(i==kFogHoleItem){P3DS_SetFogHole(v);P3DS_CfgWrite(mItems[i].key,v);return;}if((i>=kWildVisItem&&i<=kWildLastItem)||i==kWildAliveItem){wildVisV[wvIdx(i)]=v;P3DS_CfgWrite(mItems[i].key,i==kWildVisItem+1?v+1:v);PSPNativeMemLog("[WILD] %s=%d from settings (live)",mItems[i].key,i==kWildVisItem+1?v+1:v);return;}if(i==kDcSkipItem){P3DS_SetDcFlushSkip(v);P3DS_CfgWrite(mItems[i].key,v);return;}if(i==kWideBoxItem){wideBoxV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[WIDE] wide_boxes=%d from settings (applies to the next battle)",v);return;}if(i==kFpsTweakItem){const int lv=v>0?v+1:0;P3DS_SetFpsTweaks(lv);P3DS_CfgWrite(mItems[i].key,lv);BLINV;return;}if(i==kUnionGuardItem){battleBoxV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BATTLE] battle_boxes=%d from settings (applies to the next battle)",v);return;}if(i==kPanelPartyItem){ppOnV=v!=0;P3DS_CfgWrite(mItems[i].key,v);if(!ppOnV){P3DS_PanelPartyWant=0;P3DS_PanelPartyOn=0;}PSPNativeMemLog("[PANEL] panel_party=%d from settings (Want/On cleared=%d)",v,!ppOnV);return;}if(i==kMenuGreyItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[MENU] menu_grey_unsupported=%d from settings (title menu next open)",v);return;}if(i==kBottomHdItem||i==kWideDexItem||i==kWidePcItem){(i==kBottomHdItem?bottomHdV:i==kWideDexItem?wideDexV:widePcV)=v!=0;if(i==kBottomHdItem)BLINV;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[APP] %s=%d from settings",mItems[i].key,v);return;}if(i==kDirectItem){G3G_SetDirect(v);P3DS_CfgWrite(mItems[i].key,v);return;}if(i==kGcNfItem){gcStNfV=v!=0;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[GPUC] gpu_compose_stereo_nf=%d from settings",v);return;}if(i==kVolumeItem){v=v<0?0:v>6?6:v;P3DS_SetAudioGain(kVolGain[v]);P3DS_CfgWrite(mItems[i].key,kVolGain[v]);return;}if(i==kLimiterItem){P3DS_SetAudioLimiter(v);P3DS_CfgWrite(mItems[i].key,v);return;}if(i==kStallFadeItem){P3DS_SetAudioStallFade(v);P3DS_CfgWrite(mItems[i].key,v);return;}if(i==kPgKantoItem){pkV=v;BLINV;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[PGMAP] pg_kanto=%d from settings",v);return;}if(i==kSmoothItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[LUGIA] g3_smooth=%d from settings",v);return;}if(i==kSelectResetItem||i==kSkipIntroItem){P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BOOT] %s=%d from settings",mItems[i].key,v);return;}if(i==kWideScreensItem){wideScreensV=v;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[APP] wide_menu_screens=%d",v);return;}if(i==kBottomMenuItem){bmV=v;BLINV;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BMENU] bottom_menu=%d from settings",v);return;}if(i==kBumpItem){bumpV=v;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BMENU] bottom_bump=%d from settings",v);return;}if(i==kWDepthItem||i==kBottomLayoutItem||i==kBottomMapItem)return;if(i==kWideBattleItem){wideBattleV=v;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[APP] wide_battle=%d",v);return;}if(i==kMenuBtnItem){menuBtnV=v;BLINV;P3DS_CfgWrite(mItems[i].key,v);PSPNativeMemLog("[BTN] menu_button=%d from settings",v);return;}if(i==kGpuBlendItem){P3DS_SetGpuBlendCfg(v);P3DS_CfgWrite(mItems[i].key,v);
  PSPNativeMemLog("[APP] gpu_blend=%d applied live (gpu_compose=%d; blend only takes effect with gpu_compose 2 or 3)",v,P3DS_GpuComposeCfg());return;}
 if(i>=33){genGet(0);genV[i-33]=v;if(i==44){wideMenusV=v!=0;PSPNativeMemLog("[WIDE] wide_menus=%d from settings",v);}static const int kLog[4]={0,512,1024,2048};P3DS_CfgWrite(mItems[i].key,!strcmp(mItems[i].key,"log_max_kb")?kLog[v&3]:v);return;}if(i>=27&&i<33)cheatV[i-27]=v;switch(i){case 0:fpsOn=v!=0;break;case 1:wideCfg=v;break;case 2:P3DS_NativeWide=v;PSPNativeMemLog("[NATIVE] settings native_wide=%d",v);break;case 3:P3DS_SetCstickMode(v?2:0);break;
  case 4:P3DS_CtlZl=v;if(!v){extern volatile int P3DS_RunToggle;P3DS_RunToggle=0;}break;case 5:P3DS_CtlZr=v;break;case 6:P3DS_CtlCp=v;break;case 7:wideFxV=v;break;case 8:P3DS_SetLogLevel(v?2:1);break;
  case 9:P3DS_SetCamZoom(v-2);break;case 10:stereoStr=v;break;case 11:P3DS_SetGpuSwizzle(v);break;case 12:G3G_SetFastConv(v);break;case 13:splitCfg=v;break;case 14:P3DS_SetFollowerCfg(v);break;case 15:P3DS_SetGpuComposeCfg(v);break;
  case 16:folSlotV=v;break;case 17:folTalkV=v;break;case 18:menuAudioV=v;break;case 19:gcStereoV=v;break;case 20:stereo2dV=v;break;case 21:P3DS_SetWideHazeCfg(v);break;case 22:fastTextV=kFastTextN[v&3];PSPNativeMemLog("[TEXT] fast_text=%d (from settings)",fastTextV);break;case 23:reuseTmV=v;break;case 24:noEncV=v;break;case 25:repPV=v;break;case 26:sumIvV=v;break;}
 P3DS_CfgWrite(mItems[i].key,i==3?(v?2:0):i==8?(v?2:1):i==9?v-2:i==22?kFastTextN[v&3]:v);}
static void prettyLab(char*d,const char*s,int n);
/* ---- ss3ds settings app (settings_app=1, default): L+R+Y, or hold the top-left corner of the touch screen, opens it on
   the bottom screen. The game is paused inside Present (no game state touched), the same
   items/getters/setters, changes applied on close and written to config.txt. Redesigned for SoulSilver: only the
   options that work in this port (Platinum's game-side extras - cheats, Pal followers, catch info, Start-menu
   shortcuts, wild map, Distortion World - need hooks in Platinum's game code and are gone), drawn in SoulSilver's
   font and message-box frame with ss3ds_settings_ui.h. Tabs Display / Wide / 3D / Input / Battle / Play / Setup,
   a scrolling list with a tooltip under it (kTabs): Up/Down = row, Left/Right or X/A = value, tap a value's left / right half to step it,
   L/R = tab, B / START / L+R+Y close. The top screen shows the dimmed game picture with the title and the version. ---- */
#ifndef P3DS_VERSION
#include "ss3ds_version.h"
#define P3DS_VERSION SS3DS_VERSION
#endif
static const char*kAppVer="SoulSilver 3DS " P3DS_VERSION " (" __DATE__ ")";
#include "ss3ds_settings_ui.h"
#include "ss3ds_minimap.h"
#include "p3ds_movenames.h" /* moved up: ss3ds_dexnav.h shows the egg move name */
#include "ss3ds_dexnav.h"
#include "ss3ds_pgmap.h"
#include "ss3ds_pgextra.h"
#include "ss3ds_blnative.h"
/* 2026-11-25 collapsible panels (Nathan: "the bottom screen is too cluttered"). What the player picked with the handle strip
   (remembered in config.txt as bl_side_hide / bl_top_hide, written at the next screen change so the tap itself never waits on
   the SD card), and the slide positions (0..1) the native column and tab row are drawn at. Layout (gBlSideHid/gBlTopHid) snaps
   at once, one repaint; only the sharp overlay pieces move during the slide. */
static int gBlSideWant=-1,gBlTopWant=-1,gBlWantSave;static unsigned gBlWantAge;static float gBlSideT,gBlTopT;
static void blWantLoad(){if(gBlSideWant>=0)return;gBlSideWant=P3DS_CfgInt("bl_side_hide",0)!=0;gBlTopWant=P3DS_CfgInt("bl_top_hide",0)!=0;gBlSideT=(float)gBlSideWant;gBlTopT=(float)gBlTopWant;
 PSPNativeMemLog("[PANEL] handles: buttons %s, tabs %s (remembered)",gBlSideWant?"hidden":"shown",gBlTopWant?"hidden":"shown");}
static void blGrabTap(int y){blWantLoad();
 if(y<kBlTopGrabY){gBlTopWant^=1;PSPNativeMemLog("[PANEL] handle: tabs %s",gBlTopWant?"rolled up":"dropped down");}
 else{gBlSideWant^=1;PSPNativeMemLog("[PANEL] handle: buttons %s",gBlSideWant?"slid away":"slid back");}
 gBlWantSave=1;gBlWantAge=0;}
/* once a frame, before the bottom menu is drawn: forced = the panel holds something with a fixed size (the game's party/bag/Pokegear
   in the panel), so the column and tabs come back for it and hide again after */
static void blGrabFrame(bool forced,bool quiet){
 blWantLoad();
 const int gOn=panelHandlesCfg()&&bottomHdCfg()&&P3DS_ScaleMode()!=0&&!forced?1:0;
 const int sh=gOn&&gBlSideWant,th=gOn&&gBlTopWant;
 if(sh!=gBlSideHid||th!=gBlTopHid||gOn!=gBlGrabOn){gBlSideHid=sh;gBlTopHid=th;gBlGrabOn=gOn;BLINV;}
 static u64 last;const u64 now=svcGetSystemTick();float dt=last?(float)(now-last)/(float)SYSCLOCK_ARM11:0.f;last=now;if(dt>0.05f)dt=0.05f;
 const float step=dt/0.18f; /* a full slide takes 0.18 s */
 auto go=[&](float &t,int want){if(t<want){t+=step;if(t>want)t=(float)want;}else if(t>want){t-=step;if(t<want)t=(float)want;}};
 go(gBlSideT,sh);go(gBlTopT,th);
 auto ease=[](float t){return t*t*(3.f-2.f*t);};
 gBlSideN=(int)(ease(gBlSideT)*kBlSideShiftN+0.5f);gBlTopN=(int)(ease(gBlTopT)*kBlTopSlideN+0.5f);
 /* the choice reaches config.txt on the next screen change (battle, door, menu) or after a minute, never on the tap's frame */
 if(gBlWantSave&&(quiet||++gBlWantAge>3600)){gBlWantSave=0;P3DS_CfgWrite("bl_side_hide",gBlSideWant);P3DS_CfgWrite("bl_top_hide",gBlTopWant);}}
static SPg gPg; static int blMode=-1; /* run 10: JOHTO layout map view: -1 Pokegear map, 0..2 the bottom_map views */
/* run 11: the game's own icons at native 3DS resolution (gpuscale.c overlay). Atlas: 7 start-menu icons at 1:1, the 20x21 middle of the game's 32x26 menu tile (glyph and its backdrop, frame cropped), at (i*20,0),
   player heads 32x32 at (0,32) boy / (32,32) girl, registered item 32x32 at (64,32). Returns the mask of icons found:
   bits 0..6 buttons, 8 item, 16/17 heads. */
extern "C" { u32*P3DS_PnBufGet(void); extern volatile int P3DS_PnOn,P3DS_PnDirty; extern int P3DS_PnX,P3DS_PnY,P3DS_PnW,P3DS_PnH; } /* run 138: final-res panel picture (gpuscale.c) */
extern "C" { u32*P3DS_OvAtlasGet(void); extern volatile int P3DS_OvDirty,P3DS_OvN; struct P3DS_OvRect{short dx,dy,w,h,sx,sy;}; extern P3DS_OvRect P3DS_OvRects[96]; }
static SPgIcon blIcTmp;
/* run 12: just the symbol of a start-menu tile, transparent elsewhere. The tile's frame (pal 9), backdrop gradient
   (0,2,3,4,15) and the shading next to the outline (5) are flood-filled away from the tile edge, so light pixels
   enclosed by the outline (pal 8) survive; the symbol is then recentred 1:1 in a 20x21 slot. */
static bool blGlyph(const SPgIcon&ic,uint32_t*out){uint32_t pal[16];if(!pgPal16(114,0,pal))return false;
 static const int kBg[]={0,2,3,4,5,9,15};auto bg=[&](uint32_t c){if(!(c>>24))return true;for(int k:kBg)if((c&0xFFFFFFu)==(pal[k]&0xFFFFFFu))return true;return false;};
 static uint8_t gone[26*32];memset(gone,0,sizeof gone);static short st[26*32*2];int sp=0;
 auto push=[&](int x,int y){if(x<0||y<0||x>=32||y>=26||gone[y*32+x]||!bg(ic.px[y*32+x]))return;gone[y*32+x]=1;st[sp++]=(short)x;st[sp++]=(short)y;};
 for(int x=0;x<32;x++){push(x,0);push(x,25);}for(int y=0;y<26;y++){push(0,y);push(31,y);}
 while(sp){const int y=st[--sp],x=st[--sp];push(x+1,y);push(x-1,y);push(x,y+1);push(x,y-1);}
 int x0=32,y0=26,x1=-1,y1=-1;for(int y=0;y<26;y++)for(int x=0;x<32;x++)if(!gone[y*32+x]&&(ic.px[y*32+x]>>24)){if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;}
 if(x1<0)return false;const int ox=(x0+x1+1)/2-10,oy=(y0+y1+1)/2-11;
 for(int y=0;y<22;y++)for(int x=0;x<20;x++){const int sx=ox+x,sy=oy+y;out[y*20+x]=(sx>=0&&sy>=0&&sx<32&&sy<26&&!gone[sy*32+sx])?ic.px[sy*32+sx]:0;}
 static bool once;if(!once){once=true;PSPNativeMemLog("[ICONS] symbol bbox %dx%d (backdrop removed)",x1-x0+1,y1-y0+1);}return true;}
static bool blHas(const char*h,const char*n){const int k=(int)strlen(n);for(;*h;h++)if(!strncasecmp(h,n,k))return true;return false;}
static unsigned bnAtlasGen;static unsigned blBuildIcons(){u32*A=P3DS_OvAtlasGet();if(!A)return 0;unsigned mask=0;memset(A,0,512*256*4);bnAtlasGen++;
 auto put=[&](const uint32_t*src,int w,int h,int ax,int ay){for(int y=0;y<h;y++)for(int x=0;x<w;x++){const uint32_t c=src[y*w+x];A[(ay+y)*512+ax+x]=(c>>24)?((c&255)<<24|((c>>8)&255)<<16|((c>>16)&255)<<8|0xFFu):0;}};
 static const int kIco[7]={0,1,2,4,5,6,7}; /* start-menu icon order in a/0/1/4: dex, ball, bag (boy), bag (girl), pokegear, card, save, options, ... */
 for(int i=0;i<7;i++){int k=kIco[i];if(i==2&&P3DS_PgGender==1)k=3;if(pgIcon32(blIcTmp,118+k*3,114,0)){uint32_t sm[20*22];if(blGlyph(blIcTmp,sm)){put(sm,20,22,i*20,0);mask|=1u<<i;
   const int sk=i==1?0:i==4?1:i==2?2:-1; /* run 13: half-size copies (every 2nd pixel) for the map's stat rows */
   if(sk>=0){uint32_t hs[10*11];for(int y=0;y<11;y++)for(int x=0;x<10;x++)hs[y*10+x]=sm[(y*2)*20+x*2];put(hs,10,11,sk*12,64);mask|=1u<<(24+sk);}}}}
 for(int g=0;g<2;g++)if(pgCell(blIcTmp,1,2,0,2+g)){put(blIcTmp.px,32,32,g*32,32);mask|=1u<<(16+g);}
 blItemIconMask=0;
 for(int slot=0;slot<2;slot++){
  const int item=slot?P3DS_PgItem2:P3DS_PgItem, key=200+2*slot;
  if(item<=0||!pgIcon32(blIcTmp,key,key+1,0))continue;
  auto &icon=blItemIcons[slot];
  for(int y=0;y<kBlItemIconSize;y++)for(int x=0;x<kBlItemIconSize;x++)
   icon[y*kBlItemIconSize+x]=blIcTmp.px[(2+y*28/kBlItemIconSize)*32+2+x*28/kBlItemIconSize];
  put(icon,kBlItemIconSize,kBlItemIconSize,64+kBlItemIconSize*slot,32);
  blItemIconMask|=1u<<slot;
  mask|=1u<<(slot?kBlItem2:kBlItem1);
 }
 {static uint32_t sp[31*32];gBnSprintOk=false;for(int o=0;o<2;o++){if(!pgSprint(sp,o!=0))break;for(int k=0;k<31*32;k++){const uint32_t c=sp[k];gBnSprint[o][k]=bnRGB(c&255,c>>8&255,c>>16&255);}if(o)gBnSprintOk=true;}
  PSPNativeMemLog("[ICONS] Sprint Button (a/0/1/4 pal 7, cells 68, chars 70): %s",gBnSprintOk?"decoded":"not available");} /* run 20 */
 P3DS_OvDirty=1;return mask;}
static bool blPgDraw(uint32_t*b,const SUiText&T,int X0,int Y0,int X1,int Y1,bool blink){if(!gPg.decoded)return false;
 suiPanel(b,X0,Y0,X1,Y1,kSuiCell,kSuiCellLo,kSuiEdge,false);pgDraw(b,T,gPg,X0+2,Y0+2,X1-2,Y1-2,blink);return true;}
#include "p3ds_abilnames.h"
/* ss3ds 0121 type_hint (Settings > Battle "Move type hint", default off): while the FIGHT menu is open (hook 0121 snapshot
   P3DS_MoveHint, read-only) a rounded badge on each damaging move's touch-screen button: SUPER X2/X4 (green), RESIST X1/2, X1/4 (red), NO EFFECT (grey);
   neutral and status moves show nothing. Gen 4 chart; abilities, items and Foresight are not considered (a hint). */
extern "C" volatile int P3DS_MoveHint[24];
extern "C" volatile int P3DS_TargetHint[24];
static int hintMult(int a,int d){/* x2 units: 0 immune, 1 half, 2 normal, 4 double */
 static const signed char T[][3]={{0,5,1},{0,8,1},{0,7,0},{10,10,1},{10,11,1},{10,12,4},{10,15,4},{10,6,4},{10,5,1},{10,16,1},{10,8,4},
 {11,10,4},{11,11,1},{11,12,1},{11,4,4},{11,5,4},{11,16,1},{13,11,4},{13,13,1},{13,12,1},{13,4,0},{13,2,4},{13,16,1},
 {12,10,1},{12,11,4},{12,12,1},{12,3,1},{12,4,4},{12,2,1},{12,6,1},{12,5,4},{12,16,1},{12,8,1},{15,10,1},{15,11,1},{15,12,4},{15,15,1},{15,4,4},{15,2,4},{15,16,4},{15,8,1},
 {1,0,4},{1,15,4},{1,3,1},{1,2,1},{1,14,1},{1,6,1},{1,5,4},{1,7,0},{1,17,4},{1,8,4},{3,12,4},{3,3,1},{3,4,1},{3,5,1},{3,7,1},{3,8,0},
 {4,10,4},{4,13,4},{4,12,1},{4,3,4},{4,2,0},{4,6,1},{4,5,4},{4,8,4},{2,13,1},{2,12,4},{2,1,4},{2,6,4},{2,5,1},{2,8,1},
 {14,1,4},{14,3,4},{14,14,1},{14,17,0},{14,8,1},{6,10,1},{6,12,4},{6,1,1},{6,3,1},{6,2,1},{6,14,4},{6,7,1},{6,17,4},{6,8,1},
 {5,10,4},{5,15,4},{5,1,1},{5,4,1},{5,2,4},{5,6,4},{5,8,1},{7,0,0},{7,14,4},{7,7,4},{7,17,1},{7,8,1},{16,16,4},{16,8,1},
 {17,1,1},{17,14,4},{17,7,4},{17,17,1},{17,8,1},{8,10,1},{8,11,1},{8,13,1},{8,15,4},{8,5,4},{8,8,1}};
 for(auto&e:T)if(e[0]==a&&e[1]==d)return e[2];return 2;}
/* Bottom-screen version: the FIGHT menu's four move buttons are on the touch screen (2x2, move 0 top-left, 1 top-right,
   2 bottom-left, 3 bottom-right), so the tag is drawn on the white name plate above the move name (checked against an Azahar screenshot of the FIGHT menu:
   buttons x 4..124 / 132..252, plates start at y 26 and 98 in DS pixels). Neutral and status moves show nothing. kHintX/kHintY are the button tops; the first time a
   FIGHT menu opens the log prints a colour profile of the bottom image so the offsets can be checked from a log. */
static bool hintSharpBegin(u32*img);static bool hintSharpDraw(u32*img,int x0,int y0,int mult);static void hintSharpEnd(bool began);
/* ss3ds 0306: doubles target screen. Hook 0306 publishes each legal target slot's types (P3DS_TargetHint) and the pressed move (P3DS_MoveHint[23]);
   the same pill as the FIGHT menu goes on that target's button (slots: 0 bottom-left, 1 top-right, 2 bottom-right, 3 top-left; buttons x 0..120 / 136..255,
   y 8..80 / 88..144 in DS pixels). Neutral targets show nothing. */
static void drawTargetHint(u32*img){
 int k=-1;const int mv=P3DS_MoveHint[23];
 for(int j=0;j<4;j++)if(mv>0&&P3DS_MoveHint[2+j]==mv){k=j;break;}
 if(k<0)return;const int ty=P3DS_MoveHint[6+k];if(ty>=18||P3DS_MoveHint[10+k]<=0)return;
 static const int kTx[4]={0,136,136,0},kTy[4]={95,15,95,15};
 int bm[4]={-1,-1,-1,-1};
 for(int i=0;i<4;i++){if(!P3DS_TargetHint[2+i])continue;const int t1=P3DS_TargetHint[6+i],t2=P3DS_TargetHint[10+i];if(t1>=18)continue;
  bm[i]=hintMult(ty,t1)*(t2<18&&t2!=t1?hintMult(ty,t2):2);}
 static int seen;if(seen!=P3DS_TargetHint[1]){seen=P3DS_TargetHint[1];
  PSPNativeMemLog("[HINT] target menu: move %d type %d | slots valid %d/%d/%d/%d types %d/%d %d/%d %d/%d %d/%d | mult x4-units %d/%d/%d/%d",mv,ty,(int)P3DS_TargetHint[2],(int)P3DS_TargetHint[3],(int)P3DS_TargetHint[4],(int)P3DS_TargetHint[5],
   (int)P3DS_TargetHint[6],(int)P3DS_TargetHint[10],(int)P3DS_TargetHint[7],(int)P3DS_TargetHint[11],(int)P3DS_TargetHint[8],(int)P3DS_TargetHint[12],(int)P3DS_TargetHint[9],(int)P3DS_TargetHint[13],bm[0],bm[1],bm[2],bm[3]);}
 const bool sharp=hintSharpBegin(img);
 for(int i=0;i<4;i++){if(bm[i]<0||bm[i]==4)continue;
  if(sharp&&hintSharpDraw(img,kTx[i],kTy[i],bm[i]))continue;
  const int m=bm[i];const char*t=m==0?"NO EFFECT":m==1?"RESIST X1/4":m==2?"RESIST X1/2":m==8?"SUPER X2":"SUPER X4";
  const u32 col=m==0?0x00707070u:m<4?0x003030C8u:0x0030A030u,dk=(col>>1)&0x007F7F7Fu;const int w=(int)strlen(t)*4-1,pw=w+6,px=kTx[i]+120-4-pw,py=kTy[i],ph=9;
  for(int yy=0;yy<ph;yy++)for(int xx=0;xx<pw;xx++){if((xx==0||xx==pw-1)&&(yy==0||yy>=ph-2))continue;
   const int X=px+xx,Y=py+yy;if(X>=0&&X<256&&Y>=0&&Y<192)img[Y*256+X]=yy>=ph-1?dk:col;}
  drawTiny(img,px+3,py+2,t,0x00FFFFFFu);}
 hintSharpEnd(sharp);}
static void drawBallHint(u32*img); /* hook 0363, below hintSharpEnd */
static void drawTypeHint(u32*img){
 drawBallHint(img);
 if(P3DS_InBattle&&P3DS_TargetHint[0]&&P3DS_CfgInt("type_hint",0)){drawTargetHint(img);return;}
 if(!P3DS_InBattle||!P3DS_MoveHint[0]||!P3DS_CfgInt("type_hint",0))return;
 static const int kHintX[2]={4,132},kHintY[2]={79,144},kHintW=120;/* badge tops: in the gap under each button row (measured on the FIGHT menu: gaps y 77..88 and 143..152) */
 const char*txt[4]={0,0,0,0};u32 col[4]={0,0,0,0};int bm[4]={-1,-1,-1,-1};
 for(int k=0;k<4;k++){const int mv=P3DS_MoveHint[2+k],ty=P3DS_MoveHint[6+k];if(mv<=0||mv>=468||ty>=18||P3DS_MoveHint[10+k]<=0)continue;
  int best=-1;bool two=P3DS_MoveHint[16]<18;
  for(int f=0;f<(two?2:1);f++){const int t1=P3DS_MoveHint[14+2*f],t2=P3DS_MoveHint[15+2*f];if(t1>=18)continue;
   int m=hintMult(ty,t1)*(t2<18&&t2!=t1?hintMult(ty,t2):2);/* x4 units: 0,1,2,4,8,16 for x0..x4 */
   if(f==0||m>best)best=m;}
  bm[k]=best;
  if(best<0||best==4)continue;
  txt[k]=best==0?"NO EFFECT":best==1?"RESIST X1/4":best==2?"RESIST X1/2":best==8?"SUPER X2":"SUPER X4";
  col[k]=best==0?0x00707070u:best<4?0x003030C8u:0x0030A030u;}
 static int seen;if(seen!=P3DS_MoveHint[1]){seen=P3DS_MoveHint[1];const volatile int*h=P3DS_MoveHint;
  PSPNativeMemLog("[HINT] fight menu: moves %d/%d/%d/%d types %d/%d/%d/%d power %d/%d/%d/%d foeA %d/%d foeB %d/%d | mult x4-units %d/%d/%d/%d | drawn on bottom screen: %s/%s/%s/%s",(int)h[2],(int)h[3],(int)h[4],(int)h[5],(int)h[6],(int)h[7],(int)h[8],(int)h[9],(int)h[10],(int)h[11],(int)h[12],(int)h[13],(int)h[14],(int)h[15],(int)h[16],(int)h[17],bm[0],bm[1],bm[2],bm[3],txt[0]?txt[0]:"-",txt[1]?txt[1]:"-",txt[2]?txt[2]:"-",txt[3]?txt[3]:"-");
  for(int c=0;c<2;c++){char ln[300];int o=snprintf(ln,sizeof ln,"[HINT] bottom column x=%d colour runs (y:rgb):",c?192:64);u32 prev=0xFFFFFFFFu;
   for(int y=0;y<192&&o<(int)sizeof ln-20;y++){u32 v=img[y*256+(c?192:64)]&0xF8F8F8u;if(v!=prev){o+=snprintf(ln+o,sizeof ln-o," %d:%06x",y,(unsigned)v);prev=v;}}
   PSPNativeMemLog("%s",ln);}}
 const bool sharp=hintSharpBegin(img);
 for(int k=0;k<4;k++){if(!txt[k])continue;const int x0=kHintX[k&1],y0=kHintY[k>>1];if(sharp&&hintSharpDraw(img,x0,y0,bm[k]))continue;const int w=(int)strlen(txt[k])*4-1;
  /* small badge like the game's own NORMAL/WATER type tags: coloured rounded tag, white 3x5 text, darker lower edge,
     in the gap under the move button so it never covers the move name, type tag or PP */
  const int pw=w+6,px=x0+kHintW-4-pw,py=y0,ph=9;const u32 dk=(col[k]>>1)&0x007F7F7Fu;
  for(int yy=0;yy<ph;yy++)for(int xx=0;xx<pw;xx++){if((xx==0||xx==pw-1)&&(yy==0||yy>=ph-2))continue;
   const int X=px+xx,Y=py+yy;if(X>=0&&X<256&&Y>=0&&Y<192)img[Y*256+X]=yy>=ph-1?dk:col[k];}
  drawTiny(img,px+3,py+2,txt[k],0x00FFFFFFu);}
 hintSharpEnd(sharp);}
/* Settings app tabs. Each row = mItems index, short name, tooltip (shown under the list; keep each under ~80 characters).
   Rows may be more than one screen long (the list scrolls). */
struct SAppRow{int it;const char*nm,*tip;};
enum { kMaxTabRows = 26 };
struct SAppTab{int n;SAppRow r[kMaxTabRows];};
/* the Wide tab was removed (its rows stay in config.txt: wide_battle, wide_boxes, wide_menus ... all default ON, wide_fx default OFF) */
/* 2026-11-19: a hidden Debug tab holds the odd toggles; SELECT in the menu shows or hides it. (2026-11-18: the old Render tab is gone.) Their keys keep their tuned defaults in psp_ctru.c kCfgDefaults
   (config.txt still overrides them as an escape hatch); FPS counter moved to Display. */
enum { kPlayerTabs = 4, kTotalTabs = 5 };
static const char*const kTabNm[kTotalTabs]={"LOOK","BATTLE","PLAY","SYSTEM","DEBUG"};
/* 2026-11-19 removed rows (built-in default kept, config.txt line still read): Live party/bag OFF, Menu button OFF, Kanto on map GATED,
   X tile cursor ON, Map zoom (the map's -/+ chips), Roamer sprites ON, Contest helper ON, Breeding tab ON, Sprite depth ON, Fast tab swap ON, Pokegear tabs.
   Also gone (owner's levels are the default): Even loudness ON, Steady music ON, Menu music ON, Visible at once 6, Visible shiny sparkle ON,
   Visible wild cries ON, Low battery warning ON, Wide view ON (L+R+X toggle removed too), Pokewalker ON.
   Standard look, no row: 60 fps field ON, Wide layouts ON, Sharp text ON, Sharp game text ON, Sharp 3D FAST AUTO, Title layout WIDE,
   Tap to Fly ON, Pokedex finder ON, Party in panel ON,
   Visible wild Pokemon ON, Alive wild Pokemon ON + TOWNS, Move type hint ON, Damage check ON, Roamer + breeding tracker ON, IV/EV on summary ON, Special date effects ON. */
static const SAppTab kTabs[kTotalTabs]={
 {10,{{2,"Native wide","Top screen only. FIELD shows more scenery at 1x. ALL adds battles and menus."},
     {kBottomSizeItem,"Bottom size","FULL fills the touch screen with sharp scaling. 1:1 centers the original DS pixels. Johto panels stay full size."},
     {9,"Camera zoom","Overworld camera distance. 0 is the original; minus is closer, plus is farther."},
     {kAmbientWeatherItem,"Ambient weather","Weekly seasons bring showers, snow and mist. Tap WX on the Johto map for the seasonal forecast."},
     {kTownShowerItem,"Town showers","With Ambient weather off, LONG gives 2-3 minutes of rain and longer dry breaks. SHORT restores brief showers."},
     {kSeasonalTreesItem,"Seasonal trees","Changes common outdoor tree colors. Applies when the area reloads."},
     {kWeatherFxItem,"Weather look","NEW: a soft rainbow after daytime rain, and petals, leaves, seed fluff or snowflakes that turn as they fall on clear days. CLASSIC: the old look."},
     {10,"3D strength","How deep the 3D slider looks: 1X is normal, 2X is stronger."},
     {kStereoLookItem,"3D look","Overworld 3D with the slider up. DEEP: real depth, nearest things at the screen. POP: you at the screen, the ground in front pops out. CLASSIC: the old look."},
     {20,"Battle 3D depth","How far battle backgrounds sit behind the screen with the 3D slider up. FOE DEEPER: the foe and its platform sit further back, yours nearer."}}},
 {13,{{58,"Faster battles","1: skips plain move animations. 2: HP bars also drain 3 times faster."},
     {kLastBallItem,"Last ball (R)","In a wild battle, tap R at the FIGHT menu, or the ball button above BAG, to throw your last ball without opening the bag. Never a Master Ball."},
     {kExpAllItem,"Party Exp. Share","Party Pokemon that did not fight get Exp. Points too, but not Eggs or fainted ones. FULL: as much as one that fought. HALF: half of that. Default OFF."},
     {kCatchSwapItem,"Catch swap","Catch a Pokemon with a full party and you can add it right away: pick who goes to the PC instead. Not in the Safari Zone or Bug Contest. Default OFF."},
     {78,"SELECT = reset","SELECT soft-resets the game. Handy for shiny hunting."},
     {79,"Skip intro on reset","After a soft reset, skips the logos and title straight to the menu."},
     {104,"Shiny odds","Wild shiny chance: 1/8192 is the real game, lower numbers are easier."},
     {123,"Hunt stats (ZR)","ZR (back trigger) in the overworld opens a read-only hunt page: totals per species, timeline, best streaks. Needs the shiny suite or hunt counter."},
     {100,"Only visible battle","No random encounters while visible Pokemon are on: only walked-into ones."},
     {kFps60AreaItem,"60 fps battles","Extra in-between 3D pictures in battles. Game logic stays at its own speed. Default OFF."},
     {kBAlphaItem,"Battle menu on GPU","Draws the see-through battle menu on the touch screen with the GPU instead of the CPU, which saves about 12 ms per frame in battle. Same colours as the CPU, pixel for pixel. OFF uses the CPU. Default ON."},
     {kDexNavItem,"DexNav search","Pokedex finder card on the JOHTO map: tap SEARCH and that Pokemon steps out where it lives. Sneak up (no running or biking close by), battle or catch it to build a chain: better shiny odds, perfect IVs and egg moves. Chain kept in dexnav.txt, never the save."},
     {kB2Item,"Black 2 sprites","Every Pokemon uses its animated Black 2 / White 2 sprite, in battle and on the summary and other big pictures. Needs b2sprites.bin (builder: tick Black 2 sprites). Battles switch at the next battle. Default OFF."}}},
 {15,{{23,"Reusable TMs","TMs are not used up when you teach a move."},
     {50,"Field moves w/o HM","Field moves like Cut and Surf work without a Pokemon that knows them."},
     {25,"Repel prompt","When a Repel runs out, asks if you want to use another."},
     {24,"No wild battles","Cheat: random wild encounters never happen."},
     {129,"Event Pokemon w/o event","Ilex shrine (Spiky-eared Pichu, Celebi) and Arceus scenes start with any Pichu, Celebi or Arceus in the lead: no event Pokemon needed. Needs the scene's story conditions."},
     {106,"Ribbon checklist (X)","Press X on a summary screen to see which ribbons it has and is missing."},
     {118,"Achievement toasts","Pop-up on the top screen when you unlock an achievement. The achievement list works either way."},
     {113,"Pokemon menu X/Y","In the Pokemon menu, X opens the Move Reminder and Y the Move Tutor."},
     {22,"Fast text","Speeds up text boxes: 2X, 4X, or instant. Never skips a prompt."},
     {69,"Hold B skips text","Holding B prints text instantly and moves on. Never picks a choice."},
     {70,"Auto-advance text","Text boxes move on by themselves after a moment."},
     {kXmasItem,"Seasonal events","Christmas, Valentine's, Easter and Halloween, by the date: a gift in Goldenrod, a hunt and a page on the map panel. Outfits you earn stay, in the wardrobe beside the store door there. OFF hides all of it; your progress is kept."},
     {kTasksItem,"Daily tasks","Daily and weekly goals pay bag items. ON saves steps in the background. TEST gives tiny goals. SYNC writes every step and can cause stutter."},
     {kTownLifeItem,"Town life","Poke Marts close 10 PM to 4 AM, your partner reacts to weather and places and finds items, festival days bring guests and fireworks. Pick one part or ALL."},
     {kWildMixItem,"Wild mix","Hoenn and Sinnoh Pokemon join the wild in grass, caves and water, picked to fit each place. A few rare ones come after the Hall of Fame. Never the Safari Zone or Bug Contest. Default OFF."},
     {kTerminalItem,"Global Terminal","Experimental, online. Opens the Goldenrod Global Terminal counters: Battle Videos, Box Data, Dress-Up and Rankings, on the community server. Needs Wi-Fi and cheats off. Default OFF."}}},
 {6,{{76,"Bottom menu","Johto touch menu on the bottom screen. OFF = the stock touch screen."},
     {114,"Auto run","Run by default; B walks instead. ZL or the RUN tile still flip it."},
     {109,"Export save","Press A, then close this menu: copies your save to the SD export folder."},
     {kHandlesItem,"Panel handles","Thin strip beside the map: middle slides the buttons away (map gets wider), top hides the tabs. Tap again to bring them back."},
     {kMobilePcItem,"Mobile PC","BOXES chip on the party screen opens the Pokemon Storage System from the overworld, any time you have a Pokemon. No Hall of Fame needed. Default OFF."},
     {kSlot2Item,"GBA SLOT","Continue menu: pick a GBA Game Pak from the SD. Official migrate uses a work copy of that .sav, never the original. Default OFF."}}},
 {7,{{0,"FPS counter","Shows the frame rate on screen."},
     {51,"Save backups","Keeps 8 rotating copies of your save: at launch, after each save, at exit."},
     {kGtsPickerItem,"GTS server picker","Adds Online Settings to the title menu."},
     {kBattleAreaItem,"Battle area","Experimental. CAMERA: the real place you are in, seen from behind you the way you face (taken while the screen is black before the battle). LIVE: the same place drawn again by the 3DS in battle, with a camera move as the battle opens. Platforms and move pictures stay. Gym and Frontier rooms keep the game's art. Default OFF."},
     {kBattleCameraItem,"Battle camera","How CAMERA frames the place. CLOSE: low and near. WIDE: from your trainer's eyes, the ground running under the Pokemon (default). HIGH: from above, more ground."},
     {kTreesItem,"Stand up trees","Experimental, with Battle area. Trees and bushes are flat pictures leaning back for the overworld camera; ON stands each one up and turns it to face the battle camera. Default ON."},
     {kUnionGuardItem,"Battle layout","Experimental, needs Native wide ALL. NATIVE: the battle laid out for the wide screen. The message box sits at the bottom edge with more of the place above, the HP plates keep their DS size and reach the real screen edges. From the next battle. Default DS."}}},
};
static void prettyLab(char*d,const char*s,int n){/* run 64: "WIDE VIEW FX" -> "Wide view FX" (acronyms kept) */
 static const char*const acr[]={"FPS","GPU","ZL","ZR","FX","3D","1X","2X","25X","5X","ROM","IV","EV","TM","HM","LED","UI","OK","KB","MB","Y","X","A","B","L","R"};
 int o=0,first=1;for(int i=0;s[i]&&o<n-1;){if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='a'&&s[i]<='z')||(s[i]>='0'&&s[i]<='9'))){d[o++]=s[i++];continue;}
  int j=i;while((s[j]>='A'&&s[j]<='Z')||(s[j]>='a'&&s[j]<='z')||(s[j]>='0'&&s[j]<='9'))j++;char w[16];int L=j-i<15?j-i:15;memcpy(w,s+i,L);w[L]=0;
  bool k=false;for(auto a2:acr)if(!strcmp(w,a2))k=true;bool prevAlpha=i>0&&s[i-1]=='-';
  for(int q=0;q<j-i&&o<n-1;q++){char c=s[i+q];if(!k&&c>='A'&&c<='Z'&&(q>0||(!first&&!prevAlpha&&false)))c+=32;if(!k&&q==0&&!first&&c>='A'&&c<='Z')c+=32;d[o++]=c;}
  first=0;i=j;}d[o]=0;
 if(!strcmp(s,"DPAD"))snprintf(d,n,"D-pad");else if(!strcmp(s,"POKETCH"))snprintf(d,n,"Poketch");else if(!strcmp(s,"CIRCLE PAD DPAD"))snprintf(d,n,"Circle pad D-pad");else if(!strcmp(s,"FOLLOWING POKEMON"))snprintf(d,n,"Following Pok\xe9mon");}
static void plate(u32*img,int x0,int y0,int x1,int y1,u32 fill,u32 edge){for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){if(x<0||x>255||y<0||y>191)continue;
 bool corner=(x==x0||x==x1-1)&&(y==y0||y==y1-1);if(corner)continue;bool e=y==y0||y==y1-1||x==x0||x==x1-1;img[y*256+x]=e?edge:fill;}}
static int gtxt(u32*img,int x,int y,const char*t,u32 fg,u32 sh){if(P3DS_GameFontReady())return P3DS_GameFontDraw(img,256,256,192,x,y,t,fg,sh,1,1);char u[64];toUpper(u,t,sizeof u);drawBig(img,x,y+4,u,fg);return (int)strlen(u)*8;}
static int gw(const char*t){if(P3DS_GameFontReady())return P3DS_GameFontWidth(1,t);return (int)strlen(t)*8;}
extern "C" void P3DS_GpuInvalidateBot(void);
extern "C" int P3DS_MapTouch(int,int,int*,int*);
static int touchToDS(int px,int py,int*x,int*y){return P3DS_MapTouch(px,py,x,y);}
static int suiDraw(u32*b,int x,int y,const char*t,u32 fg,u32 sh){return gtxt(b,x,y,t,fg,sh);}
extern "C" int P3DS_GameFontWidth34(int,const char*);extern "C" int P3DS_GameFontDraw34(u32*,int,int,int,int,int,const char*,u32,int);
static int suiDrawS(u32*b,int x,int y,const char*t,u32 fg,u32 sh){if(P3DS_GameFontReady())return P3DS_GameFontDraw34(b,256,256,192,x,y,t,fg,1);return gtxt(b,x,y,t,fg,sh);}
static int gwS(const char*t){return P3DS_GameFontReady()?P3DS_GameFontWidth34(1,t):gw(t);}
/* 2026-11-18 sharp text (ss3ds_sharptext.h): with sharp_text ON, the GPU stretch on and the ROM font loaded, kSuiText measures and draws at
   the native size; strings drawn while btxBegin records leave the DS picture and go to the 320x240 text layer (gpuscale.c txDraw).
   Widths and drawing switch together, so layouts and touch hit tests always match what is shown. */
#include "ss3ds_sharptext.h"
extern "C" { int P3DS_GameFontGlyph(int,int,unsigned char(*)[16]); u32*P3DS_TxBufGet(void); extern volatile int P3DS_TxOn,P3DS_TxDirty,P3DS_TxFailed; }
static SBtxRec*gBtx;static bool txLastOn;static const SBtxList*txShownL;static uint32_t txShownGen;static unsigned txLogN;
static bool btxMode(){
 if(!sharpTextCfg()||P3DS_ScaleMode()==0||P3DS_TxFailed||!P3DS_GameFontReady())return false;
 if(!gBtx){gBtx=(SBtxRec*)malloc(sizeof(SBtxRec));if(!gBtx){P3DS_TxFailed=1;PSPNativeMemLog("[TEXT] no memory for the text recorder (%u bytes): text stays in the DS picture",(unsigned)sizeof(SBtxRec));return false;}gBtx->on=false;gBtx->dst=nullptr;gBtxGlyph=P3DS_GameFontGlyph;}
 return P3DS_TxBufGet()!=nullptr;}
static int sharpDraw(u32*b,int x,int y,const char*t,u32 fg,u32 sh){return btxMode()?btxText(*gBtx,b,x,y,t,fg,sh,false):suiDraw(b,x,y,t,fg,sh);}
static int sharpW(const char*t){return btxMode()?btxDsW(t,false):gw(t);}
static int sharpDrawS(u32*b,int x,int y,const char*t,u32 fg,u32 sh){return btxMode()?btxText(*gBtx,b,x,y,t,fg,0,true):suiDrawS(b,x,y,t,fg,sh);}
static int sharpWS(const char*t){return btxMode()?btxDsW(t,true):gwS(t);}
static const SUiText kSuiText={sharpDraw,sharpW,sharpDrawS,sharpWS};
/* the list on screen: re-rendered into the layer only when another list or a changed one is shown; P3DS_TxOn for this present */
static void btxShow(const SBtxList*l){
 if(!l||!l->n){P3DS_TxOn=0;return;}u32*a=P3DS_TxBufGet();if(!a){P3DS_TxOn=0;return;}
 if(l!=txShownL||l->gen!=txShownGen){btxRender(*l,a);P3DS_TxDirty=1;txShownL=l;txShownGen=l->gen;}
 P3DS_TxOn=1;}
static void btxLog(const char*where,const SBtxList*l){if(!gBtx||txLogN>=12||(txLogN>=2&&!gBtx->covered&&!gBtx->full))return;txLogN++;
 PSPNativeMemLog("[TEXT] sharp %s: %d strings at 320x240, %d left in the DS picture (something drawn over them), %d over the recorder size",where,l?l->n:0,gBtx->covered,gBtx->full);}
#include "ss3ds_gts_preview.h"

extern "C" int P3DS_GtsPickerEnabled(void);
extern "C" int P3DS_GtsStarMeSelected(void);
static bool onlineSettingsRequested;

extern "C" void P3DS_RequestOnlineSettings(void)
{
    __atomic_store_n(&onlineSettingsRequested, true, __ATOMIC_RELEASE);
}

static void runOnlineSettings(const u32 *top, int mode, bool gpu)
{
    u32 *bottom = (u32 *)malloc(256 * 192 * sizeof(u32));
    if (!bottom) return;

    P3DS_MenuOpen = 1;
    P3DS_BmOn = 0;
    P3DS_OvN = 0;
    const char *const names[] = {"Poke Classic", "StarMe", "Wi-Fi Setup"};
    const GtsPreview preview[] = {P3DS_GtsPreviewRead(0), P3DS_GtsPreviewRead(1), {}};
    constexpr int rowHeight = 20;
    constexpr int previewHeight = 38;
    int rowY[] = {26, 0, 0};
    uint32_t icons[2][32 * 32];
    for (int server = 0; server < 2; ++server) {
        rowY[server + 1] = rowY[server] + rowHeight + 3 +
                          (preview[server].state ? previewHeight + 3 : 0);
        pgMonIcon(preview[server].species, icons[server], true);
    }

    bool wifiSetup = false;
    int choice = P3DS_GtsStarMeSelected();
    u32 held = hidKeysHeld();
    while (aptMainLoop()) {
        hidScanInput();
        held &= hidKeysHeld();
        const u32 pressed = hidKeysDown() & ~held;
        bool select = (pressed & KEY_A) != 0;
        if (!wifiSetup && (pressed & KEY_TOUCH)) {
            touchPosition touch;
            hidTouchRead(&touch);
            int x, y;
            if (touchToDS(touch.px, touch.py, &x, &y) && x >= 4 && x < 252) {
                for (int row = 0; row < 3; ++row) {
                    if (y >= rowY[row] && y < rowY[row] + rowHeight) {
                        choice = row;
                        select = true;
                        break;
                    }
                }
            }
        }
        if (pressed & KEY_B) {
            if (!wifiSetup) break;
            wifiSetup = false;
        } else if (!wifiSetup) {
            if (pressed & KEY_DUP) choice = (choice + 2) % 3;
            if (pressed & KEY_DDOWN) choice = (choice + 1) % 3;
            if (select) {
                if (choice == 2) {
                    wifiSetup = true;
                } else if (choice != P3DS_GtsStarMeSelected()) {
                    P3DS_CfgWrite("gts_server", choice);
                    PSPNativeMemLog("[GTS] selected %s", choice ? "StarMe" : "Poké Classic");
                }
            }
        }

        suiBackground(bottom);
        gtxt(bottom, 12, 10, wifiSetup ? "Wi-Fi Setup" : "GTS Server", kMsgFg, kMsgSh);
        if (wifiSetup) {
            gtxt(bottom, 12, 44, "Set up your connection in", kMsgFg, kMsgSh);
            gtxt(bottom, 12, 62, "Nintendo 3DS System Settings.", kMsgFg, kMsgSh);
            gtxt(bottom, 12, 96, "Online connects on its own.", kMsgFg, kMsgSh);
        } else {
            const int active = P3DS_GtsStarMeSelected();
            for (int row = 0; row < 3; ++row) {
                const int y = rowY[row];
                const bool selected = choice == row;
                suiPanel(bottom, 4, y, 252, y + rowHeight,
                         selected ? kSuiSelCell : kSuiCell,
                         selected ? kSuiSelLo : kSuiCellLo,
                         selected ? kSuiSelEdge : kSuiEdge, selected);
                gtxt(bottom, 10, y + 2, names[row], kSuiName, kSuiNameSh);
                if (row == active)
                    gtxt(bottom, 240 - gw("Active"), y + 2, "Active", kSuiVal, kSuiValSh);

                const GtsPreview &p = preview[row];
                if (!p.state) continue;
                const int top = y + rowHeight + 2;
                suiPanel(bottom, 14, top, 252, top + previewHeight,
                         kSuiCell, kSuiCellLo, kSuiEdge, false);
                if (p.species) {
                    for (int sy = 0; sy < 32; ++sy)
                        for (int sx = 0; sx < 32; ++sx)
                            if (uint32_t px = icons[row][sy * 32 + sx])
                                suiPx(bottom, 19 + sx, top + 2 + sy, px);
                    char name[40], detail[52];
                    snprintf(name, sizeof name, "%s  Lv. %u", kP3dsSpecies[p.species], p.level);
                    if (p.wanted)
                        snprintf(detail, sizeof detail, "Last seen: Seeking %s", kP3dsSpecies[p.wanted]);
                    else
                        snprintf(detail, sizeof detail, "Last seen: Deposited");
                    gtxt(bottom, 56, top + 2, name, kSuiName, kSuiNameSh);
                    suiDrawS(bottom, 56, top + 20, detail, kSuiVal, kSuiValSh);
                } else {
                    const char *status = p.state == GTS_PREVIEW_PICKUP ?
                        "Last seen: Trade ready for pickup" : "Last seen: Pokemon deposited";
                    gtxt(bottom, 22, top + 9, status, kSuiName, kSuiNameSh);
                }
            }
            gtxt(bottom, 12, 174, "A: Select   B: Back", kSuiName, kSuiNameSh);
        }
        extern int P3DS_GpuBotSame;
        P3DS_GpuBotSame = 0;
        if (mode && gpu) {
            P3DS_GpuPresent(top, bottom, mode, true, nullptr, gTopField, gTopFixed);
        } else {
            present(GFX_TOP, 400, top, 0);
            present(GFX_BOTTOM, 320, bottom, 0);
            gfxFlushBuffers();
            gfxSwapBuffers();
        }
        gspWaitForVBlank();
    }
    for (int frame = 0; frame < 120 && aptMainLoop() &&
        (hidKeysHeld() & (KEY_A | KEY_B | KEY_TOUCH)); ++frame) {
        gspWaitForVBlank();
        hidScanInput();
    }
    free(bottom);
    P3DS_GpuInvalidateBot();
    P3DS_MenuOpen = 0;
}

static void runApp(const u32*top,int mode,bool gpu){
 const size_t PX=256*192;u32*base=(u32*)malloc(PX*4*3);if(!base){PSPNativeMemLog("[APP] no memory");return;}u32*img=base+PX,*bimg=img+PX;memcpy(base,top,PX*4);
 enum{N=MENU_N};int val[N];for(int i=0;i<N;i++)val[i]=menuGet(i);int old[N];memcpy(old,val,sizeof old);
 for(int i=0;i<256*192;i++){u32 c=base[i];base[i]=((c>>1)&0x007F7F7Fu)|(c&0xFF000000u);}
 P3DS_MenuOpen=1;P3DS_OvN=0;P3DS_BmOn=0;P3DS_Toast("");toastAt=0; /* the JOHTO icon overlay is drawn by the GPU present; clear it so it cannot sit on top of the settings screen */
 static int tab=0;static bool dbgOn=false;int NT=dbgOn?kTotalTabs:kPlayerTabs;if(tab>=NT)tab=0;int sel=0,ltop=0;
 PSPNativeMemLog("[APP] settings open (tab %s, font %d, frame %d)",kTabNm[tab],P3DS_GameFontReady(),P3DS_GameBoxReady());
 u32 held=hidKeysHeld();bool wasTouch=(held&KEY_TOUCH)!=0;u64 t0=svcGetSystemTick();
 while(aptMainLoop()){
  hidScanInput();u32 kh=hidKeysHeld(),kd=hidKeysDown()&~held;held&=kh;
  if(kd&(KEY_B|KEY_START))break;if((kd&KEY_Y)&&(kh&KEY_L)&&(kh&KEY_R))break;
  if(kd&KEY_SELECT){dbgOn=!dbgOn;NT=dbgOn?kTotalTabs:kPlayerTabs;if(tab>=NT)tab=0;sel=0;PSPNativeMemLog("[APP] debug tab %s",dbgOn?"shown":"hidden");}
  if(kd&KEY_L){tab=(tab+NT-1)%NT;sel=0;PSPNativeMemLog("[APP] tab %s",kTabNm[tab]);}if(kd&KEY_R){tab=(tab+1)%NT;sel=0;PSPNativeMemLog("[APP] tab %s",kTabNm[tab]);}
  const SAppTab&T=kTabs[tab];const int cnt=T.n;
  /* Up/Down = row, Left/X = value back, Right/A = value forward */
  if(kd&KEY_DUP)sel=(sel+cnt-1)%cnt;if(kd&KEY_DDOWN)sel=(sel+1)%cnt;
  if(sel>=cnt)sel=cnt-1;
  {const int it=T.r[sel].it,nn=mItems[it].n;const int dv=(kd&(KEY_A|KEY_DRIGHT))?1:(kd&(KEY_X|KEY_DLEFT))?-1:0;if(dv)val[it]=(val[it]+nn+dv)%nn;
   if(dv)PSPNativeMemLog("[APP] %s -> %s",T.r[sel].nm,mItems[it].lab[val[it]]);}
  /* touch: act on press (not while the opening combo is still held) */
  bool tdown=(kh&KEY_TOUCH)!=0;if(tdown&&!wasTouch){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)){
    if(y<kSaTabH){int t=x*NT/256;if(t>=0&&t<NT&&t!=tab){tab=t;sel=0;PSPNativeMemLog("[APP] tab %s",kTabNm[tab]);}}
    else{/* tap a row's value: left half back, right half forward; tap its name: select it (a second tap steps it forward) */
      const int r=(y-kSaListY)/kSaRowPitch,i=ltop+r;if(y>=kSaListY&&y<kSaFootY&&r<kSaRows&&i<cnt&&x<246){const bool was=sel==i;sel=i;const int it=T.r[i].it,nn=mItems[it].n;
       const int dv=x>=kSaValX?(x<(kSaValX+240)/2?-1:1):was?1:0;if(dv){val[it]=(val[it]+nn+dv)%nn;PSPNativeMemLog("[APP] touch %s -> %s",T.r[i].nm,mItems[it].lab[val[it]]);}}}}}
  wasTouch=tdown;
  /* top: dimmed game + title box with version */
  memcpy(img,base,PX*4);
  if(useGF()){static const SUiText kTopText={gtxt,gw,suiDrawS,gwS};suiAppTop(img,kTopText,P3DS_VERSION,__DATE__,kTabNm[tab],T.r[sel].nm,T.r[sel].tip);}
  else{menuBox(img,8,10,248,52,0x00703020u,0x00F0E0D0u);drawBig(img,16,18,"SETTINGS (PAUSED)",0x00F8F0E0u);drawBig(img,16,34,"SOULSILVER 3DS",0x00E0C8B0u);}
  /* bottom: the app (sharp text: recorded while drawn, shown by the 320x240 text layer; only with the GPU present) */
  static SBtxList*appTx;const bool txApp=mode&&gpu&&btxMode();if(txApp&&!appTx)appTx=(SBtxList*)calloc(1,sizeof(SBtxList));if(txApp&&appTx)btxBegin(*gBtx,bimg);
  SUiCell cells[kMaxTabRows];char labs[kMaxTabRows][24];
  for(int i=0;i<cnt;i++){const int it=T.r[i].it;prettyLab(labs[i],mItems[it].lab[val[it]],sizeof labs[i]);cells[i]={T.r[i].nm,labs[i],i==sel,val[it]!=old[it]};}
  if(sel<ltop)ltop=sel;if(sel>=ltop+kSaRows)ltop=sel-kSaRows+1;if(ltop>cnt-kSaRows)ltop=cnt>kSaRows?cnt-kSaRows:0;if(ltop<0)ltop=0;
  suiAppBottom(bimg,kSuiText,kTabNm,NT,tab,cells,cnt,ltop);
  if(txApp&&appTx){btxEnd(*gBtx,*appTx);if(appTx->gen!=txShownGen||txShownL!=appTx)btxLog("settings",appTx);btxShow(appTx);}else{if(gBtx)gBtx->on=false;P3DS_TxOn=0;}
  {extern int P3DS_GpuBotSame;P3DS_GpuBotSame=0;}
  if(mode&&gpu){P3DS_AppBase=base;P3DS_GpuPresent(img,bimg,mode,true,nullptr,gTopField,gTopFixed);P3DS_AppBase=nullptr;}
  else{P3DS_PresentDeferSettle();present(GFX_TOP,400,img,0);present(GFX_BOTTOM,320,bimg,0);gfxFlushBuffers();gfxSwapBuffers();}
  gspWaitForVBlank();
  if(menuAudioCfg()){static u64 mt;u64 nw=svcGetSystemTick();unsigned us=mt&&nw>mt?(unsigned)((nw-mt)/CPU_TICKS_PER_USEC):16667;mt=nw;if(us>66666)us=16667;PSPNativeSoundAdvance(us);}
 }
 for(int i=0;i<120&&aptMainLoop();i++){hidScanInput();if(!(hidKeysHeld()&(KEY_A|KEY_B|KEY_X|KEY_START|KEY_Y|KEY_L|KEY_R|KEY_TOUCH|KEY_DUP|KEY_DDOWN|KEY_DLEFT|KEY_DRIGHT)))break;gspWaitForVBlank();}
 free(base);P3DS_GpuInvalidateBot();int ch=0;for(int i=0;i<N;i++)if(val[i]!=old[i]){menuSet(i,val[i]);ch++;PSPNativeMemLog("[APP] saved %s=%s",mItems[i].key,mItems[i].lab[val[i]]);}
 P3DS_MenuOpen=0;PSPNativeMemLog("[APP] settings closed after %u ms, %d change(s)",(unsigned)((svcGetSystemTick()-t0)/CPU_TICKS_PER_MSEC),ch);
 tPrevEnd=svcGetSystemTick();secStart=0;secFrames=secG3=secComp=secGpu=secGame=secTris=0;secG3G=0;
}
/* ss3ds 0030 catch info: Y at a wild battle's command menu (catch_overlay=1) shows what the game knows about the foe.
   The snapshot is P3DS_CatchInfo (battle_controller_player.c hook, read-only); [0] = valid, [19] = battle counter. */
static void catchTick(){static int seen;volatile int*ci=P3DS_CatchInfo;
 if(!ci[0]||ci[19]==seen)return;seen=ci[19];
 PSPNativeMemLog("[CATCH] wild #%d Lv%d hp %d/%d nature %d ability %d IVs %d/%d/%d/%d/%d/%d catch rate %d %s%s",ci[1],ci[2],ci[3],ci[4],ci[7],ci[6],ci[9],ci[10],ci[11],ci[12],ci[13],ci[14],ci[15],ci[16]?"(caught before)":"(new)",ci[18]?" SHINY":"");
 if(ci[18]&&P3DS_CfgInt("catch_overlay",0)){P3DS_Toast("SHINY POKEMON!");PSPNativeMemLog("[CATCH] shiny alert");}}
/* 2026-11-19 battle Y screen, rework (Nathan: "total reworking, ugly, old text", "must not interrupt the battle at all", "Ultra Sun and Moon pretty").
   It is an OVERLAY now, not a modal loop: the game, the top screen, the music and the battle all keep running. Y (catch_overlay or the hunt
   counter on, command menu up) swaps the bottom picture for this screen; while it is up the game gets no buttons or touches (P3DS_CatchMask,
   psp_ctru.c / main3ds.c) and for a few frames after, until every key is released, so the B that closes it cannot also cancel a game menu.
   Pages (tabs on the screen): wild = INFO, CATCH, [HUNT], [DAMAGE]; trainer = FOE, PARTY, [DAMAGE]. Tap a tab, swipe, Left/Right or L/R to
   change page; B, A, Y, Start, ZR or the X chip close it. Drawing lives in ss3ds_catchui.h (sharp native text through the same recorder
   as the settings app); this file only gathers the snapshots and runs the input. Logs: [CATCH] open / page / close with the battle frames passed. */
#include "ss3ds_catchui.h"
extern "C" volatile int P3DS_FoeInfo[40];
extern "C" volatile int P3DS_DmgInfo[32];
static const char*cStatus(int st){return (st&7)?"SLP":(st&0x20)?"FRZ":(st&0x40)?"PAR":(st&0x10)?"BRN":(st&0x88)?"PSN":"";}
static void cFill(u32*b,int x0,int y0,int x1,int y1,u32 c){for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)suiPx(b,x,y,c);}
static void cBar(u32*b,int x,int y,int w,int hp,int mx){cFill(b,x-1,y-1,x+w+1,y+7,SUI_RGB(8,12,24));cFill(b,x,y,x+w,y+6,SUI_RGB(52,60,84));
 if(mx<=0||hp<=0)return;int f=hp*w/mx;if(f<1)f=1;const int pc=hp*100/mx;cFill(b,x,y,x+f,y+6,pc>50?SUI_RGB(64,216,96):pc>20?SUI_RGB(240,200,48):SUI_RGB(232,64,56));}
/* battery_warn=0 (default off, Battle tab "Low battery warning"; Platinum run 119): every 10 s the 3DS battery level (PTMU, 0-5);
   at 1 or less and not charging: a toast every minute and the hunt counters are written to the SD at once. */
static void batteryTick(){static u64 last;static int inited,warned;const u64 now=svcGetSystemTick();
 if(last&&now-last<10000ull*CPU_TICKS_PER_MSEC)return;last=now;if(!P3DS_CfgInt("battery_warn",0)){warned=0;return;}
 if(!inited){inited=R_SUCCEEDED(ptmuInit())?1:-1;PSPNativeMemLog("[BATTERY] ptmu %s",inited>0?"ok":"failed");}if(inited<0)return;
 u8 lv=5,ch=0;if(R_FAILED(PTMU_GetBatteryLevel(&lv))||R_FAILED(PTMU_GetBatteryChargeState(&ch)))return;
 if(lv>1||ch){warned=0;return;}
 if(warned++%6==0){P3DS_Toast("BATTERY LOW: SAVE NOW");P3DS_HuntFlush();PSPNativeMemLog("[BATTERY] low battery (level %u), hunt.txt written",(unsigned)lv);}}
static int hintMultCb(int a,int d){return hintMult(a,d);}
struct CyState{bool open,release,trainer,tPrev,zrPrev,field;/* field: the overworld HUNT STATS screen (hsOpen below), not the battle Y screen */int pg,n,kinds[4];u32 key;u64 t0;unsigned frames;u32*img;SBtxList*tx;int tx0,ty0,tx1,ty1;};
static CyState cy;
struct CyData{cc::Wild w;cc::Foe fo;cc::Dmg dm;cc::Hunt hu;char wn[24],wab[24],fn[24],fab[24],dn[24],hn[24];bool huntPg,dmgPg;};
static void cyGather(CyData&D,bool*trainer,int*kinds,int*n){
 static const char*const nat[25]={"Hardy","Lonely","Brave","Adamant","Naughty","Bold","Docile","Relaxed","Impish","Lax","Timid","Hasty","Serious","Jolly","Naive","Modest","Mild","Quiet","Bashful","Rash","Calm","Gentle","Sassy","Careful","Quirky"};
 for(int i=0;i<20;i++)D.w.c[i]=P3DS_CatchInfo[i];for(int i=0;i<40;i++)D.fo.f[i]=P3DS_FoeInfo[i];for(int i=0;i<32;i++)D.dm.d[i]=P3DS_DmgInfo[i];
 const int*c=D.w.c;const int*f=D.fo.f;const int*d=D.dm.d;const bool tr=!c[0]&&f[0];*trainer=tr;
 D.huntPg=!tr&&P3DS_HuntOn()&&c[1]>0;D.dmgPg=P3DS_CfgInt("dmg_check",0)&&d[0];
 snprintf(D.wn,sizeof D.wn,"%s",c[1]>0&&c[1]<494?kP3dsSpec[c[1]]:"?");D.w.name=D.wn;D.w.ability=c[6]>=0&&c[6]<124?kP3dsAbil[c[6]]:"?";D.w.nature=nat[((unsigned)c[7])%25];
 D.w.metOn=P3DS_CfgInt("hunt_counter",0)!=0;D.w.met=D.w.metOn?P3DS_HuntCount(c[1]):0;
 snprintf(D.fn,sizeof D.fn,"%s",f[4]>0&&f[4]<494?kP3dsSpec[f[4]]:"?");D.fo.name=D.fn;D.fo.ability=f[9]>=0&&f[9]<124?kP3dsAbil[f[9]]:"?";
 D.fo.moves=kP3dsMove;D.fo.nMoves=468;D.fo.spec=kP3dsSpec;D.fo.nSpec=494;D.fo.moveType=nullptr;
 snprintf(D.dn,sizeof D.dn,"%s",d[17]>0&&d[17]<494?kP3dsSpec[d[17]]:"?");D.dm.foeName=D.dn;D.dm.moves=kP3dsMove;D.dm.nMoves=468;D.dm.mult=hintMultCb;
 if(D.huntPg){const P3DS_HuntRec&r=*P3DS_HuntGet(c[1]);const int odds=P3DS_HuntRateOdds();snprintf(D.hn,sizeof D.hn,"%s",D.wn);
  D.hu={D.hn,r.enc,r.streak,r.resets,r.shinies,r.secs,r.start,r.lastShinyAt,odds,P3DS_HuntEncFor(0.5,odds),P3DS_HuntEncFor(0.9,odds),P3DS_HuntChanceBy(r.streak,odds),P3DS_Cheat(2)!=0};}
 int k=0;if(tr){kinds[k++]=cc::P_FOE;kinds[k++]=cc::P_PARTY;}else{kinds[k++]=cc::P_INFO;kinds[k++]=cc::P_CATCH;if(D.huntPg)kinds[k++]=cc::P_HUNT;}
 if(D.dmgPg)kinds[k++]=cc::P_DMG;*n=k;}
static u32 cyHash(const CyData&D,int pg){u32 h=2166136261u^(u32)pg;auto mx=[&](const int*a,int n){for(int i=0;i<n;i++){h^=(u32)a[i];h*=16777619u;}};mx(D.w.c,20);mx(D.fo.f,40);mx(D.dm.d,32);
 h^=D.huntPg?(u32)(D.hu.enc*31+D.hu.streak):0;h*=16777619u;return h;}
static void cyClose(const char*why){if(!cy.open)return;cy.open=false;cy.release=true;P3DS_CatchMask=1;free(cy.img);cy.img=nullptr;P3DS_GpuInvalidateBot();P3DS_TxOn=0;txShownL=nullptr;
 if(cy.field)BLINV; /* the field panel picture is recomposed on the next present */
 PSPNativeMemLog("%s screen closed (%s) after %u ms, %u %s frames ran underneath, keys held back until released",cy.field?"[HSTAT] stats":"[CATCH]",why,(unsigned)((svcGetSystemTick()-cy.t0)/CPU_TICKS_PER_MSEC),cy.frames,cy.field?"field":"battle");}
static void cyOpen(){if(cy.open)return;static CyData D;bool tr;cyGather(D,&tr,cy.kinds,&cy.n);cy.img=(u32*)malloc(256*192*4);if(!cy.img){PSPNativeMemLog("[CATCH] no memory for the screen (%u bytes)",256u*192u*4u);return;}
 cy.open=true;cy.field=false;cy.release=false;cy.trainer=tr;cy.pg=0;cy.key=0;cy.frames=0;cy.t0=svcGetSystemTick();cy.tPrev=hidKeysHeld()&KEY_TOUCH;cy.zrPrev=true;P3DS_CatchMask=1;
 const int*c=D.w.c;const int*f=D.fo.f;
 PSPNativeMemLog("[CATCH] screen opened as an overlay, the battle keeps running (%s #%d, %d pages)",tr?"trainer foe":"wild",tr?f[4]:c[1],cy.n);
 if(tr)PSPNativeMemLog("[CATCH] foe Lv%d hp %d/%d status %d ability %d moves %d/%d/%d/%d pp %d/%d/%d/%d party %d",f[5],f[6],f[7],f[8],f[9],f[11],f[12],f[13],f[14],f[15],f[16],f[17],f[18],f[2]);
 if(D.dmgPg){const int*d=D.dm.d;PSPNativeMemLog("[DMG] me Lv%d atk %d spa %d spe %d st %d types %d/%d | foe #%d Lv%d def %d spd %d spe %d hp %d/%d st %d types %d/%d | moves %d/%d/%d/%d types %d/%d/%d/%d power %d/%d/%d/%d",d[2],d[3],d[4],d[5],d[6],d[7],d[8],d[17],d[9],d[10],d[11],d[12],d[13],d[30],d[16],d[14],d[15],d[18],d[19],d[20],d[21],d[22],d[23],d[24],d[25],d[26],d[27],d[28],d[29]);}}
/* every present while it is up: returns the picture to show on the bottom screen (nullptr = the game's own). txOk = the sharp text layer can be used */
static const u32*hsFrame(bool txOk);static void hsInput(u32 kd,u32 kh);
static const u32*cyFrame(bool txOk){
 if(!cy.open)return nullptr;
 if(cy.field)return hsFrame(txOk);
 if(P3DS_InField||!(P3DS_CatchInfo[0]||P3DS_FoeInfo[0])){cyClose("battle moved on");return nullptr;}
 static CyData D;bool tr;int kinds[4],n;cyGather(D,&tr,kinds,&n);if(tr!=cy.trainer||n!=cy.n){cy.trainer=tr;cy.n=n;if(cy.pg>=n)cy.pg=0;}memcpy(cy.kinds,kinds,sizeof kinds);
 if(cy.pg>=cy.n)cy.pg=0;cy.frames++;
 const u32 key=cyHash(D,cy.pg)^(txOk?0x9E3779B9u:0);
 if(key!=cy.key||!cy.tx){cy.key=key;if(!cy.tx)cy.tx=(SBtxList*)calloc(1,sizeof(SBtxList));
  const bool rec=txOk&&cy.tx;if(rec)btxBegin(*gBtx,cy.img);const SUiText&T=rec?kSuiText:SUiText{suiDraw,gw,suiDrawS,gwS};const int k=cy.kinds[cy.pg];
  switch(k){case cc::P_INFO:cc::wildInfo(cy.img,T,D.w,cy.n,cy.kinds,cy.pg);break;case cc::P_CATCH:cc::wildCatch(cy.img,T,D.w,cy.n,cy.kinds,cy.pg);break;
   case cc::P_HUNT:cc::huntPage(cy.img,T,D.hu,cy.n,cy.kinds,cy.pg);break;case cc::P_DMG:cc::dmgPage(cy.img,T,D.dm,cy.n,cy.kinds,cy.pg);break;
   case cc::P_FOE:cc::foePage(cy.img,T,D.fo,cy.n,cy.kinds,cy.pg);break;default:cc::partyPage(cy.img,T,D.fo,cy.n,cy.kinds,cy.pg);}
  if(rec){btxEnd(*gBtx,*cy.tx);btxLog("battle Y screen",cy.tx);}else{if(gBtx)gBtx->on=false;}}
 if(txOk&&cy.tx)btxShow(cy.tx);else P3DS_TxOn=0;
 P3DS_OvN=0;return cy.img;}
/* input, once per present while it is up (hid state, the game is masked from these keys by P3DS_CatchMask) */
static void cyInput(u32 kd,u32 kh){
 if(!cy.open)return;
 if(cy.field){hsInput(kd,kh);return;}
 const bool zrEdge=(kh&KEY_ZR)&&!cy.zrPrev;cy.zrPrev=(kh&KEY_ZR)!=0;
 if((kd&(KEY_B|KEY_A|KEY_Y|KEY_START))||zrEdge){cyClose("button");return;}
 int np=cy.pg;if(cy.n>1){if(kd&(KEY_RIGHT|KEY_R|KEY_DRIGHT))np=(cy.pg+1)%cy.n;if(kd&(KEY_LEFT|KEY_L|KEY_DLEFT))np=(cy.pg+cy.n-1)%cy.n;}
 const bool tNow=(kh&KEY_TOUCH)!=0;
 if(tNow){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)){if(!cy.tPrev){cy.tx0=x;cy.ty0=y;}cy.tx1=x;cy.ty1=y;}}
 else if(cy.tPrev){const int dx=cy.tx1-cy.tx0,dy=cy.ty1-cy.ty0;
  if(cy.n>1&&(dx>=36||dx<=-36)&&(dy<40&&dy>-40))np=dx<0?(cy.pg+1)%cy.n:(cy.pg+cy.n-1)%cy.n;
  else if(dx<10&&dx>-10&&dy<10&&dy>-10){const int h=cc::hit(cy.n,cy.tx0,cy.ty0);if(h==-2){cyClose("X tapped");cy.tPrev=false;return;}if(h>=0&&h<cy.n)np=h;}}
 cy.tPrev=tNow;
 if(np!=cy.pg){cy.pg=np;PSPNativeMemLog("[CATCH] page %d/%d: %s",np+1,cy.n,cc::kPageName[cy.kinds[np]]);}}
/* after it closed: keep the game masked until every key and the stylus are up, so the closing press never reaches the game as a new press */
static void cyTick(u32 kh){if(cy.release&&!cy.open){const u32 m=KEY_A|KEY_B|KEY_X|KEY_Y|KEY_L|KEY_R|KEY_ZL|KEY_ZR|KEY_START|KEY_DUP|KEY_DDOWN|KEY_DLEFT|KEY_DRIGHT|KEY_TOUCH;if(!(kh&m)){cy.release=false;P3DS_CatchMask=0;}}}

/* 2026-11-19 FIGHT-menu type hint, prettier (Nathan: old, primitive, blocky): a glossy pill with an arrow and sharp native text in the gap under each
   move button. Same data and chart as before (hintMult); only the drawing changed. Falls back to the old 3x5 badge when the sharp text layer is off. */
static SBtxList*hintTx;static unsigned hintLogN;
// The move labels must use the same DS pixels as their buttons in ALL.
static bool hintSharpOn(){return !bottom1xCfg()&&btxMode();}
static bool hintSharpBegin(u32*img){if(!hintSharpOn())return false;if(!hintTx)hintTx=(SBtxList*)calloc(1,sizeof(SBtxList));if(!hintTx)return false;btxBegin(*gBtx,img);return true;}
static bool hintSharpDraw(u32*img,int x0,int y0,int m){
 const char*t=m==0?"No effect":m==1?"Resist x1/4":m==2?"Resist x1/2":m==8?"Super x2":"Super x4";
 const u32 c=m==0?SUI_RGB(110,116,132):m<4?SUI_RGB(208,86,62):m==8?SUI_RGB(48,168,84):SUI_RGB(30,192,70);
 const int tw=btxDsW(t,false),pw=tw+22,px=x0+120-4-pw,py=y0-2,ph=10;
 cc::pillBase(img,px,py,px+pw,py+ph,c);
 if(m==0)cc::cross(img,px+5,py+2,SUI_RGB(255,255,255));else if(m<4)cc::triDn(img,px+5,py+3,SUI_RGB(255,255,255));else cc::triUp(img,px+5,py+3,SUI_RGB(255,255,255));
 btxText(*gBtx,img,px+16,py-1,t,SUI_RGB(255,255,255),cc::mixc(c,SUI_RGB(0,0,0),150),false);
 if(hintLogN<3){hintLogN++;PSPNativeMemLog("[HINT] sharp pill \"%s\" at DS %d,%d (%d wide)",t,px,py,pw);}
 return true;}
static void hintSharpEnd(bool began){if(!began||!hintTx)return;btxEnd(*gBtx,*hintTx);btxShow(hintTx);}
/* 2026-12-30 last_ball (hook 0363): while the wild battle command menu is up, a button in the gap between FIGHT and BAG (DS y 128..145) shows
   what R throws, like the quick ball button of Sun and Moon: R key, the ball's own bag sprite, name and count. P3DS_BallHint = {item id, count,
   menu number}. battle_input.c reads the sprite (item_icon NCGR/NCLR) into P3DS_BallChr/P3DS_BallPal and then sets P3DS_BallIcon to its item
   id. A tap on it throws too: P3DS_BallTagW = its right edge in DS pixels, 0 while it is not shown. */
extern "C" { extern volatile int P3DS_BallMenu,P3DS_BallHint[3],P3DS_BallIcon,P3DS_BallTagW; extern unsigned char P3DS_BallChr[0x400],P3DS_BallPal[0x400]; }
static bool ballSprite(uint32_t*out){ /* the 20x20 middle (2..21) of the 32x32 picture; every ball is 18 to 20 pixels wide in there */
 const uint8_t*c=pgSect(P3DS_BallChr,sizeof P3DS_BallChr,"RAHC"),*p=pgSect(P3DS_BallPal,sizeof P3DS_BallPal,"TTLP");if(!c||!p)return false;
 const uint8_t*C=c+8+pgU32(c+28),*P=p+8+pgU32(p+20);if(pgU32(c+24)<512||C+512>P3DS_BallChr+sizeof P3DS_BallChr||P+32>P3DS_BallPal+sizeof P3DS_BallPal)return false;
 for(int y=0;y<20;y++)for(int x=0;x<20;x++){const int X=x+2,Y=y+2,v=C[(Y/8*4+X/8)*32+(Y&7)*4+(X&7)/2]>>(4*(X&1))&15;const uint16_t k=pgU16(P+2*v);
  out[y*20+x]=v?SUI_RGB((k&31)*255/31,(k>>5&31)*255/31,(k>>10&31)*255/31)|0xFF000000u:0;}
 return true;}
static void drawBallHint(u32*img){
 P3DS_BallTagW=0;if(P3DS_BallMenu<=0||!P3DS_InBattle||P3DS_CatchMask||P3DS_BallHint[0]<=0)return;
 static const char*const kBall[17]={"","Master","Ultra","Great","Pok\xe9","Safari","Net","Dive","Nest","Repeat","Timer","Luxury","Premier","Dusk","Heal","Quick","Cherish"};
 static const char*const kApri[7]={"Fast","Level","Lure","Heavy","Love","Friend","Moon"};
 const int it=P3DS_BallHint[0],n=P3DS_BallHint[1];
 const char*nm=it<17?kBall[it]:it>=492&&it<=498?kApri[it-492]:"Last";char t[32];snprintf(t,sizeof t,"%s Ball x%d",nm,n);
 static uint32_t spr[400];static int sprIt;if(P3DS_BallIcon!=it)sprIt=0;else if(sprIt!=it)sprIt=ballSprite(spr)?it:-1;
 const bool pic=sprIt==it;
 static int seen;if(seen!=P3DS_BallHint[2]){const bool first=!seen;seen=P3DS_BallHint[2];if(first)PSPNativeMemLog("[BALL] button: R throws item %d (%s), sprite %s",it,t,pic?"ok":"missing");}
 const int py=130,ph=13;const u32 white=SUI_RGB(255,255,255),c=SUI_RGB(58,66,84),dk=SUI_RGB(40,44,56);
 const bool sharp=hintSharpBegin(img);const int tx=pic?38:20;char u[32];
 if(!sharp){toUpper(u,it==4?"Poke Ball":t,sizeof u);if(it==4)snprintf(u,sizeof u,"POKE BALL X%d",n);}
 const int x1=tx+(sharp?btxDsW(t,false):(int)strlen(u)*4)+7;
 cc::rrect(img,-8,py-1,x1+1,py+ph+1,8,dk,dk);cc::rrect(img,-8,py,x1,py+ph,7,cc::mixc(c,white,50),cc::mixc(c,SUI_RGB(0,0,0),50)); /* a tab that grows out of the left edge */
 cc::rrect(img,4,py+2,16,py+ph-2,3,white,SUI_RGB(214,218,226));
 if(sharp){
  btxText(*gBtx,img,8,py-1,"R",dk,SUI_RGB(230,233,238),false);
  btxText(*gBtx,img,tx,py-1,t,white,SUI_RGB(24,28,38),false);
 }else{drawTiny(img,9,py+4,"R",dk);drawTiny(img,tx,py+4,u,white);}
 if(pic)btxSprite(img,19,py-2,it,spr);
 hintSharpEnd(sharp);P3DS_BallTagW=x1;}
/* hunt_stats (Battle tab "HUNT STATS (ZR)"): ZR in the overworld opens the HUNT STATS screen. Reworked 2026-11-19 (Nathan: "needs the same
   overhaul as the y button in battle ... actually make it useful not kill the game"). It used to be a modal loop with its own presents: the
   whole game (field, music timing, the panel) stood still until it closed. Now it is the same OVERLAY as the battle Y screen (cy above,
   cy.field = true): the bottom picture is swapped in Present, the field keeps running, and the game only loses the buttons and the touch
   screen (P3DS_CatchMask) while it is up and until every key is released after it closes. Drawing: ss3ds_huntui.h. Data: the hunt.txt
   counters (hunt.c), read only. Pages HUNT / TOTALS / TOP / RECENT / SHINY; Up/Down on HUNT = other species. Closes itself if the field
   ends (battle, warp fade does not count: P3DS_InField stays), a menu opens or the console takes the bottom screen.
   Logs: [HSTAT] opened / page / species / closed (with the field frames that ran underneath). */
#include "ss3ds_huntui.h"
static const long kHsNone=-1000000000L;
static long hsKeyEnc(const P3DS_HuntRec&r){return r.enc>0?(long)r.enc:kHsNone;}
static long hsKeyStart(const P3DS_HuntRec&r){return r.start>0?(long)r.start:kHsNone;}
static long hsKeyBest(const P3DS_HuntRec&r){return r.shinies>0?-(long)r.lastShinyAt:kHsNone;}
/* the n species with the largest key (ties: lower species id first); returns how many were found */
static int hsTop(int n,int*out,long(*key)(const P3DS_HuntRec&)){
 static bool taken[P3DS_HUNT_SPECIES];memset(taken,0,sizeof taken);int cnt=0;
 for(int s=0;s<n;s++){long best=kHsNone;int bk=0;
  for(int k=1;k<P3DS_HUNT_SPECIES;k++){if(taken[k])continue;const long v=key(*P3DS_HuntGet(k));if(v==kHsNone)continue;if(!bk||v>best){best=v;bk=k;}}
  if(!bk)break;taken[bk]=true;out[cnt++]=bk;}
 return cnt;
}
static void hsName(char*o,int n,int sp){snprintf(o,n,"%s",sp>0&&sp<P3DS_HUNT_SPECIES?kP3dsSpec[sp]:"?");for(char*q=o;*q;q++)if(*q>='a'&&*q<='z')*q-=32;}
static bool hsHas(const P3DS_HuntRec&r){return r.enc||r.resets||r.shinies;}
static int hsSp; /* species shown on the HUNT page (0 = none recorded) */
static bool hsAll; /* Y on the HUNT page: Up/Down walks every species (to pin one not met yet), not only the recorded ones */
static unsigned hsArmed; /* RESET was tapped once: a second tap before this frame count clears the species (cy.frames) */
/* cheap fingerprint of everything the pages show; a change redraws the picture */
static u32 hsKey(int pg){u32 h=2166136261u^(u32)pg^((u32)hsSp<<8);auto mx=[&](int v){h^=(u32)v;h*=16777619u;};
 for(int k=1;k<P3DS_HUNT_SPECIES;k++){const P3DS_HuntRec&r=*P3DS_HuntGet(k);if(!hsHas(r))continue;mx(k);mx(r.enc);mx(r.resets);mx(r.shinies);mx(r.streak);}
 const P3DS_HuntRec&v=*P3DS_HuntGet(hsSp);mx(v.secs/60);mx(P3DS_HuntTarget());mx(P3DS_HuntPinned());mx(hsAll);mx(hsArmed>cy.frames);mx(P3DS_HuntRateOdds());mx(P3DS_Cheat(2)!=0);return h;}
static void hsGather(hs::Data&D){
 memset(&D,0,sizeof D);const int odds=P3DS_HuntRateOdds(),tg=P3DS_HuntTarget();
 hs::Tot&t=D.t;int luckSp=0,longSp=0,n=0,idx=0;
 for(int k=1;k<P3DS_HUNT_SPECIES;k++){const P3DS_HuntRec&r=*P3DS_HuntGet(k);if(!hsHas(r))continue;n++;if(k==hsSp)idx=n;
  t.met++;t.enc+=r.enc;t.resets+=r.resets;t.shinies+=r.shinies;t.secs+=r.secs;
  if(r.shinies&&(!luckSp||r.lastShinyAt<t.luckAt)){luckSp=k;t.luckAt=r.lastShinyAt;}
  if(r.streak>t.longN){t.longN=r.streak;longSp=k;}
  if(r.start&&(!t.start||r.start<t.start))t.start=r.start;}
 if(luckSp)hsName(t.luck,sizeof t.luck,luckSp);if(longSp)hsName(t.lng,sizeof t.lng,longSp);
 if(tg>0&&hsHas(*P3DS_HuntGet(tg))){hsName(t.cur,sizeof t.cur,tg);t.curStreak=P3DS_HuntGet(tg)->streak;}
 hs::View&v=D.v;
 const int pin=P3DS_HuntPinned();t.pinned=pin>0&&pin==tg;if(t.pinned&&!t.cur[0]){hsName(t.cur,sizeof t.cur,tg);t.curStreak=0;}
 v.all=hsAll;
 if(hsSp>0&&(hsAll||hsSp==pin||hsHas(*P3DS_HuntGet(hsSp)))){const P3DS_HuntRec&r=*P3DS_HuntGet(hsSp);hsName(v.name,sizeof v.name,hsSp);v.sp=hsSp;
  v.pinned=hsSp==pin;v.met=r.enc>0;v.armed=hsArmed>cy.frames;
  v.enc=r.enc;v.streak=r.streak;v.resets=r.resets;v.shinies=r.shinies;v.secs=r.secs;v.start=r.start;v.lastShinyAt=r.lastShinyAt;
  v.odds=odds;v.enc50=P3DS_HuntEncFor(0.5,odds);v.enc90=P3DS_HuntEncFor(0.9,odds);v.chance=P3DS_HuntChanceBy(r.streak,odds);v.cheat=P3DS_Cheat(2)!=0;
  v.target=hsSp==tg;v.idx=idx;v.nIdx=n;}
 int ids[6];
 D.top.n=hsTop(6,ids,hsKeyEnc);for(int i=0;i<D.top.n;i++){const P3DS_HuntRec&r=*P3DS_HuntGet(ids[i]);hsName(D.top.name[i],24,ids[i]);D.top.a[i]=r.enc;D.top.b[i]=r.shinies;}
 D.recent.n=hsTop(6,ids,hsKeyStart);for(int i=0;i<D.recent.n;i++){const P3DS_HuntRec&r=*P3DS_HuntGet(ids[i]);hsName(D.recent.name[i],24,ids[i]);D.recent.a[i]=r.start;D.recent.b[i]=r.enc;D.recent.c[i]=r.shinies;}
 D.shiny.n=hsTop(6,ids,hsKeyBest);for(int i=0;i<D.shiny.n;i++){const P3DS_HuntRec&r=*P3DS_HuntGet(ids[i]);hsName(D.shiny.name[i],24,ids[i]);D.shiny.a[i]=r.lastShinyAt;D.shiny.b[i]=r.shinies;}
}
static void hsOpen(){if(cy.open)return;cy.img=(u32*)malloc(256*192*4);if(!cy.img){PSPNativeMemLog("[HSTAT] no memory for the screen (%u bytes)",256u*192u*4u);return;}
 const int tg=P3DS_HuntTarget(),pin=P3DS_HuntPinned();hsSp=pin>0?pin:tg>0&&hsHas(*P3DS_HuntGet(tg))?tg:P3DS_HuntNext(0,1);hsAll=false;hsArmed=0;
 cy.open=true;cy.field=true;cy.release=false;cy.pg=hs::H_HUNT;cy.n=hs::H_N;cy.key=0;cy.frames=0;cy.t0=svcGetSystemTick();cy.tPrev=hidKeysHeld()&KEY_TOUCH;cy.zrPrev=true;P3DS_CatchMask=1;
 PSPNativeMemLog("[HSTAT] stats screen opened as an overlay, the field keeps running (species #%d, target #%d, pinned #%d, odds 1/%d)",hsSp,tg,pin,P3DS_HuntRateOdds());}
static const u32*hsFrame(bool txOk){
 if(!P3DS_InField){cyClose("left the field");return nullptr;}
 if(P3DS_MenuOpen||P3DS_ConsoleOnBottom()||P3DS_PanelPartyOn||P3DS_PanelPartyWant){cyClose("a menu took the screen");return nullptr;}
 cy.frames++;
 /* the fingerprint walks every species: every 15th frame is plenty (a new encounter cannot happen while the field is masked anyway) */
 if(cy.tx&&cy.key&&(cy.frames%15)!=1&&((cy.key&1u)==(txOk?1u:0u))){if(txOk)btxShow(cy.tx);else P3DS_TxOn=0;P3DS_OvN=0;return cy.img;}
 const u32 key=(hsKey(cy.pg)&~1u)|(txOk?1u:0u);
 if(key!=cy.key||!cy.tx){cy.key=key;if(!cy.tx)cy.tx=(SBtxList*)calloc(1,sizeof(SBtxList));
  static hs::Data D;const u64 tg=svcGetSystemTick();hsGather(D);
  const bool rec=txOk&&cy.tx;if(rec)btxBegin(*gBtx,cy.img);const SUiText&T=rec?kSuiText:SUiText{suiDraw,gw,suiDrawS,gwS};
  hs::page(cy.img,T,D,cy.pg);
  if(rec){btxEnd(*gBtx,*cy.tx);btxLog("hunt stats screen",cy.tx);}else{if(gBtx)gBtx->on=false;}
  static unsigned nLog;if(nLog++<12)PSPNativeMemLog("[HSTAT] drew %s page in %u us (%d species, %d encounters, %d shinies)",hs::kTab[cy.pg],(unsigned)((svcGetSystemTick()-tg)/CPU_TICKS_PER_USEC),D.t.met,D.t.enc,D.t.shinies);}
 if(txOk&&cy.tx)btxShow(cy.tx);else P3DS_TxOn=0;
 P3DS_OvN=0;return cy.img;}
/* HUNT page actions: Up/Down species, X pin/unpin, Y every species on/off, RESET (touch, twice) clears the shown species' counters */
static void hsStep(int dir,const char*how){int nx;
 if(hsAll){nx=hsSp+dir;if(nx<1)nx=P3DS_HUNT_SPECIES-1;if(nx>=P3DS_HUNT_SPECIES)nx=1;}else nx=P3DS_HuntNext(hsSp,dir);
 if(nx&&nx!=hsSp){hsSp=nx;hsArmed=0;cy.key=0;PSPNativeMemLog("[HSTAT] species #%d (%s%s)",hsSp,how,hsAll?", all species":"");}}
static void hsPinToggle(){if(hsSp<=0)return;const bool un=P3DS_HuntPinned()==hsSp;P3DS_HuntPin(un?0:hsSp);hsArmed=0;cy.key=0;
 PSPNativeMemLog("[HSTAT] %s species #%d",un?"unpinned":"pinned the hunt to",hsSp);P3DS_Toast(un?"HUNT UNPINNED":"HUNT SET");}
static void hsAllToggle(){hsAll=!hsAll;hsArmed=0;if(!hsAll&&hsSp>0&&!hsHas(*P3DS_HuntGet(hsSp))&&hsSp!=P3DS_HuntPinned()){const int t=P3DS_HuntTarget();hsSp=t>0&&hsHas(*P3DS_HuntGet(t))?t:P3DS_HuntNext(0,1);}
 if(hsAll&&hsSp<=0)hsSp=1;cy.key=0;PSPNativeMemLog("[HSTAT] all species %s",hsAll?"on":"off");}
static void hsResetTap(){const P3DS_HuntRec&r=*P3DS_HuntGet(hsSp);if(hsSp<=0||!(r.enc||r.resets||r.shinies))return;
 if(hsArmed>cy.frames){P3DS_HuntClear(hsSp);hsArmed=0;cy.key=0;P3DS_Toast("HUNT COUNTER RESET");PSPNativeMemLog("[HSTAT] species #%d counters reset",hsSp);
  if(!hsAll&&hsSp!=P3DS_HuntPinned()){const int nx=P3DS_HuntNext(hsSp,1);hsSp=nx;}}
 else{hsArmed=cy.frames+180;cy.key=0;PSPNativeMemLog("[HSTAT] reset armed for species #%d (tap again within 3 s)",hsSp);}}
static void hsInput(u32 kd,u32 kh){
 const bool zrEdge=(kh&KEY_ZR)&&!cy.zrPrev;cy.zrPrev=(kh&KEY_ZR)!=0;
 if((kd&(KEY_B|KEY_A|KEY_START))||zrEdge){cyClose("button");return;}
 if(hsArmed&&hsArmed<=cy.frames){hsArmed=0;cy.key=0;}
 int np=cy.pg;if(kd&(KEY_RIGHT|KEY_R|KEY_DRIGHT))np=(cy.pg+1)%cy.n;if(kd&(KEY_LEFT|KEY_L|KEY_DLEFT))np=(cy.pg+cy.n-1)%cy.n;
 if(kd&(KEY_X|KEY_Y)){if(cy.pg!=hs::H_HUNT){np=hs::H_HUNT;}else if(kd&KEY_X)hsPinToggle();else hsAllToggle();}
 if(cy.pg==hs::H_HUNT&&(kd&(KEY_UP|KEY_DUP|KEY_DOWN|KEY_DDOWN)))hsStep((kd&(KEY_UP|KEY_DUP))?-1:1,"D-pad");
 const bool tNow=(kh&KEY_TOUCH)!=0;
 if(tNow){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)){if(!cy.tPrev){cy.tx0=x;cy.ty0=y;}cy.tx1=x;cy.ty1=y;}}
 else if(cy.tPrev){const int dx=cy.tx1-cy.tx0,dy=cy.ty1-cy.ty0;
  if((dx>=36||dx<=-36)&&(dy<40&&dy>-40))np=dx<0?(cy.pg+1)%cy.n:(cy.pg+cy.n-1)%cy.n;
  else if(cy.pg==hs::H_HUNT&&(dy>=30||dy<=-30)&&dx<30&&dx>-30)hsStep(dy>0?-1:1,"swipe");
  else if(dx<10&&dx>-10&&dy<10&&dy>-10){const int h=cc::hit(cy.n,cy.tx0,cy.ty0);if(h==-2){cyClose("X tapped");cy.tPrev=false;return;}if(h>=0&&h<cy.n)np=h;
   else if(cy.pg==hs::H_HUNT){const int bt=hs::btnHit(cy.tx0,cy.ty0);if(bt==0)hsPinToggle();else if(bt==1)hsAllToggle();else if(bt==2)hsResetTap();}}}
 cy.tPrev=tNow;
 if(np!=cy.pg){cy.pg=np;cy.key=0;PSPNativeMemLog("[HSTAT] page %d/%d: %s",np+1,cy.n,hs::kTab[np]);}}
extern "C" int PSPNativeRenderBegin(){if(!initialized||openFrame)return -1;openFrame=true;G3SIM_DrawCleanUp();P3DS_G3BeginFrame();return 0;}
/* Precompute pixel coverage for the exact box filter. Geometry rarely changes,
 * so division is confined to setup rather than the scanline loops. */
struct PanelFilterSpan {
    int first, last, firstWeight, lastWeight;
};

static void panelFilterSpans(PanelFilterSpan *spans, int source, int dest) {
    for (int i = 0; i < dest; i++) {
        const int begin = i * source, end = begin + source;
        const int first = begin / dest, last = (end - 1) / dest;
        spans[i] = {first, last, first == last ? source : (first + 1) * dest - begin,
                    end - last * dest};
    }
}

static void ppFinalResample(const u32 *snap, int sourceHeight, u32 *out, int fw, int fh) {
    static PanelFilterSpan cols[256], rows[256];
    static int cachedWidth, cachedHeight, cachedSourceHeight;
    static u16 tmp[192 * 256 * 3];
    if (fw != cachedWidth) {
        panelFilterSpans(cols, 256, fw);
        cachedWidth = fw;
    }
    if (fh != cachedHeight || sourceHeight != cachedSourceHeight) {
        panelFilterSpans(rows, sourceHeight, fh);
        cachedSourceHeight = sourceHeight;
        cachedHeight = fh;
    }
    for (int y = 0; y < sourceHeight; y++) {
        const u32 *src = snap + y * 256;
        u16 *dst = tmp + y * fw * 3;
        for (int x = 0; x < fw; x++) {
            const auto &span = cols[x];
            unsigned r = 0, g = 0, b = 0;
            for (int i = span.first; i <= span.last; i++) {
                const int weight = i == span.first ? span.firstWeight :
                                   i == span.last ? span.lastWeight : fw;
                const u32 c = src[i];
                r += (c & 255) * weight;
                g += ((c >> 8) & 255) * weight;
                b += ((c >> 16) & 255) * weight;
            }
            dst[x * 3] = r;
            dst[x * 3 + 1] = g;
            dst[x * 3 + 2] = b;
        }
    }
    for (int y = 0; y < fh; y++) {
        const auto &span = rows[y];
        for (int x = 0; x < fw; x++) {
            unsigned r = 0, g = 0, b = 0;
            for (int i = span.first; i <= span.last; i++) {
                const int weight = i == span.first ? span.firstWeight :
                                   i == span.last ? span.lastWeight : fh;
                const u16 *c = tmp + (i * fw + x) * 3;
                r += c[0] * weight;
                g += c[1] * weight;
                b += c[2] * weight;
            }
            const unsigned area = 256 * sourceHeight;
            r = (r + area / 2) / area;
            g = (g + area / 2) / area;
            b = (b + area / 2) / area;
            out[y * 256 + x] = (r << 24) | (g << 16) | (b << 8) | 0xFFu;
        }
    }
}
static unsigned ppTapF,ppTapQ;static int ppLatPend; /* run 141: tab-tap frame / latency log pending; ppTapQ (2026-11-18): frame of a tab tap that waited for a swap or a busy menu, so the latency line counts from the finger */

extern "C" int P3DS_GcComposeB(const u8*,const u8*,const u8*,const u16*,const u16*,const u16*,u32*,unsigned*);
static void composeGpuB(int mode){
 bGpuFrame=bGpuVerify=false;if(!mode||!engineB.Enabled||bHideB||P3DS_MenuOpen)return;
 if(mode==2&&!bGpuCheck)bGpuCheck=(u32*)memalign(64,256*256*4);
 u32*out=mode==2?bGpuCheck:display[1];if(!out)return;
 /* Preserve the held field before the shared compositor target is reused. */
 holdSync();P3DS_GcFinish();unsigned why=0;
 const u64 t=svcGetSystemTick();int ok=P3DS_GcComposeB(PSPNative_GfxRegisters+0x1000,GPU::VRAMFlat_BBG,GPU::VRAMFlat_BOBJ,(const u16*)(GPU::Palette+1024),(const u16*)(GPU::Palette+1536),(const u16*)(GPU::OAM+1024),out,&why);
 static unsigned frames,good,reasons[16];static u64 ticks;ticks+=svcGetSystemTick()-t;frames++;good+=ok!=0;
 if(why)for(unsigned k=0;k<16;k++)reasons[k]+=(why>>k)&1;
 if(ok){bGpuFrame=mode==1;bGpuVerify=mode==2;}
 if(frames%300==0){PSPNativeMemLog("[GCB] frames=%u composed=%u avg=%u us/frame rejects dm=%u forceblank=%u window=%u affineBG=%u extpal=%u blend=%u affineOBJ=%u objmode=%u fade=%u",frames,good,(unsigned)(ticks/CPU_TICKS_PER_USEC/frames),reasons[0],reasons[1],reasons[2],reasons[4],reasons[6],reasons[7],reasons[10],reasons[11],reasons[15]);}
}
static void verifyGpuB(){if(!bGpuVerify||!bGpuCheck)return;
 static unsigned count,badFrames,badPixels,maxDiff;unsigned bad=0,mx=0;
 for(unsigned i=0;i<256*192;i++){u32 a=display[1][i],b=bGpuCheck[i];if((a^b)&0xFFFFFFu){bad++;for(unsigned shift=0;shift<24;shift+=8){int d=(int)((a>>shift)&255)-(int)((b>>shift)&255);if(d<0)d=-d;if((unsigned)d>mx)mx=d;}}}
 if(titleWideValid&&P3DS_GcTitleWideValid)for(unsigned i=0;i<64*192;i++){u32 a=titleStrips[i],b=P3DS_GcTitleStrips[i];if((a^b)&0xFFFFFF00u){bad++;for(unsigned sh=8;sh<=24;sh+=8){int d=(int)((a>>sh)&255)-(int)((b>>sh)&255);if(d<0)d=-d;if((unsigned)d>mx)mx=d;}}}
 count++;badFrames+=bad!=0;badPixels+=bad;if(mx>maxDiff)maxDiff=mx;
 if(count%120==0)PSPNativeMemLog("[GCBVERIFY] checked=%u differing_frames=%u differing_pixels=%u max_channel=%u",count,badFrames,badPixels,maxDiff);
}
extern "C" volatile int P3DS_PanelBagOpening;
static int sFieldHoldOk;
static int PresentFrame(bool);
/* sharp game text: the text tiles that sprites show were taken out for this present's picture only (P3DS_GtSync); the printed
   tiles go back before the game runs again, on every way out of the present */
static int Present(bool w){const int r=PresentFrame(w);P3DS_GtObjRestore();return r;}
extern "C" void P3DS_ReportGap(unsigned,unsigned,unsigned,unsigned);
static int PresentFrame(bool){
 if(!openFrame)return -1;
 const u64 presentStart=svcGetSystemTick();
 P3DS_Crumb("present-start",nullptr);
 allocBufs();
 const u64 textStart=svcGetSystemTick();
 P3DS_GtSync(gtOkPrev);P3DS_GtWidePlan=nullptr; /* sharp game text: text whose screen could not show it last present goes back into VRAM before this compose */
 const u64 prefetchStart=svcGetSystemTick();
 P3DS_RomCachePumpC(); /* run 51 zone_prefetch: adopt staged blocks on the game thread */
 const u64 prefetchEnd=svcGetSystemTick();
 if(earlyCfg<0){earlyCfg=1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"early_b=%d",&x)==1)earlyCfg=x!=0;fclose(f);}PSPNativeMemLog("[2D] early_b=%d",earlyCfg);}
 P3DS_TitleWideRequested=P3DS_InTitle&&titleCleanCfg()==2;P3DS_GcTitleWideValid=0;
 // Use the DS scanline compositor for the Pokewalker screens to avoid GPU tile seams.
 const bool pokewalker = P3DS_InPokewalker != 0;
 const int gpuBModeFrame=(!P3DS_InField&&!pokewalker)?gpuBCfg():0;bGpuFrame=bGpuVerify=false;titleWideValid=false;
 bool earlyB=false;
 if(!gpuBModeFrame&&earlyCfg&&engineBAsync()&&stealCfg!=1&&c1Mode!=1){unsigned pw=reg16(0x304);
  mapMemory();engineB.Enabled=(pw&512)!=0;bindRegisters(engineB,0x1000);FrameStart(engineB);bPower=pw;bRightSrc=nullptr;
  bEarly=true;earlyB=true;earlyN++;bPost();}
 const u64 flushStart=svcGetSystemTick();
 G3SIM_FlushDeferred();openFrame=false;
 const u64 flushEnd=svcGetSystemTick();
 unsigned power=reg16(0x304),a=reg32(0);
 u64 t0=svcGetSystemTick();unsigned g3us=P3DS_G3LastUs();
 {u32 kd=hidKeysUp(),kh=hidKeysHeld();if((kd&KEY_START)&&(kh&KEY_L)&&(kh&KEY_R)&&!P3DS_ResetSeen){fpsOn=!fpsOn;/* run 53: on release, not after the soft-reset combo */P3DS_Toast(fpsOn?"FPS ON":"FPS OFF");}}
 if((reg32(0x64)&0x80000000u)||((a>>16)&3)==3){static int once;if(!once++)printf("[NATIVE-RENDER] display capture/FIFO unsupported (ignored)\n");}
 /* run 42 [STEREO] diag (stereo only): display capture is NOT implemented. Log (max 1 line / 15 frames) whenever
    capture is enabled, the display mode is not "normal", or engine A shows large OBJs (>=32x32, e.g. a Pokemon drawn as
    2D sprites): a 2D copy of something the 3D engine also draws gets zero disparity -> doubled image in 3D. */
 if(p3dsSlider()>0.0f){static unsigned lastF;unsigned cap=reg32(0x64),dm=(a>>16)&3;unsigned big=0;
  if(a&(1u<<12)){const u16*o=(const u16*)s_HW_OAM;for(int i=0;i<128;i++){u16 a0=o[i*4],a1=o[i*4+1];if((a0&0x300)==0x200)continue;unsigned shape=a0>>14,size=a1>>14;
    static const u8 W[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}},H[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};if(shape<3&&W[shape][size]>=32&&H[shape][size]>=32)big++;}}
  if(((cap&0x80000000u)||dm!=1||big)&&frames-lastF>=15){lastF=frames;PSPNativeMemLog("[STEREO] f=%u dispcntA %08x mode %u capcnt %08x bigOBJ %u bg0cnt %04x 3Dpolys %u",frames,a,dm,cap,big,reg16(8),P3DS_G3LastTris());}}
 const bool excl=compExcl();s32 oldPrio=0x30;if(excl){svcGetThreadPriority(&oldPrio,CUR_THREAD_HANDLE);svcSetThreadPriority(CUR_THREAD_HANDLE,0x18);}
 if(P3DS_GpuComposeCfg()==1){gcAnalyze(0,P3DS_InField);gcAnalyze(1,P3DS_InField);}
 u32 hash0=P3DS_FpsTweaks()>=5?0:stateHash();  /* level 5: the mid-composite change check is a diagnostic only */
 if(!earlyB){mapMemory();engineB.Enabled=(power&512)!=0;bindRegisters(engineB,0x1000);} /* early_b: already mapped; the worker may be reading it */
 /* run 128 panel_party: hook 0202 skips the party fade-in, so engine A keeps the field->party fade-to-black in MASTER_BRIGHT (0x6c) and the party list rendered pure black (run 126: bot rgbNz=0). Clear it while the party is in the panel. */
 // Hook 0256 marks an embedded Pokégear and identifies apps with an upper dialogue window.
 const bool gearInPanel=P3DS_PanelPartyOn>=2;
 const bool gearTextStrip=P3DS_PanelPartyOn==2;
 if(P3DS_PanelPartyOn&&!gearInPanel&&!P3DS_InField){*(volatile u16*)(PSPNative_GfxRegisters+0x6c)=0;*(volatile u16*)(PSPNative_GfxRegisters+0x106c)=0;}
 engineA.Enabled=(power&2)!=0;bindRegisters(engineA,0);hbSnap();
 /* run 76 display capture through the renderer's own DoCapture (melonDS): source A = 2D+3D composite or 3D, source B =
    VRAM, blend A/B. Motion blur at Spear Pillar (Dialga/Palkia) shows VRAM C fed by capture; ignored it was black. */
 {const u32 cc=reg32(0x64);const int cm=P3DS_CfgInt("display_capture",1);engineA.CaptureCnt=cm==1?cc:0;engineA.CaptureLatch=cm==1&&(cc&0x80000000u)&&engineA.Enabled;}
 /* per-vertex stereo (g3soft rendered both eyes) if it was enabled at frame start; else flat-layer fallback */
 {static unsigned diagN;if(++diagN%120==0&&!G3G_DirectPending()){unsigned n=0;for(unsigned i=0;i<256*192;i++)if(GPU3D::NativeFrame[i]>>24)n++;
   printf("[3DLAYER] dispcntA %08x powcnt %04x 3D px alpha>0 %u bg0cnt %04x blend %04x/%04x\n",reg32(0),power,n,reg16(8),reg16(0x50),reg16(0x52));}}
 const bool async = engineBAsync();
 // Engine A's 2D result is discarded while the Bag displays B below the held field.
 const bool hidePanelTop = async && P3DS_PanelPartyOn && !gearInPanel && !P3DS_InField &&
     sFieldHoldOk && (power & 0x8000) && !P3DS_MenuOpen &&
     !P3DS_ConsoleOnBottom() && !(reg32(0x64) & 0x80000000u) &&
     P3DS_GpuComposeCfg() == 2;
 u32*rightEye=P3DS_G3RightEye();
 int sd=rightEye?0:stereoShift(P3DS_ScaleMode());bool stereo=(rightEye||sd)&&(power&0x8000)&&engineA.Enabled;
 if(stereo&&!rightEye&&!hidePanelTop){G3G_DirectResolveWhy(1);shift3D(-sd);}  /* gpu_direct3d: shift3D edits NativeFrame on the CPU */
 FrameStart(engineA);if(!earlyB)FrameStart(engineB);renderer.SetFramebuffer(raw[0],raw[1]);
 composeGpuB(gpuBModeFrame);
 static int par3d=-1;if(par3d<0){par3d=1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");int x;char l[64];if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"stereo2d_par=%d",&x)==1)par3d=x!=0;fclose(f);}PSPNativeMemLog("[2D] stereo right eye on core 2: %d",par3d);}
 const int gcMode=pokewalker?0:P3DS_GpuComposeCfg();
 const bool gcSt=!hbOn&&!hidePanelTop&&gcMode==2&&stereo&&rightEye&&(P3DS_InField||gcStNfCfg())&&engineA.Enabled&&gcStereoCfg()&&gcEligible();
 bool rightPar=!hidePanelTop&&async&&par3d&&stereo&&rightEye&&!gcSt;
 if(stereo&&!gcSt)G3G_DirectResolveWhy(2);  /* gpu_direct3d: the CPU right-eye worker (core 2) is about to read the right eye */
 if(rightPar){memcpy((void*)&engineA2,(const void*)&engineA,sizeof engineA);engineA2.CaptureCnt=0;engineA2.CaptureLatch=false;}
 /* run 55 stereo_2d=1 (default): outside the overworld (battles, menus, title) the right eye's 2D background layers
    get depth by BG priority: priority 3 (back) = the far-3D disparity (2 x shift), priority 2 = 1.5 x, priorities 0-1
    (text boxes, menus, HUD) and sprites stay at the screen plane. Text-mode BGs only (affine/bitmap untouched).
    Overworld unchanged (its BG overlays sit in front of the 3D world). */
 bdMask=0;bdSplit=kBattleSplitY;
 if(rightPar&&!P3DS_InField){const int cfg=stereo2dCfg();
  if(cfg){const int sd=stereoShiftF(P3DS_ScaleMode());const unsigned bgm=engineA2.DispCnt&7;const int bdE=P3DS_BattleSideExtra(sd);
   for(int i=1;i<4;i++){if(!(engineA2.DispCnt&(0x100<<i)))continue;const bool text=i<2||bgm==0||(i==2&&bgm==1);if(!text)continue;
    const int pr=engineA2.BGCnt[i]&3,d=cfg==1?(pr==3?2*sd:pr==2?(3*sd)/2:0):cfg==4?(pr>=2?(sd+1)/2:0):(pr==3?(sd+1)/2:pr==2?(sd+2)/4:0);
    if(d&&bdE&&pr>=2){bdG[i]=engineA2.BGXPos[i];bdMine[i]=0xFFFF;bdD[i]=(u16)d;bdSd=sd;bdMask|=1<<i;}else if(d)engineA2.BGXPos[i]=(u16)((engineA2.BGXPos[i]-d)&0x1FF);}}}
 bRightSrc=rightPar?rightEye:nullptr;
 bPower=power;if(!async)P3DS_BottomReused=0;
 const bool onC1=rightPar&&!earlyB&&c1Ready();bSkipB=onC1||earlyB;
 if(onC1)LightEvent_Signal(&c1Start);
 if(stealCfg<0){stealCfg=0;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"steal_b=%d",&x)==1)stealCfg=x!=0;fclose(f);}PSPNativeMemLog("[2D] steal_b=%d",stealCfg);}
 bClaim=0;const bool stealNow=async&&stealCfg==1&&rightPar&&!onC1&&!earlyB;
 if(splitCfg<0){splitCfg=1;/* run 57: default 1 (Azahar: identical images overworld/battle/menus, mono composite -37%) */FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"split_top=%d",&x)==1)splitCfg=x!=0;fclose(f);}PSPNativeMemLog("[2D] split_top=%d",splitCfg);}
 if(gcMode>=2)gcFrames++;
 const bool gcOK=!hbOn&&!hidePanelTop&&gcMode==2&&(!stereo||gcSt)&&!rightPar&&engineA.Enabled&&(gcSt||gcEligible());
 if(!gcOK){G3G_DirectResolveWhy(3);holdSync();P3DS_GcDrop();}  /* gpu_direct3d: CPU composite (or the split-top worker) reads NativeFrame. CPU frame: a picture left pending by the last GPU frame is stale (thrown Poke Ball invisible with gc_direct) */
 const bool splitNow=!hidePanelTop&&!gcOK&&splitCfg&&async&&!stereo&&!rightPar&&!onC1&&!stealNow&&engineA.Enabled&&((a>>16)&3)==1&&!(reg32(0x64)&0x80000000u);
 if(splitNow){memcpy((void*)&engineAS,(const void*)&engineA,sizeof engineA);line0Done=false;bSplit=true;splitN++;}
 if(async)bPost();
 const unsigned aEnd=splitNow?96:192;
 bool gcDone=false,gcStR=false;static unsigned gcStN;void*f60L=nullptr,*f60R=nullptr;unsigned f60CompUs=0,f60StripUs=0;int f60Shown=0,f60Why=1;{static unsigned gsl;if(gcSt&&++gsl%600==0){PSPNativeMemLog("[GPUC] stereo: %u of last 600 stereo-eligible frames GPU-composed for both eyes",gcStN);gcStN=0;}}
 P3DS_GcCapShown=0;  /* battle_area: set by this frame's left-eye GPU compose */
 if(gcOK){if(!async&&!bGpuFrame)for(unsigned line=0;line<192;line++){GPU::VCount=line;engineB.CheckWindows(line);renderer.DrawSprites(line,&engineB);renderer.DrawScanline(line,&engineB);}
  {if(gHoldLazy){if(P3DS_PanelPartyWant||P3DS_PanelPartyOn)holdSync();gHoldLazy=0;}
   gDfDec=gcDirectCfg()&&(!stereo||gcSt)&&(P3DS_InField||P3DS_InBattle)&&(power&0x8000)&&P3DS_ScaleMode()!=0&&!P3DS_PanelPartyWant&&!P3DS_PanelPartyOn&&!P3DS_MenuOpen&&P3DS_CfgInt("g3_sharp",0)!=4;P3DS_GcDeferOut=gDfDec;
   const u64 tq=svcGetSystemTick();P3DS_GcEye(0,gcSt);gcDone=gcCompose(display[0],G3G_MidReady()?G3G_MidTex(0):nullptr,&f60L,&f60CompUs);P3DS_GcDeferOut=0;pfT[PF_GCL]+=svcGetSystemTick()-tq;pfU[PU_LB]+=P3DS_GcBeginUs;G3G_AbComposeWait(P3DS_GcBeginUs);pfU[PU_LE]+=P3DS_GcEndUs;pfU[PU_LS]+=P3DS_GcSyncUs;
  }if(gcDone)gcUsed++;line0Done=true;
  if(gcDone&&gcSt){const u8*regsR=(const u8*)PSPNative_GfxRegisters;
   /* run 17: outside the overworld the right eye's BG layers get depth by priority (stereo_2d, same rule as the CPU path above): shift their H scroll in a register copy */
   static u8 regsCopy[0x100] __attribute__((aligned(4)));if(!P3DS_InField&&stereo2dCfg()){memcpy(regsCopy,regsR,sizeof regsCopy);regsR=regsCopy;
    const int cfg=stereo2dCfg(),sd2=stereoShiftF(P3DS_ScaleMode());const unsigned dc2=reg32(0),bgm=dc2&7;
    for(int i=1;i<4;i++){if(!(dc2&(0x100u<<i)))continue;const bool text=i<2||bgm==0||(i==2&&bgm==1);if(!text)continue;
     const int pr=reg16(8+i*2)&3,d=cfg==1?(pr==3?2*sd2:pr==2?(3*sd2)/2:0):cfg==4?(pr>=2?(sd2+1)/2:0):(pr==3?(sd2+1)/2:pr==2?(sd2+2)/4:0);
     const int bdE=(d&&pr>=2)?P3DS_BattleSideExtra(sd2):0;
     if(d)*(u16*)(regsCopy+0x10+i*4)=(u16)((reg16(0x10+i*4)-d)&0x1FF);
     if(i==3)P3DS_GcCapDx=d;  /* battle_area: the field picture moves with BG3 */
     if(bdE){P3DS_GcRowSd=sd2;P3DS_GcRowOn[i]=1;{static unsigned bdLg;if(bdLg++%300==0)PSPNativeMemLog("[BATTLE] foe deeper ground plane, BG layer %d prio %d: total right-eye px backdrop y20 %d / foe feet y96 %d / your feet y160 %d / bottom y188 %d",i,pr,d+P3DS_BattleRowExtra(20,sd2),d+P3DS_BattleRowExtra(96,sd2),d+P3DS_BattleRowExtra(160,sd2),d+P3DS_BattleRowExtra(188,sd2));}}}}
   {static unsigned nfN;if(!P3DS_InField&&++nfN%300==1)PSPNativeMemLog("[GPUC] stereo outside the overworld: both eyes GPU-composed (%u frames so far, battle %d)",nfN,P3DS_InBattle);}
   {const u64 tq=svcGetSystemTick();P3DS_GcEye(1,0);P3DS_GcDeferOut=gDfDec;gcStR=P3DS_GcComposeA(regsR,GPU::VRAMFlat_ABG,GPU::VRAMFlat_AOBJ,(const u16*)GPU::Palette,(const u16*)(GPU::Palette+512),(const u16*)GPU::OAM,rightEye,rawR,f60L?G3G_MidTex(1):nullptr,&f60R,&f60CompUs)!=0;P3DS_GcDeferOut=0;
    P3DS_GcRowSd=-1;memset(P3DS_GcRowOn,0,sizeof P3DS_GcRowOn);P3DS_GcCapDx=0;
    pfT[PF_GCR]+=svcGetSystemTick()-tq;pfU[PU_RB]+=P3DS_GcBeginUs;pfU[PU_RE]+=P3DS_GcEndUs;pfU[PU_RS]+=P3DS_GcSyncUs;pfR++;
   }if(gcStR)gcStN++;}}
 P3DS_GcFinish();  /* fps_tweaks 6 overlap: a left eye still pending is converted before anything reads display[0] */
 P3DS_GcCapCpuFrame(!gcDone&&!hidePanelTop?(const u8*)PSPNative_GfxRegisters:nullptr,GPU::VRAMFlat_ABG);  /* battle_area: a CPU frame keeps the picture in BG3 (hook 0343) */
 P3DS_GcCapCount(gcDone);
 if(!gcDone||(gcSt&&!gcStR))G3G_DirectResolveWhy(4);  /* gpu_direct3d: GPU compose rejected the frame, fall back to the CPU pixels */
 {const u64 ta=svcGetSystemTick();
 if(!hidePanelTop&&!gcDone)for(unsigned line=0;line<192;line++){if(line>=aEnd&&async)break;GPU::VCount=line;hbLine(engineA,line);engineA.CheckWindows(line);renderer.DrawSprites(line,&engineA);renderer.DrawScanline(line,&engineA);if(!line)line0Done=true;
  if(!async&&!gcOK&&!bGpuFrame){engineB.CheckWindows(line);renderer.DrawSprites(line,&engineB);renderer.DrawScanline(line,&engineB);}}
 pfT[PF_CPUA]+=svcGetSystemTick()-ta;}
 if(stealNow&&claimB()){stealMain++;drawEngineB();}
 P3DS_Crumb(async?(excl?"b-spin":"b-wait"):"b-none",0);
 const u64 tBw=svcGetSystemTick();
 if(async)bWaitDone(excl,earlyB?2:1,earlyB);
 const u64 bFrameDone = svcGetSystemTick();
 pfT[PF_BWAIT] += bFrameDone - tBw;
 if(onC1) {
  LightEvent_Wait(&c1Done);
  pfT[PF_C1WAIT] += svcGetSystemTick() - bFrameDone;
 }
 huntTick();batteryTick();
 {/* run 76 display capture (DISPCAPCNT 0x4000064): the Spear Pillar / Giratina transition captures the screen into a VRAM
     bank and shows that bank; unimplemented it was black. Minimal version: source A (engine A output, 8-bit -> RGB555); display_capture=0 restores the old ignore,
     no blending, written into the LCDC bank; the enable bit is cleared like on hardware. */
  volatile u32*capR=(volatile u32*)(PSPNative_GfxRegisters+0x64);const u32 cap=*capR;
  const int capCfg=P3DS_CfgInt("display_capture",1);
  if(engineA.CaptureLatch){engineA.CaptureLatch=false;*capR=cap&0x7FFFFFFFu;static unsigned cn;if(cn++%120==0)PSPNativeMemLog("[CAP] renderer capture %08x (%u)",(unsigned)cap,cn);}
  if(capCfg==2&&(cap&0x80000000u)&&display[0]){topTouch();static const int hs[4]={128,64,128,192};const int bank=(cap>>16)&3,off=((cap>>18)&3)*0x8000,sz=(cap>>20)&3,w=sz?256:128,h=hs[sz];
   u8*vb=s_HW_LCDC_VRAM+bank*0x20000;const u32*src=display[0];
   for(int y=0;y<h;y++)for(int x=0;x<w;x++){u32 c=src[y*256+x];u16 v=(u16)(((c>>3)&31)|(((c>>11)&31)<<5)|(((c>>19)&31)<<10)|0x8000);*(u16*)(vb+((off+(y*w+x)*2)&0x1FFFF))=v;}
   *capR=cap&~0x80000000u;static unsigned nc;if(!(nc++%120))PSPNativeMemLog("[CAP] display capture bank %d off %x size %d (%u)",bank,off,sz,nc);}}
 P3DS_Crumb(earlyB?"b-early":"b-noearly",0);
 if(earlyB) {
  const u64 waitStart = svcGetSystemTick();
  LightEvent_Wait(&bEarlyDone);
  pfT[PF_EARLYBWAIT] += svcGetSystemTick() - waitStart;
 }
 P3DS_Crumb("b-ok",0);
 verifyGpuB();
 if(P3DS_FpsTweaks()<5){midChecks++;if(stateHash()!=hash0)midWrites++;if(midChecks>=600){PSPNativeMemLog("[2D] game state (OAM/palette/2D regs) changed DURING composite in %u of %u frames (comp_excl=%d)",midWrites,midChecks,(int)excl);midChecks=midWrites=0;}}
 if(excl)svcSetThreadPriority(CUR_THREAD_HANDLE,oldPrio);
 if(gcMode==3&&!stereo&&engineA.Enabled&&gcEligible()){if(!gcScratch)gcScratch=(u32*)linearMemAlign(256*256*4,0x80);
  if(gcScratch)topTouch();
  if(gcScratch&&gcCompose(gcScratch)){gcVer++;unsigned bad=0;for(unsigned i=0;i<256*192;i++)if((gcScratch[i]^display[0][i])&0xFFFFFF){bad++;const u32 a=gcScratch[i],b=display[0][i];for(int sh=0;sh<24;sh+=8){int d=(int)((a>>sh)&255)-(int)((b>>sh)&255);if(d>4||d<-4){gcBadBig++;break;}}}
   if(bad){gcVerBad++;gcBadPx+=bad;static int dumps;if(dumps<3){char fn[96];snprintf(fn,sizeof fn,"sdmc:/3ds/soulsilver3ds/gpuc_mm%d_cpu.bmp",dumps);dumpBmp(fn,display[0],false);snprintf(fn,sizeof fn,"sdmc:/3ds/soulsilver3ds/gpuc_mm%d_gpu.bmp",dumps);dumpBmp(fn,gcScratch,false);
     unsigned fi=0;while(fi<256*192&&!((gcScratch[fi]^display[0][fi])&0xFFFFFF))fi++;PSPNativeMemLog("[GPUC] verify mismatch #%d frame %u: %u px, first at (%u,%u) cpu %08x gpu %08x",dumps,frames,bad,fi%256,fi/256,display[0][fi],gcScratch[fi]);dumps++;}}
   else gcVerOk++;}}
 if(gcMode>=2)gcLog();
 lastDraw=3;
 {u32 kh=hidKeysHeld();static bool dumped;static int dumpAt=-2;if(dumpAt==-2){dumpAt=-1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"dump_frame=%d",&x)==1)dumpAt=x;fclose(f);}}
  bool autoDump=dumpAt>=0&&(int)frames==dumpAt;
  {/* [FXREG] Dark Cave / Flash darkness is DS 3D fog (weather 11: black FOG_COLOR, full density table) plus a light-sphere model at the player; log fog + window/blend/brightness regs on change while fog, a window or master brightness is active (max 120 lines) */
   static unsigned pv[16];static int nl;const unsigned dc=reg16(0),wn=dc&0xE000,mb=reg16(0x6c),d3=reg16(0x60);const bool fg=(d3&0x80)!=0;
   if((fg||wn||((mb>>14)&&(mb&0x1F)))&&nl<120){const unsigned v[16]={dc,reg16(0x40),reg16(0x44),reg16(0x48),reg16(0x4a),reg16(0x50),reg16(0x54),mb,d3,reg16(0x358),reg16(0x35c),reg16(0x360),reg16(0x362),reg16(0x364),reg16(0x37c),(unsigned)P3DS_InField};
    if(memcmp(v,pv,sizeof v)){memcpy(pv,v,sizeof v);nl++;PSPNativeMemLog("[FXREG] f=%u A DISPCNT %04x WIN0H %04x V %04x WININ %04x WINOUT %04x BLDCNT %04x BLDY %04x MBRIGHT %04x | DISP3DCNT %04x FOGCOL %04x OFFS %04x TAB %04x %04x %04x ..%04x field=%u",frames,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15]);}}}
  if(autoDump){char b[400];int n=0;for(int e=0;e<2;e++){unsigned base=e?0x1000:0;n+=snprintf(b+n,sizeof b-n,"[DUMP] eng%c DISPCNT %04x%04x BG0-3CNT %04x %04x %04x %04x BLDCNT %04x BLDALPHA %04x BLDY %04x WININ %04x WINOUT %04x | ",e?'B':'A',reg16(base+2),reg16(base),reg16(base+8),reg16(base+10),reg16(base+12),reg16(base+14),reg16(base+0x50),reg16(base+0x52),reg16(base+0x54),reg16(base+0x48),reg16(base+0x4a));}
   n+=snprintf(b+n,sizeof b-n,"DISP3DCNT %04x POWCNT %04x",reg16(0x60),reg16(0x304));PSPNativeMemLog("%s",b);}
  if(autoDump||(kh&(KEY_L|KEY_R|KEY_X|KEY_Y))==(KEY_L|KEY_R|KEY_X|KEY_Y)){topTouch();/* run 43: BMP dump moved to L+R+X+Y (L+R+X = wideview) */if(!dumped){dumped=true;G3G_DirectResolveWhy(5);dumpBmp("sdmc:/3ds/soulsilver3ds/dump_3dlayer.bmp",GPU3D::NativeFrame,true);dumpBmp("sdmc:/3ds/soulsilver3ds/dump_engineA.bmp",display[0],false);dumpBmp("sdmc:/3ds/soulsilver3ds/dump_engineB.bmp",display[1],false);printf("[3DS] dumped BMPs\n");}}else dumped=false;}
 {/* run 34 debug: dump_seq=START,COUNT dumps composed engine A/B frames START..START+COUNT-1 as raw RGBA to sdmc:/3ds/soulsilver3ds/seq/ */
  static int sq0=-2,sqn=0;if(sq0==-2){sq0=-1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int a,b;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"dump_seq=%d,%d",&a,&b)==2){sq0=a;sqn=b;}fclose(f);}if(sq0>=0)mkdir("sdmc:/3ds/soulsilver3ds/seq",0777);}
  if(sq0>=0&&(int)frames>=sq0&&(int)frames<sq0+sqn){topTouch();char fn[80];snprintf(fn,sizeof fn,"sdmc:/3ds/soulsilver3ds/seq/f%05u.raw",frames);FILE*f=fopen(fn,"wb");if(f){fwrite(display[0],4,256*192,f);fwrite(display[1],4,256*192,f);fclose(f);}}}
 const u32*eyeL=nullptr,*eyeR=nullptr;
 if(stereo&&hidePanelTop){eyeL=eyeR=display[0];}
 else if(stereo&&gcStR){eyeL=display[0];eyeR=rawR;} /* run 61: both eyes from the GPU compositor */
 else if(stereo&&rightPar){eyeL=display[0];eyeR=rawR;} /* no copies: present reads both eyes in place */
 else if(stereo){memcpy(stereoL,display[0],sizeof stereoL);if(rightEye)memcpy(GPU3D::NativeFrame,rightEye,256*192*4);else shift3D(2*sd);FrameStart(engineA);
  for(unsigned line=0;line<192;line++){GPU::VCount=line;hbLine(engineA,line);engineA.CheckWindows(line);renderer.DrawSprites(line,&engineA);renderer.DrawScanline(line,&engineA);}
  if(!rightEye)shift3D(-sd);eyeL=stereoL;eyeR=display[0];}
 {/* run 61 debug: dump_eyes=F dumps both eyes at frame F and every 300 frames after (6 max) -> eyeN_L/R.bmp */
  static int de=-2,dn;if(de==-2)de=-1 /* dump_eyes: debug option removed */;
  if(de>=0&&stereo&&eyeL&&eyeR&&dn<6&&(int)frames>=de+dn*300){topTouch();char fn[64];snprintf(fn,sizeof fn,"sdmc:/3ds/soulsilver3ds/eye%d_L.bmp",dn);dumpBmp(fn,eyeL,false);snprintf(fn,sizeof fn,"sdmc:/3ds/soulsilver3ds/eye%d_R.bmp",dn);dumpBmp(fn,eyeR,false);PSPNativeMemLog("[STEREO] dumped eyes %d at frame %u field %d gcStereo %d",dn,frames,P3DS_InField,(int)gcStR);dn++;}}
 /* run 55 stereo blob diag (stereo_blobdiag=1, default): every 60 stereo frames, 16x16 cells where one eye is black
    (rgb < 8) on > 60% of the cell and the other eye is not -> one log line; the first hit dumps both eyes and both 3D
    layers to sdmc:/3ds/soulsilver3ds/stereo_blob_{L,R,3dL,3dR}.bmp for the next report. */
 if(stereo&&eyeL&&eyeR&&P3DS_FpsTweaks()<5){topTouch();static int cfg=-1;static unsigned n,hits;static bool dumpedB;if(cfg<0){cfg=P3DS_CfgInt("stereo_blobdiag",1)!=0;}
  if(cfg&&++n%60==0&&hits<40){int bestN=0,bx=0,by=0,beye=0;
   for(int cy=0;cy<12;cy++)for(int cx=1;cx<15;cx++){int l=0,r=0;for(int y=cy*16;y<cy*16+16;y++)for(int x=cx*16;x<cx*16+16;x++){u32 a=eyeL[y*256+x]&0xF8F8F8u,b=eyeR[y*256+x]&0xF8F8F8u;if(!a&&b)l++;else if(a&&!b)r++;}
    if(l>bestN){bestN=l;bx=cx;by=cy;beye=0;}if(r>bestN){bestN=r;bx=cx;by=cy;beye=1;}}
   if(bestN>154){hits++;G3G_DirectResolveWhy(5);const u32*t3R=P3DS_G3RightEye();PSPNativeMemLog("[STEREO] blob: %s eye black-only cell x %d..%d y %d..%d (%d/256 px) | slider %.2f field %d dispcnt %08x",beye?"RIGHT":"LEFT",bx*16,bx*16+15,by*16,by*16+15,bestN,(double)p3dsSlider(),P3DS_InField,(unsigned)reg32(0));
    if(!dumpedB){dumpedB=true;dumpBmp("sdmc:/3ds/soulsilver3ds/stereo_blob_L.bmp",eyeL,false);dumpBmp("sdmc:/3ds/soulsilver3ds/stereo_blob_R.bmp",eyeR,false);
     if(rightPar)dumpBmp("sdmc:/3ds/soulsilver3ds/stereo_blob_3dL.bmp",GPU3D::NativeFrame,true);if(t3R)dumpBmp("sdmc:/3ds/soulsilver3ds/stereo_blob_3dR.bmp",t3R,true);}}}}
 /* POWCNT1 bit15: engine A on top screen. */
 const u32 *top=(power&0x8000)?display[0]:display[1],*bot=(power&0x8000)?display[1]:display[0];
 if(!(power&0x8000)&&bStale){static u32 kBlack[256*192]; /* bss, stays zero */top=kBlack;if(stereo&&eyeL==display[1])eyeL=kBlack;if(stereo&&eyeR==display[1])eyeR=kBlack;
  if(bStaleShown++%60==0)PSPNativeMemLog("[2D] screen swap: engine B still held the Bottom menu picture, top shown black this frame (%u so far)",bStaleShown);}
 /* run 126 panel_party: freeze clean overworld; snap LCD-top ONLY (SUB_MAIN -> party on top).
    Never bot/sPanelBot (run 125 bot-fallback ate chrome leftover -> recursive JOHTO in the panel). */
 static u32 sFieldHold[256*192],sPartySnap[256*192]; static int sRetHold,sRetN,sSwapAct; /* run 144: tab swap under way: freeze/hide the app picture so the Cancel press is never seen */ /* run 143: after the app closes keep the held field + strips until the live field's fade-in from black is done */ static int sPartySnapOk,sPartySrcLogged,sPartyNbLogged; static unsigned sPartySnapGen;
 static u32 sStripHold[2][64*192]; static int sStripHoldOk; /* run 136 */
 auto ppDistinct=[](const u32 *p)->int{if(!p)return 0;u32 seen[48];int ns=0;for(int i=0;i<256*192;i+=11){const u32 r=p[i]&0xFFFFFFu;int f=0;for(int k=0;k<ns;k++)if(seen[k]==r){f=1;break;}if(!f&&ns<(int)(sizeof seen/sizeof *seen))seen[ns++]=r;}return ns;};
 {static int rhPrevOn;if(rhPrevOn&&!P3DS_PanelPartyOn&&P3DS_InField&&sFieldHoldOk){sRetHold=1;sRetN=0;PSPNativeMemLog("[PANEL] return hold: keep the held field until the fade-in is done");}rhPrevOn=P3DS_PanelPartyOn;} /* the glue clears On the frame the field returns */
 if(sRetHold){topTouch();holdSync();sRetN++;unsigned long lv=0,hv=0;if(display[0])for(int i=0;i<256*192;i+=7){const u32 q=display[0][i],h=sFieldHold[i];lv+=(q&255)+((q>>8)&255)+((q>>16)&255);hv+=(h&255)+((h>>8)&255)+((h>>16)&255);}
  const bool done=display[0]&&lv*100>=hv*96; /* the palette fade-in (SS-FADE steps=6) is over once the live field is as bright as the held one */
  if(P3DS_PanelPartyWant||P3DS_PanelPartyOn||!P3DS_InField||sRetN>120||(sRetN>=2&&done)){PSPNativeMemLog("[PANEL] return hold released after %d frames (live %lu held %lu)",sRetN,lv,hv);sRetHold=0;}}
 if(!(P3DS_PanelPartyWant||P3DS_PanelPartyOn||sRetHold)){
  if(P3DS_InField&&(power&0x8000)&&display[0]){gHoldBuf=sFieldHold;if(P3DS_GcPendTex(display[0]))gHoldLazy=1;else{gHoldLazy=0;memcpy(sFieldHold,display[0],sizeof sFieldHold);}sFieldHoldOk=1;}
 }else if(P3DS_InField&&(power&0x8000)&&display[0]&&!sFieldHoldOk){
  topTouch();memcpy(sFieldHold,display[0],sizeof sFieldHold);sFieldHoldOk=1;
 }
 {/* run 127: new open => forget the previous open's snapshot (run 126 log: 2nd open showed the 1st open's stale snap=1 frame; Exit
     clears On before the InField branch, so sPartySnapOk was never reset) */
  static int ppPrevOn;if(P3DS_PanelPartyOn&&!ppPrevOn){sPartySnapOk=0;sPartySrcLogged=0;sPartyNbLogged=0;}ppPrevOn=P3DS_PanelPartyOn;}
 if(P3DS_PanelPartyOn&&!P3DS_InField){
  /* run 128: the party list is engine A (GX_DISP_SELECT_SUB_MAIN: main engine on the bottom LCD, POWCNT bit15 clear), i.e. display[0]; engine B (top) only has a backdrop
     (plus, until redrawn, the chrome this code painted into display[1] in the field). Snap display[0] here, before the chrome is painted onto it. */
  const bool useEngineB = (power & 0x8000) != 0;
  const u32 *src = useEngineB ? (bStale ? nullptr : display[1]) : display[0];
  int nSrc = 0;
  u32 rgbChanges = 0;
  if (src && !sSwapAct && !P3DS_PanelBagOpening) {
    for (int i = 0; i < 256 * 192; i++) {
      const u32 rgb = src[i] & 0xFFFFFFu;
      nSrc += rgb != 0;
      rgbChanges |= rgb ^ (sPartySnap[i] & 0xFFFFFFu);
    }
  }
  /* run 137: flashing fix. A frame where the engine buffer is mid-redraw/cleared (or the source engine just swapped) has few lit pixels; showing it flashed the panel. Take a frame only if it is not far emptier than the held one, or it persists 4 frames (a real screen change). */
  static int ppHeldNz,ppLowRun;const bool ppTake=nSrc>64&&(!sPartySnapOk||nSrc*10>=ppHeldNz*6||++ppLowRun>=4);if(ppTake){ppLowRun=0;ppHeldNz=nSrc;}else if(nSrc>=ppHeldNz*6/10)ppLowRun=0;
  if (ppTake && (!sPartySnapOk || rgbChanges)) {
    for (int i = 0; i < 256 * 192; i++) sPartySnap[i] = src[i] | 0xFF000000u;
    sPartySnapOk = 1;
    sPartySnapGen++;
  } /* run 134: engine B pixels have alpha 0 */
  if(!sPartySrcLogged&&nSrc>64){sPartySrcLogged=1;
   PSPNativeMemLog("[PANEL] party source engine %c rgbNz=%d distinct~%d pow=%04x /* once per open */",useEngineB?'B':'A',nSrc,ppDistinct(src),(unsigned)power);}
 }
 if(P3DS_PanelPartyOn&&P3DS_InField){P3DS_PanelPartyOn=0;P3DS_PanelPartyWant=0;sPartySnapOk=0;sPartySrcLogged=0;sPartyNbLogged=0;PSPNativeMemLog("[PANEL] cleared On (back in the field)");if(sFieldHoldOk){sRetHold=1;sRetN=0;}}
 u64 tComp=svcGetSystemTick();
 /* run 54 wide_fx: before the save box / toast / fps overlay are drawn onto the centre */
 const bool titleCleanActive=titleCleanCfg()&&P3DS_InTitle;
 static bool fillReady;fillReady=false;
 static bool wnReady;wnReady=false;P3DS_BattleEdgeOn=0;P3DS_PaperOn=0;P3DS_WnCapOn=0;
 {static bool wbPrev;const bool wbNow=wideCfg>0&&P3DS_ScaleMode()==1&&P3DS_InBattle&&(wideBattleCfg()||wideBoxCfg()||wbExtraLast==72);if(wbNow&&!wbPrev)PSPNativeMemLog("[WIDE] battle entered (wide_battle=1, wide native pass)");wbPrev=wbNow;}
 /* wide_layouts (2026-11-12): a screen whose game code gave layout parts (NitroPort_WideScreenParts, wideapi.c) for the engine
    on the top screen is drawn again 320 wide by widecomp (Platinum's wide layout engine): panels at their wide positions,
    backgrounds continued, sprites moved with their panels. Centre + strips replace the 256-wide picture; both eyes show it
    (menus are flat). Cached by its inputs, so a still menu costs one hash. Not drawable (WC_Check) -> the old strips. */
 bool wlDone=false;gWlDone=0;
 if(wideCfg>0&&P3DS_ScaleMode()==1&&P3DS_WideLayoutsOn()&&!P3DS_InField&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&!hidePanelTop&&!titleCleanActive&&!pokewalker){
  const int eng=(power&0x8000)?0:1;static short wlParts[WC_MAX_PARTS*8];const int np=P3DS_WideGetParts(eng,wlParts);
  if(np>0&&(eng==0?engineA.Enabled:engineB.Enabled)&&!(eng==1&&bStale)){static WcPlan wlPlan;const u8*R=(const u8*)PSPNative_GfxRegisters+(eng?0x1000:0);
   if(eng==0){G3G_DirectResolveWhy(6);topTouch();}
   {if(P3DS_WideShow[eng]!=0x1F){static u8 rc[0x100] __attribute__((aligned(4)));memcpy(rc,R,sizeof rc);*(u32*)rc&=~((u32)(~P3DS_WideShow[eng]&0x1F)<<8);R=rc;}}
   WcSrc ws=eng?WcSrc{GPU::VRAMFlat_BBG,GPU::VRAMFlat_BOBJ,GPU::VRAMFlat_BBGExtPal,GPU::VRAMFlat_BOBJExtPal,(const u16*)(GPU::Palette+1024),(const u16*)(GPU::Palette+1536),(const u16*)(GPU::OAM+1024),nullptr}
                :WcSrc{GPU::VRAMFlat_ABG,GPU::VRAMFlat_AOBJ,GPU::VRAMFlat_ABGExtPal,GPU::VRAMFlat_AOBJExtPal,(const u16*)GPU::Palette,(const u16*)(GPU::Palette+512),(const u16*)GPU::OAM,GPU3D::NativeFrame};
   const u64 t0=svcGetSystemTick();WC_Plan(&wlPlan,R,wlParts,np);if(wlPlan.changed){wlPlan.changed=0;static unsigned nl;if(nl++<120)PSPNativeMemLog("[WIDE] wide_layouts plan: %s engine %c DISPCNT %08X BGCNT %04X %04X %04X %04X hofs %d %d %d %d vofs %d %d %d %d",P3DS_WideScreenName,eng?'B':'A',*(const u32*)R,*(const u16*)(R+8),*(const u16*)(R+10),*(const u16*)(R+12),*(const u16*)(R+14),*(const u16*)(R+0x10)&511,*(const u16*)(R+0x14)&511,*(const u16*)(R+0x18)&511,*(const u16*)(R+0x1C)&511,*(const u16*)(R+0x12)&511,*(const u16*)(R+0x16)&511,*(const u16*)(R+0x1A)&511,*(const u16*)(R+0x1E)&511);}const int r=WC_Compose(&wlPlan,R,&ws,(u32*)display[eng],P3DS_WideFillBuf);if(r){P3DS_GtWidePlan=&wlPlan;P3DS_GtWideEng=eng;}
   static unsigned nF,nDrawn,nNo,us;static int lastWhy=-1;nF++;us+=(unsigned)((svcGetSystemTick()-t0)/CPU_TICKS_PER_USEC);
   if(r){wlDone=true;if(r==1)nDrawn++;
    /* the centre reaches the screen as RGB565; give the strips the same 5-bit red and blue so no seam shows at DS x 0 / 255 */
    for(int i=0;i<64*192;i++){const u32 c=P3DS_WideFillBuf[i];const u32 r5=c>>27,b5=(c>>11)&31;P3DS_WideFillBuf[i]=(c&0x00FF00FFu)|(((r5<<3)|(r5>>2))<<24)|(((b5<<3)|(b5>>2))<<8);}
    if(stereo&&eyeL){eyeL=eyeR=display[eng];}}
   else{nNo++;const int why=WC_Check(&wlPlan,R,ws.frame3d!=nullptr);if(why!=lastWhy){lastWhy=why;PSPNativeMemLog("[WIDE] wide_layouts: screen not drawable (WC_Check %d, engine %c, DISPCNT %08X), old strips",why,eng?'B':'A',*(const u32*)R);}}
   if(nF==600){PSPNativeMemLog("[WIDE] wide_layouts: engine %c, %d parts, %u of 600 frames redrawn, %u not drawable, avg %u us/frame",eng?'B':'A',np,nDrawn,nNo,us/600);nF=nDrawn=nNo=us=0;}}}
 /* nickname screen (black sides): no CPU wide pass; it still counts as battle after a catch and was redrawn every frame (13-15 ms) */
 /* 2026-12-01 wide audit: the intro movie gets no wideNative strips either (they showed other tiles of its panning maps on one side
    and cut-off grass on the other); its sides stay dark as Nathan chose on 2026-11-18 */
 const bool namingNow=P3DS_WideScreenName&&!strcmp(P3DS_WideScreenName,"naming");
 if(wlDone){wnReady=true;gWlDone=1;}else
 if(wideCfg>0&&!namingNow&&!P3DS_InIntroMovie&&P3DS_ScaleMode()==1&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&(P3DS_WideMenusCfg()||(P3DS_InBattle&&(wideBattleCfg()||wideBoxCfg()||wbExtraLast==72))||(P3DS_InWideMenu&&wideScreensCfg())||(P3DS_InWideKind==2&&wideDexCfg())||(P3DS_InWideKind==3&&widePcCfg()))&&!(G3G_Wide&&(G3G_StripValid>=1||G3G_NativeEyes)&&P3DS_InField)&&(power&0x8000)&&engineA.Enabled){wideNative();wnReady=true;if(P3DS_InBattle&&(wideBoxCfg()||wbExtraLast==72))wideBoxOverlay();else P3DS_PlateOn=0;if(P3DS_InBattle){memcpy(P3DS_BattleEdge,wnEdge,sizeof wnEdge);P3DS_BattleEdgeOn=1;wnCapExport();}
  /* 2026-11-05 (Nathan: the whole game wide): strip pixels no repeating layer reached (title, intro, plain menu screens) were
     backdrop, i.e. black bars; with edge fill on they take the mirrored, softened picture edge instead (wideFill) */
  if(!P3DS_InBattle&&P3DS_InWideKind==0&&wideFillCfg()){int un=0;for(int i=0;i<64*192;i++)un+=wnUnres[i];
   if(un){static u32 keep[64*192];memcpy(keep,P3DS_WideFillBuf,sizeof keep);topTouch();wideFill(display[0]);for(int i=0;i<64*192;i++)if(!wnUnres[i])P3DS_WideFillBuf[i]=keep[i];
    {static unsigned n;if(n++%600==0)PSPNativeMemLog("[WIDE] %d unresolved strip pixels filled from the picture edge (screen without repeating background)",un);}}}
  /* run 18: HGSS menu screens (wide_pokedex / wide_pc / wide_menu_screens): strip pixels no layer covered take the final
     picture's edge pixel of that row (DS x 0 / 255) instead of the backdrop (often black) */
  /* run 18b: rows whose strip does not continue the picture (no layer covered it, or its inner pixel differs from the
     picture's edge) take wide_fill's mirrored, softened edge instead (the earlier edge-pixel clamp made flat bands) */
  if(P3DS_InWideKind>0&&!P3DS_InBattle){topTouch();static u32 keep[64*192];static u8 bad[2*192];const u32*C=display[0];
   for(int y=0;y<192;y++)for(int side=0;side<2;side++){const u32 c=C[y*256+(side?255:0)];const u32 v=((c&255)<<24)|(((c>>8)&255)<<16)|(((c>>16)&255)<<8)|0xFF;
    const u32 n=P3DS_WideFillBuf[y*64+side*32+(side?0:31)];const int d=abs((int)(n>>24)-(int)(v>>24))+abs((int)((n>>16)&255)-(int)((v>>16)&255))+abs((int)((n>>8)&255)-(int)((v>>8)&255));
    bool u=d>48;for(int x=0;x<32&&!u;x++)u=wnUnres[y*64+side*32+x];bad[side*192+y]=u;}
   memcpy(keep,P3DS_WideFillBuf,sizeof keep);if(P3DS_InWideKind>=2)wideTile(C);else wideFill(C);
   for(int y=0;y<192;y++)for(int side=0;side<2;side++)if(!bad[side*192+y])memcpy(P3DS_WideFillBuf+y*64+side*32,keep+y*64+side*32,32*4);}}
 /* run 18: the Pokedex (and other HGSS screens) put engine B on the top screen (POWCNT bit 15 clear), which wideNative
    does not read: the menu screens' strips are then the top picture's edge pixel per row, clamped outwards */
 else if(wideCfg>0&&P3DS_ScaleMode()==1&&P3DS_InWideKind>0&&!P3DS_InBattle&&!P3DS_PanelPartyOn&&((P3DS_InWideKind==1&&wideScreensCfg())||(P3DS_InWideKind==2&&wideDexCfg())||(P3DS_InWideKind==3&&widePcCfg()))&&!(power&0x8000)){
  if(P3DS_InWideKind>=2)wideTile(display[1]);else wideFill(display[1]);/* run 21: kinds 2/3 tiled. engine B is the top screen here (display[0] = engine A = the touch screen) */
  wnReady=true;static int lg;if(lg!=P3DS_InWideKind){lg=P3DS_InWideKind;PSPNativeMemLog("[WIDE] screen kind %d on engine B (top): %s strips",lg,lg>=2?"tiled":"wide_fill mirrored");}}
 else if(!hidePanelTop&&!titleCleanActive&&wideCfg>0&&P3DS_ScaleMode()==1&&wideFillCfg()&&!(G3G_Wide&&(G3G_StripValid>=1||G3G_NativeEyes)&&P3DS_InField)){const u32*fc=(power&0x8000)?display[0]:display[1];if(fc==display[0])topTouch();wideFill(fc);fillReady=true; /* 2026-11-05: also when engine B is the top screen (title, intro, Pokedex...) */}
 P3DS_WeatherOn=0;if(wideWeatherCfg()&&G3G_Wide&&G3G_StripValid>=1&&P3DS_InField&&(power&0x8000))wideWeatherRun();
 {extern int P3DS_HazeOn;P3DS_HazeOn=0;if(P3DS_WideHazeCfg()&&(!wideFxCfg()||G3G_NativeEyes)&&G3G_Wide&&(G3G_StripValid>=1||G3G_NativeEyes)&&P3DS_InField&&(power&0x8000))wideHaze(display[0],GPU3D::NativeFrame);}
 P3DS_WideFxOn=0;if(wideFxCfg()&&G3G_Wide&&G3G_StripValid>=1&&P3DS_InField&&(power&0x8000)){topTouch();u64 tw=svcGetSystemTick();wideFx(display[0],GPU3D::NativeFrame,G3G_StripValid>=2?2:1);P3DS_WideFxOn=G3G_StripValid>=2?2:1;
  {static u64 acc;static unsigned n;acc+=svcGetSystemTick()-tw;if(++n==600){const unsigned us=(unsigned)(acc/600/268);PSPNativeMemLog("[WIDE] wide_fx avg %u us/frame",us);acc=0;n=0;
   /* ss3ds: wide_fx is a CPU pass over both strips per eye; on hardware it measured ~29 ms/frame (log 2026-10-25,
      3D on), which halves the overworld from 30 to 15 fps (Platinum run 56 saw 14 ms and made it default off).
      Say so once in log.txt and on screen, so a menu toggle is not mistaken for a renderer bug. */
   static bool warned;if(us>8000&&!warned){warned=true;PSPNativeMemLog("[WIDE] wide_fx costs %u ms per frame: the overworld drops to ~15 fps. Turn Settings > Display > Wide FX (slow) OFF (config.txt wide_fx=0).",us/1000);P3DS_Toast("WIDE FX IS SLOW");}}}}
 wideFxReal=P3DS_WideFxOn;const u64 tOv0=svcGetSystemTick();pfT[PF_WPREP]+=tOv0-tComp;
 {u64 nowT=svcGetSystemTick();u32*tt=(u32*)(stereo?eyeL:top);drawSaveBox(tt,nowT);if(stereo)drawSaveBox((u32*)eyeR,nowT);drawToast(tt,nowT);if(stereo)drawToast((u32*)eyeR,nowT);drawAchToast(tt,0);if(stereo)drawAchToast((u32*)eyeR,1);drawListCursor(tt);drawShinyFlash(tt,nowT);if(stereo)drawShinyFlash((u32*)eyeR,nowT);if(wnReady&&!wlDone)shinySides(nowT);drawTodTint(tt);if(stereo)drawTodTint((u32*)eyeR);drawDwRoll(tt);if(stereo)drawDwRoll((u32*)eyeR);drawFolTalk(tt,nowT);drawFolEmote(tt,nowT);drawDwDebris(tt,0);if(stereo)drawDwDebris((u32*)eyeR,1);if(stereo)drawFolEmote((u32*)eyeR,nowT);drawSumIV(tt);drawSumXmas(tt);P3DS_RibbonFrame(hidKeysHeld());P3DS_RibbonDraw(tt);P3DS_CelebDraw(tt,0);if(stereo)P3DS_CelebDraw((u32*)eyeR,1);drawPrompt(tt);if(stereo)drawPrompt((u32*)eyeR);if(stereo&&sumShow)drawSumIV((u32*)eyeR,1);drawSumXmas((u32*)eyeR,1);if(stereo)P3DS_RibbonDraw((u32*)eyeR);if(stereo)drawFolTalk((u32*)eyeR,nowT);}
 {static int fi;if(!fi){fi=1;fpsOn=P3DS_CfgInt("fps_counter",0)!=0;/* run 64: default 0 (clean launch) */}}/* run 55: fps_counter (menu-saved) */
 P3DS_GpTextOn=0;
 if(fpsOn){char b[24];snprintf(b,sizeof b,"%u %u.%u",fpsShown,msShown/10,msShown%10);u32*tt=(u32*)(stereo?eyeL:top);
  if(P3DS_GcPendTex(tt)&&(!stereo||P3DS_GcPendTex(eyeR))){/* direct screen: the same pixels as drawText, drawn by the GPU over the picture (gpuscale.c textMaskDraw) */
   memset(P3DS_GpTextMask,0,sizeof P3DS_GpTextMask);int x=2;for(const char*t=b;*t;t++,x+=4){int g=*t>='0'&&*t<='9'?*t-'0':*t=='.'?12:*t=='-'?11:13;
    for(int yy=-1;yy<6;yy++)for(int xx=-1;xx<4;xx++){int px=x+xx,py=2+yy;if(px<0||px>63||py<0||py>7)continue;
     bool on=yy>=0&&yy<5&&xx>=0&&xx<3&&((kFont[g]>>(14-(yy*3+xx)))&1);P3DS_GpTextMask[py][px]=on?2:1;}}P3DS_GpTextOn=1;}
  else{topTouch();const int fx=P3DS_BattleOy()>0?200:2;/* Battle layout NATIVE: top right, the lifted foe plate is in the top left */drawText(tt,fx,2,b);if(stereo)drawText((u32*)eyeR,fx,2,b);}}
 {u64 nowS=svcGetSystemTick();if(splashActive(nowS)){drawSplash((u32*)(stereo?eyeL:top),nowS);if(stereo)drawSplash((u32*)eyeR,nowS);}}

 /* ss3ds 0060 bottom_menu: tiles for the Start-menu entries over the overworld touch screen. While they are up the game
    gets no touch (P3DS_BmOn, see P3DS_TouchRead), so a tap cannot also hit the Pokegear or a registered-item button.
    Tap = P3DS_StartReq (game action id) + X pressed for the game; the hook in start_menu.c selects that entry through the
    game's own touch path, so Pokemon / Bag / Save etc. run the unchanged game code. Hidden while the real menu is open. */
 const u64 tBm0=svcGetSystemTick();pfT[PF_OVL]+=tBm0-tComp;pfT[PF_DRAWS]+=tBm0-tOv0;
 static bool bmShow;static bool bmGrace;blSameFrame=false;
 static const u32 *lastMenuSurface;
 const u32 *previousMenuSurface = lastMenuSurface;
 lastMenuSurface = nullptr;
 {static const char*const kNm[7]={"POKEDEX","POKEMON","BAG","POKEGEAR","TRAINER CARD","SAVE","OPTIONS"};
  static const int kAct[7]={0,1,2,11,3,4,5}; /* StartMenuAction ids */
  static unsigned bmTick,bmHold,bmAge;static int bmDown=-1;static bool bmPrev;
  static SMm mm;static bool mmInit;static unsigned mmSeenTick;static int mmNoDataLogged;
  /* 2026-10-27 (Nathan, run 34): a tile tap used to hide our screen for the whole time the game's Start menu ran, so its touch
     menu zoomed in on the bottom screen, and leaving Pokemon/Bag/Trainer card landed in that menu until B. bmFlow keeps our
     tiles drawn over the game's menu while a tile-launched request runs (1), waits while the sub-screen is up (2), then on
     return (3) presses B until the Start menu is gone, so the JOHTO map comes straight back. */
  static int bmFlow;static unsigned bmFlowT,bmBTries,bmReady,bmEnter;static bool bmResel; /* 2026-11-18 fast_tabs: this open went straight from the Start menu we came back to */bool tickMoved;
  if(pgFlyCfg()){static int flyAge,lh=-2,ln=-1;if(P3DS_FlyReq){if(++flyAge>150){P3DS_FlyReq=0;flyAge=0;PSPNativeMemLog("[FLY] request not taken by the game in 150 frames (script or menu busy): dropped");}}else flyAge=0;
   if(P3DS_FlyHere!=lh||P3DS_FlyN!=ln){lh=P3DS_FlyHere;ln=P3DS_FlyN;BLINV;}}
    {const unsigned t=P3DS_StartMenuTick;tickMoved=t!=bmTick;if(tickMoved){bmTick=t;bmHold=8;}else if(bmHold)bmHold--;}
  subBusyUpdate();
  if(bmFlow){bmFlowT++;
   if(bmFlow==1){if(!P3DS_InField){bmFlow=2;bmFlowT=0;bmEnter=12;if(bmResel)PSPNativeMemLog("[PANEL] fast swap: app opened straight from the Start menu");bmResel=false;PSPNativeMemLog("[BMENU] flow: sub-screen opened from a tile");}
    else if(P3DS_StartReq<0&&!bmHold&&bmFlowT>45){bmFlow=0;bmResel=false;PSPNativeMemLog("[BMENU] flow: tile action ended in the field (no Start menu to close)");}
    else if(bmResel&&P3DS_StartReq<0&&bmHold&&bmFlowT>60){bmFlow=3;bmFlowT=0;bmBTries=0;bmReady=0;bmResel=false;PSPNativeMemLog("[PANEL] fast swap: no app opened from the Start menu in 60 frames, closing it the normal way");}}
   else if(bmFlow==2){if(P3DS_InField){bmFlow=3;bmFlowT=0;bmBTries=0;bmReady=0;}}
   else if(bmFlow==3){
    if(!P3DS_InField){bmFlow=2;bmFlowT=0;}
    else if(!bmHold&&bmReady){bmFlow=0;PSPNativeMemLog("[BMENU] flow: back from the sub-screen, Start menu closed (B pressed %u times)",bmBTries);}
    else if(!bmHold&&bmFlowT>40){bmFlow=0;PSPNativeMemLog("[BMENU] flow: back from the sub-screen straight into the field");}
    else if(bmHold){if(tickMoved)bmReady++;
     /* run 40: no injected B (audible, and each press replayed the cancel sound). Hook 0102 closes the game's Start menu task itself when it is idle. */
     if(tickMoved&&bmReady>=12&&bmReady%30==12&&bmBTries<6&&!P3DS_StartClose){bmBTries++;P3DS_StartClose=1;PSPNativeMemLog("[BMENU] flow: back from the sub-screen into the Start menu, asking the game to close it (hook 0102, try %u)",bmBTries);}
     if(bmBTries>=6&&bmReady>200){bmFlow=0;P3DS_StartClose=0;PSPNativeMemLog("[BMENU] flow: Start menu did not close after %u close requests (hook 0102 missing?), giving up; the stall watchdog presses B",bmBTries);}}}}
  /* run 688 (rapid BAG/PARTY tab switching left the bag pane black and the field held): the game can take the open request and then lose the app (our tab-swap B press or a closing Start menu eats it), so no app opens and nothing ever clears Want. Want holds the field and blanks the pane, so drop it once the flow is over and nothing is pending. */
  {static unsigned wantAge;if(P3DS_PanelPartyWant&&!P3DS_PanelPartyOn&&P3DS_InField&&P3DS_StartReq<0&&!bmFlow){if(++wantAge>=20){wantAge=0;P3DS_PanelPartyWant=0;if(P3DS_PhCallReq<0)P3DS_PhCallReq=0;if(P3DS_RadTuneReq<0)P3DS_RadTuneReq=0;P3DS_VwPartySlot=0;P3DS_VwBagPocket=-1;P3DS_VwBagSlot=-1;PSPNativeMemLog("[PANEL] stuck open request dropped: no app opened (tab pane %d), field released",pxPane());if(pxNativeGear(pxPane()))pxSetPane(0,"Pokegear launch failed");BLINV;}}else wantAge=0;}
  /* run 40: the game's touch-screen mode is 1 while its own Start menu runs, which hid our tiles and showed the old menu for ~4 frames after a tap and again while it closed. Keep the tiles up through our own flow and a short grace after it. */
  {static unsigned grace;static int prevFlow;if(bmFlow)grace=30;else if(prevFlow&&!bmFlow)grace=30;else if(grace)grace--;prevFlow=bmFlow;bmGrace=grace>0;}
  /* run 43 (Nathan, run 42): our tiles own the touch screen for as long as the game's Start menu task is alive, so its own menu is never visible
     (also when it was opened with X or while it closes), EXCEPT during its Save confirm (hook 0116 P3DS_StartPrompt), whose YES/NO lives on the
     game's touch screen. */
  const bool bmPrompt=bmHold&&P3DS_StartPrompt;
  const bool bmAny=bmCfg();
  /* run 46 (Nathan, run 45: the old menu is still visible for ~4 frames): the game drops the field flag when the sub-screen's overlay manager is created, but the
     overlay only rebuilds the touch screen a few frames later (the log shows 60-90 ms frames there), so the old Start menu was on the bottom screen in the gap.
     Keep our tiles for bmEnter frames after a tile-launched sub-screen starts. */
  const bool bmGap=bmEnter>0;if(bmEnter)bmEnter--;
  // Keep drawing JOHTO until the game's hidden Start menu has finished closing.
  static bool panelChromeSession;
  const bool panelTransition = P3DS_PanelPartyWant || P3DS_PanelPartyOn || sRetHold;
  if (panelTransition) panelChromeSession = true;
  else if (bmFlow != 3) panelChromeSession = false;
  const bool ppChrome = panelChromeSession &&
      !P3DS_MenuOpen && !P3DS_ConsoleOnBottom();
  static bool previousPanelChrome;
  if (ppChrome != previousPanelChrome) {
    previousPanelChrome = ppChrome;
    BLINV;
    PSPNativeMemLog("[PANEL] JOHTO owns bottom=%d", (int)ppChrome);
  }
  const bool show=bmAny&&!P3DS_MenuOpen&&!P3DS_ConsoleOnBottom()&&((P3DS_InField&&!bmPrompt&&(!subBusyV||((bmHold||bmFlow||bmGrace)&&P3DS_SubMode<=1)))||bmGap||ppChrome);
  gBmGapOnly=show&&bmGap&&!P3DS_InField&&!ppChrome; /* 2026-11-04: tiles kept only to hide the old Start menu while a sub-screen starts */
  {static bool pl;if(bmPrompt!=pl){pl=bmPrompt;PSPNativeMemLog("[BMENU] game Save prompt %s: tiles %s so the game's own touch screen is visible",bmPrompt?"up":"done",bmPrompt?"hidden":"back");}}
  /* a Start menu nobody is using (Save cancelled, or opened with X while the tiles cover it) would freeze the player: close it through hook 0102 */
  {static unsigned idleT,idleTries;if(bmHold&&P3DS_StartIdle&&P3DS_StartReq<0){++idleT;if(idleT>=45&&idleT%30==15&&idleTries<6&&!P3DS_StartClose){idleTries++;P3DS_StartClose=1;PSPNativeMemLog("[BMENU] idle Start menu nobody is using: closing it (hook 0102, try %u)",idleTries);}}
   else{idleT=0;idleTries=0;if(!bmHold)P3DS_StartClose=0;}}
  /* run 142 (Nathan: the base game's Start menu must not peek through or be selectable by accident; a cursor got trapped under the map): while that menu is alive and nothing of ours is driving it (no tile request, no Save prompt), touch and A/B/D-pad never reach it (P3DS_BmBlock, main3ds.c / psp_ctru.c), and a stall watchdog presses B for it if it is still up after ~4 s */
  {const bool blk=bmAny&&bmHold&&!bmPrompt&&P3DS_InField&&!P3DS_MenuOpen;if(blk!=!!P3DS_BmBlock){P3DS_BmBlock=blk?1:0;PSPNativeMemLog("[BMENU] game Start menu %s: touch and buttons %s",blk?"alive under the panel":"gone",blk?"blocked from it":"released");}
   static unsigned stallT,stallN;if(blk&&P3DS_StartReq<0&&!bmFlow){if(++stallT>=240&&stallT%45==0){stallN++;P3DS_InjectKeys=KEY_B;P3DS_InjectFrames=2;PSPNativeMemLog("[BMENU] Start menu stalled under the panel for %u frames: injecting B (press %u)",stallT,stallN);}}else{stallT=0;stallN=0;}}
  if(show!=bmShow){bmShow=show;BLINV;P3DS_BmOn=show?1:0;PSPNativeMemLog("[BMENU] tiles %s (field %d menu_open %d real_menu %d game_touch_mode %d)",show?"shown":"hidden",P3DS_InField,(int)P3DS_MenuOpen,(int)(bmHold!=0),(int)P3DS_SubMode);}
  /* mini map: take the game thread's published position (hook 0080) whenever it changed; runs even while the tiles are hidden so the world map keeps filling in */
  if(bmAny){
   if(!mmInit){mmInit=true;const int ok=mmLoad(mm,"sdmc:/3ds/soulsilver3ds/minimap.bin");PSPNativeMemLog("[MINIMAP] minimap.bin %s: %d explored cells",ok?"loaded":"not found (starting empty)",mmCellCount(mm));}
   const unsigned mt=P3DS_MmTick;
   if(mt!=mmSeenTick){mmSeenTick=mt;const int oldMap=mm.map;const bool oldHave=mm.have;char oldName[sizeof mm.name];memcpy(oldName,mm.name,sizeof oldName);char nm[24];memcpy(nm,(const void*)P3DS_MmName,sizeof nm);nm[23]=0;
    const int fresh=mmUpdate(mm,P3DS_MmMap,P3DS_MmX,P3DS_MmZ,P3DS_MmCx,P3DS_MmCy,P3DS_MmType,P3DS_MmMain,nm,mt);
    if(oldMap!=mm.map)PSPNativeMemLog("[MINIMAP] source=game hook 0080: map %d '%s' type %d pos %d,%d cell %d,%d main %d (explored %d cells)",mm.map,mm.name,mm.type,mm.px,mm.pz,mm.cx,mm.cy,mm.onMain,mmCellCount(mm));
    else if(fresh)PSPNativeMemLog("[MINIMAP] new cell %d,%d on '%s' (explored %d cells)",mm.cx,mm.cy,mm.name,mmCellCount(mm));
    /* run 62: every step used to repaint the whole JOHTO overlay (10.7 ms hitch while walking). The overlay shows only the location name; the fallback mini map panel (Pokegear art not decoded) also needs the position. */
    if(!gPg.decoded||oldHave!=mm.have||memcmp(oldName,mm.name,sizeof oldName))BLINV;}
   {static u64 lastSaveT;const u64 now=svcGetSystemTick();if(mm.dirty&&now-lastSaveT>SYSCLOCK_ARM11*5){lastSaveT=now;const int ok=mmSave(mm,"sdmc:/3ds/soulsilver3ds/minimap.bin");if(!ok)PSPNativeMemLog("[MINIMAP] minimap.bin write FAILED (world map not kept for the next run)");}}
   if(!mm.have&&show&&!mmNoDataLogged&&P3DS_InField){static unsigned n;if(++n>300){mmNoDataLogged=1;PSPNativeMemLog("[MINIMAP] no data from the game after 300 frames in the overworld: hook 0080 is not in this build (the panel stays on LOCATING)");}}
  }
  {static bool pgLogged;
   if (!gPg.decoded && !gPg.failed && P3DS_PgReady) {
    const u64 started = svcGetSystemTick();
    if (pgDecode(gPg)) {
     BLINV;
     PSPNativeMemLog("[PGMAP] Pokegear map decoded from the ROM (%dx%d, %u us)", kPgW, kPgH,
                     (unsigned)((svcGetSystemTick() - started) / CPU_TICKS_PER_USEC));
    }
   }
   if(gPg.failed&&!pgLogged){pgLogged=true;PSPNativeMemLog("[PGMAP] Pokegear map data not usable: JOHTO layout shows the explored-cell map");}
   {static unsigned lastCt;if(P3DS_ContestTick!=lastCt){lastCt=P3DS_ContestTick;BLINV;}static unsigned lastTrk;if(P3DS_TrkTick!=lastTrk){lastTrk=P3DS_TrkTick;BLINV;}static unsigned lastTrkStep;if(P3DS_TrkStepTick!=lastTrkStep){lastTrkStep=P3DS_TrkStepTick;if(gPg.ov)BLINV;}} /* run 45: tracker data changed */
   const uint32_t tid=P3DS_PgTid;
   if(tid&&(!gPg.tidKnown||gPg.tid!=tid)){pgLoadVisited(gPg,tid,"sdmc:/3ds/soulsilver3ds/visited.bin");pgSubLoad(gPg,tid,"sdmc:/3ds/soulsilver3ds/subareas.bin");gPg.lastLoc=-2;BLINV;PSPNativeMemLog("[PGMAP] visited.bin for trainer %05u: %d of %d locations visited",(unsigned)(tid&0xFFFF),pgCount(gPg),kPgN);}
   if(gPg.tidKnown&&P3DS_PgLoc!=gPg.lastLoc){gPg.lastLoc=P3DS_PgLoc;gPg.glide=true;BLINV;
    if(pgMark(gPg,P3DS_PgLoc))PSPNativeMemLog("[PGMAP] first visit: location %d '%s' (%d of %d)",P3DS_PgLoc,P3DS_PgName[P3DS_PgLoc],pgCount(gPg),kPgN);}
   if(gPg.tidKnown&&P3DS_SubN>0){static int lastSec=-1;static int lastN=0;const int sc=P3DS_MmSec;if(sc!=lastSec||P3DS_SubN!=lastN){lastSec=sc;lastN=P3DS_SubN;if(pgSubMark(gPg,sc)){BLINV;PSPNativeMemLog("[SUBAREA] first visit: section %d (%d sub-areas known)",sc,P3DS_SubN);}}}
   {static u64 lastS;const u64 now=svcGetSystemTick();if(gPg.subDirty&&now-lastS>SYSCLOCK_ARM11*2){lastS=now;if(!pgSubSave(gPg,"sdmc:/3ds/soulsilver3ds/subareas.bin"))PSPNativeMemLog("[SUBAREA] subareas.bin write FAILED");}}
   {static u64 lastT;const u64 now=svcGetSystemTick();if(gPg.dirty&&now-lastT>SYSCLOCK_ARM11*2){lastT=now;if(!pgSaveVisited(gPg,"sdmc:/3ds/soulsilver3ds/visited.bin"))PSPNativeMemLog("[PGMAP] visited.bin write FAILED");}}
   if(gPg.decoded&&gPg.tidKnown&&P3DS_PgReady&&pgKantoUpdate(gPg,pkCfg())){BLINV;
    if(gPg.kantoX==-3){gPg.kantoX=-4;PSPNativeMemLog("[PGMAP] Kanto gate off: no Kanto town name found in the Pokegear location names");}
    else if(gPg.kantoX>=0)PSPNativeMemLog("[PGMAP] Kanto on map: %s (map columns from %d, pg_kanto=%d, here %d '%s')",gPg.kantoOpen?"shown":"hidden until a Kanto place is visited",gPg.kantoX,pkCfg(),P3DS_PgLoc,P3DS_PgLoc>=0&&P3DS_PgLoc<kPgN?P3DS_PgName[P3DS_PgLoc]:"");}}
  if(P3DS_StartReq>=0){if(++bmAge>90){PSPNativeMemLog("[BMENU] request %d timed out: the game's Start menu did not open",P3DS_StartReq);P3DS_StartReq=-1;P3DS_PhCallReq=0;P3DS_RadTuneReq=0;P3DS_VwPartySlot=0;P3DS_VwBagPocket=-1;P3DS_VwBagSlot=-1;P3DS_PanelPartyWant=0;if(pxNativeGear(pxPane()))pxSetPane(0,"Pokegear launch timed out");bmAge=0;}if(!bmHold&&bmAge%8==4){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2; /* X missed mid-step: pulse again until the menu opens */}}
  else if(bmAge){PSPNativeMemLog("[BMENU] request handled by the game after %u frames",bmAge);bmAge=0;}
  {static unsigned mpcAge;if(P3DS_MobilePcReq){if(++mpcAge>90){P3DS_MobilePcReq=0;mpcAge=0;P3DS_Toast("NOT RIGHT NOW");PSPNativeMemLog("[MPC] open request timed out (not idle overworld)");}}else mpcAge=0;}
  P3DS_MobilePcAnimTick();
  if (P3DS_MobilePcChipFooterShown()) P3DS_MobilePcNotePartyVisible();
  { static unsigned mpcCloseAge;
    if (!P3DS_MobilePcCloseThenLaunch) mpcCloseAge = 0;
    else {
      mpcCloseAge++;
      extern volatile int P3DS_InPartyMenu;
      if (P3DS_InField && !P3DS_PanelPartyOn && !P3DS_InPartyMenu && !sRetHold && P3DS_StartReq < 0 && (bmFlow == 0 || bmFlow == 3)) {
        P3DS_MobilePcCloseThenLaunch = 0; mpcCloseAge = 0;
        P3DS_MobilePcRequestOpen();
        PSPNativeMemLog("[MPC] party closed; requesting box launch");
      } else if ((mpcCloseAge % 12) == 1 && mpcCloseAge < 420) {
        P3DS_InjectKeys = KEY_B; P3DS_InjectFrames = 2;
      } else if (mpcCloseAge >= 420) {
        P3DS_MobilePcCloseThenLaunch = 0; mpcCloseAge = 0;
        P3DS_Toast("NOT RIGHT NOW");
        PSPNativeMemLog("[MPC] close-then-launch gave up after 420 frames");
      }
    }
  }
  static bool ignorePanelTouch;
  {static unsigned itemReqAge;
   if(!P3DS_PgItemReq)itemReqAge=0;
   else if(!P3DS_InField||bmHold||++itemReqAge>=12){P3DS_PgItemReq=0;itemReqAge=0;}
  }
  const bool panelTouchHeld = (hidKeysHeld() & KEY_TOUCH) != 0 && !cy.open && !cy.release; /* 2026-11-19: the HUNT STATS overlay owns the touch screen */
  if (!panelTouchHeld) ignorePanelTouch = false;
  else if (bmFlow || P3DS_PanelPartyWant || P3DS_StartReq >= 0 || sRetHold) {
    ignorePanelTouch = true;
    bmDown = -1;
  }
  pxRingFrame();
  /* 2026-11-26 (Nathan): nothing forces the old narrow layout any more. Bag/Party/Phone/Radio panes and the game pictures in the
     panel are all sized from the panel rect (kBlPanX1 follows the collapsed column), so they use the space the collapse frees. */
  blGrabFrame(false,
              !P3DS_InField||P3DS_InBattle);
  { /* hook 0313: the DexNav panel slides over the finder in 0.22 s (same ease as the panel handles); width follows the panel */
    static u64 dnLast;static float dnT;const u64 now=svcGetSystemTick();float dt=dnLast?(float)(now-dnLast)/(float)SYSCLOCK_ARM11:0.f;dnLast=now;if(dt>0.05f)dt=0.05f;
    if(gPg.find<=0||!P3DS_DexNavCfg()||!pgFindCfg())gPg.dnOpen=0;
    const float want=gPg.dnOpen?1.f:0.f;if(dnT<want){dnT+=dt/0.22f;if(dnT>want)dnT=want;}else if(dnT>want){dnT-=dt/0.22f;if(dnT<want)dnT=want;}
    const int n=(int)(dnT*dnT*(3.f-2.f*dnT)*((kBlPanX1-2)-(kBlPanX0+2))+0.5f);if(n!=gPg.dnN){gPg.dnN=n;BLINV;}}
  P3DS_PgWeatherOn=show&&gPg.decoded&&blMode<0&&!pxPane()&&!gPg.ov&&!gPg.achOpen&&!gPg.xtOpen&&!gXwOn&&gPg.weather&&P3DS_AmbientWeatherCfg();
  if(P3DS_PgWeatherOn){
   static uint32_t weatherSeen;
   const uint32_t tick=P3DS_PgWeatherTick;
   if(tick!=weatherSeen){weatherSeen=tick;BLINV;}
  }
  if(show){
   static int swTgt=-1;static unsigned swT;static bool swPrev; /* run 143: tab tap while an app is open in the panel = close the app and switch (no Cancel first) */
   {const bool swTouch=(hidKeysHeld()&KEY_TOUCH)!=0&&!cy.open&&!cy.release;
    const bool fastT=fastTabsCfg();
    if(P3DS_PanelPartyOn&&bmFlow==2){
     if(swTouch&&!swPrev&&swTgt<0){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)&&blHit(x,y)==11&&pxOn()){const int t=pxChipHit(kSuiText,kBlPanX1,kBlPanY0,x);if(t>=0&&t!=pxPane()){swTgt=t;swT=0;ppTapQ=frames;PSPNativeMemLog("[PANEL] tab swap: %s tapped while an app is open, closing it first",kPxTabs[t]);}}}
     /* fast_tabs: first B on the next frame, then every 12 (was frame 6, then every 24) */
     if(swTgt>=0){swT++;if((fastT?swT%12==1:swT%24==6)&&swT<400){P3DS_InjectKeys=KEY_B;P3DS_InjectFrames=2;}if(swT>=420){PSPNativeMemLog("[PANEL] tab swap to %s gave up after %u frames",kPxTabs[swTgt],swT);swTgt=-1;ppTapQ=0;}}}
    else if(fastT){/* 2026-11-18 fast_tabs: a tab tapped while a menu is opening or closing was dropped; keep the last one and switch as soon as the panel is free */
     static unsigned qAge;
     if(swTouch&&!swPrev&&(ignorePanelTouch||bmFlow)){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)&&blHit(x,y)==11&&pxOn()){const int t=pxChipHit(kSuiText,kBlPanX1,kBlPanY0,x);
      if(t>=0&&t!=pxPane()&&t!=swTgt){swTgt=t;swT=0;qAge=0;ppTapQ=frames;PSPNativeMemLog("[PANEL] tab %s tapped while a menu is busy (flow %d, req %d): queued",kPxTabs[t],bmFlow,P3DS_StartReq);}
      else if(t>=0&&t==pxPane()&&swTgt>=0){PSPNativeMemLog("[PANEL] queued tab %s cancelled (tapped %s again)",kPxTabs[swTgt],kPxTabs[t]);swTgt=-1;ppTapQ=0;}}}
     if(swTgt>=0&&!P3DS_PanelPartyOn){
      if(!P3DS_PanelPartyWant&&P3DS_StartReq<0&&!sRetHold&&(bmFlow==0||bmFlow==3)){const int t=swTgt;swTgt=-1;if(!(t==3||t==4||pxNativeGear(t)))ppTapQ=0;pxSetPane(t,"queued tab");}
      else if(++qAge>300){PSPNativeMemLog("[PANEL] queued tab %s dropped: the menu stayed busy for 300 frames",kPxTabs[swTgt]);swTgt=-1;ppTapQ=0;}}
     else qAge=0;}
    sSwapAct=swTgt>=0&&P3DS_PanelPartyOn;swPrev=swTouch;}
   static int tX0,tY0,tXl,tYl,tXp,hLast=-1,achScr0;static bool tDrag;int hit=-1;const bool tNow=panelTouchHeld&&!ignorePanelTouch&&!bmFlow;
   if(tNow){touchPosition tp;hidTouchRead(&tp);int x,y;if(touchToDS(tp.px,tp.py,&x,&y)){hit=blHit(x,y);if(hit==10&&pxRingHit(x,y))hit=3;if(hit==10)hit=21;else if(hit==8)hit=20;else if(hit==9)hit=22;else if(hit==kBlItem2Hit)hit=24;else if(hit==11)hit=pxOn()?23:-1;else if(hit==13)hit=25;if(gXwOn&&hit!=21)hit=-1;/* the wardrobe is open: only its own page takes taps */tXl=x;tYl=y;}}
   if(tNow&&!bmPrev){bmDown=hit;tX0=tXp=tXl;tY0=tYl;tDrag=false;if(gPg.achOpen)achScr0=gPg.achScroll;
    /* 2026-11-18 fast_tabs: a tab switches the moment the pen touches it (was on release), and the chip under the pen on the map panel lights at once */
    if(bmDown==25){blGrabTap(tYl);bmDown=-1;} /* 2026-11-25 handle strip: works the moment the pen lands */
    else if(bmDown==23&&fastTabsCfg()){pxChipTap(kSuiText,kBlPanX1,kBlPanY0,tXl);bmDown=-1;}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()){/* only a press on a chip repaints (a plain map press or drag costs nothing extra) */
     const bool onChip=pgZoomHit(gPg,tXl,tYl)||pgWeatherHit(gPg,tXl,tYl)||pgAchBtnHit(gPg,tXl,tYl)||pgIn(tXl,tYl,gPg.achX0,gPg.achY0,gPg.achX1,gPg.achY1)||pgIn(tXl,tYl,gPg.xtX0,gPg.xtY0,gPg.xtX1,gPg.xtY1)||pgIn(tXl,tYl,gPg.dotsX0,gPg.dotsY0,gPg.dotsX1,gPg.dotsY1)||(gPg.sel>=0&&!gPg.page&&pgIn(tXl,tYl,gPg.flyX0,gPg.flyY0,gPg.flyX1,gPg.flyY1,3,3));
     if(onChip){gPg.pressX=tXl;gPg.pressY=tYl;BLINV;}}}
   xtFrame(gPg); /* Christmas 2026: repaint when the ornament count changes */
   xwFrame(blMode<0&&gPg.decoded&&!pxPane()&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&!ppChrome);if(gXwOn&&pxPane()&&!bmFlow&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant)pxSetPane(0,"the wardrobe"); /* the dressing room takes the MAP pane while it is open */
   if(gPg.pressX>=0&&(!tNow||tDrag||bmDown!=21)){gPg.pressX=gPg.pressY=-1;BLINV;}
   if(tNow)hLast=hit; /* run 148: where the finger is NOW; a button tap only counts if it lifts on the button it landed on */
   {/* run 128 panel_party: tapping the PARTY tab itself opens the real party in the panel (no row tap needed); leaving the party returns the panel to MAP so the next PARTY tap is a fresh tap */
    static int ppPane,ppWasOn;const int pn=pxPane();
    if(P3DS_PanelPartyOn){ppWasOn=1;}
    else if(ppWasOn){ppWasOn=0;const int swGo=swTgt;
     if (swGo >= 0 && P3DS_InjectKeys == KEY_B) P3DS_InjectFrames = 0;
     swTgt=-1;sSwapAct=0;if(!(swGo==3||swGo==4||(swGo>=0&&pxNativeGear(swGo))))ppTapQ=0;pxSetPane(swGo>=0?swGo:0,swGo>=0?"tab swap":"left the panel party");}
    }
   pxFrame(tNow&&bmDown==21&&pxScrolls());if(pxPane())gPg.markOk=false; /* run 118 B3 */
   {/* run 141: the tab handler runs after pxFrame so the tap that switches the pane also starts the open, not the next frame (was +1 frame) */
    static int ppPane;const int pn=pxPane();
    /* run 689: a tab swap (bag -> party and back, tapped fast) switches the pane while the game's Start menu is still closing; the open request then raced the close, was lost, and the pane stayed on a blank 'Opening' state. Wait for the previous flow and the Start menu to finish, then open. */
    /* 2026-11-18 fast_tabs: back from one app into the game's Start menu with another app's tab picked: select it in that menu now instead of closing the menu (12+ ticks) and pressing X again. Falls back to the close path in flow 1 if nothing opens. */
    const bool resel=fastTabsCfg()&&bmFlow==3&&bmHold&&bmReady>=4&&!P3DS_StartClose&&P3DS_InField&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&P3DS_StartReq<0&&ppPane!=pn;
    const bool ppBusy=(pn==3||pn==4)&&ppPane!=pn&&panelPartyCfg()&&!panelLiveCfg()&&!P3DS_PanelPartyOn&&(bmFlow||bmHold||P3DS_StartReq>=0||P3DS_PanelPartyWant)&&!resel;
    if(resel&&(pn==3||pn==4)&&panelPartyCfg()&&!panelLiveCfg()&&((P3DS_StartAvail>>(pn==3?1:2))&1)){bmResel=true;PSPNativeMemLog("[PANEL] fast swap: %s picked straight from the Start menu (%u menu ticks after the last app closed)",kPxTabs[pn],bmReady);}
    if(pn==3&&ppPane!=3&&!ppBusy&&panelPartyCfg()&&!panelLiveCfg()&&!P3DS_PanelPartyOn&&P3DS_StartReq<0&&((P3DS_StartAvail>>1)&1)){P3DS_VwPartySlot=0;P3DS_PanelPartyWant=1;ppTapF=ppTapQ?ppTapQ:frames;ppTapQ=0;ppLatPend=1;P3DS_StartReq=1;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}PSPNativeMemLog("[PANEL] PARTY tab: open the party in the panel, %s",bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}
    if(pn==4&&ppPane!=4&&!ppBusy&&panelPartyCfg()&&!panelLiveCfg()&&!P3DS_PanelPartyOn&&P3DS_StartReq<0&&((P3DS_StartAvail>>2)&1)){P3DS_VwBagPocket=-1;P3DS_VwBagSlot=-1;P3DS_PanelPartyWant=1;ppTapF=ppTapQ?ppTapQ:frames;ppTapQ=0;ppLatPend=1;P3DS_StartReq=2;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}PSPNativeMemLog("[PANEL] BAG tab: open the bag in the panel, %s",bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");} /* run 132 */
    if(!ppBusy)ppPane=pn;}
   const int gearPane=pxPane();
   const bool gearResel=fastTabsCfg()&&bmFlow==3&&bmHold&&bmReady>=4&&!P3DS_StartClose;
   if(pxNativeGear(gearPane)&&P3DS_InField&&(!bmFlow||gearResel)&&!sRetHold&&!P3DS_PanelPartyOn&&
      !P3DS_PanelPartyWant&&P3DS_StartReq<0){
    const bool hasGear=(P3DS_StartAvail>>11)&1;
    if(!hasGear||(gearPane==2&&P3DS_PhReady&&!P3DS_RadCard)){
     P3DS_Toast(hasGear?"NO RADIO CARD YET":"NO POKEGEAR YET");
     pxSetPane(0,"Pokegear app unavailable");
    }else{
     P3DS_PhCallReq=gearPane==1?-1:0;
     P3DS_RadTuneReq=gearPane==2?-1:0;
     P3DS_PanelPartyWant=1;ppTapF=ppTapQ?ppTapQ:frames;ppTapQ=0;ppLatPend=1;
     if(bmFlow==3){bmResel=true;PSPNativeMemLog("[PANEL] fast swap: %s picked straight from the Start menu (%u menu ticks after the last app closed)",kPxTabs[gearPane],bmReady);}
     P3DS_StartReq=11;bmAge=0;bmFlow=1;bmFlowT=0;
     if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}
     PSPNativeMemLog("[PANEL] opening original %s in the JOHTO panel",kPxTabs[gearPane]);
    }
   }
   if(gPx.lvOpen){/* run 145 panel_live: an action the live tabs cannot do opens the real Pokemon / Bag menu, same path as a tab tap */
    const int o=gPx.lvOpen;gPx.lvOpen=0;
    if(P3DS_StartReq>=0||P3DS_PanelPartyOn||P3DS_PanelPartyWant)PSPNativeMemLog("[LIVE] open %s ignored: a menu request is already running",o==1?"party":"bag");
    else if(!((P3DS_StartAvail>>(o==1?1:2))&1)){P3DS_Toast("NOT AVAILABLE YET");PSPNativeMemLog("[LIVE] open %s: not in the game's menu (avail mask %04x)",o==1?"party":"bag",P3DS_StartAvail);}
    else{if(o==1)P3DS_VwPartySlot=gPx.lvOpenSlot>=0?gPx.lvOpenSlot+1:0;else{P3DS_VwBagPocket=gPx.lvPocket;P3DS_VwBagSlot=gPx.lvSlot;}P3DS_PanelPartyWant=panelPartyCfg()?1:0;P3DS_StartReq=o;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}
     PSPNativeMemLog("[LIVE] opening the real %s (slot %d pocket %d item slot %d, in panel %d), %s",o==1?"Pokemon menu":"Bag",gPx.lvOpenSlot,gPx.lvPocket,gPx.lvSlot,P3DS_PanelPartyWant,bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}}
   /* run 118 A1: tap vs drag threshold 16 DS px (was 6); list scroll only after drag so stylus jitter does not eat row taps.
      2026-11-18 (pen felt sticky): 10 px with fast_tabs on, and the stroke made before the gate is kept (pxDrag holds lastY until then) */
   const int dragGate=fastTabsCfg()?10:16;
   if(tNow&&bmDown==21&&pxPane()){const int dist=abs(tXl-tX0)+abs(tYl-tY0);if(dist>dragGate){if(!tDrag){tDrag=true;PSPNativeMemLog("[BMENU] panel drag (dist %d): row tap suppressed until release without drag",dist);} }pxDrag(tXl,tYl,!bmPrev,tDrag);}
   if(!tNow&&blMode<0&&gPg.decoded&&!pxPane()&&!gPg.achOpen&&!gPg.xtOpen&&!gXwOn&&!gPg.ov&&pgPanTick(gPg))BLINV;
   if(tNow&&bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()){const int dist=abs(tXl-tX0)+abs(tYl-tY0);static int tYp,aPrev,aDrag;if(tNow&&!bmPrev){tYp=tYl;aPrev=tYl;aDrag=0;gPg.velX=gPg.velY=0;gPg.accX=gPg.accY=0;}
    if(gPg.achOpen&&!gXwOn){const int d=pgAchDragDelta(&aDrag,&aPrev,tYl,dist);if(aDrag)tDrag=true;if(d){int n=gPg.achScroll+d;if(n<0)n=0;if(gPg.achMax>0&&n>gPg.achMax)n=gPg.achMax;if(n!=gPg.achScroll){gPg.achScroll=n;BLINV;}}}
    else if(!gPg.xtOpen&&!gXwOn){/* 2026-11-18: overview list scrolls after 8 px up/down, the map pans after 10; tXp/tYp stay at the press point until then so the first moving frame applies the whole stroke */
     if(!tDrag&&(gPg.ov?abs(tYl-tY0)>(fastTabsCfg()?8:16):dist>dragGate))tDrag=true;
     if(tDrag&&gPg.ov){if(tYl!=tYp){gPg.ovScroll-=tYl-tYp;BLINV;}}else if(tDrag){const float zf=gPg.zoom<2?1.f:2.f,dx=-(float)(tXl-tXp)/zf,dy=gPg.zoom<2?0.f:-(float)(tYl-tYp)/zf;if(dx!=0.f||dy!=0.f){gPg.glide=false;pgPanBy(gPg,dx,dy);BLINV;}gPg.velX=gPg.velX*0.5f+dx*0.5f;gPg.velY=gPg.velY*0.5f+dy*0.5f;}
     if(tDrag||!fastTabsCfg()){tYp=tYl;tXp=tXl;}}}
   const int press=(tNow&&hit==bmDown)?bmDown:-1;
   /* run 49 (Nathan): X is a tile cursor, not a wave. psp_ctru.c swallows X (and A/B/D-pad while the cursor is up) and queues the presses in P3DS_TileKeys;
      X opens the cursor (a second X closes it), D-pad right/down steps to the next usable tile, D-pad left/up to the previous, A taps it, B or 6 s idle drops it. */
   static int tCur=-1;static unsigned tIdle;bool kbFire=false;
   {static const int kCurL[kBlButtonCount]={0,1,2,3,4,5,6,7,20,24,22};
    const unsigned kk=P3DS_TileKeys;P3DS_TileKeys=0;P3DS_TileOn=(bumpCfg()&&!bmFlow&&!gBlSideHid&&!gXwOn)?1:0; /* column slid away: X is the game's own menu again */
    if(tNow||bmFlow||!P3DS_TileOn){if(tCur>=0)PSPNativeMemLog("[BMENU] tile cursor dropped (touch/flow/off)");tCur=-1;}
    else if(kk){int step=0;if(kk&(KEY_X|KEY_DRIGHT|KEY_DDOWN))step=1;else if(kk&(KEY_DLEFT|KEY_DUP))step=-1;
     if(tCur>=0&&(kk&KEY_B)){tCur=-1;PSPNativeMemLog("[BMENU] tile cursor: B, dropped");}
     else if(tCur>=0&&(kk&KEY_X)){tCur=-1;PSPNativeMemLog("[BMENU] tile cursor: second X, closed");}
     else if(tCur>=0&&(kk&KEY_A)){kbFire=true;bmDown=tCur;tDrag=false;tX0=tY0=0;PSPNativeMemLog("[BMENU] tile cursor: A on tile %d",tCur);tCur=-1;}
     else if(step){int ix=-1;for(int i=0;i<kBlButtonCount;i++)if(kCurL[i]==tCur)ix=i;
      for(int n=0;n<kBlButtonCount;n++){ix=(ix<0?(step>0?-1:0):ix)+step;ix=(ix+kBlButtonCount)%kBlButtonCount;const int c=kCurL[ix];if(c>=7||((P3DS_StartAvail>>kAct[c])&1)){tCur=c;break;}}
      tIdle=0;PSPNativeMemLog("[BMENU] tile cursor -> tile %d",tCur);}}
    if(tCur>=0&&++tIdle>360){tCur=-1;PSPNativeMemLog("[BMENU] tile cursor idle, dropped");}
    P3DS_TileCur=tCur;}
   const int pressShow=press>=0?press:tCur;
   const int buttonPress=pressShow==20?kBlItem1:pressShow==24?kBlItem2:pressShow==22?kBlRun:pressShow;
   if(!kbFire&&!tNow&&bmPrev&&bmDown>=0&&bmDown<=6&&hLast!=bmDown){PSPNativeMemLog("[BMENU] run 148: touch landed on %s but lifted on %d: ignored (no stray tile)",kNm[bmDown],hLast);bmDown=-1;}
   if(kbFire||(!tNow&&bmPrev&&bmDown>=0)){
    if(bmDown==23){if(hLast==23&&pxChipHit(kSuiText,kBlPanX1,kBlPanY0,tX0)==pxChipHit(kSuiText,kBlPanX1,kBlPanY0,tXl))pxChipTap(kSuiText,kBlPanX1,kBlPanY0,tX0);}
    else if(bmDown==21&&pxNativeGear(pxPane())){}
    else if(bmDown==21&&pxPane()==2){
      if(tDrag)PSPNativeMemLog("[RADIO] station tap ignored: drag");
      else{const int rs=pxRadioAt(tX0,tY0);if(rs>=0){/* A4 */
        if(!P3DS_RadCard){P3DS_Toast("NO RADIO CARD YET");PSPNativeMemLog("[RADIO] tune station %d: no Radio Card yet",rs);}
        else if(!((P3DS_StartAvail>>11)&1)){P3DS_Toast("NO POKEGEAR YET");PSPNativeMemLog("[RADIO] tune station %d: the game's menu has no Pokegear entry (avail mask %04x)",rs,P3DS_StartAvail);}
        else if(P3DS_StartReq<0){P3DS_RadTuneReq=rs+1;P3DS_StartReq=11;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}PSPNativeMemLog("[RADIO] tune station %d: opening the Pokegear, %s",rs,bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}
        else PSPNativeMemLog("[RADIO] tune station %d ignored: a menu request is already running",rs);}}}
    else if(bmDown==21&&pxPane()==1){
      if(tDrag)PSPNativeMemLog("[PHONE] row tap ignored: drag");
      else if(pxSortTap(tX0,tY0)){}
      else{const int id=pxRowAt(tX0,tY0);if(id>=0){const int l=P3DS_PhLoc[id];
        if(!pxTapIsPlace(kSuiText,id,tX0)){/* A2 */
          if(!((P3DS_StartAvail>>11)&1)){P3DS_Toast("NO POKEGEAR YET");PSPNativeMemLog("[PHONE] call %s: the game's menu has no Pokegear entry (avail mask %04x)",kPxName[id],P3DS_StartAvail);}
          else if(P3DS_StartReq<0){P3DS_PhCallReq=id+1;P3DS_StartReq=11;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}PSPNativeMemLog("[PHONE] call %s (contact %d): opening the Pokegear, %s",kPxName[id],id,bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}
          else PSPNativeMemLog("[PHONE] call %s ignored: a menu request is already running",kPxName[id]);}
        else if(l>=0&&l<kPgN&&gPg.decoded){pxSetPane(0,"contact MAP chip");gPg.ov=false;gPg.sel=l;gPg.page=0;int x,y,w,h;pgSpecRect(l,&x,&y,&w,&h);int ix0,iy0,ix1,iy1;pgInner(&ix0,&iy0,&ix1,&iy1);pgCenterOn(gPg,x*8+w*4,y*8+h*4,ix1-ix0,iy1-iy0);BLINV;PSPNativeMemLog("[PHONE] tap %s -> map location %d '%s'",kPxName[id],l,P3DS_PgName[l]);}
        else{P3DS_Toast("NO MAP SPOT");PSPNativeMemLog("[PHONE] tap %s: no place on the Pokegear map (loc %d)",kPxName[id],l);}}}}
    else if(bmDown==21&&(pxPane()==3||pxPane()==4)&&panelLiveCfg()&&gPx.lvSheet&&!tDrag&&pxLiveSheetTap(tX0,tY0)){}
    else if(bmDown==21&&pxPane()==3&&panelLiveCfg()&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant){if(tDrag)PSPNativeMemLog("[LIVE] party tap ignored: drag");else pxLiveTapParty(tX0,tY0);}
    else if(bmDown==21&&pxPane()==3){
      if(tDrag)PSPNativeMemLog("[VIEW] party tap ignored: drag");
      else if(!((P3DS_StartAvail>>1)&1)){P3DS_Toast("NOT AVAILABLE YET");PSPNativeMemLog("[VIEW] party tap: not in the game's menu (avail mask %04x)",P3DS_StartAvail);}
      else if(P3DS_PanelPartyOn){PSPNativeMemLog("[PANEL] party tab tap ignored (already in panel)");}
      else if(P3DS_StartReq<0){const int slot=pxPartyAt(tY0);P3DS_VwPartySlot=slot>=0?slot+1:0;if(panelPartyCfg()){P3DS_PanelPartyWant=1;PSPNativeMemLog("[PANEL] party tap: Want=1 (panel_party ON)");}else P3DS_PanelPartyWant=0;P3DS_StartReq=1;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}if(slot>=0)PSPNativeMemLog("[VIEW] party tap slot %d -> open Pokemon menu%s, %s",slot,panelPartyCfg()?" (panel)":"",bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");else PSPNativeMemLog("[VIEW] party tap -> open Pokemon menu%s, %s",panelPartyCfg()?" (panel)":"",bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}
      else PSPNativeMemLog("[VIEW] party tap ignored: a menu request is already running");}
    else if(bmDown==21&&pxPane()==4){
      if(tDrag)PSPNativeMemLog("[VIEW] bag tap ignored: drag");
      else if(P3DS_PanelPartyOn||P3DS_PanelPartyWant){PSPNativeMemLog("[PANEL] bag tab tap ignored (already in panel)");}
      else if(pxBagTap(tX0,tY0)){}
      else if(panelLiveCfg()&&pxLiveTapBag(tX0,tY0)){}
      else if(pxViewerListHit(tY0)){
        if(!((P3DS_StartAvail>>2)&1)){P3DS_Toast("NOT AVAILABLE YET");PSPNativeMemLog("[VIEW] bag tap: not in the game's menu (avail mask %04x)",P3DS_StartAvail);}
        else if(P3DS_StartReq<0){const int row=pxBagRowAt(tX0,tY0);if(row>=0){P3DS_VwBagPocket=gPx.bag;P3DS_VwBagSlot=gPx.bagList[row];}else{P3DS_VwBagPocket=-1;P3DS_VwBagSlot=-1;}P3DS_StartReq=2;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}if(row>=0)PSPNativeMemLog("[VIEW] bag tap pocket %d slot %d -> open Bag, %s",gPx.bag,gPx.bagList[row],bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");else PSPNativeMemLog("[VIEW] bag tap -> open Bag (no row), %s",bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}
        else PSPNativeMemLog("[VIEW] bag tap ignored: a menu request is already running");}}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gXwOn)xwTap(tX0,tY0,tXl);
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&pgDexNavHit(gPg,tX0,tY0)){if(!tDrag){const int dh=pgDexNavHit(gPg,tX0,tY0); /* hook 0313 DexNav panel: back, START/STOP, the rest is the panel's */
      if(dh==1){gPg.dnOpen=0;PSPNativeMemLog("[DEXNAV] panel closed (%s)",kP3dsSpecies[gPg.find]);}else if(dh==2)P3DS_DexNavTap(gPg.find);BLINV;}}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gPg.achOpen&&tDrag){static int nlog;if(gPg.achScroll!=achScr0&&nlog<8){nlog++;PSPNativeMemLog("[ACH] drag scroll %d -> %d",achScr0,gPg.achScroll);}}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gPg.achOpen&&!tDrag&&pgAchBtnHit(gPg,tX0,tY0)){const int h=pgAchBtnHit(gPg,tX0,tY0);const int was=gPg.achScroll,step=gPg.achPage>16?gPg.achPage:48;int n=was+(h==2?step:-step);if(n<0)n=0;if(gPg.achMax>0&&n>gPg.achMax)n=gPg.achMax;gPg.achScroll=n;BLINV;PSPNativeMemLog("[ACH] %s scroll %d -> %d",h==2?"DN":"UP",was,n);}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gPg.achOpen&&!tDrag&&pgTaskHit(gPg,tX0,tY0)>=0){const int th=pgTaskHit(gPg,tX0,tY0),sc=th/8,ix=th%8;gPg.taskOpen[sc]^=(uint8_t)(1u<<ix);BLINV;static int nlog;if(nlog<8){nlog++;PSPNativeMemLog("[ACH] %s task %d name %s",sc?"weekly":"daily",ix,gPg.taskOpen[sc]>>ix&1?"opened":"closed");}}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&!tDrag&&gPg.xtOpen&&gXtOn&&(pgIn(tX0,tY0,gXtRow[0][0],gXtRow[0][1],gXtRow[0][2],gXtRow[0][3],0,0)||pgIn(tX0,tY0,gXtRow[1][0],gXtRow[1][1],gXtRow[1][2],gXtRow[1][3],0,0)||pgIn(tX0,tY0,gXtRow[2][0],gXtRow[2][1],gXtRow[2][2],gXtRow[2][3],0,0))){const int k=pgIn(tX0,tY0,gXtRow[0][0],gXtRow[0][1],gXtRow[0][2],gXtRow[0][3],0,0)?1:pgIn(tX0,tY0,gXtRow[1][0],gXtRow[1][1],gXtRow[1][2],gXtRow[1][3],0,0)?2:3;const int was=gXt.outfitActive,now=P3DS_XmasToggleOutfit(k);if(now!=was)gXtTap=true;PSPNativeMemLog("[XMAS] outfit tap %d -> worn %d",k,now);BLINV;} /* Christmas 2026: wear / take off an outfit */
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&!tDrag&&pgIn(tX0,tY0,gPg.xtX0,gPg.xtY0,gPg.xtX1,gPg.xtY1,2,4)){gPg.xtOpen=!gPg.xtOpen;gXtTap=false;gPg.achOpen=gPg.ov=false;gPg.sel=-1;BLINV;PSPNativeMemLog("[XMAS] tree page %s",gPg.xtOpen?"open":"closed");} /* Christmas 2026 */
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&!tDrag&&pgIn(tX0,tY0,gPg.achX0,gPg.achY0,gPg.achX1,gPg.achY1,2,4)){gPg.achOpen=!gPg.achOpen;gPg.xtOpen=false;gPg.ov=false;gPg.sel=-1;gPg.achScroll=0;gPg.taskOpen[0]=gPg.taskOpen[1]=0;if(gPg.achOpen)P3DS_AchViewed();BLINV;PSPNativeMemLog("[ACH] list %s",gPg.achOpen?"open":"closed");}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&!tDrag&&pgIn(tX0,tY0,gPg.dotsX0,gPg.dotsY0,gPg.dotsX1,gPg.dotsY1,2,4)){gPg.achOpen=gPg.xtOpen=false;gPg.ov=!gPg.ov;gPg.sel=-1;gPg.ovScroll=0;BLINV;PSPNativeMemLog("[PGSTAT] overview %s",gPg.ov?"open":"closed");}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gPg.xtOpen){} /* the tree page has nothing else to tap */
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()&&gPg.ov){if(!tDrag){const int l=pgOvHit(gPg,tY0);if(l>=0){gPg.ov=false;gPg.sel=l;int x,y,w,h;pgSpecRect(l,&x,&y,&w,&h);int ix0,iy0,ix1,iy1;pgInner(&ix0,&iy0,&ix1,&iy1);pgCenterOn(gPg,x*8+w*4,y*8+h*4,ix1-ix0,iy1-iy0);BLINV;
      PSPNativeMemLog("[PGSTAT] overview -> location %d '%s'",l,P3DS_PgName[l]);}}}
    else if(bmDown==21&&blMode<0&&gPg.decoded&&!pxPane()){if(!tDrag){int mx,my;pgTouchMap(gPg,tX0,tY0,&mx,&my);int ix0,iy0,ix1,iy1;pgInner(&ix0,&iy0,&ix1,&iy1);
      const int cardTop=iy1-pgCardH(gPg);
      const int zh=pgZoomHit(gPg,tX0,tY0),fh=pgFindCfg()?pgFindHit(gPg,iy0,tX0,tY0):0;int fsp=0;
      if(P3DS_AmbientWeatherCfg()&&pgWeatherHit(gPg,tX0,tY0)){
       gPg.weather=!gPg.weather;BLINV;
       PSPNativeMemLog("[WEATHER] Johto radar %s",gPg.weather?"opened":"closed");
      }
      else if(zh)pgSetZoom(pgMapZoomIdx()+(zh==2?1:-1));
      else if(fh){if(fh==10){gPg.dnOpen=!gPg.dnOpen;gPg.achOpen=false;gPg.ov=false;PSPNativeMemLog("[DEXNAV] panel %s for %s",gPg.dnOpen?"opened":"closed",kP3dsSpecies[gPg.find]);}else if(fh==1){PSPNativeMemLog("[FIND] cleared (%s)",kP3dsSpecies[gPg.find]);gPg.find=0;gPg.findTm=0;gPg.findList=0;gPg.findPage=0;}else if(fh==6){gPg.findList=!gPg.findList;gPg.findPage=0;gPg.sel=-1;gPg.page=0;PSPNativeMemLog("[FIND] where-to-catch list %s for %s (%d rate entries)",gPg.findList?"open":"closed",kP3dsSpecies[gPg.find],P3DS_PsRtN);}else if(fh==7||fh==8){gPg.findPage+=fh==8?1:-1;if(gPg.findPage<0)gPg.findPage=0;}else if(fh==9){}else{gPg.findTm=fh-2;gPg.findPage=0;PSPNativeMemLog("[FIND] %s time filter %s -> %d places",kP3dsSpecies[gPg.find],kPgFindTm[gPg.findTm],pgFindCount(gPg));}BLINV;}
      else if(pgFlyCfg()&&gPg.sel>=0&&!gPg.page&&gPg.flyX1>gPg.flyX0&&tX0>=gPg.flyX0-3&&tX0<gPg.flyX1+3&&tY0>=gPg.flyY0-3&&tY0<gPg.flyY1+3){
        const int fm=sLocationSpecs[gPg.sel].mapId,fst=P3DS_FlyHere;
        if(bmHold||P3DS_StartReq>=0||P3DS_PanelPartyOn||P3DS_FlyReq){P3DS_Toast("NOT NOW");PSPNativeMemLog("[FLY] tap '%s' ignored: a menu or an earlier request is running (menu %u, req %d, panel %d, fly req %d)",P3DS_PgName[gPg.sel],bmHold,P3DS_StartReq,(int)P3DS_PanelPartyOn,P3DS_FlyReq);}
        else if(fst!=0){static const char*const kWhy[]={"READY","CANNOT FLY HERE","NEED STORM BADGE","NOT NOW","NO POKEMON FOR FLY"};P3DS_Toast(fst>=1&&fst<=4?kWhy[fst]:"TAKE A STEP FIRST");PSPNativeMemLog("[FLY] tap '%s' (map %d) refused: Fly state %d%s",P3DS_PgName[gPg.sel],fm,fst,fst<0?" (hook 0228 has not reported yet)":"");}
        else{P3DS_FlyRes=0;P3DS_FlyReq=fm;PSPNativeMemLog("[FLY] tap FLY on '%s' (map %d): asked the game to fly there",P3DS_PgName[gPg.sel],fm);}}
      else if(pgFindCfg()&&gPg.sel>=0&&tY0>=cardTop&&(fsp=pgWildHit(gPg,tX0,tY0))>0){gPg.find=fsp;gPg.findTm=0;gPg.findList=0;gPg.findPage=0;gPg.page=0;gPg.sel=-1;gPg.glide=false;BLINV;PSPNativeMemLog("[FIND] %s: %d places (time table %s)",kP3dsSpecies[fsp],pgFindCount(gPg),pgTmHave()?"ok":"missing, hook 0209 not in this build");}
      else if(gPg.sel>=0&&!gPg.page&&gPg.subX1>gPg.subX0&&tX0>=gPg.subX0-3&&tX0<gPg.subX1+3&&tY0>=gPg.subY0-3&&tY0<gPg.subY1+3){gPg.page=2;BLINV;PSPNativeMemLog("[SUBAREA] card page areas for '%s' (%d)",P3DS_PgName[gPg.sel],pgSubCount(gPg,gPg.sel,0));}
      else if(gPg.sel>=0&&tY0>=cardTop){gPg.page=gPg.page==2?0:!gPg.page;BLINV;int wl[64],cg=0;const int wn=pgWild(gPg.sel,wl,64,&cg);PSPNativeMemLog("[PGMAP] card page %s for '%s' (wild %d, caught %d%s)",gPg.page?"wild list":"info",P3DS_PgName[gPg.sel],wn,cg,P3DS_PsReady&&P3DS_PsStat[gPg.sel][0]&&!wn?", hook 0084 missing":"");}
      else{/* 2026-11-18 pen: a tap just beside a small town still picks it */const int lx=pgHitLoc(mx,my);int l=fastTabsCfg()?pgHitLocNear(mx,my,gPg.zoom<2?4:2):lx;if(l>=0){int sx,sy,sw,sh;pgSpecRect(l,&sx,&sy,&sw,&sh);if(l==lx?pgHiddenAt(gPg,mx,my):pgHiddenAt(gPg,sx*8+sw*4,sy*8+sh*4))l=-1;}gPg.sel=(l==gPg.sel)?-1:l;gPg.page=0;BLINV;
      PSPNativeMemLog("[PGMAP] tap map %d,%d -> location %d '%s' (%s)",mx,my,l,l>=0?P3DS_PgName[l]:"",l>=0&&pgVis(gPg,l)?"visited":"not visited");}}
     else PSPNativeMemLog("[PGMAP] map panned to x %d",gPg.viewX);}
    else if(bmDown==7){pxSetPane(0,"MAP button");gPg.sel=-1;gPg.ov=gPg.xtOpen=false;gPg.glide=true;BLINV;PSPNativeMemLog("[PGMAP] MAP button: back to the player's location (INFO/WORLD/LOCAL views removed 2026-10-27)");}
    else if(bmDown==22){extern volatile int P3DS_RunToggle;
     if(P3DS_PgShoes!=1){P3DS_Toast(P3DS_PgShoes<0?"TAKE A STEP FIRST":"NO RUNNING SHOES YET");PSPNativeMemLog("[RUN] RUN button: running shoes %s",P3DS_PgShoes<0?"not known yet (no step since boot)":"not given by the game yet");}
     else{P3DS_RunToggle=!P3DS_RunToggle;P3DS_Toast(P3DS_RunToggle?"RUN ON":"RUN OFF");PSPNativeMemLog("[RUN] RUN button -> run toggle %d (shoes %d)",P3DS_RunToggle,P3DS_PgShoes);}BLINV;}
    else if(bmDown==20||bmDown==24){
     const int slot=bmDown==20?1:2;
     if((kbFire||hLast==bmDown)&&!tDrag&&!bmHold&&P3DS_InField&&(slot==1?P3DS_PgItem:P3DS_PgItem2)>0){
      P3DS_PgItemReq=slot;
      PSPNativeMemLog("[BMENU] requested registered item slot %d",slot);
     }
    }
    else{const int act=kAct[bmDown];
    if(!((P3DS_StartAvail>>act)&1)){P3DS_Toast("NOT AVAILABLE YET");PSPNativeMemLog("[BMENU] %s tapped but not in the game's menu (avail mask %04x)",kNm[bmDown],P3DS_StartAvail);}
    else if(P3DS_PanelPartyOn){PSPNativeMemLog("[PANEL] ignore %s tap while party is in the panel",kNm[bmDown]);}
    else if(P3DS_StartReq<0){P3DS_StartReq=act;bmAge=0;bmFlow=1;bmFlowT=0;if(!bmHold){P3DS_InjectKeys=KEY_X;P3DS_InjectFrames=2;}PSPNativeMemLog("[BMENU] tap %s -> action %d, %s",kNm[bmDown],act,bmHold?"Start menu already open, selecting it":"pressing X to open the Start menu");}}}
   if(!tNow)bmDown=-1;bmPrev=tNow;
   P3DS_OvN=0;
   u32*b=(u32*)bot;const bool blink=((svcGetSystemTick()/(SYSCLOCK_ARM11/2))&1)!=0;
   {static const char*const kBl[kBlButtonCount]={"POKEDEX","POKEMON","BAG","POKEGEAR","TRAINER","SAVE","OPTIONS","MAP","ITEM 1","RUN","ITEM 2"},*const kBlA[kBlButtonCount]={"DEX","PKMN","BAG","GEAR","CARD","SAVE","OPTS","MAP","1","RUN","2"};extern volatile int P3DS_RunToggle;
    static const char*const kMapBl[3]={"INFO","WORLD","LOCAL"};const char*lb[kBlButtonCount];bool on[kBlButtonCount];for(int i=0;i<kBlButtonCount;i++){lb[i]=kBl[i];on[i]=i<7?((P3DS_StartAvail>>kAct[i])&1)!=0:true;}
    const int runNow=P3DS_RunToggle;lb[9]=P3DS_PgShoes!=1?"NO SHOES":runNow?"RUN ON":"RUN OFF";on[9]=P3DS_PgShoes==1&&runNow;const char*al[kBlButtonCount];for(int i=0;i<kBlButtonCount;i++)al[i]=(ppChrome?lb[i]:kBlA[i]);al[9]=P3DS_PgShoes!=1?(ppChrome?"NO SHOES":"--"):(runNow?(ppChrome?"RUN ON":"ON"):(ppChrome?"RUN OFF":"OFF")); /* run 121: no short DEX/PKMN column while party is in the panel */lb[7]=blMode<0?"JOHTO":kMapBl[blMode];if(pxRinging()){lb[3]="ANSWER";al[3]="CALL";}
    static unsigned icMask;static int icItem=-2,icItem2=-2,icGender=-2;static bool icTried;
    if(P3DS_PgReady&&(!icTried||icItem!=P3DS_PgItem||icItem2!=P3DS_PgItem2||icGender!=P3DS_PgGender)){icTried=true;icItem=P3DS_PgItem;icItem2=P3DS_PgItem2;icGender=P3DS_PgGender;icMask=blBuildIcons();
     PSPNativeMemLog("[ICONS] game icons from the ROM: buttons %02x heads %d (items %d/%d, icon mask %u, gender %d)",icMask&0x7F,(icMask>>16)&3,icItem,icItem2,blItemIconMask,icGender);}
    const bool native=P3DS_ScaleMode()!=0&&icMask!=0;blGameIconMask=native?(icMask&0x7FF):0;
    const int g=P3DS_PgGender==1?1:0;gPg.gameMarker=native&&((icMask>>(16+g))&1);gPg.gameIco=false; /* run 14: labelled text stats, no half-size icons */
    {static uint32_t psT;static uint16_t psPrev[101][9];if(P3DS_PsTick!=psT){psT=P3DS_PsTick;if(memcmp(psPrev,P3DS_PsStat,sizeof psPrev)){memcpy(psPrev,P3DS_PsStat,sizeof psPrev);BLINV;} /* run 62: the game republishes these stats every 16 steps even when nothing changed; that repainted the overlay (10.7 ms) every ~2.5 s of walking */ static bool lg;if(!lg){lg=true;
      for(int i=0;i<kPgN;i++)if(P3DS_PgName[i][0]&&(blHas(P3DS_PgName[i],"route 29")||blHas(P3DS_PgName[i],"route 30")||blHas(P3DS_PgName[i],"route 31")||blHas(P3DS_PgName[i],"cherrygrove")||blHas(P3DS_PgName[i],"new bark")))
       PSPNativeMemLog("[PGSTAT] %s: species %d (caught %d, seen %d), trainers %d/%d, items %d/%d, hidden %d/%d",P3DS_PgName[i],P3DS_PsStat[i][0],P3DS_PsStat[i][1],P3DS_PsStat[i][2],P3DS_PsStat[i][4],P3DS_PsStat[i][3],P3DS_PsStat[i][6],P3DS_PsStat[i][5],P3DS_PsStat[i][8],P3DS_PsStat[i][7]);
      const uint16_t*t=P3DS_PsStat[100];PSPNativeMemLog("[PGSTAT] whole map: species %d (caught %d, seen %d), trainers %d/%d, items %d/%d, hidden %d/%d",t[0],t[1],t[2],t[4],t[3],t[6],t[5],t[8],t[7]);}}}
    /* run 22: nothing is drawn until the game has published the ROM art and the player's position (hooks 0081/0094,
       the first field frame); before, the column showed our drawn fallback icons and the map "LOCATING..." for a moment */
    const bool blReady=P3DS_PgReady&&icTried&&mm.have;
    if(!blReady){for(int i=0;i<256*192;i++)b[i]=SUI_RGB(16,32,72);P3DS_OvN=0;BLINV;static bool lg;if(!lg){lg=true;PSPNativeMemLog("[BMENU] waiting for the game's icons and position: bottom screen blank");}}
    else{
    {/* run 17: the overlay was repainted (gradient, map, 10 buttons, text) and re-uploaded 30x/s = +10.4 ms present (log 2026-10-26: 22 fps with tiles, 30 without). Paint into blCache only when an input changed, copy it otherwise, and tell the GPU path the bottom texture is unchanged. */
     static u32*blCache;static unsigned blSeenGen=~0u,blKey,blRedraw,blReuse,blAge;static u64 blUs;
     unsigned key=(unsigned)(gBlHd?0:pressShow)+16u*(unsigned)(blink&&pxRinging())+64u*(unsigned)(blMode+1)+512u*P3DS_StartAvail+0x40000000u*(P3DS_PgShoes==1)+0x20000000u*(runNow!=0);for(int i=0;i<kBlButtonCount;i++)key=key*31u+(on[i]?1u:0u)+(unsigned)(uintptr_t)lb[i]*7u+(unsigned)(uintptr_t)al[i]*11u;key=key*31u+icMask;key=key*31u+(unsigned)native;key=key*31u+(unsigned)pxPane();key=key*31u+(unsigned)pgMapZoomIdx()+4u*(unsigned)pgRoamSpr();key=key*31u+(P3DS_PanelPartyWant?1u:0u)+(P3DS_PanelPartyOn?2u:0u)+(ppChrome?8u:0u);key=key*31u+(unsigned)pxRingShown();key=key*31u+(unsigned)(P3DS_MobilePcAnimFrame()+2)*19u+(P3DS_MobilePcChipOn()?4u:0u);key=key*31u+(unsigned)(gBlSideHid+2*gBlTopHid+4*gBlGrabOn); /* run 139: panel Want/On in the key (pxBag/pxParty draw a plain header while set); the blink cache pair flipped between a stale ITEMS (5) header and BAG */ /* run 118: pane + sticky ring so ANSWER banner is never stuck in the overlay cache */
     /* sharp text: not while the panel shows the party/bag app (its picture covers the panel; the native layer must not show through) */
     const bool txRec=btxMode()&&!P3DS_PanelPartyWant&&!P3DS_PanelPartyOn&&!ppChrome;key=key*31u+(txRec?1u:0u);
     if(!blCache)blCache=(u32*)malloc(256*192*4);
     /* fps_tweaks >= 2 (2026-10-27): the blink flips twice a second and each flip repainted the whole overlay (~10.7 ms,
        log run 24: 20 of ~25 repaints per 300 frames, a dropped frame each). Keep one cached picture per blink state. */
     static SBtxList*btxL[2]; /* the native strings of blCache / blCacheB */
     static u32*blCacheB;static unsigned blSeenGenB=~0u,blKeyB,blAgeB;const bool twB=P3DS_FpsTweaks()>=2&&blink&&pxRinging();
     if(twB&&!blCacheB)blCacheB=(u32*)malloc(256*192*4);
     u32*const cc=twB?blCacheB:blCache;unsigned&cGen=twB?blSeenGenB:blSeenGen,&cKey=twB?blKeyB:blKey,&cAge=twB?blAgeB:blAge;
     /* fps_tweaks >= 2: the unchanged picture was force-repainted every 60 frames (idle log: 4 to 6 repaints per 300 at ~10.7 ms, a hitch every 2 s). Input and state changes already bump blGen/key, so the safety refresh is now every 20 s. */
     static const u32*blShown; /* the cached picture presented last frame: only that one lets the GPU present skip the bottom upload */
     static bool mkBlink,mkShown;static int mkN,mkX[4],mkY[4];static unsigned rpLog; /* mkBlink = blink state drawn into the cached picture, mkShown = state last presented */
     const bool fieldSurface = (power & 0x8000) && P3DS_InField && !P3DS_InBattle && !ppChrome;
     if(cc&&cGen==blGen&&cKey==key&&++cAge<(P3DS_FpsTweaks()>=2?600:60)){
      blSameFrame=cc==blShown;
      // The worker left Engine B untouched when the Bottom Menu covered it.
      const bool keepSurface = fieldSurface && async && bHideB && bStale &&
                               b == previousMenuSurface && blSameFrame && mkShown == blink;
      if(!keepSurface) memcpy(b,cc,256*192*4);
      blReuse++;blShown=cc;
     }
     else{if(rpLog<24){rpLog++;PSPNativeMemLog("[BMENU] repaint %u: %s (last BLINV at render3ds.cpp:%u, blink %d)",rpLog,!cc?"no cache":cGen!=blGen?"overlay state changed":cKey!=key?"key changed (button/mode/icons/pane)":"safety refresh",blLine,(int)blink);}
      blShown=cc;const u64 t0b=svcGetSystemTick();cAge=0;cGen=blGen;cKey=key;gPg.moving=false;gMkRec=true;gMkN=0;if(txRec)btxBegin(*gBtx,b);blDraw(b,kSuiText,mm,blMode<0?-1:blMode,blink,lb,al,on,buttonPress);gMkRec=false;{SBtxList*&tl=btxL[twB?1:0];if(txRec&&!tl){tl=(SBtxList*)calloc(1,sizeof(SBtxList));}if(txRec&&tl){btxEnd(*gBtx,*tl);btxLog("panel",tl);}else{if(gBtx)gBtx->on=false;if(tl&&tl->n){tl->n=0;tl->gen++;}}}mkN=gMkN;for(int i=0;i<mkN;i++){mkX[i]=gMkX[i];mkY[i]=gMkY[i];}mkBlink=blink;if(gPg.moving){static unsigned mvT;if(P3DS_FpsTweaks()<5||(mvT++&1)==0)BLINV;}if(cc)memcpy(cc,b,256*192*4);blRedraw++;pfBlRep++;blUs+=(svcGetSystemTick()-t0b)/CPU_TICKS_PER_USEC;}
     btxShow(txRec?btxL[twB?1:0]:nullptr);txLastOn=P3DS_TxOn!=0; /* this picture's text, drawn at 320x240 over it */
     if(mkBlink!=blink)for(int i=0;i<mkN;i++)mmPlayer(b,mkX[i],mkY[i],blink); /* the cached picture has the other blink state: redraw just the marker */
     if(mkShown!=blink){mkShown=blink;blSameFrame=false;}
     if(fieldSurface) lastMenuSurface=b;
     {static unsigned lg;if(++lg%300==0){PSPNativeMemLog("[BMENU] overlay cache: reused %u, repainted %u of last 300 (%u us per repaint)",blReuse,blRedraw,blRedraw?(unsigned)(blUs/blRedraw):0);blReuse=blRedraw=0;blUs=0;}}} /* run 16: map still sliding to the new location */
    /* run 18 bottom_hd=1 (default): the button column at native 320x240 (ss3ds_blnative.h, after GabeSud0's port_lowermenu.c); 0 = the run 17 stretched column */
    static int bnX[kBlButtonCount],bnY[kBlButtonCount];static unsigned bnKey=~0u;const int bhd=bottomHdCfg()&&P3DS_ScaleMode()!=0;static int bhdPrev=-1;if(bhd!=bhdPrev){bhdPrev=bhd;bnKey=~0u;gBlHd=bhd;BLINV;}
    if(native||(bhd&&P3DS_ScaleMode()!=0)){int n=0;auto R=[&](int dx,int dy,int w,int h,int sx,int sy){if(n<96){P3DS_OvRects[n]={(short)dx,(short)dy,(short)w,(short)h,(short)sx,(short)sy};n++;}};
     /* clipped to the screen (the sliding column and rolling tabs run off its edges) */
     auto RC=[&](int dx,int dy,int w,int h,int sx,int sy){if(dx<0){sx-=dx;w+=dx;dx=0;}if(dy<0){sy-=dy;h+=dy;dy=0;}if(dx+w>320)w=320-dx;if(dy+h>240)h=240-dy;if(w>0&&h>0)R(dx,dy,w,h,sx,sy);};
     const int so=bhd?gBlSideN:0,colL=235+so; /* map icons right of colL are under the column (it slides over the widened panel) */
     if(bhd){const int pr=buttonPress;unsigned k=(unsigned)(pr+1)*2654435761u^(native?icMask:0u)*40503u;for(int i=0;i<kBlButtonCount;i++)k=k*31u+(on[i]?1u:0u)+(unsigned)(uintptr_t)lb[i]*7u+(unsigned)(uintptr_t)al[i]*11u;
      k=k*31u+bnAtlasGen;k=k*31u+(pxOn()?(unsigned)pxPane()+1u:0u)+(unsigned)pxNTab()*13u+(unsigned)(P3DS_MobilePcAnimFrame()+2)*17u+(unsigned)(P3DS_MobilePcZoomFrame()+2)*29u+(P3DS_MobilePcChipFooterShown()?3u:0u)+(ppChrome?8u:0u)+(P3DS_PanelPartyWant?1u:0u)+(P3DS_PanelPartyOn?2u:0u);k=k*31u+(unsigned)(gBlSideHid+2*gBlTopHid+4*gBlGrabOn);
      static SBnTabDst bnTabD[kPxMaxTab]; static int bnTabN;
      if(k!=bnKey){bnKey=k;bnFrame(P3DS_OvAtlasGet(),lb,al,on,pr,native?(icMask&0x7FF):0,bnX,bnY);bnTabN=0;
       if(pxOn()){int cx0[kPxMaxTab],cx1[kPxMaxTab],cy0,cy1;pxChips(kSuiText,kBlPanX1,kBlPanY0,cx0,cx1,&cy0,&cy1);bnTabN=bnTabStrip(P3DS_OvAtlasGet(),pxPane(),pxNTab(),cx0,cx1,cy0,cy1,kPxTabIcon,kPxTabs,kPxTabShort,bnTabD,kPxMaxTab);
        static bool lgT;if(!lgT){lgT=true;PSPNativeMemLog("[BMENU] native tab strip: %d buttons, column-style icon cells, labels and red accents",bnTabN);}}
       bnGrabPills(P3DS_OvAtlasGet());P3DS_OvDirty=1;static bool lg;if(!lg){lg=true;PSPNativeMemLog("[BMENU] native column drawn (atlas 512x256)");}}
      /* 2026-11-25 collapsible panels: so = native px the column is pushed right this frame. The frame's top/bottom edges grow under
         it (copies of their plain middle), the column is cut at the screen edge, and the handle pills ride on its left strip. */
      if(so>0){RC(235,0,so,4,100,160);RC(235,236,so,4,100,164);}
      RC(235+so,0,85,240,256,0);R(0,0,235,4,0,160);R(0,236,235,4,0,164);R(0,4,4,232,344,0);
      if(gBlGrabOn){RC(237+so,4,kBnGrabW,kBnGrabH,kBnGrabAX+(gBlTopHid?36:24),kBnGrabAY);RC(237+so,110,kBnGrabW,kBnGrabH,kBnGrabAX+(gBlSideHid?12:0),kBnGrabAY);}
      if(gBlTopN<kBlTopSlideN)for(int i=0;i<bnTabN;i++)RC(bnTabD[i].dx,bnTabD[i].dy-gBlTopN,bnTabD[i].w,bnTabD[i].h,bnTabD[i].sx,bnTabD[i].sy);}
     for(int i=0;i<7;i++)if(native&&((icMask>>i)&1)){int x0,y0,x1,y1;blRect(i,&x0,&y0,&x1,&y1);if(bhd)RC(bnX[i]+so,bnY[i],20,22,i*20,0);else R(x0*5/4+1,(y0*5+3)/4-1,20,22,i*20,0); /* run 13: 22 rows, the top one in the 1 px gap, so the Pokedex symbol is not clipped */}
     if(native)for(int slot=0;slot<2;slot++){
      const int i=slot?kBlItem2:kBlItem1;
      if(!(icMask&(1u<<i)))continue;
      int x0,y0,x1,y1;blRect(i,&x0,&y0,&x1,&y1);
      RC(bhd?bnX[i]+so:(x0+x1)*5/8-kBlItemIconSize/2,bhd?bnY[i]:(y0+y1)*5/8-kBlItemIconSize/2,
        kBlItemIconSize,kBlItemIconSize,64+kBlItemIconSize*slot,32);
     }
     if(blMode<0&&gPg.decoded&&gPg.gameIco&&!pxPane())for(int k=0;k<gPg.nIco;k++)if(gPg.ico[k].x*5/4+10<=colL)R(gPg.ico[k].x*5/4,gPg.ico[k].y*5/4+1,10,11,gPg.ico[k].k*12,64);
     if(gPg.gameMarker&&gPg.markOk&&blMode<0&&gPg.decoded&&!pxPane()&&pgDsToNative(gPg.markX)+16<=colL)R(pgDsToNative(gPg.markX)-16,pgDsToNative(gPg.markY)-18,32,32,g*32,32); /* head sits on the same DS pixel the scaled map shows; run 118 B3: no stale MAP head on list panes */
     P3DS_OvN=n;}
    } /* run 22 blReady */
    {static bool once;if(!once){once=true;PSPNativeMemLog("[BMENU] layout JOHTO: map panel %dx%d, 8 buttons + two registered items and Run",kBlPanX1-kBlPanX0,kBlPanY1-kBlPanY0);}}}
  }else{/* 2026-11-04: the frame the tiles hide (battle start, warps), engine B was not composed last frame (bHideB), so the bottom still shows
     the last menu picture once; its HD column overlay stays for that frame too (it flashed the low-res fallback column for a frame) */
   if(!bHideB||P3DS_MenuOpen){P3DS_OvN=0;txLastOn=false;}else if(txLastOn)P3DS_TxOn=1; /* the hide frame shows the last menu picture: keep its text */
   bmDown=-1;bmPrev=(hidKeysHeld()&KEY_TOUCH)!=0;}}
 pfT[PF_BMENU]+=svcGetSystemTick()-tBm0;
 /* Mobile PC: native BOXES chip on the official party footer, plus the short open zoom, even when JOHTO chrome is hidden. */
 {const int zf=P3DS_MobilePcZoomFrame(); const bool chip=P3DS_MobilePcChipFooterShown();
  u32 *mpcAt=P3DS_OvAtlasGet();
  if((chip||zf>=0)&&P3DS_ScaleMode()!=0&&mpcAt){
    int cx0,cy0,cx1,cy1; P3DS_MobilePcChipRectNative(&cx0,&cy0,&cx1,&cy1);
    static int cw,ch; static unsigned chipGen=~0u; static int lastAf=-2; const int af=P3DS_MobilePcAnimFrame();
    if(chipGen!=bnAtlasGen||af!=lastAf){bnBoxesChip(mpcAt,af,&cw,&ch);chipGen=bnAtlasGen;lastAf=af;P3DS_OvDirty=1;}
    /* a 16x16 blue tile for the zoom wipe, just under the chip in the atlas */
    {const uint32_t bl=bnRGB(20,80,160); for(int y=0;y<16;y++) for(int x=0;x<16;x++) mpcAt[(kBnZoomAY+y)*512+(kBnZoomAX+x)]=bl;}
    int n=P3DS_OvN; auto R=[&](int dx,int dy,int w,int h,int sx,int sy){if(n<96){P3DS_OvRects[n]={(short)dx,(short)dy,(short)w,(short)h,(short)sx,(short)sy};n++;}};
    if(zf>=0){
      const int t=zf>kMobilePcZoomLast?kMobilePcZoomLast:zf;
      const int x0=cx0+(0-cx0)*t/kMobilePcZoomLast, y0=cy0+(0-cy0)*t/kMobilePcZoomLast;
      const int x1=cx1+(320-cx1)*t/kMobilePcZoomLast, y1=cy1+(240-cy1)*t/kMobilePcZoomLast;
      int w=x1-x0, h=y1-y0; if(w<1)w=1; if(h<1)h=1;
      R(x0,y0,w,h,kBnZoomAX,kBnZoomAY);
    }
    if(chip){
      const int pad=kBnBoxesPad; R(cx0-pad,cy0-pad,cw,ch,kBnBoxesAX,kBnBoxesAY);
    }
    P3DS_OvN=n;
  }
 }
 /* fps_tweaks >= 2: this frame's Bottom menu painted the whole bottom image (blDraw / blCache / blank / suiBackground cover
    256x192), so next frame engine B is not composed; the frame it hides again, the bottom shows the last menu picture once */
 {extern int P3DS_BotFade;static int lastBF;const int prevBF=lastBF;P3DS_BotFade=0;
  if(!bmShow&&bHideB)P3DS_BotFade=prevBF; /* the hide frame still shows last frame's menu picture (engine B was skipped): keep its fade too */
  else if(bmShow&&!P3DS_ConsoleOnBottom()&&!P3DS_PanelPartyWant&&!P3DS_PanelPartyOn&&!sRetHold&&!sSwapAct){ /* not while the panel holds the field: the game fades behind it */const unsigned mb=reg16((power&0x8000)?0x106C:0x6C),m=mb>>14;int f=(int)(mb&31);if(f>16)f=16;
  if(gBmGapOnly){P3DS_BotFade=-16;f=0;} /* the bottom shows black, not the menu, between a tile tap and the new screen (the menu used to fade back in there for ~0.7 s) */
  if(f&&(m==1||m==2)){P3DS_BotFade=m==1?f:-f;static unsigned n;if(n++%120==0)PSPNativeMemLog("[BMENU] bottom menu follows the game's fade (MASTER_BRIGHT %04x)",mb);}}
  lastBF=P3DS_BotFade;}
 const bool heldMenu=bHideB&&(power&0x8000);
 bHideB=P3DS_FpsTweaks()>=2&&bmShow&&(power&0x8000)&&!P3DS_ConsoleOnBottom()&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant; /* run 134: bag/summary in the panel is engine B on the bottom LCD, so it must be drawn */
 /* ss3ds menu_button (default LEFT): small button in a corner of the touch screen, overworld only, tap = settings app.
    Drawn into the composed bottom image every frame (idempotent), so a reused bottom frame keeps it. */
 static bool btnPressed,btnDirty,btnWas;
 {const int side=menuBtnCfg()-1;const bool show=side>=0&&!bmShow&&!subBusyV&&P3DS_InField&&!P3DS_MenuOpen&&menuCfg()&&!P3DS_ConsoleOnBottom();
  if(show)suiMenuButton((u32*)bot,side,btnPressed);if(show!=btnWas){btnWas=show;btnDirty=true;BLINV;PSPNativeMemLog("[BTN] button %s",show?"shown":"hidden");}}
 drawTypeHint((u32*)bot); /* ss3ds 0121: move type tags on the FIGHT menu buttons (touch screen), idempotent per frame */
 P3DS_Slot2Present((u32*)top,(u32*)bot); /* visual Slot 2: official windows on top, GBA button / list on bottom */
 P3DS_StripOn=0; /* ss3ds: Platinum's run 78 bottom button strip (Menu / Ball shortcuts) is not used */
 int showNative=0;
 const int nativeMode=nativeWideCfg();
 int mode=P3DS_ScaleMode();if(titleCleanActive)mode=1;
 static int gpuOk=-1;if(mode&&gpuOk<0){gpuOk=P3DS_GpuInit();printf("[3DS] GPU scaling init %s\n",gpuOk?"ok":"FAILED (falling back to 1:1)");}
 {/* run 43 wideview (experimental, config wideview=1, default 0; L+R+X toggles): Hor+ side strips of the 3D world in
     the pillarbox (mode 1, overworld only, 3D on BG0). The flag drives the NEXT frame's 3D pass; the strips drawn now
     come from this frame's pass. Off = no extra work at all. */
  if(wideCfg<0){wideCfg=1;/* ss3ds: default on (wide 400 px top screen) */FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"wideview=%d",&x)==1)wideCfg=x!=0;fclose(f);}PSPNativeMemLog("[WIDE] wideview=%d",wideCfg);}
  /* 2026-11-19: the L+R+X wide view toggle is gone; wide view is how the port looks (config.txt wideview=0 is still read as an escape hatch) */
  const u32 dc=reg32(0);const bool act=wideCfg&&P3DS_InField&&mode==1&&gpuOk==1&&(dc&8)&&(dc&0x100)&&((dc>>16)&3)==1&&engineA.Enabled;
  {static int lastAct=-1;if((int)act!=lastAct){lastAct=act;PSPNativeMemLog("[WIDE] active=%d (cfg %d field %d mode %d 3Dbg0 %d)",(int)act,wideCfg,P3DS_InField,mode,(int)((dc&0x108)==0x108));}}
  {const u64 tds=svcGetSystemTick();G3G_DirectStrips();pfT[PF_DSTRIP]+=svcGetSystemTick()-tds;}/* gpu_direct3d wide: convert this frame's side strips from the readback G3G_End queued */
  /* battle_area CAMERA (2026-12-22): the camera frames are drawn while the screen is black, when the game may have BG0 off, so act is
     false and the 3D pass drew no side strips: the picture's sides were then made up. While the camera holds, the 3D pass is asked
     for its wide strips anyway (they only feed the picture; the black screen shows nothing). */
  const bool camWide=wideCfg&&P3DS_InField&&mode==1&&gpuOk==1&&P3DS_BaCamHolding();
  P3DS_WideStrip[0]=(act||camWide)&&G3G_Wide&&G3G_StripValid>=1?G3G_Strip[0]:nullptr;P3DS_WideStrip[1]=(act||camWide)&&G3G_Wide&&G3G_StripValid>=2?G3G_Strip[1]:nullptr;
  if(P3DS_BaCamGrabNow()){/* battle_area CAMERA (hook 0340): this hidden black frame's 3D layer is the battle camera picture; empty pixels become sky in battlearea.c */
   if(G3G_NativeEyes>0)P3DS_GcCamGrabNative();else{G3G_DirectResolve();P3DS_BaCamGrabCpu(GPU3D::NativeFrame,P3DS_WideStrip[0]);}}
  if(act&&P3DS_WideStrip[0]){/* window-aware 3D strips (see winEdge): rows where the DS hides BG0 (the 3D) at the edge get the backdrop; rows where a black BG covers the edge (edgeBgBlack) go black */
   const u16 bp=*(const u16*)GPU::Palette;const u32 r=bp&31,g=(bp>>5)&31,b=(bp>>10)&31;const u32 bdc=(((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((b<<3)|(b>>2))<<8)|0xFF;
   static u32 wcp[2][64*192];bool cp=false;unsigned rows=0;for(int y=0;y<192;y++)for(int side=0;side<2;side++){const bool hid=!(winEdge(y,side)&1);if(!hid&&!edgeBgBlack(y,side))continue;rows++;
    if(!cp){cp=true;for(int e=0;e<2;e++)if(P3DS_WideStrip[e]){memcpy(wcp[e],P3DS_WideStrip[e],sizeof wcp[e]);P3DS_WideStrip[e]=wcp[e];}} /* a copy: the 3D strips may be reused unchanged next frame */
    for(int e=0;e<2;e++)if(P3DS_WideStrip[e]){u32*o=wcp[e]+y*64+side*32;for(int x=0;x<32;x++)o[x]=hid?bdc:0x000000FFu;}}
   if(rows){winStripN++;winStripRows+=rows;if(winStripN==1||winStripN%300==0)PSPNativeMemLog("[WIDE] window/black-BG hidden strip rows: %u frames, avg %u rows (DISPCNT %08x WININ %04x WINOUT %04x)",winStripN,winStripRows/winStripN,(unsigned)dc,reg16(0x48),reg16(0x4A));}}
  if(!P3DS_WideStrip[0]&&fillReady&&gpuOk==1){P3DS_WideStrip[0]=P3DS_WideFillBuf;P3DS_WideStrip[1]=P3DS_WideFillBuf;P3DS_WideFxOn=1;}
  if(!P3DS_WideStrip[0]&&wnReady&&gpuOk==1){P3DS_WideStrip[0]=P3DS_WideFillBuf;P3DS_WideStrip[1]=stereo?P3DS_WideFillBuf:nullptr;} /* run 65 wide_menus (fade applied in strips()) */
  /* 2026-11-05: only the real wide_fx pass fills P3DS_WideFxBuf; the edge fill also sets WideFxOn (= fades already in the picture),
     and this swap used to replace its strips with the empty wide_fx buffer: edge fill always showed black bars */
  if(wideFxCfg()&&wideFxReal>=1&&P3DS_WideStrip[0])P3DS_WideStrip[0]=P3DS_WideFxBuf[0];if(wideFxCfg()&&wideFxReal>=2&&P3DS_WideStrip[1])P3DS_WideStrip[1]=P3DS_WideFxBuf[1];
  if(gWlDone&&P3DS_WideStrip[0]==P3DS_WideFillBuf)P3DS_WideFxOn=1; /* wide_layouts: widecomp applied brightness and blends itself; strips() must not add the 3D fade rule (BG0 off = black) */
  if((panelPartyCfg()||pxNativeGear(1))&&P3DS_InField&&!P3DS_PanelPartyWant&&!P3DS_PanelPartyOn&&!sRetHold){sStripHoldOk=0;for(int e=0;e<2;e++)if(P3DS_WideStrip[e]){memcpy(sStripHold[e],P3DS_WideStrip[e],sizeof sStripHold[e]);sStripHoldOk|=1<<e;}} /* run 136 */
  G3G_Wide=act||camWide;
  /* run 45 wide_cull=1 (default; only while wideview is active): the game's box test (map props / buildings) uses a
     1.25x wider view so the side strips are populated. 0 = DS culling (edge pop-in). */
  static int wideCull=-1;if(wideCull<0){wideCull=1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"wide_cull=%d",&x)==1)wideCull=x!=0;fclose(f);}PSPNativeMemLog("[WIDE] wide_cull=%d",wideCull);}
  P3DS_WideCull=(act||camWide)&&wideCull?(nativeMode?2:1):0;  /* battle_area: the camera frames keep the props at the picture's sides */
  showNative=act&&nativeMode&&G3G_NativeEyes>0&&(power&0x8000)&&!P3DS_InBattle;
  /* run 47 land_fastload=1 (default: only while wideview is active; 2 = always, 0 = off): the game's lazy map-block
     loader reads a new block's model in 56 KiB chunks, one per frame, then binds/initialises it on later frames; with
     the wider view the far corners can show a block (grass, ground) popping in during those frames. Fast mode does the
     whole read + bind + init in one task step (ROM is cached; ~100-200 KiB). */
  static int landCfg=-1;if(landCfg<0){landCfg=1;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"land_fastload=%d",&x)==1)landCfg=x;fclose(f);}PSPNativeMemLog("[WIDE] land_fastload=%d",landCfg);}
  P3DS_LandFast=landCfg==2||(landCfg==1&&act);}
 /* run 125: present party+chrome from a private scratch buffer. Painting into display[0]/bot)
    was visible in CPU samples then lost: engine A / GPU compose can rewrite that buffer before upload.
    Scratch is not a game framebuffer, so the upload sees what we composed. */
 /* run 133: between the tab tap (Want=1) and the app's Init (~9 frames) the game fades the field to black (SS-FADE, MBRIGHT 8005->8010), which showed as a pause and a black top screen; keep showing the last field frame from the tap on */
 if(P3DS_PanelPartyWant||P3DS_PanelPartyOn||sRetHold)holdSync(); /* direct screen: the field hold is fetched now if the panel is about to show it */
 const bool ppSnapWait=P3DS_PanelPartyOn&&!P3DS_InField&&!sPartySnapOk; /* run 141: app is up but its first picture is not: keep the previous panel and the held field, no blank frame */
 if((P3DS_PanelPartyWant||ppSnapWait)&&(!P3DS_PanelPartyOn||ppSnapWait)&&sFieldHoldOk&&!P3DS_MenuOpen){top=sFieldHold;if(stereo)eyeL=eyeR=sFieldHold;P3DS_WideStrip[0]=(sStripHoldOk&1)?sStripHold[0]:nullptr;P3DS_WideStrip[1]=(sStripHoldOk&2)?sStripHold[1]:nullptr;if(P3DS_WideStrip[0])P3DS_WideFxOn=1;} /* run 143: the held strips too while the app opens (the wide strips went black for ~9 frames); run 140: 3D slider on: both eyes show the held field, not the app's own top screen */
 if(sRetHold&&sFieldHoldOk&&!P3DS_MenuOpen){top=sFieldHold;if(stereo)eyeL=eyeR=sFieldHold;P3DS_WideStrip[0]=(sStripHoldOk&1)?sStripHold[0]:nullptr;P3DS_WideStrip[1]=(sStripHoldOk&2)?sStripHold[1]:nullptr;if(P3DS_WideStrip[0])P3DS_WideFxOn=1;} /* run 143: the field fades in from black after the app closes (SS-FADE steps=6); show the last field frame and its strips until the live brightness is back */
 /* 2026-11-04 (Nathan: "screen swaps" must be seamless): during a tab swap out of an app in the panel (BAG -> PHONE etc.) the panel
    block below is skipped, so the top showed the app's own top screen (the Bag's item picture) and its fade to black for ~1 s
    (Azahar, run 148 build). Keep the held field and its strips on top until the field is back, as when the app opens. */
 if(sSwapAct&&P3DS_PanelPartyOn&&!P3DS_InField&&sFieldHoldOk&&!P3DS_MenuOpen){holdSync();top=sFieldHold;if(stereo)eyeL=eyeR=sFieldHold;P3DS_WideStrip[0]=(sStripHoldOk&1)?sStripHold[0]:nullptr;P3DS_WideStrip[1]=(sStripHoldOk&2)?sStripHold[1]:nullptr;if(P3DS_WideStrip[0])P3DS_WideFxOn=1;
  {static unsigned sw;if(++sw%60==1)PSPNativeMemLog("[PANEL] tab swap: held field kept on top (%u frames so far)",sw);}}
 if(P3DS_PanelPartyOn&&!P3DS_InField&&!P3DS_MenuOpen&&!P3DS_ConsoleOnBottom()&&!ppSnapWait){ /* 2026-11-04: also during a tab swap, with the app picture frozen (sPartySnap is not taken while sSwapAct), instead of a blank panel for ~1 s */
  static unsigned ppLog;static u32 sPanelBot[256*192];int dx0=0,dy0=0,dx1=0,dy1=0;
  // Phone calls and Radio programs use upper LCD rows 128–183 for their title and dialogue.
  constexpr int gearTextHeight=62, gearTextSourceY=125;
  // The native switcher starts at row 160. A Phone context menu temporarily uses that strip for its tooltip.
  const int sourceHeight=gearTextStrip&&!P3DS_PanelGearTooltip?160:192;
  static u32 gearText[256*(gearTextHeight-2)];
  if(gearTextStrip&&!sSwapAct){
   topTouch();
   memcpy(gearText,top+gearTextSourceY*256,sizeof gearText);
  }
  if(bot){
   memcpy(sPanelBot,bot,sizeof sPanelBot); /* chrome (and any game bottom) snapshot */
   if(sPartySnapOk){
    const int x0=kBlPanX0+(gearTextStrip?2:0),y0=kBlPanY0+17,x1=kBlPanX1-(gearTextStrip?2:0);
    const int y1=kBlPanY1-(gearTextStrip?gearTextHeight+1:0),dw=x1-x0,dh=y1-y0;
    if(dw>0&&dh>0){
     int outW,outH;if(gearTextStrip){outW=dw;outH=dh;}else if(dw*192<=dh*256){outW=dw;outH=(192*dw+128)/256;}else{outH=dh;outW=(256*dh+96)/192;}
     if(gearTextStrip&&outW>204)outW=204; /* same 256 px final-buffer limit */
     if(!gearTextStrip){const int capW=204,capH=153;if(outW>capW){outH=outH*capW/outW;outW=capW;}if(outH>capH){outW=outW*capH/outH;outH=capH;}} /* 2026-11-26: the final-res panel buffer is 256 px max (x1.25) */
     if(outW<1)outW=1;if(outH<1)outH=1;if(outW>dw)outW=dw;if(outH>dh)outH=dh;
     const int ox=x0+(dw-outW)/2,oy=y0+(dh-outH)/2;dx0=ox;dy0=oy;dx1=ox+outW;dy1=oy+outH;
     /* run 138: the panel picture is resampled once, to the final bottom-screen size (dest x 1.25), and drawn by the GPU over the stretched DS bottom (gpuscale.c pnDraw). */
     bool ppHd=false;
     if(mode&&gpuOk==1){int fx0=dx0*5/4,fy0=dy0*5/4,fw=(dx1*5+3)/4-fx0,fh=(dy1*5+3)/4-fy0;if(fw>256)fw=256;if(fh>256)fh=256;
      u32*pb=P3DS_PnBufGet();
      if(pb&&fw>0&&fh>0){static unsigned genDone=~0u;static int fwD,fhD,shD;
       if(genDone!=sPartySnapGen||fw!=fwD||fh!=fhD||sourceHeight!=shD){ppFinalResample(sPartySnap,sourceHeight,pb,fw,fh);genDone=sPartySnapGen;fwD=fw;fhD=fh;shD=sourceHeight;P3DS_PnDirty=1;}
       P3DS_PnX=fx0;P3DS_PnY=fy0;P3DS_PnW=fw;P3DS_PnH=fh;P3DS_PnOn=1;ppHd=true;}}
     if(!ppHd){
     /* run 128: box (area-average) downscale; nearest-neighbour dropped pixels unevenly and made the party text look blurry/garbled */
     for(int y=0;y<outH;y++){const int sy0=y*sourceHeight/outH;int sy1=(y+1)*sourceHeight/outH;if(sy1<=sy0)sy1=sy0+1;u32 *row=sPanelBot+(oy+y)*256+ox;
      for(int x=0;x<outW;x++){const int sx0=x*256/outW;int sx1=(x+1)*256/outW;if(sx1<=sx0)sx1=sx0+1;
       unsigned a=0,r=0,g=0,b=0,n=0;for(int yy=sy0;yy<sy1;yy++){const u32 *sp=sPartySnap+yy*256;for(int xx=sx0;xx<sx1;xx++){const u32 c=sp[xx];a+=c>>24;r+=(c>>16)&255;g+=(c>>8)&255;b+=c&255;n++;}}
       row[x]=((a/n)<<24)|((r/n)<<16)|((g/n)<<8)|(b/n);}}}
    }
   }
   if(gearTextStrip&&sPartySnapOk){
    const int x0=kBlPanX0+2,x1=kBlPanX1-2,y0=kBlPanY1-gearTextHeight;
    for(int y=1;y<gearTextHeight-1;y++){
     const u32 *src=gearText+(y-1)*256;
     for(int x=x0+1;x<x1-1;x++)
      sPanelBot[(y0+y)*256+x]=src[8+(x-x0-1)*240/(x1-x0-2)]|0xFF000000u;
    }
    mmFrame(sPanelBot,x0,y0,x1,kBlPanY1,kBlNavy);
   }
   if(ppLatPend&&sPartySnapOk){ppLatPend=0;PSPNativeMemLog("[PANEL] latency: tab tap f=%u -> panel picture presented f=%u (%u frames)",ppTapF,frames,frames-ppTapF);}
   P3DS_PanelSrcHeight=sourceHeight;
   P3DS_PanelDest[3]=dy1;P3DS_PanelDest[2]=dx1;P3DS_PanelDest[1]=dy0;P3DS_PanelDest[0]=dx0; /* run 130: stylus taps in this rect drive the party (main3ds.c) */
   bot=sPanelBot; /* GpuPresent must upload THIS, not display[] */
   blSameFrame=false;
  }
  if((!gearInPanel||gearTextStrip)&&sFieldHoldOk){top=sFieldHold;if(stereo)eyeL=eyeR=sFieldHold;} /* run 140 */
  if(!gearInPanel||gearTextStrip){
   P3DS_WideStrip[0]=(sStripHoldOk&1)&&sFieldHoldOk?sStripHold[0]:nullptr;P3DS_WideStrip[1]=(sStripHoldOk&2)&&sFieldHoldOk?sStripHold[1]:nullptr;if(P3DS_WideStrip[0])P3DS_WideFxOn=1;G3G_Wide=0; /* keep the wide strips with the held field frame */
  }else{P3DS_WideStrip[0]=P3DS_WideStrip[1]=nullptr;P3DS_WideFxOn=0;}
  {int nz=0;if(sPartySnapOk)for(int i=0;i<256*192;i++)if((sPartySnap[i]&0xFFFFFFu)!=0)nz++;
   if(!sPartyNbLogged){sPartyNbLogged=1;const u32 *D=bot;
    PSPNativeMemLog("[PANEL] scratch present dest=(%d,%d)-(%d,%d) rgbNz=%d hold=%d ovN=%d panelSamp %08x %08x %08x /* once per open */",
     dx0,dy0,dx1,dy1,nz,sFieldHoldOk,P3DS_OvN,D&&dx1>dx0?D[dy0*256+dx0]:0,D&&dx1>dx0?D[(dy0+dy1)/2*256+(dx0+dx1)/2]:0,D&&dx1>dx0?D[(dy1-1)*256+(dx1-1)]:0);}
   if((++ppLog%120)==1)PSPNativeMemLog("[PANEL] compose: scratch bot hold=%d snap=%d ovN=%d rgbNz=%d dest=(%d,%d)-(%d,%d)",sFieldHoldOk,sPartySnapOk,P3DS_OvN,nz,dx0,dy0,dx1,dy1);}
 }
 if (ppSnapWait || sSwapAct || !P3DS_PanelPartyOn) {
    P3DS_PanelDest[2] = P3DS_PanelDest[3] = 0;
 }
 if(titleCleanActive){P3DS_WideStrip[0]=P3DS_WideStrip[1]=nullptr;P3DS_WideFxOn=0;}
 if(titleWideValid){P3DS_WideStrip[0]=P3DS_WideStrip[1]=titleStrips;P3DS_WideFxOn=1;}
 if(P3DS_GcTitleWideValid&&!bGpuVerify){P3DS_WideStrip[0]=P3DS_WideStrip[1]=P3DS_GcTitleStrips;P3DS_WideFxOn=1;}
 bool cyShow=false;
 {/* battle Y screen overlay (ss3ds_catchui.h): the bottom picture is ours while it is up; the battle underneath keeps running */
  const bool txOk=mode&&gpuOk==1&&btxMode();const u32*cyImg=cyFrame(txOk);if(cyImg){bot=cyImg;cyShow=true;{extern int P3DS_BotFade;P3DS_BotFade=0;}{extern volatile int P3DS_PnOn;P3DS_PnOn=0;}}}
 unsigned presentFenceIdleUs=0;
 {/* sharp game text: the screens whose picture this present is the live engine picture (not a held, black, panel or menu picture) */
  static bool gtBmPrev;const u32*liveTop=(power&0x8000)?display[0]:display[1],*liveBot=(power&0x8000)?display[1]:display[0];
  const bool topOk=mode&&gpuOk==1&&top==liveTop&&(!stereo||(eyeL!=(const u32*)sFieldHold&&eyeL!=nullptr));
  showNative=showNative&&topOk&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&!P3DS_MenuOpen;
  if(top==sFieldHold&&sFieldHoldOk&&G3G_FieldHold&&P3DS_NativeWide&&!P3DS_MenuOpen)showNative=2;
  if(showNative)P3DS_WideStrip[0]=P3DS_WideStrip[1]=nullptr;
  {static int last=0;if(last!=showNative){last=showNative;
    PSPNativeMemLog("[NATIVE] %s eyes=%d",last==2?"held field":last?"400x240 field":nativeMode==2&&wideCfg>0&&mode==1?"fixed screen":"standard view",G3G_NativeEyes);}}
  const bool botOk=mode&&gpuOk==1&&!P3DS_ConsoleOnBottom()&&bot==liveBot&&!bmShow&&!gtBmPrev&&!P3DS_MenuOpen&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&!P3DS_Slot2ListOpen();
  gtBmPrev=bmShow;
  const unsigned gtNow=(topOk?1u:0u)|(botOk?2u:0u);
  /* P3DS_GtSync already ran this frame with gtOkPrev (VRAM in or out to match). Present the layer
     with those same bits: using this frame's decision a frame early flashed missing text when a
     tab or menu hid the layer, or doubled it when the layer came back. This decision is synced next frame. */
  if(gtNow!=gtOkPrev){static unsigned n;if(n++<60)PSPNativeMemLog("[GTEXT] screens: top %s, bottom %s",topOk?"live":top!=liveTop?"held/other picture":"not scaled",
   botOk?"live":P3DS_ConsoleOnBottom()?"console":bot!=liveBot?"panel picture":bmShow||gtBmPrev?"Bottom menu":P3DS_MenuOpen?"menu open":(P3DS_PanelPartyOn||P3DS_PanelPartyWant)?"panel party":"not scaled");}
  P3DS_GtScreensNow=gtOkPrev;if(showNative||!(gtOkPrev&1u))P3DS_GtWidePlan=nullptr;
  gtOkPrev=gtNow;}
 if(mode&&gpuOk==1){extern int P3DS_GpuBotSame;P3DS_GpuBotSame=(P3DS_PanelPartyOn||cyShow)?0:((power&0x8000)&&(P3DS_BottomReused||blSameFrame)&&!btnDirty);btnDirty=false;
  /* fps60: the in-between picture goes out first, top screen only; the present below then waits for the screen to take it, so the two
     land on two V-blanks in a row. Only while this tick's own picture is still on the GPU and is what gets shown. */
  if(f60L){const u32*tp0=stereo?eyeL:top;
   if(tp0!=display[0]||(stereo&&eyeR!=rawR)||P3DS_MenuOpen)f60Why=3;
   else if(!P3DS_GcPendTex(tp0)||(stereo&&(!f60R||!P3DS_GcPendTex(eyeR))))f60Why=2;
   else{u32*midStrips[2]={};const u64 ts=svcGetSystemTick();bool ok=true;
    for(int eye=0;eye<(stereo?2:1);eye++){
     if(!P3DS_WideStrip[eye])continue;
     if(P3DS_WideStrip[eye]!=G3G_Strip[eye]){ok=false;break;}
     midStrips[eye]=P3DS_GpuMidStripBuffer(eye);
     if(!midStrips[eye]||!G3G_MidStrip(eye,midStrips[eye])){ok=false;break;}
    }
    f60StripUs=(unsigned)((svcGetSystemTick()-ts)/CPU_TICKS_PER_USEC);
    if(!ok)f60Why=3;else f60Shown=P3DS_GpuPresentMid(f60L,stereo?f60R:nullptr,midStrips[0],midStrips[1],mode,stereo?1:0);}}
  else if(G3G_FpsHold()){const u32*tp0=stereo?eyeL:top;void*rl=P3DS_GcPendTex(display[0]);void*rr=stereo?(void*)P3DS_GcPendTex(rawR):nullptr;
   if(tp0!=display[0]||(stereo&&eyeR!=rawR)||P3DS_MenuOpen||!rl||(stereo&&!rr))f60Why=2;
   else f60Shown=P3DS_GpuPresentMid(rl,rr,P3DS_WideStrip[0],stereo?P3DS_WideStrip[1]:nullptr,mode,stereo?1:0);}
  // The port draws its own panels and touch controls on a 320x240 canvas.
  // Include the one held frame when engine B was hidden under a closing panel.
  const bool portBottom=bmShow||heldMenu||cyShow||P3DS_PanelPartyOn||P3DS_PanelPartyWant||
      P3DS_MenuOpen||P3DS_TxOn||P3DS_PnOn;
  const int fixedScreens=nativeScreenMask(nativeMode,wideCfg,mode,showNative,bottom1xCfg(),portBottom);
  gTopField=showNative?2:0;gTopFixed=fixedScreens&1; /* 2 = the same field, no new one was drawn */
  {const u64 tp=svcGetSystemTick();P3DS_GpuPresent(stereo?eyeL:top,bot,mode,!P3DS_ConsoleOnBottom(),stereo?eyeR:nullptr,showNative,fixedScreens);P3DS_GtScreensNow=0;pfT[PF_PRESENT]+=svcGetSystemTick()-tp;pfU[PU_PB]+=P3DS_GpBeginUs;pfU[PU_PT]+=P3DS_GpTearUs;presentFenceIdleUs=P3DS_GpFenceIdleUs;pfU[PU_PE]+=P3DS_GpEndUs;pfU[PU_UP]+=P3DS_GpUpUs;pfU[PU_DR]+=P3DS_GpDrawUs;pfU[PU_ST]+=P3DS_GpStripUs;}}
 else{P3DS_PresentDeferSettle();topTouch();present(GFX_TOP,400,top,0);if(!P3DS_ConsoleOnBottom())present(GFX_BOTTOM,320,bot,0);gfxFlushBuffers();gfxSwapBuffers();}
 P3DS_GameFramePresented();
 u64 tEnd=svcGetSystemTick();last2DUs=(unsigned)((tEnd-t0)/CPU_TICKS_PER_USEC);frames++;
 {static unsigned bl,lastSkips,lastDraws;if(++bl%600==0){PSPNativeMemLog("[2D] bottom_skip: reused %u, recomposed %u of last 600 | steal_b: engine B on main %u, worker %u | early_b %u | split_top %u",bSkips-lastSkips,bDraws-lastDraws,stealMain,stealWorker,earlyN,splitN);lastSkips=bSkips;lastDraws=bDraws;earlyN=0;splitN=0;stealMain=stealWorker=0;}}
 {unsigned total=tPrevEnd?(unsigned)((tEnd-tPrevEnd)/CPU_TICKS_PER_USEC):0,comp=(unsigned)((tComp-t0)/CPU_TICKS_PER_USEC),gpu=(unsigned)((tEnd-tComp)/CPU_TICKS_PER_USEC);
  P3DS_ReportGap(frames,total,(unsigned)((presentStart-tPrevEnd)/CPU_TICKS_PER_MSEC),
      (unsigned)((flushEnd-flushStart)/CPU_TICKS_PER_MSEC));
  if (total >= 1000000) {
   PSPNativeMemLog("[STALL] f=%u frame %u ms | before present %u | text sync %u | ROM cache pump %u | 3D flush %u | composite %u | present %u",
       frames, total/1000, (unsigned)((presentStart-tPrevEnd)/CPU_TICKS_PER_MSEC),
       (unsigned)((prefetchStart-textStart)/CPU_TICKS_PER_MSEC), (unsigned)((prefetchEnd-prefetchStart)/CPU_TICKS_PER_MSEC),
       (unsigned)((flushEnd-flushStart)/CPU_TICKS_PER_MSEC), comp/1000, gpu/1000);
  }
  {/* run 43 [SPIKE] diag: any frame > spike_ms (default 70, 0 = off) logs where the time went (max 60 lines / session).
     g3soft time includes the game's own CPU work between frame start and the 3D flush (loads, decompression). */
   extern int P3DS_InField;static int spikeMs=-1,spikeCfg=0;static unsigned spikeN,spikeFieldN;bool spkPr=false;if(spikeMs<0){spikeMs=70;FILE*f=fopen("sdmc:/3ds/soulsilver3ds/config.txt","r");char l[64];int x;if(f){while(fgets(l,sizeof l,f))if(sscanf(l,"spike_ms=%d",&x)==1){spikeMs=x;spikeCfg=1;}fclose(f);}PSPNativeMemLog("[SPIKE] spike_ms=%d",spikeMs);}
   static unsigned lastSpikeF,runLen;/* a run of back-to-back slow frames logs its first frame and then every 30th, so the 60-line cap is not used up by one slow screen */
   /* 2026-11-14 (fps thread): with no spike_ms in config.txt, overworld frames over 36 ms are also logged (own 60-line cap, [SPIKE] fld), to find the unexplained one slow frame per second; other scenes keep the 70 ms limit */
   const bool fld=!spikeCfg&&P3DS_InField;const int thr=fld?36:spikeMs;const bool spk=thr>0&&total>(unsigned)thr*1000;if(spk){runLen=(frames==lastSpikeF+1)?runLen+1:0;lastSpikeF=frames;}
   if(spk&&(runLen==0||runLen%30==0)&&(fld?spikeFieldN<60:spikeN<60)){spkPr=true;if(fld)spikeFieldN++;else spikeN++;struct mallinfo mi=mallinfo();
    PSPNativeMemLog("[SPIKE] f=%u frame %u ms = g3soft+game %u + composite %u + present %u | romfs %u ms (%u x16K misses) | GetTexture %u ms | GPU tex create %u ms (%u) | tris %u | malloc %u KiB",
     frames,total/1000,g3us/1000,comp/1000,gpu/1000,(unsigned)(P3DS_SpkRomTicks/CPU_TICKS_PER_MSEC),P3DS_SpkRomBlocks,(unsigned)(P3DS_SpkGetTexTicks/CPU_TICKS_PER_MSEC),(unsigned)(P3DS_SpkTexTicks/CPU_TICKS_PER_MSEC),P3DS_SpkTexN,P3DS_G3LastTris(),(unsigned)(mi.uordblks/1024));
    /* second line: the map (and the one before it, whether zone_prefetch had learned it, ms since the change) and the ROM files that missed */
    int zc,zp,zl;unsigned zms;P3DS_ZoneInfo(&zc,&zp,&zl,&zms);char mf[200];P3DS_RomSpikeFiles(mf,sizeof mf);
    PSPNativeMemLog("[SPIKE] f=%u map %s <- %s (%s, +%u ms)%s",frames,P3DS_AreaName(zc),P3DS_AreaName(zp),zl<0?"no prefetch data":zl?"learned":"first visit",zms,mf);}
   else P3DS_RomSpikeReset();
   {/* per-frame deltas of the [PERF4] stage accumulators, printed on a spike line so one slow frame shows which stage ate it */
    static u64 pv[PF_N];u64 dl[PF_N];for(int i=0;i<PF_N;i++){dl[i]=pfT[i]>=pv[i]?pfT[i]-pv[i]:pfT[i];pv[i]=pfT[i];}
    if(spkPr)PSPNativeMemLog("[SPIKE] f=%u stages ms: composite L %u R %u CPU-A %u | strips prep %u overlays %u bottom menu %u GPU present %u | VBlank idle %u",frames,(unsigned)(dl[PF_GCL]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_GCR]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_CPUA]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_WPREP]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_OVL]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_BMENU]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_PRESENT]/CPU_TICKS_PER_MSEC),(unsigned)(dl[PF_IDLE]/CPU_TICKS_PER_MSEC));}
   P3DS_SpkRomTicks=P3DS_SpkTexTicks=P3DS_SpkGetTexTicks=0;P3DS_SpkRomBlocks=P3DS_SpkTexN=0;}
  static unsigned f60SecN;f60SecN+=f60Shown;   /* in-between pictures count as shown frames in the fps figure */
  static u64 lastIdle;
  const u64 idleNow=P3DS_VblIdleTicks,idleTicks=idleNow-lastIdle;
  lastIdle=idleNow;pfT[PF_IDLE]+=idleTicks;
  if(P3DS_Fps60Scene()&&total)
   P3DS_Fps60Tick(total,(unsigned)(idleTicks/CPU_TICKS_PER_USEC),presentFenceIdleUs,f60Shown,f60Why,f60CompUs,f60StripUs);
  if(P3DS_InField&&!P3DS_InBattle&&total)P3DS_Fps60Area(total,f60Shown);
  secUp+=P3DS_UploadUs;secConv+=G3G_ConvUs;
  {static unsigned w3;if(total>w3)w3=total;P3DS_Perf3Worst=w3;if(secFrames==0)w3=total;}tPrevEnd=tEnd;secFrames++;secG3+=g3us;secComp+=comp;secGpu+=gpu;secGame+=total>comp+gpu+g3us?total-comp-gpu-g3us:0;secTris+=P3DS_G3LastTris();secG3G+=G3G_LastUs();
  if(!secStart)secStart=tEnd;unsigned el=(unsigned)((tEnd-secStart)/CPU_TICKS_PER_USEC);
  if(el>=1000000){unsigned n=secFrames;fpsShown=(unsigned)((u64)(n+f60SecN)*1000000/el);f60SecN=0;msShown=(unsigned)((u64)el/n/100);
   /* perf pass 2026-11-14: mallinfo() walks every heap chunk (it showed as ~3% of guest samples in the cloud profile, all of it in one frame per second);
      the [PERF] "malloc used" figure is refreshed every 20 s instead. */
   static struct mallinfo mi;static unsigned miAge=99;if(++miAge>=20){miAge=0;mi=mallinfo();}
   PSPNativeMemLogC("[PERF] fps %u | ms/frame %u.%u = game %u.%u + g3soft %u.%u + composite %u.%u + present %u.%u | tris/frame %u | malloc used %u KiB | mode %d slider %.2f | res3d %d, 3D GPU draw+readback %u us",
    fpsShown,msShown/10,msShown%10,secGame/n/1000,(secGame/n/100)%10,secG3/n/1000,(secG3/n/100)%10,secComp/n/1000,(secComp/n/100)%10,secGpu/n/1000,(secGpu/n/100)%10,secTris/n,(unsigned)(mi.uordblks/1024),P3DS_ScaleMode(),(double)p3dsSlider(),G3G_Hi()?2:0,secG3G/n);
   PSPNativeMemLogC("[PERF2] upload %u us | 3D convert %u us | composite %u us",secUp/n,secConv/n,secComp/n);secUp=secConv=0;
   {static unsigned lS,lD;int zc,zp,zl;unsigned zms;P3DS_ZoneInfo(&zc,&zp,&zl,&zms);PSPNativeMemLogC("[PERF3] worst frame %u ms | bottom reused %u drawn %u | map %d field %d scene %s stereo %d | zone %s <- %s",P3DS_Perf3Worst/1000,bSkips-lS,bDraws-lD,P3DS_CurMap,P3DS_InField,P3DS_InBattle?"battle":P3DS_InField?"field":"menu/other",(int)stereo,P3DS_AreaName(zc),P3DS_AreaName(zp));lS=bSkips;lD=bDraws;}
   {/* [PERF4] (2026-10-27): where the [PERF] bins go, per frame in us. g3soft = idle in the game's VBlank waits + real work
     (game logic, 3D transform/clip, 3D submit: see [G3PROF]); composite = GPU compose left/right eye (FrameBegin wait for
     earlier GPU work, FrameEnd submit, wait for compose+readback) + CPU engine A + wait for the engine B / right-eye worker;
     present = wide strips/overlays + Bottom menu + GPU present (FrameBegin wait, tearfix wait, FrameEnd). FrameEnd = all
     citro3d frame ends (with fps_tweaks 0 each one flushes the whole linear heap from the cache). */
    auto U=[&](u64 t){return (unsigned)(t/CPU_TICKS_PER_USEC/n);};const unsigned r=pfR?pfR:1;
    PSPNativeMemLogC("[PERF4] tweaks %d | g3soft %u = VBlank idle %u + work %u | composite %u = L %u (wait %u, end %u, sync %u) + R %u x%u (wait %u, end %u, sync %u) + CPU A %u + worker wait %u",
     P3DS_FpsTweaks(),secG3/n,U(pfT[PF_IDLE]),secG3/n>U(pfT[PF_IDLE])?secG3/n-U(pfT[PF_IDLE]):0,secComp/n,U(pfT[PF_GCL]),(unsigned)(pfU[PU_LB]/n),(unsigned)(pfU[PU_LE]/n),(unsigned)(pfU[PU_LS]/n),
     (unsigned)(pfT[PF_GCR]/CPU_TICKS_PER_USEC/r),pfR,(unsigned)(pfU[PU_RB]/r),(unsigned)(pfU[PU_RE]/r),(unsigned)(pfU[PU_RS]/r),U(pfT[PF_CPUA]),U(pfT[PF_BWAIT]+pfT[PF_C1WAIT]+pfT[PF_EARLYBWAIT]));
    PSPNativeMemLogC("[BPERF] us/frame waiting: core 2 frame job %u | core 1 Engine B %u | early Engine B %u | CPU Engine B scanlines %u draws, %u us/draw",
     U(pfT[PF_BWAIT]),U(pfT[PF_C1WAIT]),U(pfT[PF_EARLYBWAIT]),bScanFrames,
     bScanFrames?(unsigned)(bScanTicks/CPU_TICKS_PER_USEC/bScanFrames):0);
    bScanTicks=0;bScanFrames=0;
    PSPNativeMemLogC("[PERF4] present %u = strips+overlays %u + bottom menu %u (%u repaints) + GPU present %u (wait %u, tearfix %u, end %u) | FrameEnd x%u avg %u us | engine B hidden-skips %u | GPU fades %u | GPU 3D blend %u",
     secGpu/n,U(pfT[PF_OVL]),U(pfT[PF_BMENU]),pfBlRep,U(pfT[PF_PRESENT]),(unsigned)(pfU[PU_PB]/n),(unsigned)(pfU[PU_PT]/n),(unsigned)(pfU[PU_PE]/n),
     P3DS_FeN,P3DS_FeN?(unsigned)(P3DS_FeTicks/CPU_TICKS_PER_USEC/P3DS_FeN):0,pfBHid,P3DS_GcMbFrames,P3DS_GcB3Frames);
    PSPNativeMemLogC("[PERF5] tweaks %d | overlay stage %u = wide prep %u + overlay draws %u | wide DirectStrips (after the Bottom menu, inside present) %u | GPU present %u = upload %u + prescale/quads/overlay icons %u + wide strips %u",
     P3DS_FpsTweaks(),U(pfT[PF_OVL]),U(pfT[PF_WPREP]),U(pfT[PF_DRAWS]),U(pfT[PF_DSTRIP]),U(pfT[PF_PRESENT]),(unsigned)(pfU[PU_UP]/n),(unsigned)(pfU[PU_DR]/n),(unsigned)(pfU[PU_ST]/n));
    memset(pfT,0,sizeof pfT);memset(pfU,0,sizeof pfU);pfR=pfBlRep=pfBHid=0;P3DS_FeN=0;P3DS_FeTicks=0;P3DS_GcMbFrames=0;P3DS_GcB3Frames=0;}
   secStart=tEnd;secFrames=secG3=secComp=secGpu=secGame=secTris=0;secG3G=0;}}
 /* run 66 settings_touch=1 (default): touch and hold the top-left corner of the touch screen (DS 0..15 x 0..15, or the
    border left of / above the picture in 1:1 mode) for 0.3 s in the field = settings app (same as L+R+Y). The hold must
    start in the corner and stay there; anything else is a normal touch for the game. ss3ds: Platinum's other corners
    (Pokemon / Bag through its Start-menu hook) and the catch-info Y shortcut need Platinum game hooks and are gone. */
 static int stCfg=-1;if(stCfg<0){stCfg=P3DS_CfgInt("settings_touch",1)!=0;PSPNativeMemLog("[APP] settings_touch=%d",stCfg);}
 bool cornerOpen=false;
 if(stCfg&&P3DS_InField&&menuCfg()&&!P3DS_ConsoleOnBottom()&&!cy.open&&!cy.release){static u64 cT;static int cZone;static bool cPrev;u32 kh=hidKeysHeld();const bool tNow=(kh&KEY_TOUCH)!=0,tDown=tNow&&!cPrev;cPrev=tNow;
  if(tNow){touchPosition tp;hidTouchRead(&tp);int x,y,z=0;
   if(touchToDS(tp.px,tp.py,&x,&y)){if(x<16&&y<16)z=1;}else if(tp.px<160&&tp.py<120)z=1; /* 1:1 mode: the black border around the DS screen */
   if(tDown){cZone=z;cT=svcGetSystemTick();}else if(z!=cZone)cZone=0;
   if(cZone&&svcGetSystemTick()-cT>CPU_TICKS_PER_MSEC*300){cZone=0;cornerOpen=true;PSPNativeMemLog("[APP] opened by corner touch");}}
  else cZone=0;}
 bool btnOpen=false;
 {static bool bPrev,bIn;const int side=menuBtnCfg()-1;const u32 kh=hidKeysHeld();const bool tNow=(kh&KEY_TOUCH)!=0;bool in=false;
  if(side>=0&&!bmShow&&!subBusyV&&P3DS_InField&&!P3DS_MenuOpen&&menuCfg()&&!P3DS_ConsoleOnBottom()&&!cy.open&&!cy.release){
   if(tNow){touchPosition tp;hidTouchRead(&tp);int x,y;in=touchToDS(tp.px,tp.py,&x,&y)&&suiBtnHit(side,x,y);if(!bPrev)bIn=in;}
   else if(bPrev&&bIn&&btnPressed){btnOpen=true;PSPNativeMemLog("[BTN] opened by menu button tap");}}
  const bool pr=tNow&&bIn&&in&&side>=0;if(pr!=btnPressed){btnPressed=pr;btnDirty=true;BLINV;}
  if(!tNow)bIn=false;bPrev=tNow;}
 if(__atomic_exchange_n(&onlineSettingsRequested,false,__ATOMIC_ACQ_REL)){
  if(P3DS_GtsPickerEnabled())runOnlineSettings(stereo?eyeL:top,mode,mode&&gpuOk==1);
  BLINV;
  return 0;
 }
 {u32 kd=hidKeysDown(),kh=hidKeysHeld();catchTick();
  static bool zrHeldPrev=true;const bool zrDown=(kh&KEY_ZR)&&!zrHeldPrev;zrHeldPrev=(kh&KEY_ZR)!=0; /* ZR edge from our own held history: hidKeysDown() can miss ZR (see psp_ctru.c) */
  cyTick(kh);
  if(cy.open)cyInput(kd,kh);
  else if((kd&KEY_Y)&&!cy.release&&!(kh&(KEY_L|KEY_R|KEY_X))&&(P3DS_CatchInfo[0]||P3DS_FoeInfo[0])&&P3DS_InBattle&&!P3DS_InField&&!P3DS_SumOpen&&!P3DS_ConsoleOnBottom()&&(P3DS_CfgInt("catch_overlay",0)||P3DS_HuntOn()))cyOpen();
  else if(zrDown&&!cy.release&&!(kh&(KEY_L|KEY_R|KEY_X|KEY_Y))&&P3DS_InField&&!P3DS_MenuOpen&&!P3DS_BmBlock&&!P3DS_PanelPartyOn&&!P3DS_PanelPartyWant&&!P3DS_ConsoleOnBottom()&&P3DS_CfgInt("hunt_stats",0)&&P3DS_HuntCounting())hsOpen();
  else if(zrDown&&P3DS_InField&&!cy.open){static unsigned zn;if(zn++<6)PSPNativeMemLog("[HSTAT] ZR not opened: release %d LRXY %d menu %d startmenu %d panelapp %d/%d console %d hunt_stats %d counting %d",(int)cy.release,(kh&(KEY_L|KEY_R|KEY_X|KEY_Y))!=0,(int)P3DS_MenuOpen,(int)P3DS_BmBlock,(int)P3DS_PanelPartyOn,(int)P3DS_PanelPartyWant,(int)P3DS_ConsoleOnBottom(),P3DS_CfgInt("hunt_stats",0),P3DS_HuntCounting());}
  else if(cornerOpen||btnOpen||((kd&KEY_Y)&&(kh&KEY_L)&&(kh&KEY_R)&&!(kh&KEY_X)&&menuCfg())){if(!P3DS_ConsoleOnBottom())runApp(stereo?eyeL:top,mode,mode&&gpuOk==1);BLINV;}}
 return 0;
}
/* Soft-reset / clean exit: stop engine B + core-1 workers and join them before any GPU/heap free
   (run 934: crumbs showed w-job still running after main stopped → jump through freed state). */
extern "C" int P3DS_RenderShutdown(){
 initialized=false;
 if(!bQuit){
  bQuit=true;
  if(bMode==1){__atomic_add_fetch(&bPend,1,__ATOMIC_SEQ_CST);LightEvent_Signal(&bStart);LightEvent_Signal(&bDone);LightEvent_Signal(&bEarlyDone);}
  if(c1Mode==1)LightEvent_Signal(&c1Start);
 }
 bool stopped=true;
 if(bThread){if(threadJoin(bThread,500000000ULL)==0){threadFree(bThread);bThread=nullptr;bMode=0;}else{stopped=false;PSPNativeMemLog("[3DS] exit: engine B worker did not stop in 500 ms");}}
 if(c1Thread){if(threadJoin(c1Thread,500000000ULL)==0){threadFree(c1Thread);c1Thread=nullptr;c1Mode=0;}else{stopped=false;PSPNativeMemLog("[3DS] exit: c1 worker did not stop in 500 ms");}}
 if(stopped)PSPNativeMemLog("[3DS] exit: render workers stopped");
 return stopped;
}
extern "C" void PSPNativeRenderShutdown(){P3DS_RenderShutdown();}
extern "C" unsigned PSPNativeRenderTestPixel(unsigned e,unsigned x,unsigned y){allocBufs();return raw[e&1][(y%192)*256+(x%256)];}
extern "C" void PSPNativeRenderGetTimings(unsigned*r,unsigned*s){if(r)*r=lastReadbackUs;if(s)*s=last2DUs;}
extern "C" unsigned RenderStage(unsigned stage){return stage==0?bindUs:stage==1?drawUs:convertUs;}
extern "C" int PSPNativeRenderPresent(){return Present(true);}
extern "C" int PSPNativeRenderPresentNoWait(){return Present(false);}
