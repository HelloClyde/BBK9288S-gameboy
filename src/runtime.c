#include <stddef.h>
#ifdef GB_ENABLE_ALIGNED_RUNTIME
#include <stdint.h>
typedef uint32_t gb_runtime_word __attribute__((__may_alias__));
#endif
void *memcpy(void *d,const void *s,size_t n){
    unsigned char *a=d;
    const unsigned char *b=s;
#ifdef GB_ENABLE_ALIGNED_RUNTIME
    if(n>=4&&!(((uintptr_t)a|(uintptr_t)b)&3)){
        gb_runtime_word *out=d;
        const gb_runtime_word *in=s;
        for(size_t words=n/4;words;words--)*out++=*in++;
        a=(unsigned char *)out;
        b=(const unsigned char *)in;
        n&=3;
    }
#endif
    while(n--)*a++=*b++;
    return d;
}
void *memset(void *d,int c,size_t n){
    unsigned char *a=d;
#ifdef GB_ENABLE_ALIGNED_RUNTIME
    if(n>=4&&!((uintptr_t)a&3)){
        gb_runtime_word *out=d;
        uint32_t value=(uint32_t)(unsigned char)c*0x01010101u;
        for(size_t words=n/4;words;words--)*out++=value;
        a=(unsigned char *)out;
        n&=3;
    }
#endif
    while(n--)*a++=(unsigned char)c;
    return d;
}
int memcmp(const void *a,const void *b,size_t n){
    const unsigned char *x=a,*y=b;
#ifdef GB_ENABLE_ALIGNED_RUNTIME
    if(n>=4&&!(((uintptr_t)x|(uintptr_t)y)&3)){
        const gb_runtime_word *left=a,*right=b;
        while(n>=4&&*left==*right){left++;right++;n-=4;}
        x=(const unsigned char *)left;
        y=(const unsigned char *)right;
    }
#endif
    while(n--){if(*x!=*y)return *x-*y;x++;y++;}
    return 0;
}
static unsigned divide(unsigned n,unsigned d,unsigned *rem){unsigned bit=1,q=0;if(!d){if(rem)*rem=n;return 0;}while(d<n&&!(d&0x80000000u)){d<<=1;bit<<=1;}while(bit){if(n>=d){n-=d;q|=bit;}d>>=1;bit>>=1;}if(rem)*rem=n;return q;}
unsigned __udivsi3(unsigned n,unsigned d){return divide(n,d,0);}
unsigned __umodsi3(unsigned n,unsigned d){unsigned r;divide(n,d,&r);return r;}
int __divsi3(int n,int d){unsigned q=divide(n<0?0u-(unsigned)n:(unsigned)n,d<0?0u-(unsigned)d:(unsigned)d,0);return (n<0)^(d<0)?(int)(0u-q):(int)q;}
int __modsi3(int n,int d){unsigned r;divide(n<0?0u-(unsigned)n:(unsigned)n,d<0?0u-(unsigned)d:(unsigned)d,&r);return n<0?(int)(0u-r):(int)r;}
