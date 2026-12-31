/* encode a frame for each colour setting and print the stream's first bytes */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
int main(int c,char**v){static const struct{const char*n;int cs,enc,q,x,magic;}T[]={{"nothing set",0,0,0,0,0},{"our ISP: sRGB 601 full",8,1,1,2,1},{"709 limited",3,2,2,1,1},{"709 default",3,0,0,0,1},{"JPEG default",7,0,0,0,1},{"170M default",1,0,0,0,1},{"2020 default",10,0,0,0,1},{"garbage",255,255,255,255,1}};
 for(unsigned k=0;k<sizeof T/sizeof*T;k++){int fd=open(v[1],O_RDWR);if(fd<0){perror("open");return 1;}
  struct v4l2_format o={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT};struct v4l2_pix_format*p=&o.fmt.pix;p->width=640;p->height=480;p->pixelformat=V4L2_PIX_FMT_UYVY;p->colorspace=T[k].cs;if(T[k].magic)p->priv=V4L2_PIX_FMT_PRIV_MAGIC;p->ycbcr_enc=T[k].enc;p->quantization=T[k].q;p->xfer_func=T[k].x;
  int r=ioctl(fd,VIDIOC_S_FMT,&o);struct v4l2_format g={.type=V4L2_BUF_TYPE_VIDEO_CAPTURE};g.fmt.pix.pixelformat=V4L2_PIX_FMT_H264;g.fmt.pix.priv=V4L2_PIX_FMT_PRIV_MAGIC;int r2=ioctl(fd,VIDIOC_S_FMT,&g);
  void*m[2];unsigned len[2];int ty[2]={V4L2_BUF_TYPE_VIDEO_OUTPUT,V4L2_BUF_TYPE_VIDEO_CAPTURE};
  for(int i=0;i<2;i++){struct v4l2_requestbuffers q={.count=1,.type=ty[i],.memory=1};if(ioctl(fd,VIDIOC_REQBUFS,&q))perror("req");struct v4l2_buffer b={.type=ty[i],.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);len[i]=b.length;}
  memset(m[0],0x80,len[0]);
  for(int i=0;i<2;i++){struct v4l2_buffer b={.type=ty[i],.memory=1,.bytesused=i?0:640*480*2};if(ioctl(fd,VIDIOC_QBUF,&b))perror("qbuf");}
  for(int i=0;i<2;i++)if(ioctl(fd,VIDIOC_STREAMON,&ty[i]))perror("on");
  struct v4l2_buffer b={.type=ty[1],.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b))perror("dqbuf");
  printf("SPS|%s|%d %d|coded cs=%d enc=%d q=%d x=%d|",T[k].n,r,r2,g.fmt.pix.colorspace,g.fmt.pix.ycbcr_enc,g.fmt.pix.quantization,g.fmt.pix.xfer_func);
  for(unsigned i=0;i<64&&i<b.bytesused;i++)printf("%02x",((unsigned char*)m[1])[i]);printf("\n");for(int i=0;i<2;i++){ioctl(fd,VIDIOC_STREAMOFF,&ty[i]);munmap(m[i],len[i]);}close(fd);}
 return 0;}
