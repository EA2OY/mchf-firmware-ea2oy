#include <stdio.h>
#include <math.h>
#include "iq96.h"
#define PI 3.14159265358979
/* measure amplitude of a complex-ish real tone through decim / interp */
static double tone_decim(double f){ Iq96Decim d; Iq96_DecimInit(&d); float in[64],out[32]; double ph=0, e=0; int n=0;
  for(int b=0;b<200;b++){ for(int i=0;i<64;i++){in[i]=(float)cos(ph); ph+=2*PI*f/96000;} Iq96_Decimate(&d,in,out);
    if(b>20) for(int i=0;i<32;i++){e+=out[i]*out[i];n++;} } return sqrt(2*e/n); }
/* interp: input tone at 48k, measure output energy at the tone vs image (48k - f) via correlation */
static void tone_interp(double f,double*sig,double*img){ Iq96Interp s; Iq96_InterpInit(&s); float in[32],out[64]; double ph=0; double sr=0,si=0,ir=0,ii=0; int n=0; long t=0;
  for(int b=0;b<400;b++){ for(int i=0;i<32;i++){in[i]=(float)cos(ph); ph+=2*PI*f/48000;} Iq96_Interpolate(&s,in,out);
   if(b>20) for(int i=0;i<64;i++){ double a=2*PI*f*t/96000, c=2*PI*(48000-f)*t/96000; sr+=out[i]*cos(a); si+=out[i]*sin(a); ir+=out[i]*cos(c); ii+=out[i]*sin(c); n++; t++;} else t+=64; }
  *sig=2*sqrt(sr*sr+si*si)/n; *img=2*sqrt(ir*ir+ii*ii)/n; }
int main(void){ int fail=0;
  double fr[]={1000,6000,12000,18000,20000};
  for(int i=0;i<5;i++){ double a=tone_decim(fr[i]); printf("decim pass %5.0f Hz: %.4f dB\n",fr[i],20*log10(a)); if(fabs(20*log10(a))>0.05) fail++; }
  double fs_[]={28000,30000,36000,42000,47000};
  for(int i=0;i<5;i++){ double a=tone_decim(fs_[i]); printf("decim stop %5.0f Hz: %.1f dB\n",fs_[i],20*log10(a)); if(20*log10(a)>-70) fail++; }
  double fi[]={1000,6000,9000,12000,18000};
  for(int i=0;i<5;i++){ double s,m; tone_interp(fi[i],&s,&m); printf("interp %5.0f Hz: gain %.4f dB image(%5.0f) %.1f dBc\n",fi[i],20*log10(s),48000-fi[i],20*log10(m/s)); if(fabs(20*log10(s))>0.05||20*log10(m/s)>-70) fail++; }
  printf("fails=%d\n",fail); return fail; }
