#include "crypto.h"
#include "vfs.h"
#include <stdint.h>
#include <stddef.h>

static void *memcpy_c(void *d, const void *s, size_t n){ uint8_t *dd=(uint8_t*)d; const uint8_t*ss=(const uint8_t*)s; for(size_t i=0;i<n;i++) dd[i]=ss[i]; return d; }
static void *memset_c(void *d, int c, size_t n){ uint8_t *dd=(uint8_t*)d; for(size_t i=0;i<n;i++) dd[i]=(uint8_t)c; return d; }
static size_t strlen_c(const char *s){ size_t n=0; while(s[n]) n++; return n; }

static uint32_t rotr(uint32_t x, uint32_t n){ return (x>>n)|(x<<(32-n)); }

void sha256(const uint8_t *data, size_t len, uint8_t out[32]){
    static const uint32_t K[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    /* pre-processing */
    size_t bit_len = len * 8;
    size_t new_len = len + 1;
    while (new_len % 64 != 56) new_len++;
    uint8_t *buf = 0;
    /* use static buffer for small messages; for larger, process chunks */
    /* We'll process in streaming blocks to avoid big alloc */
    uint8_t block[64];
    size_t off = 0;
    /* process full blocks directly from data */
    while (off + 64 <= len) {
        memcpy_c(block, data + off, 64);
        /* process block */
        uint32_t w[64];
        for(int i=0;i<16;i++) w[i]=((uint32_t)block[i*4]<<24)|((uint32_t)block[i*4+1]<<16)|((uint32_t)block[i*4+2]<<8)|block[i*4+3];
        for(int i=16;i<64;i++){ uint32_t s0=rotr(w[i-15],7)^rotr(w[i-15],18)^(w[i-15]>>3); uint32_t s1=rotr(w[i-2],17)^rotr(w[i-2],19)^(w[i-2]>>10); w[i]=w[i-16]+s0+w[i-7]+s1; }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for(int i=0;i<64;i++){ uint32_t S1=rotr(e,6)^rotr(e,11)^rotr(e,25); uint32_t ch=(e&f)^(~e&g); uint32_t temp1=hh+S1+ch+K[i]+w[i]; uint32_t S0=rotr(a,2)^rotr(a,13)^rotr(a,22); uint32_t maj=(a&b)^(a&c)^(b&c); uint32_t temp2=S0+maj; hh=g; g=f; f=e; e=d+temp1; d=c; c=b; b=a; a=temp1+temp2; }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
        off += 64;
    }
    /* tail */
    size_t rem = len - off;
    uint8_t tail[128];
    memset_c(tail,0,sizeof(tail));
    if (rem>0) memcpy_c(tail, data+off, rem);
    tail[rem]=0x80;
    size_t tail_len = (rem + 1 + 8 <= 64) ? 64 : 128;
    /* length in bits big-endian at end */
    tail[tail_len-8]=(uint8_t)((bit_len>>56)&0xFF);
    tail[tail_len-7]=(uint8_t)((bit_len>>48)&0xFF);
    tail[tail_len-6]=(uint8_t)((bit_len>>40)&0xFF);
    tail[tail_len-5]=(uint8_t)((bit_len>>32)&0xFF);
    tail[tail_len-4]=(uint8_t)((bit_len>>24)&0xFF);
    tail[tail_len-3]=(uint8_t)((bit_len>>16)&0xFF);
    tail[tail_len-2]=(uint8_t)((bit_len>>8)&0xFF);
    tail[tail_len-1]=(uint8_t)(bit_len&0xFF);
    for(size_t bpos=0;bpos<tail_len;bpos+=64){
        memcpy_c(block, tail+bpos, 64);
        uint32_t w[64];
        for(int i=0;i<16;i++) w[i]=((uint32_t)block[i*4]<<24)|((uint32_t)block[i*4+1]<<16)|((uint32_t)block[i*4+2]<<8)|block[i*4+3];
        for(int i=16;i<64;i++){ uint32_t s0=rotr(w[i-15],7)^rotr(w[i-15],18)^(w[i-15]>>3); uint32_t s1=rotr(w[i-2],17)^rotr(w[i-2],19)^(w[i-2]>>10); w[i]=w[i-16]+s0+w[i-7]+s1; }
        uint32_t a=h[0],bb=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for(int i=0;i<64;i++){ uint32_t S1=rotr(e,6)^rotr(e,11)^rotr(e,25); uint32_t ch=(e&f)^(~e&g); uint32_t temp1=hh+S1+ch+K[i]+w[i]; uint32_t S0=rotr(a,2)^rotr(a,13)^rotr(a,22); uint32_t maj=(a&bb)^(a&c)^(bb&c); uint32_t temp2=S0+maj; hh=g; g=f; f=e; e=d+temp1; d=c; c=bb; bb=a; a=temp1+temp2; }
        h[0]+=a;h[1]+=bb;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    for(int i=0;i<8;i++){ out[i*4]=(uint8_t)(h[i]>>24); out[i*4+1]=(uint8_t)(h[i]>>16); out[i*4+2]=(uint8_t)(h[i]>>8); out[i*4+3]=(uint8_t)(h[i]); }
    (void)buf; (void)new_len;
}

static void hex32(uint8_t *in, int n, char *out){
    static const char *hx="0123456789abcdef";
    for(int i=0;i<n;i++){ out[i*2]=hx[(in[i]>>4)&0xF]; out[i*2+1]=hx[in[i]&0xF]; }
    out[n*2]=0;
}

void sha256_hex(const uint8_t *data, size_t len, char out[65]){
    uint8_t d[32]; sha256(data,len,d); hex32(d,32,out);
}

uint32_t crc32(const uint8_t *data, size_t len){
    uint32_t crc = 0xFFFFFFFFu;
    for(size_t i=0;i<len;i++){
        crc ^= data[i];
        for(int j=0;j<8;j++) crc = (crc>>1) ^ (0xEDB88320u & (0u - (crc&1u)));
    }
    return ~crc;
}
void crc32_hex(const uint8_t *data, size_t len, char out[9]){
    uint32_t v = crc32(data,len);
    static const char *hx="0123456789abcdef";
    for(int i=7;i>=0;i--){ out[7-i]=hx[(v>>(i*4))&0xF]; }
    out[8]=0;
}

void rc4_crypt(const uint8_t *key, size_t key_len, uint8_t *data, size_t len){
    if (key_len==0) return;
    uint8_t S[256];
    for(int i=0;i<256;i++) S[i]=(uint8_t)i;
    int j=0;
    for(int i=0;i<256;i++){ j=(j+S[i]+key[i%key_len])&0xFF; uint8_t t=S[i]; S[i]=S[j]; S[j]=t; }
    int i=0; j=0;
    for(size_t n=0;n<len;n++){ i=(i+1)&0xFF; j=(j+S[i])&0xFF; uint8_t t=S[i]; S[i]=S[j]; S[j]=t; uint8_t k=S[(S[i]+S[j])&0xFF]; data[n]^=k; }
}

int crypto_encrypt_file(const char *path, const char *key){
    struct vfs_node *n = vfs_resolve(path);
    if (!n || n->type!=0) return -1;
    if (n->size == 0) return 0;
    rc4_crypt((const uint8_t*)key, strlen_c(key), (uint8_t*)n->data, n->size);
    return 0;
}
int crypto_decrypt_file(const char *path, const char *key){
    return crypto_encrypt_file(path,key); /* RC4 symmetric */
}
