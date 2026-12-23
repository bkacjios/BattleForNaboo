// Addresses in plain 32-bit numbers, constants as handles, parameters that lost their high half.
typedef unsigned u32; typedef struct K{int v; void*__ptr32 h;}K; static K k={7,(void*)-1};
__attribute__((noinline)) static int get(K*p){return p->v;} static int(*volatile fn)(u32)=(int(*)(u32))get;
static int five[5]={1,2,3,4,5}; __attribute__((noinline)) static int at(int*p,u32 i){return p[i]+*(p+i);}
int numbers(void){ if(at(five+2,(u32)-1)!=4) return 0; u32 n=(u32)(unsigned long)&k; int s=(int)n; u32 z=0; void*__ptr32 h=(void*)-1;
 return ((K*)(unsigned long)n)->v==7&&((K*)(long)s)->v==7&&*(int*)(unsigned long)(n+0)==7&&!(void*)(unsigned long)z&&k.h==(void*)-1&&h==(void*)-1&&(int)(long)(void*)h==-1&&fn(n)==7;}
