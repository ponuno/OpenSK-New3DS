"""Compare direct and cached ARM11 quest lookups with colliding IDs."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
native = (root/"engine/quest/quest_natives.c").read_text()
src = r"""
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include "quest/quest_internal.h"
""" + native[native.index("static const OskRecNpc *npc_template_row"):native.index("/* The NPC_ with the part")] + r"""
typedef struct { OskRecTableHeader h; u32 keys[1024], rows[1024]; } Table;
int main(void) {
    Table tables[3] = {0};
    QuestRecords159 cache = {0};
    for (unsigned j=0; j<3; j++) {
        Table *t=tables+j;
        t->h.count=1024;
        t->h.row_size=4;
        t->h.keys_offset=offsetof(Table, keys);
        t->h.rows_offset=offsetof(Table, rows);
        for (unsigned i=0; i<1024; i++) t->keys[i]=i*2;
    }
    assert(!record159(&cache,NULL,0));
    for (unsigned i=0; i<100000; i++) {
        unsigned id=i%2048;
        Table *t=tables+(i%3);
        const void *row=osk_rec_find(t,id);
        assert(record159(&cache,t,id)==row);
        assert(record159(&cache,t,id)==row);
        assert(record159(&cache,tables,id)==osk_rec_find(tables,id));
    }
    assert(cache.hits>=100000 && cache.misses+cache.hits==300000);
    static OskQuestSys qs;
    static struct NPC { OskRecTableHeader h; u32 keys[12]; OskRecNpc rows[12]; } npc;
    npc.h.count=12;
    npc.h.row_size=sizeof(OskRecNpc);
    npc.h.keys_offset=offsetof(struct NPC,keys);
    npc.h.rows_offset=offsetof(struct NPC,rows);
    qs.t.npc=&npc;
    for (unsigned i=0;i<12;i++) {
        npc.keys[i]=i+1;
        npc.rows[i].template_form=i+2;
        npc.rows[i].template_flags=1;
    }
    for(unsigned base=0;base<16;base++) for(unsigned flag=0;flag<4;flag++) {
        u32 form=base;
        const OskRecNpc *n=form?osk_rec_find(&npc,form):NULL;
        for(int d=0;n && d<8 && n->template_form && (n->template_flags & flag);d++){
            const OskRecNpc *t=osk_rec_find(&npc,n->template_form);
            if(!t)break;
            form=n->template_form;
            n=t;
        }
        assert(osk_q_npc_part_form(&qs,base,flag)==form);
        assert(osk_q_npc_part(&qs,base,flag)==(form?osk_rec_find(&npc,form):NULL));
    }
    puts("PASS: 300000 lookups, 64 NPC template chains including depth limit and missing rows");
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-DOSK_CTR=1", "-I", root/"shared/include", "-I", root/"engine", "-x", "c",
                    "-", "-o", "check"], cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
