"""Host check of the port's GX tile copies and viewport. Requires cc and c++, no ROM."""
from pathlib import Path
import re
import subprocess
import tempfile

platform = Path(__file__).resolve().parents[1] / 'soulsilver3ds' / 'platform'
gpu = (platform / 'g3gpu.c').read_text()
scale = (platform / 'gpuscale.c').read_text()

def function(source, signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]

# Check the actual offsets and strides used by nativeCopy with tagged pixels.
program = r"""
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
typedef struct { u32 *data; } C3D_Tex;
typedef struct { struct { u32 *colorBuf; } frameBuf; } Target;
static Target target, *tgt[] = {&target, &target};
static C3D_Tex fieldTex[2][2];
static int G3G_NativeFrame, wideFrame, hiFrame, G3G_FlipY;
#define GX_BUFFER_DIM(w,g) ((w) | ((g)<<16))
#define GX_TRANSFER_RAW_COPY(v) (v)
static void issueTexCopy(u32 *src, u32 in, u32 *dst, u32 out, u32 bytes, int flags, int sync) {
    unsigned row = (in & 65535)*16;
    assert(row == (out & 65535)*16 && bytes%row == 0);
    for (unsigned k=0;k<bytes;k+=row) {
        memcpy(dst,src,row);
        if (k+row<bytes) {
            src += row/4 + (in>>16)*4;
            dst += row/4 + (out>>16)*4;
        }
    }
}
""" + function(gpu, 'static void nativeCopy(') + '\n' + function(gpu, 'static float viewX(') + r"""
static unsigned tile(unsigned width, unsigned x, unsigned y) {
    unsigned i = (y/8*width/8 + x/8)*64;
    for (int b=0;b<3;b++) i |= ((x>>b & 1) | (y>>b & 1)<<1) << (2*b);
    return i;
}
int main(void) {
    static u32 src[400*256], full[512*256], centre[256*256];
    target.frameBuf.colorBuf=src;
    C3D_Tex c={centre};
    assert(viewX()==1 && viewY(1,1)==-1);
    wideFrame=1;
    assert(viewX()==0.8f && viewY(-1,1)==0.5f);
    wideFrame=0;
    G3G_NativeFrame=1;
    for(int e=0;e<2;e++) for(int m=0;m<2;m++){
        fieldTex[m][e].data=full;
        unsigned tag=1000000*(1+2*e+m);
        for(unsigned i=0;i<400*256;i++) src[i]=tag+i;
        nativeCopy(e,m,&c);
        for(int y=0;y<240;y++) for(int x=0;x<400;x++){
            assert(fabsf(200*(1+viewX()*(x-200)/128.f)-x)<0.001f);
            assert(fabsf(128*(1+viewY((120-y)/96.f,1))-8-y)<0.001f);
            u32 wanted=tag+tile(400,x,247-y);
            assert(full[tile(512,x,247-y)]==wanted);
            if(x>=72 && x<328 && y>=24 && y<216)
                assert(centre[tile(256,x-72,255-(y-24))]==wanted);
        }
    }
}
"""
rects = re.findall(r'fieldRect\((\d+),(\d+),(\d+),(\d+)\)', scale)
assert 'quadTexture(t, 400, src, 72, 24, 328, 216)' in scale
coverage = bytearray(400*240)
for rect in rects + [(72, 24, 328, 216)]:
    x0, y0, x1, y1 = map(int, rect)
    for y in range(y0, y1):
        for x in range(x0, x1):
            coverage[y*400+x] += 1
assert all(n == 1 for n in coverage)
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'native'
    subprocess.run(['cc', '-std=c11', '-x', 'c', '-', '-lm', '-o', exe],
                   input=program, text=True, check=True)
    subprocess.run([exe], check=True)
print('400x240 covered once. Viewport and tiled centre agree in both eyes and frame phases.')

# Exercise the real OBJ decoder, DS window masks, and tiled overlay using
# synthetic OAM and VRAM. No game data or graphics API required.
render = (platform / 'render3ds.cpp').read_text()
def block(start, end):
    a = render.index(start)
    return render[a:render.index(end, a)]

edges = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
using u32=uint32_t; using u16=uint16_t; using u8=uint8_t;
alignas(4) u8 PSPNative_GfxRegisters[256];
namespace GPU {
 alignas(4) u8 OAM[1024], VRAMFlat_AOBJ[262144], Palette[2048];
 alignas(4) u8 VRAMFlat_ABG[524288], VRAMFlat_ABGExtPal[32768];
}
u32 reg32(int i){return *(u32*)(PSPNative_GfxRegisters+i);}
u16 &reg16(int i){return *(u16*)(PSPNative_GfxRegisters+i);}
int P3DS_WeatherOn;
u32 P3DS_WeatherObj[64*192];
bool wideWeatherCfg(){return true;}
""" + block('static unsigned winAt(', 'static unsigned winStripN') + block(
    'struct NativeEdges {','static void wideWeatherRun(') + block(
    'static int bgAt(', 'static u8 wnUnres') + r"""
u32 tex[512*256];
u32 pixel(int x,int y){
 unsigned v=247-y, m=0;
 for(int b=0;b<3;b++) m|=((x>>b&1) | (v>>b&1)<<1)<<(2*b);
 return tex[(v/8*64+x/8)*64+m];
}
int main(){
 assert(!P3DS_NativeEdges(tex,0));
 // Four corner particles must wrap across X, Y and the four corners.
 reg16(0)=0x1010;
 u16 *o=(u16*)GPU::OAM;
 for(int i=0;i<128;i++)o[4*i]=0x200;
 for(int i=0;i<4;i++){o[i*4]=i<2?0:184; o[i*4+1]=(i%2)?248:0;}
 memset(GPU::VRAMFlat_AOBJ,0x11,32);
 ((u16*)GPU::Palette)[257]=31;
 assert(P3DS_NativeEdges(tex,0));
 int n=0;
 for(int y=0;y<240;y++)for(int x=0;x<400;x++)if(pixel(x,y)){
  assert(x<72||x>=328||y<24||y>=216);
  assert(pixel(x,y)==0xff0000ffu); n++;
 }
 assert(n==12*64);
 assert(!P3DS_NativeEdges(tex,1));
 wideWeather();
 assert(P3DS_WeatherOn && P3DS_WeatherObj[24] && P3DS_WeatherObj[32]);
 // Field OAM clear pattern, with a nonempty tile and a black palette.
 // These entries used to wrap into the left margin at x=8, y=152.
 for(int i=0;i<128;i++)o[4*i]=o[4*i+1]=o[4*i+2]=0xc0;
 memset(GPU::VRAMFlat_AOBJ+192*32,0x22,32);
 assert(!P3DS_NativeEdges(tex,0));
 // Three nearby sprites cannot borrow a fourth from parked entries.
 for(int i=0;i<3;i++)o[4*i]=i*8;
 assert(!P3DS_NativeEdges(tex,0));
 o[12]=24;
 assert(P3DS_NativeEdges(tex,0));
 assert(pixel(8,24)==0x000000ffu && !pixel(8,152));
 // End a shower without clearing its tile data. Rain hidden below
 // the DS display must not wrap back onto both sides at screen y=152.
 for(int i=0;i<128;i++)o[i*4]=0x200;
 for(int i=0;i<8;i++){
  o[i*4]=40+i;
  o[i*4+1]=(i&1)?248:0;
  o[i*4+2]=0;
 }
 assert(P3DS_NativeEdges(tex,0));
 assert(pixel(328,64) && pixel(64,65));
 for(int i=0;i<8;i++)o[i*4]=192;
 assert(!P3DS_NativeEdges(tex,0));
 // Hidden drops cannot keep a three-sprite group alive.
 for(int i=0;i<3;i++)o[i*4]=40+i;
 assert(!P3DS_NativeEdges(tex,0));
 wideWeather();
 assert(!P3DS_WeatherOn);
 // Drops straddling the top remain visible, including their wrapped ends.
 for(int i=0;i<4;i++)o[i*4]=253;
 assert(P3DS_NativeEdges(tex,0));
 assert(pixel(328,21) && pixel(64,24) && pixel(328,216));
 // A fully hidden X coordinate is also ineligible, but a single
 // visible column on the left is enough to keep the group alive.
 for(int i=0;i<4;i++){o[i*4]=60+i; o[i*4+1]=504;}
 assert(!P3DS_NativeEdges(tex,0));
 o[13]=256;
 assert(!P3DS_NativeEdges(tex,0));
 for(int i=0;i<4;i++)o[i*4+1]=505;
 assert(P3DS_NativeEdges(tex,0));
 assert(pixel(65,84) && !pixel(72,84));
 // A real Mahogany shower left 82 parked objects with mixed dimensions
 // and tile numbers. Retain the OBJ graphics across multiple dry frames.
 memset(GPU::VRAMFlat_AOBJ,0x11,16*32);
 for(int i=0;i<82;i++){
  o[i*4]=0xc0;
  o[i*4+1]=(i*17%256) | ((i&1)?0x4000:0);
  o[i*4+2]=0x400 | ((i%7)*2);
 }
 for(int frame=0;frame<3;frame++)assert(!P3DS_NativeEdges(tex,0));
 // The next shower must draw again without a map change.
 for(int i=0;i<8;i++)o[i*4]=32;
 assert(P3DS_NativeEdges(tex,0) && pixel(328,56));
 // A window hiding BG0 at the top left extends over the corner only.
 reg16(0)=0x2000;reg16(0x40)=20;reg16(0x44)=16;
 reg16(0x48)=0;reg16(0x4a)=63;
 ((u16*)GPU::Palette)[0]=0x7c00;
 assert(P3DS_NativeEdges(tex,0));
 for(int y=0;y<240;y++)for(int x=0;x<400;x++){
  bool hidden=x<92&&y<40&&(x<72||y<24);
  assert(pixel(x,y)==(hidden?0x0000ffffu:0));
 }
 // Black BG1 tiles of a wipe have higher priority than the field.
 reg16(0)=0x208;reg16(8)=1;reg16(10)=0x100;
 memset(GPU::VRAMFlat_ABG,0x11,32);
 assert(P3DS_NativeEdges(tex,0));
 for(int y=0;y<240;y++)for(int x=0;x<400;x++)
  assert(pixel(x,y)==((x<72||x>=328||y<24||y>=216)?255u:0));
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'edges'
    subprocess.run(['c++', '-std=c++17', '-x', 'c++', '-', '-o', exe],
                   input=edges, text=True, check=True)
    subprocess.run([exe], check=True)
print('Weather visibility, shower cleanup, corner wrap, fade, standard strips, DS window and black wipe checks passed.')

# A failed allocation at any position in a native target set must leave
# either a complete standard set or no resources. Model both memory pools.
alloc = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned u32, V, GPU_DEPTHBUF;
typedef struct { void*data; } C3D_Tex;
typedef struct { int frameBuf; } Target;
static Target *tgt[2];
static C3D_Tex fieldTex[2][2],dirTex[2],rt[2];
static C3D_Tex heldField;
static int G3G_FieldHold,G3G_NativeEyes,dirValid,dirPend,ruRt,dirWide,dirStrip,dirRb,slimFrame,dirTexOk;
static int sharedTgt,depthLin,depth16,r1xHalf,curW,curHi,linDepthCfg,res3dFail,nativeFail,wideFail,ok;
static void *linDepth,*rbT,*rb[2],*qv=(void*)1;
static int count,fail,live,reserve;
static void *get(void){if(++count==fail||fail<0)return NULL;live++;return calloc(1,64);}
static void drop(void*p){assert(p && live>0);live--;free(p);}
static int tex(C3D_Tex*t){t->data=get();return t->data!=NULL;}
int P3DS_Fps60VramRelease(void){int r=reserve;reserve=0;return r;}
void P3DS_Toast(const char*s){}
#define C3D_RenderTargetCreate(...) get()
#define C3D_RenderTargetCreateFromTex(...) get()
#define C3D_TexInit(t,...) tex(t)
#define C3D_TexInitVRAM(t,...) tex(t)
#define C3D_TexDelete(t) drop((t)->data)
#define C3D_RenderTargetDelete drop
#define linearFree drop
#define linearAlloc(n) get()
#define linearMemAlign(n,m) get()
#define C3D_TexSetFilter(...)
#define C3D_TexSetWrap(...)
#define C3D_FrameBegin(...)
#define C3D_FrameEnd(...)
#define C3D_FrameBufColor(...)
#define C3D_FrameBufAttrib(...)
#define C3D_FrameBufDepth(...)
#define P3DS_DcFlush(...)
#define PSPNativeMemLog(...)
#define dirSync()
#define GPU_RB_DEPTH16 1
#define GPU_RB_DEPTH24_STENCIL8 2
#define vramSpaceFree() 0
""" + gpu[gpu.index('static void freeTargets(void) {'):gpu.index('static void readback(int e,')] + r"""
int main(void){
 for(int i=0;i<=8;i++){
  count=nativeFail=wideFail=0; fail=i;ok=1;
  assert(setTargets(400,0));
  assert(ok && curW==(i?320:400) && live==(i?4:8) && nativeFail==!!i);
  assert(setTargets(256,0)&&live==6);
 }
 reserve=1;count=0;fail=8;nativeFail=0;
 assert(setTargets(400,0)&&curW==400&&live==8&&!nativeFail&&!reserve);
 assert(setTargets(320,0)&&live==4);
 fail=-1;
 assert(!setTargets(400,0)&&!live&&!ok&&nativeFail&&wideFail);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'targets'
    subprocess.run(['cc', '-std=c11', '-x', 'c', '-', '-o', exe],
                   input=alloc, text=True, check=True)
    subprocess.run([exe], check=True)
print('Eight single-allocation failures, reserve retry, teardown and total exhaustion passed.')


# Run the actual viewport conversion, colour packing, tile indexing and
# cadence policy on the host, including all 76,800 bottom-screen pixels.
main = (platform / 'main3ds.c').read_text()
fixed = r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
typedef uint32_t u32;
static int P3DS_NativeBottom, upFmt16, mode = 1;
static const u32 *P3DS_AppBase; static u32 P3DS_BattleEdge[2][192]; static int P3DS_BattleEdgeOn;
static int stripFadeDir; static unsigned stripFadeAmt;
static u32 stripHalf(u32 c) { return ((c >> 1) & 0x7F7F7F00u) | 255u; }
static int P3DS_ScaleMode(void) { return mode; }
""" + function(render, 'static int nativeScreenMask(') + '\n' + function(main, 'int P3DS_MapTouch(') + '\n' + '\n'.join(
    function(scale, sig) for sig in ('static u32 edgeColour(', 'static void marginLine(',
                                     'static u32 stripFade(', 'static u32 panelColour(', 'static int battlePanel(', 'static int battleCap(',
                                     'static int marginPixels(', 'static unsigned cadenceSample(')
) + r"""
static u32 readTile(const u32 *p, int x, int row) {
    unsigned y = 7-row, n = 64*(x/8);
    for (int i=0;i<3;i++)
        n |= (((x>>i)&1) | ((y>>i)&1)*2) << (2*i);
    return p[n];
}
int main(void) {
    int x,y;
    // Both bottom choices work with every top setting. Held field frames
    // use the camera and port-owned panels keep full-screen touch.
    for (int top=0;top<3;top++) for (int wide=0;wide<2;wide++)
    for (int scale=0;scale<3;scale++) for (int field=0;field<3;field++)
    for (int bottom=0;bottom<2;bottom++) for (int panel=0;panel<2;panel++) {
        int mask=nativeScreenMask(top,wide,scale,field,bottom,panel);
        assert((mask & 1)==(top==2 && wide && scale==1 && !field));
        assert((mask >> 1)==(bottom && scale && !panel));
    }
    for (int n=0;n<2;n++) {
        P3DS_NativeBottom = nativeScreenMask(2,1,mode,0,n,0) >> 1;
        int hits = 0;
        for (int j=0;j<240;j++) for (int i=0;i<320;i++) {
            int ok = P3DS_MapTouch(i,j,&x,&y);
            hits += ok;
            if (n) {
                assert(ok == (i>=32 && i<288 && j>=24 && j<216));
                assert(x==i-32 && y==j-24);
            } else assert(ok && x==i*4/5 && y==j*4/5);
        }
        assert(hits == (n ? 256*192 : 320*240));
    }
    mode=0; P3DS_NativeBottom=0;
    assert(P3DS_MapTouch(287,215,&x,&y) && x==255 && y==191);
    static u32 src[256*192], strips[64*192], out[256*8+2];
    out[0]=out[256*8+1]=0xdeadbeef;
    for (int j=0;j<192;j++) {
        for (int i=0;i<256;i++) src[j*256+i]=0x00332211;
        for (int i=0;i<64;i++) strips[j*64+i]=((u32)j<<24) | (i<32 ? 0x1122ff : 0x3344ff);
        strips[j*64]=0xffffffff;
    }
    marginPixels(out+1,src,NULL,0,0);
    for (int j=0;j<192;j++) for(int side=0;side<2;side++)
        assert(readTile(out+1,j,side)==0x112233ff);
    marginPixels(out+1,src,strips,0,0);
    for (int j=0;j<192;j++) {
        assert(readTile(out+1,j,0)==strips[j*64+1]);
        assert(readTile(out+1,j,1)==strips[j*64+63]);
    }
    assert(readTile(out+1,0,2)==0x112233ff && readTile(out+1,0,3)==0x112233ff);
    marginPixels(out+1,NULL,strips,0,0);
    assert((readTile(out+1,0,3)>>24)==(191*63+255)/64);
    // Text must not bleed past the two clean pixels on either HP panel.
    for (int j=0;j<64;j++) strips[j]=0x494949ff;
    strips[0]=strips[1]=0xe3e3e3ff;
    strips[62]=strips[63]=0xbababaff;
    assert(!marginPixels(out+1,NULL,strips,1,0));
    assert(readTile(out+1,0,0)==0xe3e3e3ff && readTile(out+1,0,1)==0xbababaff);
    upFmt16=1;
    assert(panelColour(0xd3fbeb)==0xeffbd6ff);
    assert(panelColour(0x715941)==0x425973ff);
    upFmt16=0;
    assert(panelColour(0xd3fbeb)==0xebfbd3ff);
    // Both battle tabs, with a cursor over one side and buttons near both.
    for (int left=9;left<=89;left+=80) {
        for (int j=0;j<192;j++) {
            u32 c=j<16 || j>=176 ? 0x84db84 : j<20 || j>=172 ? 0xa5ebad : 0xd6fbef;
            src[256*j]=src[256*j+255]=c;
        }
        src[30*256]=0xff;
        u32 *last=src+256*191;
        for (int j=0;j<128;j++) last[j]=last[255-j]=
            j<left ? 0x84db84 : j<left+2 ? 0x424142 : j==left+2 ? 0xffffff : 0x735942;
        assert(marginPixels(out+1,src,NULL,1,1));
        for (int j=0;j<2;j++) {
            assert(readTile(out+1,30,j)==0xeffbd6ff);
            assert(readTile(out+1,17,j)==0xadeba5ff);
            assert(readTile(out+1,0,2+j)==0x84db84ff);
        }
        assert(readTile(out+1,128,4)==0x425973ff);
        assert(readTile(out+1,128,5)==0xffffffff);
        assert(readTile(out+1,128,7)==0x424142ff);
        assert(readTile(out+1,left,7)==0x84db84ff);
        last[128]=0;
        assert(!marginPixels(out+1,src,NULL,1,1));
        assert(!marginPixels(out+1,src,NULL,0,1));
    }
    assert(out[0]==0xdeadbeef && out[256*8+1]==0xdeadbeef);
    assert(cadenceSample(300000,0)==100000);
    assert(cadenceSample(36000,1)==36000);
    // Two isolated hitches should not force three seconds at 30 fps.
    assert((58*33333+2*cadenceSample(300000,1))/60 <= 34500);
    assert((48*33333+12*cadenceSample(300000,1))/60 > 34500);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'fixed'
    subprocess.run(['cc', '-std=c11', '-Wall', '-Werror', '-x', 'c', '-', '-o', exe],
                   input=fixed, text=True, check=True)
    subprocess.run([exe], check=True)
print('Independent screen settings, touch mapping, background margins, direct frames and native cadence passed.')
