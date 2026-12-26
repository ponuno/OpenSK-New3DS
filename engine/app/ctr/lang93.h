#pragma once
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* Same column order as labels93.inc. Old packs have no language marker. */
static const char *const languages93[]={
    "Russian","English","German","French","Italian","Spanish","Polish","Czech"
};
static unsigned language93;

static inline void language93_load(const char *path) {
    FILE *f=fopen(path,"rb");
    language93=0;
    if (!f) return;
    char name[32];
    size_t n=fread(name,1,sizeof name-1,f);
    fclose(f);
    while (n && (name[n-1]=='\r' || name[n-1]=='\n' || name[n-1]==' ')) n--;
    name[n]=0;
    language93=1;
    for (unsigned i=0;i<sizeof languages93/sizeof *languages93;i++)
        if (n==strlen(languages93[i]) && !strcasecmp(name,languages93[i])) {
            language93=i;
            break;
        }
}

#define ROW93(id,ru,en,de,fr,it,es,pl,cs) \
    static const char *const label93_##id[]={ru,en,de,fr,it,es,pl,cs};
#include "labels93.inc"
#undef ROW93
#define L93(id) (label93_##id[language93])
