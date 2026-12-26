/* Editor-only body swap. Keep the saved appearance referenced, and leave
 * quest race, starting spells and skill bonuses alone until confirmation. */
static OskCgBuilt cg95_saved;
static OskCgLook cg95_original;
static int cg95_active;
int ctr95_preview_active(void) { return cg95_active; }

int ctr95_preview(const OskCgLook *look) {
    OskCgBuilt next={0};
    if (look) {
        if (!osk_cg_build(look,&next)) return 0;
        if (!cg95_active) {
            cg95_saved=C.built;
            cg95_original=C.look;
        }
    } else if (!cg95_active) return 1;
    OskCgBuilt old=C.built;
    unalias();
    C.built=look?next:cg95_saved;
    C.look=look?*look:cg95_original;
    C.rev++;
    for (u32 i=0;i<C.built.count;i++) osk_body_alias_mesh(C.built.key[i],C.built.src_key[i]);
    osk_app_refresh_body();
    if (cg95_active) osk_cg_built_release(&old);
    cg95_active=look!=NULL;
    if (!look) memset(&cg95_saved,0,sizeof cg95_saved);
    return 1;
}
