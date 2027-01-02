/* start the stream N times; each picture of each start: is it whole? never stores one */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#define W 1280
#define H 720
static unsigned char line[H][W*2];
int main(int c,char**v){int n=atoi(v[1]),frames=atoi(v[2]),s,i,k,f=open("/dev/video0",O_RDWR|O_NONBLOCK);void*m[4];setvbuf(stdout,0,_IOLBF,0);
 struct v4l2_format fm={.type=1};fm.fmt.pix.width=W;fm.fmt.pix.height=H;fm.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;fm.fmt.pix.field=1;
 struct v4l2_requestbuffers rq={.count=4,.type=1,.memory=1};int t=1,nopic=0,slow=0;double lo=1e9,hi=0,sum=0,ulo=1e9,uhi=0;
 if(f<0||ioctl(f,VIDIOC_S_FMT,&fm)||ioctl(f,VIDIOC_REQBUFS,&rq)||rq.count!=4){perror("setup");return 1;}
 for(i=0;i<4;i++){struct v4l2_buffer b={.type=1,.memory=1,.index=i};ioctl(f,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,PROT_READ,MAP_SHARED,f,b.m.offset);if(m[i]==MAP_FAILED){perror("mmap");return 1;}}
 for(s=0;s<n;s++){double a=0,z=0;for(i=0;i<4;i++){struct v4l2_buffer b={.type=1,.memory=1,.index=i};if(ioctl(f,VIDIOC_QBUF,&b)){perror("qbuf");return 1;}}
  if(ioctl(f,VIDIOC_STREAMON,&t)){perror("streamon");return 1;}
  for(i=0;i<frames;i++){struct pollfd p={f,POLLIN};struct v4l2_buffer b={.type=1,.memory=1};
   if(poll(&p,1,3000)<=0||ioctl(f,VIDIOC_DQBUF,&b)){printf("start %d: no picture at frame %d\n",s+1,i);nopic++;break;}
   z=b.timestamp.tv_sec+b.timestamp.tv_usec/1e6;if(!i)a=z;
   if(i==frames-1){ /* neighbouring pixels (1), and rows (2): a scrambled picture differs 4 times as much */
    unsigned long dx=0,dy=0,y=0,cnt=0;int r,x;const unsigned char*q=m[b.index];
    for(r=8;r<H-8;r+=24){memcpy(line[0],q+r*W*2,W*2);memcpy(line[1],q+(r+1)*W*2,W*2);for(x=9;x<W*2-9;x+=2){int d=line[0][x]-line[0][x+2],e=line[0][x]-line[1][x];dx+=d<0?-d:d;dy+=e<0?-e:e;y+=line[0][x];cnt++;}}
    double rx=(double)dx/cnt,ry=(double)dy/cnt,g=rx>ry?rx:ry;if(g<lo)lo=g;if(g>hi)hi=g;sum+=g;
    if(c>3&&(s<3))printf("start %d: next pixel %.2f next row %.2f brightness %.1f\n",s+1,rx,ry,(double)y/cnt);
    if(g>atof(v[3]))printf("start %d: rough, next pixel %.2f next row %.2f brightness %.1f\n",s+1,rx,ry,(double)y/cnt);
    double fps=(frames-1)/(z-a);if(fps<29||fps>31)slow++,printf("start %d: %.1f fps\n",s+1,fps);}
   ioctl(f,VIDIOC_QBUF,&b);}
  ioctl(f,VIDIOC_STREAMOFF,&t);}
 printf("starts %d, no picture %d, wrong speed %d, roughness %.2f to %.2f, mean %.2f\n",n,nopic,slow,lo,hi,sum/(n-nopic?n-nopic:1));return 0;}
