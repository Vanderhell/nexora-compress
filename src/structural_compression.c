#include "structural_compression.h"
#include <limits.h>
#include <string.h>

#define SC_MAGIC 0x53433038u
typedef struct { uint16_t child[2], count; uint16_t depth; uint8_t label, arity; uint16_t next; } node;
typedef struct { uint16_t id; uint8_t state; } frame;
typedef struct { uint16_t id,count,depth; } slot;
static size_t align_up(size_t n, size_t a) { size_t r=n%a; return r ? n+(a-r) : n; }
static int add_size(size_t *v,size_t n) { if (*v>SIZE_MAX-n) return 0; *v+=n; return 1; }
static int mul_size(size_t a,size_t b,size_t *o) { if (a && b>SIZE_MAX/a) return 0; *o=a*b; return 1; }
static size_t hash_slots(uint16_t unique);
static uint16_t rd16(const uint8_t*p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t rd32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void wr16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void wr32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint32_t crc_step(uint32_t c,uint8_t b){unsigned k;c^=b;for(k=0;k<8;k++)c=(c>>1)^(0xEDB88320u&((uint32_t)0-(c&1u)));return c;}
static uint32_t crc_frame(const uint8_t*p,size_t n){uint32_t c=0xffffffffu;size_t i;for(i=0;i<12;i++)c=crc_step(c,p[i]);for(i=16;i<n;i++)c=crc_step(c,p[i]);return c^0xffffffffu;}
static int cfg_ok(sc_config c){return c.max_tokens>=1&&c.max_tokens<=65535&&c.max_depth>=1&&c.max_depth<=256&&c.max_unique_nodes>=1&&c.max_unique_nodes<=8192;}
sc_status sc_memory_requirements(sc_config c,size_t*b,size_t*a){size_t n=0,x;if(!b||!a)return SC_ERR_ARGUMENT;if(!cfg_ok(c))return SC_ERR_CONFIG;*a=_Alignof(max_align_t);n=align_up(n,_Alignof(node));if(!mul_size(c.max_unique_nodes,sizeof(node),&x)||!add_size(&n,x))return SC_ERR_OVERFLOW;n=align_up(n,_Alignof(slot));if(!mul_size(c.max_tokens,sizeof(slot),&x)||!add_size(&n,x))return SC_ERR_OVERFLOW;n=align_up(n,_Alignof(sc_token));if(!mul_size(c.max_tokens,sizeof(sc_token),&x)||!add_size(&n,x))return SC_ERR_OVERFLOW;n=align_up(n,_Alignof(frame));if(!mul_size(c.max_tokens,sizeof(frame),&x)||!add_size(&n,x))return SC_ERR_OVERFLOW;if(!mul_size(hash_slots(c.max_unique_nodes),sizeof(uint16_t),&x)||!add_size(&n,x))return SC_ERR_OVERFLOW;*b=n;return SC_OK;}
sc_status sc_init(sc_ctx*c,void*arena,size_t size,sc_config cfg){size_t need,off=0,al;if(!c||!arena)return SC_ERR_ARGUMENT;if(!cfg_ok(cfg))return SC_ERR_CONFIG;if(((uintptr_t)arena%_Alignof(max_align_t))!=0)return SC_ERR_ARENA;if(sc_memory_requirements(cfg,&need,&al)!=SC_OK)return SC_ERR_OVERFLOW;if(size<need)return SC_ERR_ARENA;memset(c,0,sizeof(*c));c->config=cfg;c->_arena_size=size;off=align_up(off,_Alignof(node));c->_nodes=(uint8_t*)arena+off;off+=cfg.max_unique_nodes*sizeof(node);off=align_up(off,_Alignof(slot));c->_token_stack=(uint8_t*)arena+off;off+=cfg.max_tokens*sizeof(slot);off=align_up(off,_Alignof(sc_token));c->_stage=(uint8_t*)arena+off;off+=cfg.max_tokens*sizeof(sc_token);off=align_up(off,_Alignof(frame));c->_frames=(uint8_t*)arena+off;off+=cfg.max_tokens*sizeof(frame);c->_marks=(uint8_t*)arena+off;memset(c->_marks,0xff,hash_slots(cfg.max_unique_nodes)*sizeof(uint16_t));c->_magic=SC_MAGIC;c->_stats.arena_high_water=need;return SC_OK;}
void sc_reset(sc_ctx*c){if(c&&c->_magic==SC_MAGIC){memset(c->_token_stack,0,c->config.max_tokens*sizeof(slot));memset(c->_stage,0,c->config.max_tokens*sizeof(sc_token));memset(c->_frames,0,c->config.max_tokens*sizeof(frame));memset(c->_marks,0xff,hash_slots(c->config.max_unique_nodes)*sizeof(uint16_t));}}
sc_status sc_get_stats(const sc_ctx*c,sc_stats*s){if(!c||!s||c->_magic!=SC_MAGIC)return SC_ERR_ARGUMENT;*s=c->_stats;return SC_OK;}
static int keyeq(const node*a,uint8_t l,uint8_t ar,uint16_t x,uint16_t y){return a->label==l&&a->arity==ar&&(ar==0||a->child[0]==x)&&(ar<2||a->child[1]==y);}
static uint32_t keyhash(uint8_t l,uint8_t ar,uint16_t x,uint16_t y){uint32_t h=(uint32_t)l|((uint32_t)ar<<8)|((uint32_t)x<<16);h^=(uint32_t)y*0x9e3779b1u;h^=h>>16;h*=0x7feb352du;h^=h>>15;return h;}
static size_t hash_slots(uint16_t unique){size_t slots=1u;while(slots<(size_t)unique)slots*=2u;return slots;}
static sc_status build(sc_ctx*c,const sc_token*t,uint32_t n,uint16_t*root,uint16_t*un){node*ns=(node*)c->_nodes;slot*st=(slot*)c->_token_stack;uint16_t*table=(uint16_t*)c->_marks;size_t index_slots=hash_slots(c->config.max_unique_nodes),mask=index_slots-1u;uint32_t i;size_t sp=0;uint16_t u=0;int overflow=0;if(!t||n==0||n>c->config.max_tokens||n>65535)return SC_ERR_TREE;memset(table,0xff,index_slots*sizeof(*table));for(i=0;i<n;i++){uint8_t ar=t[i].arity;uint16_t x=0,y=0,id=0,cnt=1;unsigned d=1;if(ar>2||sp<ar)return SC_ERR_TREE;if(ar>=1){slot q=st[--sp];x=q.id;cnt=(uint16_t)(cnt+q.count);d=(unsigned)q.depth+1;}if(ar==2){slot q=st[--sp];y=x;x=q.id;cnt=(uint16_t)(cnt+q.count);if((unsigned)q.depth+1>d)d=(unsigned)q.depth+1;}if(d>c->config.max_depth||cnt==0)return SC_ERR_TREE;if(!overflow){size_t bucket=(size_t)keyhash(t[i].label,ar,x,y)&mask;uint16_t candidate=table[bucket];while(candidate!=UINT16_MAX&&!keyeq(&ns[candidate],t[i].label,ar,x,y))candidate=ns[candidate].next;if(candidate!=UINT16_MAX)id=candidate;else if(u<c->config.max_unique_nodes){id=u++;ns[id].label=t[i].label;ns[id].arity=ar;ns[id].child[0]=x;ns[id].child[1]=y;ns[id].count=cnt;ns[id].depth=(uint16_t)d;ns[id].next=table[bucket];table[bucket]=id;}else{overflow=1;id=0;}}st[sp].id=id;st[sp].count=cnt;st[sp].depth=(uint16_t)d;sp++;}if(sp!=1)return SC_ERR_TREE;*root=st[0].id;*un=u;return overflow?SC_ERR_OVERFLOW:SC_OK;}
sc_status sc_measure(sc_ctx*c,const sc_token*t,uint32_t n,size_t*req,sc_metrics*m){uint16_t root=0,u=0;sc_status s;size_t raw,dag;node*ns;if(!c||c->_magic!=SC_MAGIC||!req)return SC_ERR_ARGUMENT;s=build(c,t,n,&root,&u);if(s!=SC_OK&&s!=SC_ERR_OVERFLOW)return s;raw=SC_HEADER_SIZE+2u*(size_t)n;dag=SC_HEADER_SIZE+4u;ns=(node*)c->_nodes;if(s==SC_OK){uint16_t i;for(i=0;i<u;i++)dag+=2u+2u*ns[i].arity;}else dag=SIZE_MAX;*req=(dag<raw)?dag:raw;if(m){m->mode=dag<raw?SC_MODE_DAG:SC_MODE_RAW;m->raw_bytes=(uint32_t)raw;m->encoded_bytes=(uint32_t)*req;m->unique_nodes=u;m->savings=(int32_t)(raw-*req);}return SC_OK;}
static void make_header(uint8_t*p,uint8_t mode,uint16_t n,uint32_t plen){p[0]='S';p[1]='C';p[2]='0';p[3]='8';p[4]=1;p[5]=mode;wr16(p+6,n);wr32(p+8,plen);wr32(p+12,0);}
sc_status sc_encode(sc_ctx*c,const sc_token*t,uint32_t n,uint8_t*out,size_t cap,size_t*written,sc_metrics*m){size_t need;sc_metrics mm;sc_status s;uint16_t root,u;node*ns;uint8_t*tmp=out;if(!c||c->_magic!=SC_MAGIC||!out||!written)return SC_ERR_ARGUMENT;s=sc_measure(c,t,n,&need,&mm);if(s!=SC_OK)return s;if(cap<need)return SC_ERR_OUTPUT;s=build(c,t,n,&root,&u);if(s!=SC_OK&&s!=SC_ERR_OVERFLOW)return s;ns=(node*)c->_nodes;make_header(tmp,(uint8_t)mm.mode,(uint16_t)n,(uint32_t)(need-SC_HEADER_SIZE));if(mm.mode==SC_MODE_RAW){uint32_t i;for(i=0;i<n;i++){tmp[16+2u*i]=t[i].label;tmp[17+2u*i]=t[i].arity;}}else{uint16_t i;size_t pos=20;wr16(tmp+16,u);wr16(tmp+18,root);for(i=0;i<u;i++){tmp[pos++]=ns[i].label;tmp[pos++]=ns[i].arity;if(ns[i].arity>0){wr16(tmp+pos,ns[i].child[0]);pos+=2;}if(ns[i].arity>1){wr16(tmp+pos,ns[i].child[1]);pos+=2;}}}wr32(tmp+12,crc_frame(tmp,need));*written=need;c->_stats.completed_encodes++;if(mm.mode==SC_MODE_RAW)c->_stats.raw_fallbacks++;else c->_stats.dag_emits++;if(m)*m=mm;return SC_OK;}
sc_status sc_probe(const uint8_t*p,size_t n,uint16_t*count,sc_mode*mode){uint32_t plen;if(!p||!count||!mode)return SC_ERR_ARGUMENT;if(n<16)return SC_ERR_FORMAT;if(p[0]!='S'||p[1]!='C'||p[2]!='0'||p[3]!='8'||p[4]!=1||p[5]>1)return SC_ERR_FORMAT;*count=rd16(p+6);*mode=(sc_mode)p[5];plen=rd32(p+8);if(*count==0||plen>2u*(uint32_t)*count)return SC_ERR_FORMAT;if((uint64_t)plen+16u>n)return SC_ERR_FORMAT;return SC_OK;}
sc_status sc_decode(sc_ctx*c,const uint8_t*p,size_t bytes,sc_token*out,size_t cap,size_t*written){
    uint16_t n,root=0,u=0,nextid=0;
    sc_mode mode;
    sc_status s;
    size_t plen,pos,sp=0,i;
    node*ns;
    sc_token*stage;
    slot*st;
    frame*fs;
    uint16_t*table;
    size_t index_slots,hash_mask;
    if(!c||c->_magic!=SC_MAGIC||!p||!out||!written)return SC_ERR_ARGUMENT;
    s=sc_probe(p,bytes,&n,&mode);
    if(s!=SC_OK)return s;
    if(n>c->config.max_tokens)return SC_ERR_FORMAT;
    plen=rd32(p+8);
    if((size_t)plen+16u!=bytes||crc_frame(p,bytes)!=rd32(p+12))return SC_ERR_FORMAT;
    ns=(node*)c->_nodes;
    stage=(sc_token*)c->_stage;
    st=(slot*)c->_token_stack;
    fs=(frame*)c->_frames;
    table=(uint16_t*)c->_marks;
    index_slots=hash_slots(c->config.max_unique_nodes);
    hash_mask=index_slots-1u;
    if(mode==SC_MODE_RAW){
        if(plen!=2u*n)return SC_ERR_FORMAT;
        for(i=0;i<n;i++){
            uint8_t ar=p[16+2*i+1];
            if(ar>2||sp<ar)return SC_ERR_FORMAT;
            {uint16_t d=1;if(ar){d=(uint16_t)(st[--sp].depth+1);if(ar==2){uint16_t q=(uint16_t)(st[--sp].depth+1);if(q>d)d=q;}}if(d>c->config.max_depth)return SC_ERR_FORMAT;st[sp++].depth=d;}
            stage[i].label=p[16+2*i];
            stage[i].arity=ar;
        }
        if(sp!=1)return SC_ERR_FORMAT;
    }else{
        if(plen<4)return SC_ERR_FORMAT;
        u=rd16(p+16);
        root=rd16(p+18);
        if(u==0||u>c->config.max_unique_nodes||u>n||root>=u)return SC_ERR_FORMAT;
        memset(table,0xff,index_slots*sizeof(*table));
        pos=20;
        for(i=0;i<u;i++){
            uint8_t ar;
            uint16_t a=0,b=0;
            uint32_t expansion=1;
            size_t bucket;
            if(pos+2>bytes)return SC_ERR_FORMAT;
            ns[i].label=p[pos++];
            ar=ns[i].arity=p[pos++];
            if(ar>2)return SC_ERR_FORMAT;
            if(ar>0){if(pos+2>bytes)return SC_ERR_FORMAT;a=rd16(p+pos);pos+=2;if(a>=i)return SC_ERR_FORMAT;}
            if(ar>1){if(pos+2>bytes)return SC_ERR_FORMAT;b=rd16(p+pos);pos+=2;if(b>=i)return SC_ERR_FORMAT;}
            ns[i].child[0]=a;
            ns[i].child[1]=b;
            if(ar)expansion+=ns[a].count;
            if(ar==2)expansion+=ns[b].count;
            if(expansion>n)return SC_ERR_FORMAT;
            ns[i].count=(uint16_t)expansion;
            ns[i].depth=1;
            if(ar){ns[i].depth=(uint16_t)(ns[a].depth+1);if(ar==2&&ns[b].depth+1>ns[i].depth)ns[i].depth=(uint16_t)(ns[b].depth+1);}
            if(ns[i].depth>c->config.max_depth)return SC_ERR_FORMAT;
            bucket=(size_t)keyhash(ns[i].label,ar,a,b)&hash_mask;
            {uint16_t candidate=table[bucket];while(candidate!=UINT16_MAX){if(keyeq(&ns[candidate],ns[i].label,ar,a,b))return SC_ERR_FORMAT;candidate=ns[candidate].next;}}
            ns[i].next=table[bucket];
            table[bucket]=(uint16_t)i;
        }
        if(pos!=bytes||ns[root].count!=n)return SC_ERR_FORMAT;
        /* Child IDs decrease strictly, so this bounded iterative walk is cycle-free. */
        {size_t top=0,w=0;fs[top++]=(frame){root,0};while(top){frame*f=&fs[top-1];node*q=&ns[f->id];if(f->state==0){f->state=1;if(q->arity)fs[top++]=(frame){q->child[0],0};}else if(f->state==1&&q->arity==2){f->state=2;fs[top++]=(frame){q->child[1],0};}else{uint16_t id=f->id;if(!(q->depth&0x8000u)){if(id!=nextid)return SC_ERR_FORMAT;q->depth|=0x8000u;nextid++;}if(w>=n)return SC_ERR_FORMAT;stage[w].label=q->label;stage[w++].arity=q->arity;top--;}}if(w!=n||nextid!=u)return SC_ERR_FORMAT;}
    }
    if(cap<n)return SC_ERR_OUTPUT;
    memcpy(out,stage,(size_t)n*sizeof(sc_token));
    *written=n;
    c->_stats.completed_decodes++;
    return SC_OK;
}
