/* reads the AWB buffer of a running stream, changing nothing */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
int main(int c,char**v){int mf=open("/dev/mem",O_RDWR|O_SYNC),n=c>1?atoi(v[1]):1;volatile unsigned*R=mmap(0,4096,PROT_READ,MAP_SHARED,mf,0x92300000);if(R==MAP_FAILED){perror("m");return 1;}
 unsigned pa=R[0x298/4]<<2;volatile unsigned*b=mmap(0,65536+4096,PROT_READ,MAP_SHARED,mf,pa&~4095u);b=(volatile unsigned*)((char*)b+(pa&4095));static unsigned s[144][4],ae[64];
 unsigned a0=R[0x290/4]<<2;volatile unsigned char*A=mmap(0,8192,PROT_READ,MAP_SHARED,mf,a0&~4095u);A+=a0&4095;
 while(n--){int t=0;while((R[0x3e0/4]&0x8800)!=0x8800&&t++<100000)usleep(500);unsigned h=b[0];for(int w=0;w<144;w++){int o=1+w*3;s[w][0]=b[o]&0xfffff;s[w][1]=b[o+1]&0xfffff;s[w][2]=b[o+2]&0xfffff;s[w][3]=b[o+2]>>20;}
  for(int w=0;w<64;w++)ae[w]=(A[4+w*12]|A[5+w*12]<<8|A[6+w*12]<<16)/13904;
  printf("VIEW wb=%08x cfg=%08x lim=%08x win=%08x %08x %08x fn=%08x ready=%08x hdr=%08x/%08x digital=%08x\n",R[0x90/4],R[0x100/4],R[0x150/4],R[0x140/4],R[0x144/4],R[0x148/4],R[0],R[0x3e0/4],h,b[0],R[0x98/4]);
  for(int w=0;w<144;w++)printf("%sAWBW %u,%u,%u,%u",w%6?" ":w?"\n":"",s[w][0],s[w][1],s[w][2],s[w][3]);printf("\nAEW");for(int w=0;w<64;w++)printf(" %u",ae[w]);printf("\n");if(n)sleep(1);}
 return 0;}
