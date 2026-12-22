"""Host check of what Native wide draws around the 256x192 picture: battle ground, Pokedex paper, paused settings screen.
   Runs the real functions from render3ds.cpp and gpuscale.c on made-up pictures. Requires c++, no ROM.
   With two arguments (in.png out.png) it draws a 400x240 preview of the Pokedex page in in.png instead (needs Pillow)."""
from pathlib import Path
import subprocess
import sys
import tempfile

platform = Path(__file__).resolve().parents[1] / 'soulsilver3ds' / 'platform'
render = (platform / 'render3ds.cpp').read_text()
scale = (platform / 'gpuscale.c').read_text()


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]


def block(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


program = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8; typedef unsigned long long u64;
static void PSPNativeMemLog(const char*,...){}
extern "C" { u32 P3DS_WideFillBuf[64*192]; int P3DS_InWideKind; }
/* gpuscale.c */
static int upFmt16;
const u32 *P3DS_AppBase;
extern "C" { int P3DS_PaperOn, P3DS_PaperP=1, P3DS_PaperQ=1, P3DS_PaperY0[2]; unsigned long long P3DS_PaperV, P3DS_PaperH; u32 P3DS_PaperLine; }
""" + '\n'.join(function(scale, s) for s in ('static u32 edgeColour(',)) + '\n' + \
    block(scale, 'u32 P3DS_BattleEdge[2][192];', 'static u32 stripFade(') + '\n' + \
    block(scale, 'static u32 stripHalf(', '\n') + '\n' + \
    '\n'.join(function(scale, s) for s in (
        'static u32 stripFade(', 'static void marginLine(', 'static u32 panelColour(', 'static int battlePanel(',
        'static int battleCap(', 'static int marginPixels(', 'static int paperLines(')) + \
    '\n' + block(scale, 'static u32 abgrHalf(u32 c)', '\n') + r"""
/* render3ds.cpp */
static u8 wnUnres[64*192];static u32 wnEdge[2][192];static u8 wnPlat[2][192];
static int boxLayer=1; static int edgeBgTop(int,int,int,u16*c){*c=0x7fff;return boxLayer;}
""" + function(render, 'static void battleEdges(){') + '\n' + function(render, 'static void battleGround(int art){') + '\n' + \
    block(render, 'static u32 wtBuf[64*192];', '/* ss3ds: default 0. SoulSilver') + r"""
static u32 tiled(const u32*p,int x,int row){unsigned y=7-row,n=64*(x/8);for(int i=0;i<3;i++)n|=(((x>>i)&1)|((y>>i)&1)*2)<<(2*i);return p[n];}
static u32 rgba(u32 c){return __builtin_bswap32(c)|255u;}
static u32 out[400*240];
/* the 400x240 screen as fixedTop / drawStrips / drawMargins compose it */
static void screen(const u32*centre,const u32*strip,int battle){
 static u32 m[256*8];marginPixels(m,centre,strip,battle,0);
 for(int y=0;y<240;y++)for(int x=0;x<400;x++){u32 c;const int dx=x-72,dy=y-24;
  if(dy<0)c=tiled(m,0,2);else if(dy>=192)c=tiled(m,0,3);
  else if(x<40)c=tiled(m,dy,0);else if(x>=360)c=tiled(m,dy,1);
  else if(dx<0)c=strip[dy*64+x-40]|255;else if(dx>=256)c=strip[dy*64+32+x-328]|255;else c=rgba(centre[dy*256+dx]);
  out[y*400+x]=c;}
 if(P3DS_PaperOn){short l[48][4];const int n=paperLines(l,48);assert(n<48);const u32 c=rgba(P3DS_PaperLine);
  for(int i=0;i<n;i++)for(int y=l[i][1];y<l[i][3];y++)for(int x=l[i][0];x<l[i][2];x++){assert(x>=0&&x<400&&y>=0&&y<240&&(x<40||x>=360||y<24||y>=216));out[y*400+x]=c;}}
}
static u32 C[256*192];
int main(int argc,char**argv){
 if(argc>1){FILE*f=fopen(argv[1],"rb");assert(fread(C,4,256*192,f)==256*192);fclose(f);P3DS_InWideKind=2;wideTile(C);screen(C,P3DS_WideFillBuf,0);f=fopen(argv[2],"wb");fwrite(out,4,400*240,f);fclose(f);return 0;}
 /* battle: ground rows 0..159, nothing below. */
 for(int y=0;y<192;y++)for(int x=0;x<64;x++){P3DS_WideFillBuf[y*64+x]=y<160?0x204a5aff:0x000000ff;wnUnres[y*64+x]=y>=160;}
 boxLayer=3;battleGround(3);assert(P3DS_WideFillBuf[191*64]==0x000000ff);   /* no text box: the centre is black as well */
 boxLayer=-1;battleGround(3);assert(P3DS_WideFillBuf[191*64]==0x000000ff);
 boxLayer=1;battleGround(3);for(int y=160;y<192;y++)for(int x=0;x<64;x++)assert(P3DS_WideFillBuf[y*64+x]==0x204a5aff);
 /* a hole higher up is not the end of the art */
 for(int y=100;y<192;y++)for(int x=0;x<64;x++){P3DS_WideFillBuf[y*64+x]=0xff;wnUnres[y*64+x]=1;}
 battleGround(3);assert(P3DS_WideFillBuf[150*64]==0xff);
 /* margins: HP boxes run on, platforms do not, and the band below is ground even though the picture ends in the text box */
 static u32 st[64*192];for(int i=0;i<64*192;i++)st[i]=0x204a5aff;
 for(int y=144;y<152;y++){for(int x=0;x<32;x++)st[y*64+x]=0x398c9cff;wnPlat[0][y]=1;} /* your platform, left: part of the backdrop layer */
 memcpy(P3DS_WideFillBuf,st,sizeof st);battleEdges();memcpy(P3DS_BattleEdge,wnEdge,sizeof wnEdge);P3DS_BattleEdgeOn=1;
 for(int y=18;y<51;y++)for(int x=0;x<32;x++)st[y*64+x]=0xe3e3e3ff;                 /* foe's box, left */
 for(int y=93;y<138;y++)for(int x=32;x<64;x++)st[y*64+x]=0xbababaff;               /* yours, right */
 for(int i=0;i<256*192;i++)C[i]=i/256>=144?0x202020:0x5a4a20;
 screen(C,st,1);
 for(int x=0;x<40;x++){assert(out[(24+30)*400+x]==0xe3e3e3ff);assert(out[(24+100)*400+360+x]==0xbababaff);assert(out[(24+147)*400+x]==0x204a5aff);}
 for(int x=0;x<400;x++)assert(out[230*400+x]==0x204a5aff);
 /* the same during a half fade to black, and paused behind the settings box */
 stripFadeDir=2;stripFadeAmt=8;screen(C,st,1);assert(out[(24+147)*400]==0x10252dff);stripFadeDir=0;stripFadeAmt=0;
 P3DS_AppBase=C;screen(C,st,1);assert(out[(24+147)*400]==0x10252dff);P3DS_AppBase=nullptr;P3DS_BattleEdgeOn=0;
 assert(abgrHalf(0xFFFFFFFFu)==0xFF7F7F7Fu&&abgrHalf(0xFF102040u)==0xFF081020u);
 /* a screen with black sides has a black band above and below too; coloured sides keep theirs */
 for(int i=0;i<64*192;i++)st[i]=0xff;for(int i=0;i<256*192;i++)C[i]=0x20c040;
 screen(C,st,0);assert(out[5*400+200]==0xff&&out[235*400+200]==0xff&&out[100*400+5]==0xff);
 for(int i=0;i<64*192;i++)st[i]=0x40c020ff;screen(C,st,0);assert(out[5*400+200]==0x40c020ff&&out[235*400+5]==0x40c020ff);
 /* Pokedex page: a header with dark ends and a white arrow, its shadow, 40 px paper mostly hidden by a map */
 P3DS_InWideKind=2;
 for(int y=0;y<192;y++)for(int x=0;x<256;x++){u32 c=(x%40==27||y%40==4)?0xaaaaaa:0xfbfbfb;
  if(y<16)c=(x<9||x>=248)?0x497118:0x71b220;else if(y<18)c=0x282828;else if(y<23)c=0xaaaaaa;else if(y<27)c=0xe3e3e3;
  if(y>=5&&y<7&&x>=3&&x<11)c=0xffffff;
  if(y>=24&&y<184&&x>=68&&x<252)c=0x8ad341;else if(y>=30&&y<186&&x>=252&&x<256)c=0xd3cbc3;
  C[y*256+x]=c;}
 wideTile(C);assert(P3DS_PaperOn&&P3DS_PaperP==40&&P3DS_PaperQ==40);screen(C,P3DS_WideFillBuf,0);
 for(int y=0;y<240;y++)for(int x=0;x<400;x++){if(x>=72&&x<328&&y>=24&&y<216)continue;const int dy=y-24,dx=x-72+400;
  const u32 w=dy<16?0x20b271ff:dy<18?0x282828ff:dy<23?0xaaaaaaff:dy<27?0xe3e3e3ff:(dx%40==27||dy%40==4)?0xaaaaaaff:0xfbfbfbff;
  if(out[y*400+x]!=w){printf("paper %d,%d: %08x, expected %08x\n",x,y,out[y*400+x],w);return 1;}}
 /* unchanged picture: the cached strips keep the paper; a page without a grid has none */
 P3DS_PaperOn=0;wideTile(C);assert(P3DS_PaperOn);
 for(int i=0;i<256*192;i++)C[i]=0xfbfbfb;wideTile(C);assert(!P3DS_PaperOn);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'sides'
    subprocess.run(['c++', '-std=gnu++17', '-O1', '-w', '-x', 'c++', '-', '-o', exe], input=program, text=True, check=True)
    if len(sys.argv) == 3:
        from PIL import Image
        im = Image.open(sys.argv[1]).convert('RGB').crop((72, 24, 328, 216)).convert('RGBA')
        im.putalpha(0)
        (Path(tmp) / 'in').write_bytes(im.tobytes())
        subprocess.run([exe, Path(tmp) / 'in', Path(tmp) / 'out'], check=True)
        px = Image.frombytes('RGBA', (400, 240), (Path(tmp) / 'out').read_bytes())
        a, b, g, r = px.split()
        Image.merge('RGB', (r, g, b)).save(sys.argv[2])
    else:
        subprocess.run([exe], check=True)
        print('Battle ground, HP boxes, platforms, fades, paused dimming and Pokedex paper around the picture passed.')
