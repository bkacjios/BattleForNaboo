typedef struct B{int a[20];}B; typedef struct H{B*__ptr32 p; void*__ptr32 q; void(*__ptr32 cb)(int);}H;
B gb; static void hit(int k){gb.a[0]+=k;}
int extra(H*h,B*b){ b->a[3]=7; h->p=b; B c=*h->p; c.a[4]=9; *h->p=c; h->q=0; h->cb=hit; h->cb(5); void*z=h->q; h->p->a[4]++; return z==0&&h->p->a[3]==7&&h->p->a[4]==10&&gb.a[0]==5&&(h->q?0:1)&&!(void*)h->q; }
