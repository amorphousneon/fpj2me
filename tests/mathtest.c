#define FPMATH_PC 1
#include "../src/fpmath.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static double md=0; static const char*mn="";
static void cmp(const char*n,double a,double b){ if(a!=a&&b!=b)return; if(a==b)return; double d=fabs(a-b)/(fabs(b)>1e-300?fabs(b):1); if(d>md){md=d;mn=n;} if(d>1e-13) printf("BAD %s got %.17g want %.17g\n",n,a,b);}
int main(){
 srand(1);
 for(int i=0;i<200000;i++){
  double x=(rand()/(double)RAND_MAX-0.5)*2*pow(10,(rand()%9)-3);
  double y=(rand()/(double)RAND_MAX-0.5)*20;
  cmp("sin",fp_sin(x),sin(x)); cmp("cos",fp_cos(x),cos(x)); if(fabs(cos(x))>1e-3)cmp("tan",fp_tan(x),tan(x));
  cmp("atan",fp_atan(x),atan(x)); cmp("atan2",fp_atan2(y,x),atan2(y,x));
  if(fabs(x)<=1){cmp("asin",fp_asin(x),asin(x));cmp("acos",fp_acos(x),acos(x));}
  if(fabs(x)<700)cmp("exp",fp_exp(x),exp(x));
  cmp("log",fp_log(fabs(x)+1e-300),log(fabs(x)+1e-300));
  cmp("sqrt",fp_sqrt(fabs(x)),sqrt(fabs(x)));
  cmp("floor",fp_floor(x),floor(x)); cmp("ceil",fp_ceil(x),ceil(x));
  if(y!=0)cmp("fmod",fp_fmod(x,y),fmod(x,y));
  cmp("pow",fp_pow(fabs(x)+0.01,y/4),pow(fabs(x)+0.01,y/4));
  char b[64]; snprintf(b,64,"%.17g",x); cmp("strtod",fp_strtod(b,NULL),strtod(b,NULL));
 }
 printf("pow(2,10)=%g pow(-2,3)=%g\n",fp_pow(2,10),fp_pow(-2,3));
 /* digits: shortest round trip + compare with %.17g derived */
 int bad=0;
 for(int i=0;i<200000;i++){
  uint64_t u=((uint64_t)rand()<<42)^((uint64_t)rand()<<21)^rand(); double v; memcpy(&v,&u,8);
  if(v!=v||isinf(v)||v==0)continue;
  char d[32]; int e; int n=fp_digits(v,0,0,d,&e);
  char b[64]; snprintf(b,64,"%s%c.%se%d",v<0?"-":"",d[0],d+1,e); if(!d[1]) snprintf(b,64,"%s%ce%d",v<0?"-":"",d[0],e);
  if(strtod(b,NULL)!=v){bad++; if(bad<5)printf("RT FAIL %s %.17g\n",b,v);}
  /* shortest: one fewer digit must not round trip (when n>1) */
  float fv=(float)v; if(fv!=0&&!isinf(fv)){ n=fp_digits(fv,1,0,d,&e); snprintf(b,64,"%c.%se%d",d[0],d[1]?d+1:"0",e); if(strtof(b,NULL)!=fabsf(fv)&&strtof(b,NULL)!=fv){bad++; if(bad<5)printf("RTF FAIL %s %.9g\n",b,fv);} }
 }
 char d[32]; int e; fp_digits(4.9e-324,0,0,d,&e); printf("minval: %s e%d ",d,e); fp_digits(4.9e-324,0,2,d,&e); printf("2dig: %s e%d\n",d,e);
 fp_digits(0.1,0,0,d,&e); printf("0.1: %s e%d\n",d,e);
 fp_digits(1e23,0,0,d,&e); printf("1e23: %s e%d\n",d,e);
 fp_digits(100.0,0,0,d,&e); printf("100: %s e%d\n",d,e);
 fp_digits(9.999999,0,3,d,&e); printf("9.999999 3dig: %s e%d\n",d,e);
 printf("max rel err %.3g (%s), digit fails %d\n",md,mn,bad);
}
