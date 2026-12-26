// A sign's STAT may not be installed. Keep the fallback tied to the selected
// spell's school and kind rather than a translated name or a hash of the STAT.
int ctr_magic_school(void) {
    const Row *r=selected();
    return r && r->s.kind==OSK_UI_SPELL ? r->av : 0;
}
