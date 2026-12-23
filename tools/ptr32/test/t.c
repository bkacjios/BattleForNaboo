#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#define P32 __ptr32
typedef struct N { struct N *P32 next; int v; int (*P32 fn)(struct N*, int); const char *P32 name; void *P32 tab[2]; } N;
_Static_assert(sizeof(N)==24,"layout");
#define G(a,T) (*(T P32*)(a))
int add(N*n,int k){ return n->v+k; }
static char image[64];
int extra(void*,void*);
int tables(int); int numbers(void);
int main(void){
  char*a=mmap((void*)0x140000000,1<<20,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON|MAP_FIXED_NOREPLACE,-1,0);
  N*x=(N*)a,*y=x+1; x->next=y; y->next=NULL; x->v=1; y->v=2; x->fn=y->fn=add; x->name="first"; y->name="second"; x->tab[1]=y;
  G(image+8,N*)=x; int s=0; for(N*i=G(image+8,N*);i;i=i->next) s+=i->fn(i,10);
  N*z=x->tab[1]; x->next++; printf("%d %s %s %d %d %p\n",s,x->next[-1].name,z->name,z==y,!y->next,(void*)x->next);
  printf("extra %d\n",extra(a+4096,a+8192)); printf("tables %d\n",tables(0)); printf("numbers %d\n",numbers()); return s!=23; }
