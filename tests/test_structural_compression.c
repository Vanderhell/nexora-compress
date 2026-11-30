#include "structural_compression.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint8_t label,arity; int left,right; } ref_node;
int ref_build(const sc_token*,size_t,ref_node*,int*);
int ref_expand(const ref_node*,int,sc_token*);
static int failures;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);failures++;return;}}while(0)
static void test_basic(void){sc_config cfg={128,64,128};size_t bytes,al,w,need;void*arena;sc_ctx c;sc_token in[23],out[24];uint8_t enc[300],sentinel[300];sc_metrics m;sc_status s;unsigned k,pos=0;for(k=0;k<6;k++){in[pos++]=(sc_token){3,0};in[pos++]=(sc_token){4,0};in[pos++]=(sc_token){9,2};if(k)in[pos++]=(sc_token){7,2};}CHECK(pos==23);CHECK(sc_memory_requirements(cfg,&bytes,&al)==SC_OK);arena=malloc(bytes);CHECK(arena!=0);CHECK(sc_init(&c,arena,bytes,cfg)==SC_OK);CHECK(sc_measure(&c,in,23,&need,&m)==SC_OK);CHECK(m.mode==SC_MODE_DAG);memset(enc,0xA5,sizeof enc);memcpy(sentinel,enc,sizeof enc);s=sc_encode(&c,in,23,enc,need-1,&w,&m);CHECK(s==SC_ERR_OUTPUT);CHECK(!memcmp(enc,sentinel,sizeof enc));CHECK(sc_encode(&c,in,23,enc,sizeof enc,&w,&m)==SC_OK);CHECK(w==need);memset(out,0x5A,sizeof out);CHECK(sc_decode(&c,enc,w,out,22,&need)==SC_ERR_OUTPUT);{unsigned i;for(i=0;i<sizeof out;i++)CHECK(((unsigned char*)out)[i]==0x5A);}CHECK(sc_decode(&c,enc,w,out,24,&need)==SC_OK);CHECK(need==23&&!memcmp(in,out,23*sizeof(sc_token)));enc[w-1]^=1;memset(out,0x5A,sizeof out);s=sc_decode(&c,enc,w,out,24,&need);CHECK(s==SC_ERR_FORMAT);{unsigned i;for(i=0;i<sizeof out;i++)CHECK(((unsigned char*)out)[i]==0x5A);}free(arena);}
static void test_invalid(void){sc_config cfg={32,16,32};size_t b,a,w;void*ar;sc_ctx c;sc_token bad1[]={{1,1}},bad2[]={{1,0},{2,0}},bad3[]={{1,0},{2,3}};uint8_t out[100];CHECK(sc_memory_requirements(cfg,&b,&a)==SC_OK);ar=malloc(b);CHECK(ar);CHECK(sc_init(&c,ar,b,cfg)==SC_OK);CHECK(sc_encode(&c,bad1,1,out,sizeof out,&w,0)==SC_ERR_TREE);CHECK(sc_encode(&c,bad2,2,out,sizeof out,&w,0)==SC_ERR_TREE);CHECK(sc_encode(&c,bad3,2,out,sizeof out,&w,0)==SC_ERR_TREE);free(ar);}
static void test_overflow_fallback(void){sc_config cfg={16,16,1};size_t b,a,w,need;void*ar;sc_ctx c;sc_token t[]={{1,0},{2,0},{3,2},{4,0},{5,2}},out[8];uint8_t enc[64];sc_metrics m;CHECK(sc_memory_requirements(cfg,&b,&a)==SC_OK);ar=malloc(b);CHECK(ar);CHECK(sc_init(&c,ar,b,cfg)==SC_OK);CHECK(sc_measure(&c,t,5,&need,&m)==SC_OK);CHECK(m.mode==SC_MODE_RAW);CHECK(sc_encode(&c,t,5,enc,sizeof enc,&w,&m)==SC_OK);CHECK(sc_decode(&c,enc,w,out,8,&need)==SC_OK);CHECK(need==5&&!memcmp(t,out,sizeof t));free(ar);}
static void test_tie_and_reset(void){sc_config cfg={32,32,32};size_t b,a,w,need;void*ar;sc_ctx c;sc_token t[19],out[24];uint8_t x[128],y[128];sc_metrics m;sc_stats stats;unsigned i,p=0;CHECK(sc_memory_requirements(cfg,&b,&a)==SC_OK);ar=malloc(b);CHECK(ar);CHECK(sc_init(&c,ar,b,cfg)==SC_OK);for(i=0;i<5;i++){t[p++]=(sc_token){1,0};t[p++]=(sc_token){2,0};t[p++]=(sc_token){3,2};if(i)t[p++]=(sc_token){4,2};}CHECK(p==19);CHECK(sc_measure(&c,t,19,&need,&m)==SC_OK);CHECK(m.mode==SC_MODE_RAW);CHECK(need==SC_HEADER_SIZE+2*19);CHECK(sc_encode(&c,t,19,x,sizeof x,&w,&m)==SC_OK);sc_reset(&c);CHECK(sc_encode(&c,t,19,y,sizeof y,&w,&m)==SC_OK);CHECK(!memcmp(x,y,w));CHECK(sc_decode(&c,y,w,out,24,&need)==SC_OK);CHECK(need==19&&!memcmp(t,out,19*sizeof(sc_token)));CHECK(sc_get_stats(&c,&stats)==SC_OK);CHECK(stats.completed_encodes==2&&stats.completed_decodes==1&&stats.raw_fallbacks==2);free(ar);}
static uint32_t test_crc(const uint8_t*p,size_t n){uint32_t c=0xffffffffu;size_t i;unsigned k;for(i=0;i<12;i++){c^=p[i];for(k=0;k<8;k++)c=(c>>1)^(0xedb88320u&((uint32_t)0-(c&1u)));}for(i=16;i<n;i++){c^=p[i];for(k=0;k<8;k++)c=(c>>1)^(0xedb88320u&((uint32_t)0-(c&1u)));}return c^0xffffffffu;}
static void make_test_frame(uint8_t*p,uint16_t count,const uint8_t*payload,size_t plen){size_t n=16+plen;p[0]='S';p[1]='C';p[2]='0';p[3]='8';p[4]=1;p[5]=1;p[6]=(uint8_t)count;p[7]=(uint8_t)(count>>8);p[8]=(uint8_t)plen;p[9]=(uint8_t)(plen>>8);p[10]=(uint8_t)(plen>>16);p[11]=(uint8_t)(plen>>24);memset(p+12,0,4);memcpy(p+16,payload,plen);{uint32_t c=test_crc(p,n);p[12]=(uint8_t)c;p[13]=(uint8_t)(c>>8);p[14]=(uint8_t)(c>>16);p[15]=(uint8_t)(c>>24);}}
static void test_noncanonical(void){sc_config cfg={32,32,16};size_t b,a,w;void*ar;sc_ctx c;uint8_t framebuf[64];sc_token out[24];uint8_t payload[48];unsigned i,p=0;CHECK(sc_memory_requirements(cfg,&b,&a)==SC_OK);ar=malloc(b);CHECK(ar);CHECK(sc_init(&c,ar,b,cfg)==SC_OK);/* Same repeated tree as the valid fixture, with the first two canonical IDs swapped. */payload[p++]=8;payload[p++]=0;payload[p++]=7;payload[p++]=0;payload[p++]=2;payload[p++]=0;payload[p++]=1;payload[p++]=0;payload[p++]=1;payload[p++]=0;payload[p++]=3;payload[p++]=2;payload[p++]=1;payload[p++]=0;payload[p++]=4;payload[p++]=2;payload[p++]=2;payload[p++]=0;payload[p++]=2;payload[p++]=0;payload[p++]=5;payload[p++]=2;payload[p++]=3;payload[p++]=0;payload[p++]=2;payload[p++]=0;payload[p++]=6;payload[p++]=2;payload[p++]=4;payload[p++]=0;payload[p++]=2;payload[p++]=0;payload[p++]=7;payload[p++]=2;payload[p++]=5;payload[p++]=0;payload[p++]=2;payload[p++]=0;payload[p++]=8;payload[p++]=2;payload[p++]=6;payload[p++]=0;payload[p++]=2;payload[p++]=0;make_test_frame(framebuf,23,payload,p);memset(out,0x5A,sizeof out);CHECK(sc_decode(&c,framebuf,16+p,out,24,&w)==SC_ERR_FORMAT);for(i=0;i<sizeof out;i++)CHECK(((uint8_t*)out)[i]==0x5A);free(ar);}
static void test_exhaustive(void){sc_config cfg={8,8,8};size_t z,a,w,required;void*arena;sc_ctx c;sc_token t[8],expanded[8],decoded[8];ref_node nodes[64];uint8_t enc[32];unsigned len,code,valid=0;CHECK(sc_memory_requirements(cfg,&z,&a)==SC_OK);arena=malloc(z);CHECK(arena);CHECK(sc_init(&c,arena,z,cfg)==SC_OK);for(len=1;len<=5;len++){unsigned limit=1;unsigned j;for(j=0;j<len;j++)limit*=6;for(code=0;code<limit;code++){unsigned v=code,i;int root,u;sc_metrics m;for(i=0;i<len;i++){unsigned x=v%6;v/=6;t[i].label=(uint8_t)(x/3);t[i].arity=(uint8_t)(x%3);}u=ref_build(t,len,nodes,&root);if(!u)continue;valid++;CHECK(ref_expand(nodes,root,expanded)==(int)len);CHECK(!memcmp(t,expanded,len*sizeof(sc_token)));CHECK(sc_measure(&c,t,len,&required,&m)==SC_OK);{size_t dp=4;for(i=0;i<(unsigned)u;i++)dp+=2+2*nodes[i].arity;CHECK(m.unique_nodes==(unsigned)u);CHECK(m.mode==(dp<2*len?SC_MODE_DAG:SC_MODE_RAW));CHECK(required==SC_HEADER_SIZE+(dp<2*len?dp:2*len));}CHECK(sc_encode(&c,t,len,enc,sizeof enc,&w,&m)==SC_OK);CHECK(sc_decode(&c,enc,w,decoded,8,&required)==SC_OK);CHECK(required==len&&!memcmp(t,decoded,len*sizeof(sc_token)));}}free(arena);printf("exhaustive token strings: valid=%u (lengths 1..5, labels 0..1) PASS\n",valid);}
static void test_arena_and_boundaries(void){
    sc_config cfg={4,3,4},bad={0,1,1};size_t z,a,w,need;void*raw;uint8_t*arena;sc_ctx c;
    sc_token chain[257],out[257];uint8_t encoded[SC_HEADER_SIZE+514];sc_metrics m;unsigned i;
    CHECK(sc_memory_requirements(cfg,&z,&a)==SC_OK);CHECK(sc_memory_requirements(bad,&need,&a)==SC_ERR_CONFIG);
    raw=malloc(z+1);CHECK(raw);arena=(uint8_t*)raw;while((uintptr_t)arena%a)++arena;
    CHECK(sc_init(&c,arena,z-1,cfg)==SC_ERR_ARENA);CHECK(sc_init(&c,arena,z,cfg)==SC_OK);
    for(i=0;i<257;i++)chain[i]=(sc_token){(uint8_t)i,i?1:0};
    memset(encoded,0,sizeof encoded);CHECK(sc_measure(&c,chain,4,&need,&m)==SC_ERR_TREE);
    CHECK(sc_encode(&c,chain,257,encoded,sizeof encoded,&w,NULL)==SC_ERR_TREE);
    for(i=0;i<257;i++)CHECK(encoded[i]==0);
    CHECK(sc_measure(&c,chain,3,&need,&m)==SC_OK);
    CHECK(sc_decode(&c,encoded,0,out,257,&w)==SC_ERR_FORMAT);
    CHECK(sc_encode(&c,chain,1,encoded,sizeof encoded,&w,NULL)==SC_OK);
    CHECK(sc_decode(&c,encoded,w,out,257,&need)==SC_OK&&need==1);
    free(raw);
}
static void test_dag_reference_corruption(void){
    sc_config cfg={32,32,16};size_t z,a,w;void*arena;sc_ctx c;uint8_t framebuf[64],payload[32];
    sc_token out[32];unsigned i;const uint8_t valid[]={5,0,4,0,1,0,2,2,0,0,0,0,2,2,1,0,1,0,2,2,2,0,2,0,2,2,3,0,3,0};
    CHECK(sc_memory_requirements(cfg,&z,&a)==SC_OK);arena=malloc(z);CHECK(arena);CHECK(sc_init(&c,arena,z,cfg)==SC_OK);
    for(i=0;i<6;i++){
        size_t plen=sizeof valid;memcpy(payload,valid,plen);
        if(i==0)payload[26]=4;                    /* self/future reference */
        if(i==1)payload[26]=5;                    /* out-of-range child */
        if(i==2){payload[0]=6;payload[30]=9;payload[31]=0;plen=32;} /* unused definition */
        if(i==3){payload[0]=6;payload[30]=1;payload[31]=0;plen=32;} /* duplicate leaf */
        if(i==4)payload[2]=3;                      /* wrong root */
        if(i==5)payload[25]=3;                     /* invalid arity */
        make_test_frame(framebuf,31,payload,plen);memset(out,0x6B,sizeof out);
        CHECK(sc_decode(&c,framebuf,16+plen,out,32,&w)==SC_ERR_FORMAT);
        for(unsigned j=0;j<sizeof out;j++)CHECK(((uint8_t*)out)[j]==0x6B);
    }
    memcpy(payload,valid,sizeof valid);make_test_frame(framebuf,31,payload,sizeof valid);
    {sc_status s=sc_decode(&c,framebuf,16+sizeof valid,out,32,&w);if(s!=SC_OK||w!=31)fprintf(stderr,"valid DAG fixture status=%d written=%lu\n",(int)s,(unsigned long)w);CHECK(s==SC_OK&&w==31);}
    free(arena);
}
static uint32_t boundary_rng=0x008C008u;
static uint8_t boundary_label(void){boundary_rng^=boundary_rng<<13;boundary_rng^=boundary_rng>>17;boundary_rng^=boundary_rng<<5;return (uint8_t)boundary_rng;}
static void emit_perfect(sc_token*t,size_t*pos,unsigned depth){if(depth==0){t[(*pos)++]=(sc_token){boundary_label(),0};return;}emit_perfect(t,pos,depth-1);emit_perfect(t,pos,depth-1);t[(*pos)++]=(sc_token){boundary_label(),2};}
static void test_maximum_tokens(void){
    const uint32_t n=65535u;const size_t frame_cap=SC_HEADER_SIZE+2u*65535u;sc_config cfg={65535u,256u,8192u};
    size_t arena_size,alignment,need,written,out_count,pos=0;void*arena;sc_ctx c;sc_token*in,*out;uint8_t*framed;sc_metrics m;sc_status status;
    CHECK(sc_memory_requirements(cfg,&arena_size,&alignment)==SC_OK);CHECK(alignment>=_Alignof(max_align_t));
    arena=malloc(arena_size);in=(sc_token*)malloc((size_t)n*sizeof(*in));out=(sc_token*)malloc((size_t)n*sizeof(*out));framed=(uint8_t*)malloc(frame_cap+32u);
    CHECK(arena&&in&&out&&framed);CHECK(sc_init(&c,arena,arena_size,cfg)==SC_OK);
    emit_perfect(in,&pos,15);CHECK(pos==n);
    CHECK(sc_measure(&c,in,n,&need,&m)==SC_OK);CHECK(m.mode==SC_MODE_RAW);CHECK(need==frame_cap);CHECK(m.unique_nodes==cfg.max_unique_nodes);
    memset(framed,0xA5,frame_cap+32u);status=sc_encode(&c,in,n,framed+16u,need-1u,&written,&m);CHECK(status==SC_ERR_OUTPUT);
    for(size_t i=0;i<frame_cap+32u;i++)CHECK(framed[i]==0xA5);
    CHECK(sc_encode(&c,in,n,framed+16u,frame_cap,&written,&m)==SC_OK);CHECK(written==frame_cap&&m.mode==SC_MODE_RAW);
    for(size_t i=0;i<16u;i++)CHECK(framed[i]==0xA5&&framed[16u+frame_cap+i]==0xA5);
    CHECK(sc_decode(&c,framed+16u,written,out,n,&out_count)==SC_OK);CHECK(out_count==n);CHECK(memcmp(in,out,(size_t)n*sizeof(*in))==0);
    {sc_token leaf={77,0},restored={0,0};uint8_t frame[SC_HEADER_SIZE+2u];size_t size=0,count=0;CHECK(sc_encode(&c,&leaf,1,frame,sizeof frame,&size,NULL)==SC_OK);CHECK(sc_decode(&c,frame,size,&restored,1,&count)==SC_OK);CHECK(count==1&&restored.label==leaf.label&&restored.arity==leaf.arity);}
    free(framed);free(out);free(in);free(arena);
    puts("maximum token count 65535, U-cap RAW fallback, canaries and post-boundary recovery PASS");
}
int main(void){test_basic();test_invalid();test_overflow_fallback();test_tie_and_reset();test_noncanonical();test_arena_and_boundaries();test_dag_reference_corruption();test_maximum_tokens();test_exhaustive();if(failures)return 1;puts("basic codec tests PASS");return 0;}
