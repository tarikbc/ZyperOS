#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef STOCK
static size_t psp_stretch(int16_t *out,size_t cap,const int16_t *in,size_t n,size_t want) {
 (void)cap;(void)want;memcpy(out,in,n*4);return n;
}
#else
#include "psp_stretch.h"
#endif
static int failures;
#define CHECK(c) do { if(!(c)){fprintf(stderr,"FAIL at %d: %s\n",__LINE__,#c);failures++;} }while(0)
static int16_t in[4096],out[6144];
int main(void) {
 for(int pitch=220;pitch<=880;pitch*=2){
  int crossings=0,last=0,total=0,maxstep=0; unsigned frames=735;
  for(unsigned block=0;block<120;block++){
   for(unsigned i=0;i<frames;i++){in[i*2]=lrint(16000*sin((block*frames+i)*pitch*2*M_PI/44100.0));in[i*2+1]=-in[i*2];}
   size_t count=psp_stretch(out,3072,in,frames,frames/4);
   CHECK(count>=frames && count<=frames+frames/4);
   for(size_t i=0;i<count;i++){
    int sample=out[2*i];CHECK(sample==-out[2*i+1]);if(last<=0&&sample>0)crossings++;
    if(abs(last-sample)>maxstep)maxstep=abs(last-sample);last=sample;
   }
   total+=count;
  }
  double hz=crossings*44100.0/total;
  printf("pitch=%d estimated=%.3f added=%d samples max_step=%d\n",pitch,hz,total-88200,maxstep);
  CHECK(fabs(hz-pitch)<2.0);CHECK(total>88200);CHECK(maxstep<16000*pitch*2*M_PI/44100.0+80);
 }
 for(int n=0;n<=2048;n++){
  for(int k=0;k<n*2;k++)in[k]=(int16_t)(k*7919+n*41);
  CHECK(psp_stretch(out,3072,in,n,0)==(size_t)n && !memcmp(in,out,4*n));
  CHECK(psp_stretch(out,n,in,n,900)==(size_t)n && !memcmp(in,out,4*n));
  size_t more=psp_stretch(out,3072,in,n,1024);
  CHECK(more>=n&&more<=n+n/4);
 }
 printf("audio failures=%d\n",failures);return !!failures;
}
