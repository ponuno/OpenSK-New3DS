#pragma once
/* Indices here refer to the current sorted game rows, never to the
 * filtered touch list. Do not retain stack pointers across an action. */
typedef struct {
    char name[192];
    u32 form,category,equip,kind;
    s32 count;
    int favorite,stolen;
} Row188;
typedef struct {
    char description[768],cost[64],level[64];
    u32 model;
    int school,delta,stat,value,words;
    float weight,remaining;
} Detail188;
int ctr_spells188(void);
int ctr_spell188(int i,Row188 *r,Detail188 *d);
void ctr_cast188(int i,u32 action);
int ctr_items188(void);
int ctr_item188(int i,Row188 *r,Detail188 *d);
void ctr_use188(int i,u32 action);
int ctr_gems188(int i);
u32 ctr_gem188(int i,int use);
void ctr_totals188(char *weight,unsigned cap,char *gold,unsigned size);
