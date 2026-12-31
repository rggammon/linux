/* what white paper in the middle looks like, and the gains in use; changes nothing */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
static int fd;static int get(unsigned id){struct v4l2_ext_control e={.id=id};struct v4l2_ext_controls x={.which=V4L2_CTRL_WHICH_CUR_VAL,.count=1,.controls=&e};return ioctl(fd,VIDIOC_G_EXT_CTRLS,&x)?-1:e.value;}
int main(int c,char**v){int n=atoi(v[1]),every=atoi(v[2]);fd=open("/dev/video0",O_RDWR);void*m[8];struct v4l2_format f={.type=1};f.fmt.pix.width=1280;f.fmt.pix.height=720;f.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;ioctl(fd,VIDIOC_S_FMT,&f);
 struct v4l2_requestbuffers q={.count=4,.type=1,.memory=1};ioctl(fd,VIDIOC_REQBUFS,&q);for(unsigned i=0;i<q.count;i++){struct v4l2_buffer b={.index=i,.type=1,.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);ioctl(fd,VIDIOC_QBUF,&b);}
 int t=1;ioctl(fd,VIDIOC_STREAMON,&t);setvbuf(stdout,0,_IOLBF,0);
 for(int k=0;k<n;k++){struct v4l2_buffer b={.type=1,.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b)){perror("dq");return 1;}
  if(k%every==0){unsigned char*p=m[b.index];double s[2][3]={{0}};unsigned z[2]={0};for(int y=4;y<720;y+=16)for(int x=0;x<1280;x+=16){unsigned char*o=p+y*2560+x*2;int in=y>=240&&y<480&&x>=480&&x<800;for(int a=0;a<=in;a++){s[a][0]+=o[1];s[a][1]+=o[0];s[a][2]+=o[2];z[a]++;}}
   printf("WHITE %d mid Y %.0f U %.1f V %.1f all Y %.0f U %.1f V %.1f gains %d %d lines %d gain %d\n",k,s[1][0]/z[1],s[1][1]/z[1],s[1][2]/z[1],s[0][0]/z[0],s[0][1]/z[0],s[0][2]/z[0],get(V4L2_CID_RED_BALANCE),get(V4L2_CID_BLUE_BALANCE),get(V4L2_CID_EXPOSURE),get(V4L2_CID_ANALOGUE_GAIN));}
  ioctl(fd,VIDIOC_QBUF,&b);}
 ioctl(fd,VIDIOC_STREAMOFF,&t);return 0;}
