/* Host oracle for the PSP program. The four VFPU sorts each read the same
 * original quad. The last one overwrites that quad in the guest. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
	uint32_t seed=1,total=0;
	for (unsigned frame=1;frame<=120;frame++) {
		for(int rep=0;rep<2048;rep++) {
			uint32_t bits[4];
			float x[4];
			for(int i=0;i<4;i++){
				seed=seed*1664525u+1013904223u;
				bits[i]=(seed&0x807fffffu)|0x40000000u;
			}
			memcpy(x,bits,sizeof x);
			for(unsigned op=0;op<4;op++){
				for(unsigned lane=0;lane<4;lane++){
					unsigned other=lane^((op&1)?3:1);
					int bigger=(((op&1)?lane>>1:lane&1)^(op>>1));
					unsigned pick=(bigger?x[lane]<x[other]:x[other]<x[lane])?other:lane;
					total=total*33+bits[pick];
				}
			}
		}
		if(frame%60==0)printf("guest frame %u: %08x\n",frame,total);
	}
	return 0;
}
