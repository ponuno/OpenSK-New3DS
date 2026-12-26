int ctr_pick(void) {
    const OskInput *prev=W.in;
    OskInput turn={.buttons=OSK_BTN_R};
    W.in=&turn;
    memset(&V,0,sizeof V);
    V.diff=2; V.skill=25; V.spot=65;
    tune();
    new_pick();
    V.lock_in=LOCK_INTRO;
    V.pick_in=PICK_INTRO;
    for (int i=0;i<30 && V.health>=1 && !V.open;i++) lock_tick(1.f/30);
    int jammed=V.health<1 && !V.open;
    /* Release the cylinder before changing angle: the limit is latched on press. */
    turn.buttons=0;
    for (int i=0;i<60 && V.lock>0;i++) lock_tick(1.f/30);
    V.angle=V.spot;
    turn.buttons=OSK_BTN_R;
    for (int i=0;i<60 && !V.open;i++) lock_tick(1.f/30);
    W.in=prev;
    return jammed && V.open>0 && V.lock==LOCK_ANGLE;
}
