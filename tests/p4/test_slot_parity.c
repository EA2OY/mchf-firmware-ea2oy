/* slot parity: every protocol, consecutive slots, exact slot number vs. value rebuilt from whole seconds */
#include <stdio.h>
#include "ftx.h"
#include "timesync_util.h"
int main(void){ const struct{ftx_proto_t p; tsu_proto_t t;const char*n;} v[3]={{FTX_FT8,TSU_PROTO_FT8,"FT8"},{FTX_FT4,TSU_PROTO_FT4,"FT4"},{FTX_FT2,TSU_PROTO_FT2,"FT2"}};
 int f=0; for(int i=0;i<3;i++){ uint64_t L=Tsu_SlotLengthMs(v[i].t), s0=1797984000000ULL/L; int bad=0,old=0; uint32_t d=i==0?15:i==1?7:3;
 for(uint64_t s=s0;s<s0+200000;s++){ uint32_t u=(uint32_t)(s*L/1000); if(Ftx_SlotParity(v[i].p,u)!=(s&1))bad++; if(((u/d)&1)!=(s&1))old++; }
 printf("%s: 200000 slots, wrong now %d, wrong before %d\n",v[i].n,bad,old); f+=bad; } return f!=0; }
