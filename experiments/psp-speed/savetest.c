/* Generated PSP workload. No file access or controller input.
 * Submit 240 textured rectangles, sort 2048 vectors and report the
 * accumulated checksum in guest RAM on each vertical blank. */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#include "mailbox.h"
#define BOX ((volatile u32 *)0x08A00000)

#define STUBS(lib, name, n) \
	extern const u32 nid_##lib[]; extern u32 stub_##lib[]; static const char name_##lib[] = name; \
	__attribute__((section(".lib.stub"), used)) const struct { const char *s; u16 v, f; u8 size, vars; u16 funcs; const u32 *nids; u32 *stubs; } \
		lib_##lib = { name_##lib, 0, 0x4001, 5, 0, n, nid_##lib, stub_##lib }
STUBS(util, "sceUtility", 4);
STUBS(disp, "sceDisplay", 3);
STUBS(ge, "sceGe_user", 2);
#ifdef REWRITE
STUBS(cache, "UtilsForUser", 1);
__asm__(".section .rodata.nid,\"a\"\n.align 2\n.globl nid_cache\nnid_cache: .word 0x3EE30821\n"
        ".section .sceStub.text,\"ax\"\n.set noreorder\n.align 2\n.globl stub_cache\n.globl FlushTexture\n"
        "stub_cache:\nFlushTexture: jr $31\nnop\n.set reorder\n.text\n");
extern int FlushTexture(void *,int);
#endif
__asm__(".section .rodata.nid,\"a\"\n.align 2\n"
	"nid_util: .word 0x50C4CD57,0xD4B95FFB,0x8874DBE0,0x9790B33C\n" "nid_disp: .word 0x984C27E7,0x0E20F177,0x289D82FE\n" "nid_ge: .word 0xAB49E76A,0xB287BD61\n"
	".globl nid_ge\n.globl nid_util\n.globl nid_disp\n.section .sceStub.text,\"ax\"\n.set noreorder\n.align 2\n"
	"stub_util:\nInitStart: jr $31\nnop\nUpdate: jr $31\nnop\nGetStatus: jr $31\nnop\nShutdownStart: jr $31\nnop\n"
	"stub_disp:\nVblank: jr $31\nnop\nSetMode: jr $31\nnop\nSetFrameBuf: jr $31\nnop\nstub_ge:\nListEnQueue: jr $31\nnop\nDrawSync: jr $31\nnop\n.set reorder\n"
	".globl stub_ge\n.globl ListEnQueue\n.globl DrawSync\n.globl stub_util\n.globl stub_disp\n.globl InitStart\n.globl Update\n.globl GetStatus\n.globl ShutdownStart\n.globl Vblank\n.globl SetMode\n.globl SetFrameBuf\n.text\n");
extern int InitStart(void *), Update(int), GetStatus(void), ShutdownStart(void), Vblank(void), SetMode(int, int, int), SetFrameBuf(void *, int, int, int), ListEnQueue(const void *, void *, int, void *), DrawSync(int);
extern const u8 __stub_start[], __stub_end[];
__attribute__((section(".rodata.sceModuleInfo"), used)) const struct { u16 attr, ver; char name[28]; u32 gp; const void *ent, *entend, *stub, *stubend; }
	module_info = { 0, 0x0101, "pspbench", 0, 0, 0, __stub_start, __stub_end };


static struct { u32 color; short x,y,z,pad; } clear[2] __attribute__((aligned(16))) = {{0xff102030,0,0,0,0},{0xff102030,480,272,0,0}};
static struct { unsigned short u,v; u32 color; short x,y,z,pad;} verts[2*256] __attribute__((aligned(16)));
static u32 tex[2][64*64] __attribute__((aligned(64)));
static u32 list[4096] __attribute__((aligned(64)));
#define GE(c,a) list[n++]=((u32)(c)<<24)|((a)&0xffffff)
#define VAL(ptr) ((u32)(ptr))
#define HI(ptr) ((VAL(ptr)>>8)&0xf0000)
static unsigned draw(void){
 unsigned n=0;
 GE(0x9c,0);GE(0x9d,0x040000|512);GE(0xd2,3);GE(0x9e,0x110000);GE(0x9f,0x040000|512);
 GE(0x15,0);GE(0x16,271<<10|479);GE(0xd4,0);GE(0xd5,271<<10|479);
 GE(0x1e,0);GE(0xd3,0x701);GE(0x12,0x80011c);GE(0x10,HI(clear));GE(1,VAL(clear));GE(4,6<<16|2);GE(0xd3,0);
 GE(0x1e,1);GE(0x12,0x80011e);GE(0x10,HI(verts));GE(0xc2,0);GE(0xc3,3);GE(0xc9,0x103);
 GE(0xb8,0x606);GE(0xc6,0);GE(0xc7,0x101);
 for(unsigned i=0;i<240;i++){
  unsigned id=i&1;
  GE(0xa0,VAL(tex[id]));GE(0xa8,HI(tex[id])|64);GE(1,VAL(&verts[2*i]));GE(4,(6<<16)|2);
 }
 GE(0x0f,0);GE(0xc,0);
 return ListEnQueue(list,0,-1,0);
}
static u32 lanes[4] __attribute__((aligned(16)));
static u32 results[4][4] __attribute__((aligned(16)));
__asm__(".text\n.set noreorder\n.globl sort\nsort:\n"
 ".word 0xd8800000\n"
 ".word 0xd0408081\n.word 0xf8a10000\n"
 ".word 0xd0418082\n.word 0xf8a20010\n"
 ".word 0xd0488083\n.word 0xf8a30020\n"
 ".word 0xd0498080\n.word 0xf8a00030\n"
 "jr $31\nnop\n.set reorder\n");
extern void sort(u32 *,u32 *);
void _start(void){
 unsigned random=1,sum=0,frame=0;
 for(unsigned i=0;i<240;i++){
  int x=i%20*24,y=i/20*22;
  verts[2*i]=(typeof(verts[0])){0,0,~0u,x,y,0,0};
  verts[2*i+1]=(typeof(verts[0])){64,64,~0u,x+22,y+20,0,0};
 }
 for(unsigned k=0;k<2;k++)for(unsigned i=0;i<4096;i++)tex[k][i]=0xff000000u|(k?0xc02a01:0x14a010)^(i*257u&0x000f0f0fu);
 SetMode(0,480,272); SetFrameBuf((void*)0x04000000,512,3,1);
 for(;;){
  Vblank(); frame++;
  for(int k=0;k<2;k++)tex[k][144]=0xff000000u|(frame*0x10203u&0xffffffu);
#ifdef REWRITE
  /* Two draws separated by a completed list. The address and the first
   * word are identical. Only the inside of the texture changes. */
  for(int k=0;k<2;k++) for(unsigned i=1024;i<3072;i++) tex[k][i]=0xff770099u;
  BOX[10]=draw();
  BOX[11]=DrawSync(0);
  for(int k=0;k<2;k++) for(unsigned i=1024;i<3072;i++) tex[k][i]=0xff00f0aau;
  if (REWRITE==1) BOX[12]=FlushTexture(tex,sizeof(tex));
#endif
  BOX[10]=draw();
  for(int i=0;i<2048;i++){
   for(int j=0;j<4;j++){random=random*1664525u+1013904223u;lanes[j]=(random&0x807fffffu)|0x40000000u;}
   sort(lanes,results[0]);
   for(unsigned k=0;k<16;k++)sum=sum*33u+results[k/4][k%4];
  }
  BOX[11]=DrawSync(0);
  if(frame<=240)BOX[32+frame]=sum;
  BOX[B_FRAMES]=frame;
  BOX[B_MAGIC]=MAGIC;
 }
}
