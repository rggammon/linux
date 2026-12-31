/* what the AWB engine writes for a given window layout: marks the buffer first */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
static int fd,mf;static volatile unsigned*R;static void*m[8];
#define W(o) R[(o)/4]
static void*pm(unsigned a,unsigned l){void*p=mmap(0,l+(a&4095),3,MAP_SHARED,mf,a&~4095u);if(p==MAP_FAILED){perror("mmap");exit(1);}return (char*)p+(a&4095);}
static unsigned char*last;static void frames(int n){for(int i=0;i<n;i++){struct v4l2_buffer b={.type=1,.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b)){perror("dq");exit(1);}last=m[b.index];ioctl(fd,VIDIOC_QBUF,&b);}}
int main(int c,char**v){fd=open("/dev/video0",O_RDWR);mf=open("/dev/mem",O_RDWR|O_SYNC);R=pm(0x92300000,4096);
 struct v4l2_format f={.type=1};f.fmt.pix.width=1280;f.fmt.pix.height=720;f.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;ioctl(fd,VIDIOC_S_FMT,&f);
 struct v4l2_requestbuffers q={.count=4,.type=1,.memory=1};ioctl(fd,VIDIOC_REQBUFS,&q);
 for(unsigned i=0;i<q.count;i++){struct v4l2_buffer b={.index=i,.type=1,.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);ioctl(fd,VIDIOC_QBUF,&b);}
 int t=1;ioctl(fd,VIDIOC_STREAMON,&t);frames(60);unsigned pa=W(0x298)<<2;volatile unsigned*awb=pm(pa,65536);
 for(int a=1;a+7<c+0;a+=8){unsigned nx=atoi(v[a]),ny=atoi(v[a+1]),w=atoi(v[a+2]),h=atoi(v[a+3]),x=atoi(v[a+4]),y=atoi(v[a+5]),mode=strtoul(v[a+6],0,16),re=atoi(v[a+7]);
  if(re){W(0)&=~(1<<16);frames(3);}
  W(0x140)=y<<16|x;W(0x144)=h<<16|w;W(0x148)=ny<<16|nx;W(0x14c)=0;W(0x150)=0xff00;W(0x100)=mode;
  if(re){W(0)|=1<<16;}
  frames(4);W(0x3e0)=0xff00;frames(4);
  for(int i=0;i<16384;i++)awb[i]=0xdeadbeef;W(0x3e0)=0xff00;frames(5);
  int first=-1,lastw=-1,cnt=0;for(int i=0;i<16384;i++)if(awb[i]!=0xdeadbeef){if(first<0)first=i;lastw=i;cnt++;}
  int ok=0,n=nx*ny;double lo=1e9,hi=0;for(int i=0;i<n&&1+i*3+2<16384;i++){unsigned k=awb[1+i*3+2]>>20;ok+=k==w*h/2;}
  printf("RAW %ux%u of %ux%u at %u,%u mode %08x%s: words %d..%d (%d written, %d expected), header %08x, counts right %d/%d, ready %08x status %08x\n",nx,ny,w,h,x,y,mode,re?" restarted":"",first,lastw,cnt,1+n*3,awb[0],ok,n,W(0x3e0),W(0x3e4));
  printf("RAW   G/n row by row:");for(unsigned j=0;j<ny&&j<12;j++){printf(" |");for(unsigned i=0;i<nx;i+=nx>8?nx/8:1){unsigned o=1+(j*nx+i)*3;unsigned k=awb[o+2]>>20;printf(" %u",k?(awb[o+1]&0xfffff)/k:0);}}
  printf("\nRAW   picture Y     :");for(unsigned j=0;j<ny&&j<12;j++){printf(" |");for(unsigned i=0;i<nx;i+=nx>8?nx/8:1){unsigned s=0,z=0;for(unsigned yy=y+j*h;yy<y+j*h+h&&yy<720;yy+=8)for(unsigned xx=x+i*w;xx<x+i*w+w&&xx<1280;xx+=4){s+=last[yy*2560+xx*2+1];z++;}printf(" %u",z?s/z:0);}}printf("\n");}
 ioctl(fd,VIDIOC_STREAMOFF,&t);return 0;}
