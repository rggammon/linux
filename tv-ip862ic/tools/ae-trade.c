/* mean brightness of every frame while exposure and gain are traded at equal product */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
static int fd;
static int set(unsigned id,int v){struct v4l2_ext_control e={.id=id,.value=v};struct v4l2_ext_controls x={.which=V4L2_CTRL_WHICH_CUR_VAL,.count=1,.controls=&e};int r=ioctl(fd,VIDIOC_S_EXT_CTRLS,&x);if(r)printf("set %x=%d errno %d\n",id,v,errno);return r;}
static void apply(const int*s){set(V4L2_CID_EXPOSURE,s[0]);set(V4L2_CID_ANALOGUE_GAIN,s[1]);set(V4L2_CID_DIGITAL_GAIN,s[2]);}
int main(int c,char**v){
 static const struct{const char*n;int a[3],b[3];}T[]={
  {"exposure only",{207,32,1024},{414,32,1024}},{"gain only",{414,16,1024},{414,32,1024}},{"digital only",{414,32,1024},{414,32,2048}},
  {"207x4 / 414x2",{207,32,1024},{414,16,1024}},{"414x4 / 824x2",{414,32,1024},{824,16,1024}},{"gain 2x / digital 2x",{414,32,1024},{414,16,2048}}};
 fd=open(v[1],O_RDWR);struct v4l2_requestbuffers q={.count=4,.type=1,.memory=V4L2_MEMORY_MMAP};void*m[8];
 struct v4l2_format f={.type=1};f.fmt.pix.width=1280;f.fmt.pix.height=720;f.fmt.pix.pixelformat=V4L2_PIX_FMT_UYVY;ioctl(fd,VIDIOC_S_FMT,&f);
 if(ioctl(fd,VIDIOC_REQBUFS,&q)){perror("reqbufs");return 1;}
 for(unsigned i=0;i<q.count;i++){struct v4l2_buffer b={.index=i,.type=1,.memory=1};ioctl(fd,VIDIOC_QUERYBUF,&b);m[i]=mmap(0,b.length,3,MAP_SHARED,fd,b.m.offset);ioctl(fd,VIDIOC_QBUF,&b);}
 set(V4L2_CID_EXPOSURE_AUTO,1);set(V4L2_CID_AUTOGAIN,0);apply(T[0].a);int t=1;ioctl(fd,VIDIOC_STREAMON,&t);
 for(unsigned k=0;k<sizeof T/sizeof*T;k++){apply(T[k].a);printf("TRADE %s:",T[k].n);
  for(int i=0;i<44;i++){struct v4l2_buffer b={.type=1,.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b)){perror("dq");return 1;}
   if(i>=8&&(i-8)%9==0){int o=(i-8)/9;printf(" |%c",o&1?'a':'b');apply(o&1?T[k].a:T[k].b);}
   unsigned char*p=m[b.index];unsigned s=0,n=0;for(int y=40;y<700;y+=20)for(int x=1;x<2560;x+=62){s+=p[y*2560+(x|1)];n++;}
   if(i>=6)printf(" %u",s/n);ioctl(fd,VIDIOC_QBUF,&b);}
  printf("\n");}
 if(c>2){static const int cp[][2]={{0,412},{0,549},{412,275}};char s[16];set(V4L2_CID_EXPOSURE_AUTO,0);set(V4L2_CID_AUTOGAIN,1);
  for(unsigned k=0;k<3;k++){int pf=open(v[2],O_WRONLY);if(pf<0){perror("cap");return 1;}
   #define CAP(x) do{pwrite(pf,s,sprintf(s,"%d",x),0);set(V4L2_CID_POWER_LINE_FREQUENCY,1+(tog^=1));}while(0)
   static int tog;CAP(cp[k][0]);printf("AETRADE %d/%d:",cp[k][0],cp[k][1]);
   for(int i=0;i<95;i++){struct v4l2_buffer b={.type=1,.memory=1};if(ioctl(fd,VIDIOC_DQBUF,&b)){perror("dq");return 1;}
    if(i>=40&&(i-40)%14==0){int o=(i-40)/14;printf(" |%c",o&1?'a':'b');CAP(cp[k][!(o&1)]);}
    unsigned char*p=m[b.index];unsigned s2=0,n=0;for(int y=40;y<700;y+=20)for(int x=1;x<2560;x+=62){s2+=p[y*2560+(x|1)];n++;}
    if(i>=38)printf(" %u",s2/n);ioctl(fd,VIDIOC_QBUF,&b);}
   printf("\n");close(pf);}}
 ioctl(fd,VIDIOC_STREAMOFF,&t);set(V4L2_CID_EXPOSURE_AUTO,0);set(V4L2_CID_AUTOGAIN,1);return 0;}
