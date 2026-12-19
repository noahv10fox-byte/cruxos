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

/* ---- AES-128 ECB (minimal, freestanding) ---- */
static const uint8_t aes_sbox[256] = {
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};

static const uint8_t aes_rcon[11] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36,0x00};

static uint8_t aes_gf_mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1) r ^= a;
        uint8_t hi = a & 0x80;
        a <<= 1;
        if (hi) a ^= 0x1b;
        b >>= 1;
    }
    return r;
}

static void aes_key_expand(const uint8_t key[16], uint8_t rk[176]) {
    for (int i = 0; i < 16; i++) rk[i] = key[i];
    for (int i = 16; i < 176; i += 4) {
        uint8_t t0 = rk[i-4], t1 = rk[i-3], t2 = rk[i-2], t3 = rk[i-1];
        if (i % 16 == 0) {
            uint8_t tmp = t0;
            t0 = aes_sbox[t1] ^ aes_rcon[(i/16)-1];
            t1 = aes_sbox[t2];
            t2 = aes_sbox[t3];
            t3 = aes_sbox[tmp];
        } else if (i % 16 == 12) {
            t0 = aes_sbox[t0]; t1 = aes_sbox[t1]; t2 = aes_sbox[t2]; t3 = aes_sbox[t3];
        }
        rk[i]   = rk[i-16] ^ t0;
        rk[i+1] = rk[i-15] ^ t1;
        rk[i+2] = rk[i-14] ^ t2;
        rk[i+3] = rk[i-13] ^ t3;
    }
}

static void aes_add_round_key(uint8_t s[16], const uint8_t *rk) {
    for (int i = 0; i < 16; i++) s[i] ^= rk[i];
}

static void aes_sub_bytes(uint8_t s[16]) {
    for (int i = 0; i < 16; i++) s[i] = aes_sbox[s[i]];
}

static void aes_shift_rows(uint8_t s[16]) {
    uint8_t t;
    /* row1 */
    t = s[1]; s[1]=s[5]; s[5]=s[9]; s[9]=s[13]; s[13]=t;
    /* row2 */
    t = s[2]; s[2]=s[10]; s[10]=t; t=s[6]; s[6]=s[14]; s[14]=t;
    /* row3 */
    t = s[3]; s[3]=s[15]; s[15]=s[11]; s[11]=s[7]; s[7]=t;
}

static void aes_mix_columns(uint8_t s[16]) {
    for (int c = 0; c < 4; c++) {
        int i = c*4;
        uint8_t a=s[i], b=s[i+1], cc=s[i+2], d=s[i+3];
        s[i]   = aes_gf_mul(a,2)^aes_gf_mul(b,3)^cc^d;
        s[i+1] = a^aes_gf_mul(b,2)^aes_gf_mul(cc,3)^d;
        s[i+2] = a^b^aes_gf_mul(cc,2)^aes_gf_mul(d,3);
        s[i+3] = aes_gf_mul(a,3)^b^cc^aes_gf_mul(d,2);
    }
}

void aes128_encrypt_block(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]) {
    uint8_t s[16]; uint8_t rk[176];
    for (int i=0;i<16;i++) s[i]=in[i];
    aes_key_expand(key, rk);
    aes_add_round_key(s, rk);
    for (int r=1; r<=9; r++) {
        aes_sub_bytes(s);
        aes_shift_rows(s);
        aes_mix_columns(s);
        aes_add_round_key(s, rk + r*16);
    }
    aes_sub_bytes(s);
    aes_shift_rows(s);
    aes_add_round_key(s, rk + 10*16);
    for (int i=0;i<16;i++) out[i]=s[i];
}

/* inverse sbox */
static const uint8_t aes_inv_sbox[256] = {
0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d};

static void aes_inv_shift_rows(uint8_t s[16]) {
    uint8_t t;
    t = s[13]; s[13]=s[9]; s[9]=s[5]; s[5]=s[1]; s[1]=t;
    t = s[2]; s[2]=s[10]; s[10]=t; t=s[6]; s[6]=s[14]; s[14]=t;
    t = s[3]; s[3]=s[7]; s[7]=s[11]; s[11]=s[15]; s[15]=t;
}
static void aes_inv_sub_bytes(uint8_t s[16]) {
    for (int i=0;i<16;i++) s[i]=aes_inv_sbox[s[i]];
}
static void aes_inv_mix_columns(uint8_t s[16]) {
    for (int c=0;c<4;c++) {
        int i=c*4;
        uint8_t a=s[i],b=s[i+1],cc=s[i+2],d=s[i+3];
        s[i]   = aes_gf_mul(a,14)^aes_gf_mul(b,11)^aes_gf_mul(cc,13)^aes_gf_mul(d,9);
        s[i+1] = aes_gf_mul(a,9)^aes_gf_mul(b,14)^aes_gf_mul(cc,11)^aes_gf_mul(d,13);
        s[i+2] = aes_gf_mul(a,13)^aes_gf_mul(b,9)^aes_gf_mul(cc,14)^aes_gf_mul(d,11);
        s[i+3] = aes_gf_mul(a,11)^aes_gf_mul(b,13)^aes_gf_mul(cc,9)^aes_gf_mul(d,14);
    }
}

void aes128_decrypt_block(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]) {
    uint8_t s[16]; uint8_t rk[176];
    for (int i=0;i<16;i++) s[i]=in[i];
    aes_key_expand(key, rk);
    aes_add_round_key(s, rk + 10*16);
    for (int r=9; r>=1; r--) {
        aes_inv_shift_rows(s);
        aes_inv_sub_bytes(s);
        aes_add_round_key(s, rk + r*16);
        aes_inv_mix_columns(s);
    }
    aes_inv_shift_rows(s);
    aes_inv_sub_bytes(s);
    aes_add_round_key(s, rk);
    for (int i=0;i<16;i++) out[i]=s[i];
}

int aes_self_test(void) {
    uint8_t key[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    uint8_t pt[16] = {0x32,0x43,0xf6,0xa8,0x88,0x5a,0x30,0x8d,0x31,0x31,0x98,0xa2,0xe0,0x37,0x07,0x34};
    uint8_t ct[16], dec[16];
    uint8_t exp[16] = {0x39,0x25,0x84,0x1d,0x02,0xdc,0x09,0xfb,0xdc,0x11,0x85,0x97,0x19,0x6a,0x0b,0x32};
    aes128_encrypt_block(pt, ct, key);
    for (int i=0;i<16;i++) if (ct[i]!=exp[i]) return 0;
    aes128_decrypt_block(ct, dec, key);
    for (int i=0;i<16;i++) if (dec[i]!=pt[i]) return 0;
    return 1;
}
