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
assert 'quad(t, 400, i, 72, 24, 328, 216)' in scale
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
print('Weather, corner wrap, fade, standard strips, DS window and black wipe checks passed.')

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
