/* ISP210 AWB statistics: layout, where they are taken, and what the gains do to them */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
static int fd,mf;static volatile unsigned*R;static void*m[8];static volatile unsigned char*awb,*ae[2];
#define W(o) R[(o)/4]
static void set(unsigned id,int v){struct v4l2_ext_control e={.id=id,.value=v};struct v4l2_ext_controls x={.which=V4L2_CTRL_WHICH_CUR_VAL,.count=1,.controls=&e};if(ioctl(fd,VIDIOC_S_EXT_CTRLS,&x))perror("ctrl");}
static void*pm(unsigned a,unsigned l){void*p=mmap(0,l+(a&4095),3,MAP_SHARED,mf,a&~4095u);if(p==MAP_FAILED){perror("mmap");exit(1);}return (char*)p+(a&4095);}
static unsigned char pic[144][3];static double pg[144];
static void frames(int n,int keep){for(int i=0;i<n;i++){struct v4l2_buffer b={.type=1,.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b)){perror("dq");exit(1);}
  if(keep&&i==n-1){unsigned char*p=m[b.index];for(int w=0;w<144;w++){unsigned y=0,u=0,v=0,c=0;int x0=w%16*80,y0=w/16*80;for(int j=2;j<80;j+=4)for(int k=0;k<80;k+=4){unsigned char*q=p+(y0+j)*2560+(x0+k)*2;u+=q[0];y+=q[1];v+=q[2];c++;}pic[w][0]=y/c;pic[w][1]=u/c;pic[w][2]=v/c;}}
  ioctl(fd,VIDIOC_QBUF,&b);}}
struct s{unsigned r,g,b,n;};static struct s st[144];
static void stats(void){W(0x3e0)=0xff00;frames(6,1);/* both banks go to one buffer, then it stays */
  for(int w=0;w<144;w++){volatile unsigned*q=(volatile unsigned*)(awb+4+(w/16*128+w%16)*12);unsigned a=q[0],b=q[1],c=q[2];st[w].r=a&0xfffff;st[w].g=b&0xfffff;st[w].b=c&0xfffff;st[w].n=c>>20;}}
static void sum(const char*t){double r=0,g=0,b=0,n=0;for(int w=0;w<144;w++){r+=st[w].r;g+=st[w].g;b+=st[w].b;n+=st[w].n;}unsigned y=0;for(int w=0;w<64;w++){volatile unsigned char*q=ae[0]+4+w*12;y+=q[0]|q[1]<<8|q[2]<<16;}
  double py=0,pu=0,pv=0;for(int w=0;w<144;w++){py+=pic[w][0];pu+=pic[w][1];pv+=pic[w][2];}
  printf("AWB %-26s R %.2f G %.2f B %.2f n %.0f | R/G %.4f B/G %.4f | AE Y %.2f | picture Y %.1f U %.1f V %.1f\n",t,r/n,g/n,b/n,n/144,r/g,b/g,y/64./(158*88),py/144,pu/144,pv/144);}
int main(int c,char**v){int lines=atoi(v[2]),gain=atoi(v[3]);fd=open(v[1],O_RDWR);mf=open("/dev/mem",O_RDWR|O_SYNC);R=pm(0x92300000,4096);
 struct v4l2_format f={.type=1};f.fmt.pix.width=1280;f.fmt.pix.height=720;f.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;ioctl(fd,VIDIOC_S_FMT,&f);
 struct v4l2_requestbuffers q={.count=4,.type=1,.memory=1};ioctl(fd,VIDIOC_REQBUFS,&q);
 for(unsigned i=0;i<q.count;i++){struct v4l2_buffer b={.index=i,.type=1,.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);ioctl(fd,VIDIOC_QBUF,&b);}
 if(lines){set(V4L2_CID_EXPOSURE_AUTO,1);set(V4L2_CID_AUTOGAIN,0);set(V4L2_CID_EXPOSURE,lines);set(V4L2_CID_ANALOGUE_GAIN,gain);set(V4L2_CID_DIGITAL_GAIN,1024);}
 int t=1;if(ioctl(fd,VIDIOC_STREAMON,&t)){perror("on");return 1;}frames(lines?8:90,0);
 awb=pm(W(0x298)<<2,65536);ae[0]=pm(W(0x290)<<2,1024);
 unsigned g0=W(0x90),d0=W(0x98);printf("AWB regs 0x100=%08x 0x150=%08x wb=%08x digital=%08x awb at %08x\n",W(0x100),W(0x150),g0,d0,W(0x298)<<2);
 W(0x140)=0;W(0x144)=80<<16|80;W(0x148)=9<<16|16;W(0x14c)=0;W(0x150)=strtoul(getenv("LIM"),0,16);W(0x100)=(W(0x100)|2<<24|1<<20)&~(1<<26);frames(12,0);if(getenv("DUMP")){W(0x3e0)=0xff00;frames(12,0);stats();for(int w=0;w<144;w++)printf("%sAWBW %u,%u,%u,%u",w%6?" ":w?"\n":"",st[w].r,st[w].g,st[w].b,st[w].n);printf("\n");return 0;}
 if(c>4&&!strncmp(v[4],"mon",3)){int n=atoi(v[4]+3);for(int k=0;k<n;k++){stats();frames(20,0);double r=0,g=0,bb=0,mn=9,mx=0,mb=9,xb=0;unsigned y=0,u=0,vv=0;
   for(int j=3;j<6;j++)for(int i=6;i<10;i++){int w=j*16+i;r+=st[w].r;g+=st[w].g;bb+=st[w].b;double q=(double)st[w].r/st[w].g,z=(double)st[w].b/st[w].g;if(q<mn)mn=q;if(q>mx)mx=q;if(z<mb)mb=z;if(z>xb)xb=z;y+=pic[w][0];u+=pic[w][1];vv+=pic[w][2];}
   double R0=0,G0=0,B0=0;for(int w=0;w<144;w++){R0+=st[w].r;G0+=st[w].g;B0+=st[w].b;}
   unsigned gw=W(0x90);printf("MON %d mid R/G %.4f (%.3f-%.3f) B/G %.4f (%.3f-%.3f) G %.0f pic %u,%u,%u | all R/G %.4f B/G %.4f | wb %08x\n",k,r/g,mn,mx,bb/g,mb,xb,g/12/3200,y/12,u/12,vv/12,R0/G0,B0/G0,gw);fflush(stdout);}
  ioctl(fd,VIDIOC_STREAMOFF,&t);return 0;}
 stats();printf("AWB header %08x first records:",*(volatile unsigned*)awb);for(int i=0;i<9;i++)printf(" %08x",((volatile unsigned*)(awb+4))[i]);printf(" after last %08x\n",*(volatile unsigned*)(awb+4+144*12));
 sum("as is");stats();sum("again");
 W(0x90)=1024<<16|1024;frames(3,0);stats();sum("wb gains 1, 1");
 W(0x90)=1024<<16|2048;frames(3,0);stats();sum("wb low half 2x");
 W(0x90)=2048<<16|1024;frames(3,0);stats();sum("wb high half 2x");
 W(0x90)=g0;W(0x94)=2048<<16|2048;frames(3,0);stats();sum("green gains 2x");W(0x94)=1024<<16|1024;
 W(0x98)=1024<<16|2048;frames(3,0);stats();sum("digital low half 2x");W(0x98)=d0;
 W(0x58)=0;frames(3,0);stats();sum("black level 0");W(0x58)=0x03030303;
 W(0x100)&=~(1<<26);W(0x150)=0x8020;frames(3,0);stats();sum("only Y 32..128");W(0x150)=0xff00;W(0x100)|=1<<26;frames(3,0);stats();sum("back");
 if(c>4){for(int w=0;w<144;w++){double n=st[w].n?st[w].n:1;printf("%sAWBW %.0f,%.0f,%.0f,%u/%u,%u,%u",w%4?" ":w?"\n":"",st[w].r/n,st[w].g/n,st[w].b/n,st[w].n,pic[w][0],pic[w][1],pic[w][2]);}printf("\n");}
 ioctl(fd,VIDIOC_STREAMOFF,&t);set(V4L2_CID_EXPOSURE_AUTO,0);set(V4L2_CID_AUTOGAIN,1);return 0;}
