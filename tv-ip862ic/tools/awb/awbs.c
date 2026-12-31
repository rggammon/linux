/* start a stream, compare each AWB window with the picture; the driver's settings */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
int main(int c,char**v){int fd=open("/dev/video0",O_RDWR),mf=open("/dev/mem",O_RDWR|O_SYNC);void*m[8];volatile unsigned*R=mmap(0,4096,PROT_READ,MAP_SHARED,mf,0x92300000);
 struct v4l2_format f={.type=1};f.fmt.pix.width=1280;f.fmt.pix.height=720;f.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;ioctl(fd,VIDIOC_S_FMT,&f);struct v4l2_requestbuffers q={.count=4,.type=1,.memory=1};ioctl(fd,VIDIOC_REQBUFS,&q);
 for(unsigned i=0;i<q.count;i++){struct v4l2_buffer b={.index=i,.type=1,.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);ioctl(fd,VIDIOC_QBUF,&b);}
 int t=1;ioctl(fd,VIDIOC_STREAMON,&t);unsigned char*p=0;for(int i=0;i<90;i++){struct v4l2_buffer b={.type=1,.memory=1};ioctl(fd,VIDIOC_DQBUF,&b);p=m[b.index];if(i<89)ioctl(fd,VIDIOC_QBUF,&b);}
 unsigned pa=R[0x298/4]<<2;volatile unsigned*b=mmap(0,65536+4096,PROT_READ,MAP_SHARED,mf,pa&~4095u);b=(volatile unsigned*)((char*)b+(pa&4095));
 for(int k=0;k<200&&(R[0x3e0/4]&0x8800)!=0x8800;k++)usleep(1000);
 printf("CMP cfg=%08x lim=%08x wb=%08x ready=%08x\n",R[0x100/4],R[0x150/4],R[0x90/4],R[0x3e0/4]);
 for(int j=0;j<9;j++){printf("CMP pic");for(int i=0;i<16;i+=2){unsigned s=0,n=0;for(int y=j*80;y<j*80+80;y+=5)for(int x=i*80;x<i*80+80;x+=4){s+=p[y*2560+x*2+1];n++;}printf(" %3u",s/n);}
  printf(" | awb G/n");for(int i=0;i<16;i+=2){int o=1+(j*16+i)*3;unsigned n=b[o+2]>>20;printf(" %3u",n?(b[o+1]&0xfffff)/n:0);}printf(" | n");for(int i=0;i<16;i+=2)printf(" %4u",b[1+(j*16+i)*3+2]>>20);printf("\n");}
 ioctl(fd,VIDIOC_STREAMOFF,&t);return 0;}
