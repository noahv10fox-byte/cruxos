static void cmd_crack(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: crack <sha256hex> [wordlist words...]\n"); return; }
    /* first token hash */
    char hash[65]; int i=0;
    const char *p = arg;
    while (*p && *p!=' ' && *p!='\t' && i<64) hash[i++]=*p++; hash[i]='\0';
    while (*p==' '||*p=='\t') p++;
    if (i < 64) { print_err("crack: hash must be 64 hex chars\n"); return; }
    /* built-in wordlist */
    static const char *words[] = {"password","123456","admin","root","toor","letmein","qwerty","abc","hello","crux","cruxos","secret","test","guest","welcome"};
    int nwords = (int)(sizeof(words)/sizeof(words[0]));
    /* if extra words provided, use them (bounded 16) */
    int nextra = 0;
    /* parse up to 16 extra words from p */
    /* We'll build a combined list pointer array */
    const char *cand[64]; int ncand = 0;
    for (int w = 0; w < nwords && ncand < 64; w++) cand[ncand++] = words[w];
    /* parse extra */
    const char *q = p;
    while (*q && ncand < 64 && nextra < 16) {
        while (*q==' '||*q=='\t') q++;
        if (!*q) break;
        int j=0; char buf[64];
        while (*q && *q!=' ' && *q!='\t' && j<63) buf[j++]=*q++;
        buf[j]='\0';
        if (j>0) {
            /* store in extra (need persistent; use static) */
            static char pool[16][64];
            if (nextra < 16) {
                int k=0; while (buf[k] && k<63){ pool[nextra][k]=buf[k]; k++; } pool[nextra][k]='\0';
                cand[ncand++] = pool[nextra];
                nextra++;
            }
        }
    }
    /* try each */
    int found = -1;
    for (int w = 0; w < ncand; w++) {
        char out[65];
        sha256_hex((const uint8_t*)cand[w], strlen(cand[w]), out);
        /* compare case-insensitive-ish (lowercase) */
        int match = 1;
        for (int k = 0; k < 64; k++) {
            char a = hash[k]; char b = out[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) { match = 0; break; }
        }
        if (match) { found = w; break; }
    }
    if (found >= 0) {
        outs("crack: found "); outs(cand[found]); outs("\n");
    } else {
        outs("crack: not found (tried "); 
        char tmp[16]; int ti=0; uint64_t v=(uint64_t)ncand; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); outs(" words)\n");
    }
}

static void cmd_sha256(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg) arg = "";
    char out[65];
    sha256_hex((const uint8_t*)arg, strlen(arg), out);
    outs(out); outs("\n");
}