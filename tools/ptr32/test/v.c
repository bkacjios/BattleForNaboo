typedef struct{int n;const char*__ptr32 s[2];int(*__ptr32 f)(int);}Q; static int tw(int i){return 2*i;} static int arr[4]={0,1,2,3};
static const Q q[]={{1,{"abc","de"},tw},{2,{0,"x"},0}}; static int*__ptr32 pi=&arr[2];
int tables(int i){return q[i].f(q[i].s[1][1])==2*'e'&&!q[1].f&&!q[1].s[0]&&*pi==2&&(unsigned long)q[0].s[0]>>32==1;}
