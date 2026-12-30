#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8;
#define ISP_AE_TARGET (70U*256)
#define ISP_DIGITAL_UNITY 1024
#define ISP_AE_DELAY 2
#define ISP_AE_RETRY 30
#define max(a,b) ((a)>(b)?(a):(b))
#define clamp(v,l,h) ((v)<(l)?(l):(v)>(h)?(h):(v))
#define clamp_t(t,v,l,h) ((t)clamp((t)(v),(t)(l),(t)(h)))
#define rounddown(x,y) ((x)-(x)%(y))
#define div_u64(a,b) ((u64)(a)/(u32)(b))
enum {V4L2_CID_POWER_LINE_FREQUENCY_DISABLED,V4L2_CID_POWER_LINE_FREQUENCY_50HZ,V4L2_CID_POWER_LINE_FREQUENCY_60HZ};
struct v4l2_ctrl {struct{int val;}cur; long maximum;};
struct gm_isp210 {struct v4l2_ctrl *sensor_lines,*sensor_gain,*mains;u32 line_rate,digital_gain;unsigned skip;u32 next_gain,next_digital_gain;bool gains_pending;bool on_target,changed;};
static int writes;
static int __v4l2_ctrl_s_ctrl(struct v4l2_ctrl*c,int v){if(v>c->maximum)v=c->maximum;if(v<0)abort();writes+=c->cur.val!=v;c->cur.val=v;return 0;}
static void isp_set_digital_gain(struct gm_isp210*i,u32 d){i->digital_gain=d;}
#include "step.inc"
/* scene: 8-bit linear mean per (line * gain1x); saturates at 255 */
int main(int c,char**v){
 int bad=0,n=0,worst=0; double worsterr=0;
 for(int ae=0;ae<2;ae++)for(int ag=0;ag<2;ag++){ if(!ae&&!ag)continue; int cb=0,cw=0,cn=0,lim=0;
  for(int m=0;m<3;m++)for(int s=-30;s<=60;s++)for(int st=0;st<6;st++)for(int mg=0;mg<64;mg+=ag?64:9){
   double scene=pow(10,-s/15.0+0.3); /* mean at 1 line, gain 1 */
   struct v4l2_ctrl L={{0},824},G={{0},63},M={{m},2}; struct gm_isp210 I={&L,&G,&M,24840,1024,0,0,1};
   int starts[6][3]={{1,0,1024},{824,63,2048},{206,0,1024},{207,0,1024},{414,20,1100},{821,9,1024}};
   L.cur.val=starts[st][0];G.cur.val=ag?starts[st][1]:mg;I.digital_gain=ag?starts[st][2]:1024;
   double hist[2]={0,0}; double pipe[3]; 
   #define EXPO ((double)L.cur.val)
   for(int k=0;k<3;k++)pipe[k]=EXPO;
   int last=0; double y=0,gg=isp_sensor_gain(G.cur.val)/16.0*I.digital_gain/1024; int f;
   for(f=0;f<400;f++){ /* sensor change seen from the third frame on; digital at once */
     y=scene*pipe[0]*gg; if(y>255)y=255;
     u32 mean=y*256,error=abs((int)mean-(int)ISP_AE_TARGET);
     int l0=L.cur.val,g0=G.cur.val,d0=I.digital_gain;
     if(I.gains_pending)isp_ae_set_gains(&I); if(I.skip)I.skip--; else {I.on_target=!I.changed&&error<=(I.on_target?6:3)*256;I.changed=false;if(!I.on_target)isp_ae_step(&I,mean,ae,ag);}
     if(l0!=L.cur.val||g0!=G.cur.val||d0!=(int)I.digital_gain)last=f;
     pipe[0]=pipe[1];pipe[1]=EXPO;gg=isp_sensor_gain(G.cur.val)/16.0*I.digital_gain/1024;
   }
   n++;cn++;
   double e=y/70; bool atmax=(!ae||L.cur.val==824)&&(!ag||(G.cur.val==63&&I.digital_gain==2048)); bool atmin=(!ae||L.cur.val==1)&&(!ag||(G.cur.val==0&&I.digital_gain==1024));
   if(last>worst)worst=last; if(last>300){cb++;if(cb<6)printf("NEVER SETTLES ae=%d ag=%d mains=%d scene=%.4f start=%d gain=%d: lines=%d g=%d d=%d y=%.1f\n",ae,ag,m,scene,st,mg,L.cur.val,G.cur.val,I.digital_gain,y);}
   else if((e<0.9&&!atmax)||(e>1.1&&!atmin)){cw++; if(e<.9&&1/e>worsterr)worsterr=1/e; if(cw<8)printf("WRONG ae=%d ag=%d mains=%d scene=%.4f start=%d gain=%d: lines=%d g=%d d=%d y=%.1f\n",ae,ag,m,scene,st,mg,L.cur.val,G.cur.val,I.digital_gain,y);}
   if(last>cn*0+lim&&last<=300)lim=last;
  }
  printf("ae=%d ag=%d: %d cases, never settle %d, settled on the wrong brightness %d, longest settling %d frames\n",ae,ag,cn,cb,cw,lim);
 }
 printf("worst underexposure %.1fx\n",worsterr); return 0;}
