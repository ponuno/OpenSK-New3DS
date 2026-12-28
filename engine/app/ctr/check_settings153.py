"""Inject write, verification, install and rollback failures into the CTR cfg writer."""
from pathlib import Path
import subprocess
import tempfile

header = Path(__file__).with_name("frontend93.h").read_text()
src = r"""
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define OSK_OK 0
#define OSK_LOGE(...)
static int fail;
static int osk_savefs_remove(const char *p){return remove(p) && errno!=ENOENT;}
static int osk_savefs_write(const char *p,const char *s,unsigned n){
    if(fail==1)return -1;
    FILE *f=fopen(p,"wb");
    assert(f && fwrite(fail==2?"bad":s,1,n,f)==n);
    return fclose(f);
}
static int move153(const char *a,const char *b){
    if((fail==3 && strstr(a,".tmp")) || (fail==4 && !strcmp(b,"cfg")))return -1;
    return rename(a,b);
}
#define rename move153
""" + header[header.index("static bool commit153"):header.index("static bool fe93_save_settings")] + r"""
static void check(const char *p,const char *s){
    char data[8]={0};
    FILE *f=fopen(p,"rb");
    assert(f && fread(data,1,sizeof data,f)==3 && !strcmp(data,s));
    fclose(f);
}
int main(void){
    assert(commit153("cfg","old",3));
    for(fail=1;fail<=4;fail++){
        assert(!commit153("cfg","new",3));
        check(fail==4?"cfg.bak":"cfg","old");
    }
    fail=0;
    assert(commit153("cfg","new",3));
    check("cfg","new");
    assert(commit153("cfg","alt",3));
    check("cfg","alt");
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-Wall", "-Werror", "-fsanitize=address,undefined", "-x", "c",
                    "-", "-o", "check"], cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
print("PASS: verified config replacement, failed writes, corrupt data, rollback, backup")
