#define main main0
#include "sim.c"
#undef main
int main(void){struct v4l2_ctrl L={{824},824},G={{40},63},M={{2},2};struct gm_isp210 I={&L,&G,&M,24840,1024,0};I.changed=1;
 double l1=824,l2=824,g=isp_sensor_gain(40)/16.0,d=1,scene=.009,worst=0,prev=0;int fl=0,tr=0;double y1=0,y2=0;
 for(int f=0;f<6000;f++){scene*=f<3000?1.003:1/1.003; double y=scene*l2*g*d;if(y>255)y=255;
  if(f>50&&y1>0){double e=fabs(log(y1/sqrt(y*y2)));if(e>worst)worst=e;if(e>log(1.15))fl++;}
  y2=y1;y1=y;u32 mean=y*256,error=abs((int)mean-(int)ISP_AE_TARGET);int l0=L.cur.val;
#ifdef NEW
  if(I.gains_pending)isp_ae_set_gains(&I);
#endif
  if(I.skip)I.skip--;else{I.on_target=!I.changed&&error<=(I.on_target?6:3)*256;I.changed=false;if(!I.on_target)isp_ae_step(&I,mean,1,1);}
  tr+=l0!=L.cur.val; l2=l1;l1=L.cur.val;g=isp_sensor_gain(G.cur.val)/16.0;d=I.digital_gain/1024.0;}
 printf("exposure changes %d, one-frame flashes over 15%%: %d, worst %.0f%%\n",tr,fl,(exp(worst)-1)*100);return 0;}
