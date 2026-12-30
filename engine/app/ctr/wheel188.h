/* Keep the map, north and pins fixed. Only the rim and side symbols move. */
static int wheel188;
static int wheel_step188;
static bool wheel_held188;
static void line188(int x,int y,int u,int v,u32 c) {
    int a=abs(u-x),b=-abs(v-y),sx=x<u?1:-1,sy=y<v?1:-1,err=a+b;
    for (;;) {
        rect83(x,y,1,1,c);
        if (x==u && y==v) break;
        int k=2*err;
        if (k>=b) {err+=b; x+=sx;}
        if (k<=a) {err+=a; y+=sy;}
    }
}
static void symbol188(int x,int y,bool bag,u32 c) {
    for (int s=-1;s<=1;s+=2) {
        if (bag) {
            line188(x,y-20,x+s*5,y-20,c);
            line188(x+s*5,y-20,x+s*7,y-14,c);
            line188(x,y-14,x+s*12,y-14,c);
            line188(x+s*12,y-14,x+s*16,y-10,c);
            line188(x+s*16,y-10,x+s*16,y+16,c);
            line188(x+s*16,y+16,x+s*12,y+20,c);
            line188(x,y+20,x+s*12,y+20,c);
            line188(x+s*16,y-5,x,y+3,c);
            line188(x+s*16,y,x+s*20,y+4,c);
            line188(x+s*20,y+4,x+s*20,y+14,c);
            line188(x+s*20,y+14,x+s*16,y+14,c);
            rect83(x+s*8,y+1,1,12,c); rect83(x+s*8-2,y+7,5,2,c);
        } else {
            line188(x,y-23,x+s*4,y-10,c);
            line188(x+s*4,y-10,x+s*10,y-6,c);
            line188(x+s*10,y-6,x+s*4,y-3,c);
            line188(x+s*4,y-3,x,y+10,c);
            line188(x+s*2,y+21,x+s*16,y+11,c);
            line188(x+s*16,y+11,x+s*21,y-3,c);
            line188(x+s*21,y-3,x+s*9,y+6,c);
            line188(x+s*16,y+11,x+s*6,y+11,c);
            rect83(x+s*14,y-18,1,8,c); rect83(x+s*14-3,y-15,7,1,c);
        }
    }
    for (int r=1;r<4;r++) diamond83(x,y+(bag?2:-6),r,c);
}
static void wheel_draw188(void) {
    int dx=wheel188==MAGIC83?-1:wheel188==ITEMS83?1:0;
    int dy=wheel188==SKILLS83?-1:wheel188==MAP83?1:0;
    int x=160+dx*wheel_step188*2,y=105+dy*wheel_step188;
    /* Fixed inner bezel; leave the moving ring attached to the gesture. */
    for (int j=-40;j<=40;j++) {
        int k=(int)(sqrtf(57*57-j*j)+.5f);
        for (int s=-1;s<=1;s+=2) {
            rect83(160+s*k,105+j,1,1,0xc0c5c1);
            rect83(160+j,105+s*k,1,1,0xc0c5c1);
        }
    }
    static const int ticks[][2]={{0,59},{8,58},{15,57},{23,55},{30,51},{36,47},{42,42}};
    for (int i=0;i<7;i++) for (int u=-1;u<=1;u+=2) for (int v=-1;v<=1;v+=2) {
        int a=ticks[i][0],b=ticks[i][1];
        rect83(160+u*a,105+v*b,1,1,silver83);
        rect83(160+u*b,105+v*a,1,1,silver83);
    }
    for (int j=-61;j<=61;j++) {
        int k=(int)(sqrtf(3721-j*j)+.5f);
        for (int s=-1;s<=1;s+=2) {
            rect83(x+s*k,y+j,1,1,s==dx?white83:0x89949c);
            rect83(x+j,y+s*k,1,1,s==dy?white83:0x89949c);
        }
    }
    for (int s=-1;s<=1;s+=2) {
        int side=s<0?MAGIC83:ITEMS83,vert=s<0?SKILLS83:MAP83;
        u32 c=wheel188 && wheel188!=side?0x7d858b:white83;
        int mid=160+s*113+dx*wheel_step188;
        symbol188(mid,91,s>0,c);
        small189(mid-44,122,88,c,title83(side),true);
        rect83(mid-22,145,16,1,c); rect83(mid+7,145,16,1,c);
        diamond83(mid,145,3,c);
        diamond83(x+s*61,y,s==dx?6:4,c);
        if (s==dx) {
            diamond83(x+s*61,y,3,c);
            line188(x+s*71,y-5,x+s*76,y,c);
            line188(x+s*71,y+5,x+s*76,y,c);
        }
        c=wheel188 && wheel188!=vert?0x7d858b:white83;
        diamond83(x,y+s*61,2,c);
        small189(102+dx*wheel_step188,s<0?25:168,116,c,title83(vert),true);
    }
}
static int direction188(touchPosition t) {
    int x=t.px-160,y=t.py-105;
    if (t.py>185 || x*x+y*y<24*24) return 0;
    return abs(x)>abs(y)?(x<0?MAGIC83:ITEMS83):(y<0?SKILLS83:MAP83);
}
