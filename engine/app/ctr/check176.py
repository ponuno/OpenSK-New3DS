"""Exercise the CTR indices with the engine's actual insertion and removal paths."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
quest = (root/"engine/quest/quest.c").read_text()
ai = (root/"engine/quest/quest_ai.c").read_text()


def section(start, end):
    a = quest.index(start)
    return quest[a:quest.index(end, a)]


src = r"""
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "quest/quest_internal.h"
#define OSK_LOGW(...) ((void)0)
#define OSK_LOGI(...) ((void)0)
int lookup176=2;
unsigned aliasHits176,aliasMiss176,refSkips176,abilityHits176,checks176,errors176;
""" + section("static u32 hash32(u32 x) {","int osk_q_ref_dead(") + section(
    "static u32 kv_hash(", "u32 osk_quest_ref_base(") + section(
    "int osk_q_index(", "const char *osk_q_str(") + section(
    "static const OskRecQust *qrow(", "/* T-QUEST8: \"force into alias") + ai[
    ai.index("static int linear_effect175"):ai.index("static s32 ability_object(")].replace("#endif","") + r"""
static OskQuestSys q;
static struct Table {OskRecTableHeader h; OskRecQuestAlias a[512];} table;
int main(void){
    u32 keys[]={1,257},fill[512]={0};
    OskRecQust rows[2]={0};
    q.qkeys=keys;q.qrows=rows;q.nquest=2;q.t.qust=&table;q.alias_fill=fill;
    table.h.lists_offset=offsetof(struct Table,a);
    for(unsigned i=0;i<2;i++){
        rows[i].aliases.first=i*256;rows[i].aliases.count=256;
        for(unsigned j=0;j<256;j++)table.a[i*256+j].id=j%254;
    }
    for(unsigned i=0;i<20000;i++){
        unsigned j=rand()%2,k=rand()%260,slot=j*256+k;
        u32 value=k<254?i:0;
        if(k<254)fill[slot]=value;
        assert(osk_quest_alias_ref(&q,keys[j],k)==value);
        if(k<254) fill[slot]=value=rand();
        assert(osk_quest_alias_ref(&q,keys[j],k)==value);
    }
    q.refs=calloc(4096,sizeof *q.refs);q.ref_cap=4096;q.refs_own=1;
    q.kv=calloc(8192,sizeof *q.kv);q.kv_cap=8192;q.kv_own=1;q.bind=(void*)&table;
    const u32 ids[]={1,2,3,4};
    for(unsigned i=0;i<10000;i++){
        if(i==3000)refs_make_room(&q,3000);
        if(i==9000)refs_make_room(&q,6000);
        RefState *r=osk_q_ref(&q,1+rand()%2400,1);
        assert(r);
        if(i%3==0)ref_row_remove(&q,r-q.refs);
        if(i%50==0){
            u32 seen=0;
            for(u32 j=0;j<q.ref_cap;j=next176(&q,j+1))seen+=q.refs[j].form!=0;
            assert(seen==q.ref_used);
        }
        unsigned kind=i%5?KV_FACTION:KV_ABILITY,a=1+rand()%8,b=rand()%7;
        u32 *v=osk_q_kv(&q,kind,a,b,1);assert(v);
        *v=OSK_PLAYER_REF;
        assert(osk_quest_any_player_effect175(&q,ids)==linear_effect175(&q,ids));
        *v=0;
        if(i%2)osk_q_kv_remove(&q,kind,a,b);
        if(i==5000)kv_make_room(&q,6000);
        assert(osk_quest_any_player_effect175(&q,ids)==linear_effect175(&q,ids));
    }
    for(unsigned i=0;i<65;i++)assert(osk_q_kv(&q,KV_ABILITY,900+i,1,1));
    assert(!effects176(&q));
    assert(osk_quest_any_player_effect175(&q,ids)==linear_effect175(&q,ids));
    assert(aliasHits176 && refSkips176 && abilityHits176 && checks176 && !errors176);
    printf("PASS %u checks, %u alias hits, %u empty slots skipped, %u effects, overflow fallback\n",
        checks176,aliasHits176,refSkips176,abilityHits176);
    free(q.kv);free(q.refs);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc","-O2","-no-pie","-fsanitize=address,undefined","-DOSK_CTR=1",
                    "-I",root/"shared/include","-I",root/"engine","-x","c","-","-o","check"],
                   cwd=work,input=src,text=True,check=True)
    subprocess.run(["./check"],cwd=work,check=True)
