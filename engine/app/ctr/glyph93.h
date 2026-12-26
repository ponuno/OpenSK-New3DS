#pragma once

/* The CTR atlases use CP1251 followed by U+00A0..017F. Consume a whole
 * UTF-8 character even for missing glyphs, so wrapping never splits it. */
static int glyph83(const char **s) {
    unsigned c=(unsigned char)*(*s)++;
    if (c<128) return c;
    if (c<0xc2 || c>0xf4) return '?';
    int n=c<0xe0?1:c<0xf0?2:3;
    c&=63u>>n;
    for (int i=0;i<n;i++) {
        unsigned b=(unsigned char)**s;
        if ((b&192)!=128) return '?';
        (*s)++;
        c=c*64+(b&63);
    }
    if (c>=0x410 && c<=0x44f) return 192+c-0x410;
    if (c==0x401 || c==0x451) return c==0x401?168:184;
    if (c>=0xa0 && c<=0x17f) return 256+c-0xa0;
    switch (c) {
    case 0x2013: return 150;
    case 0x2014: return 151;
    case 0x2018: return 145;
    case 0x2019: return 146;
    case 0x201c: return 147;
    case 0x201d: return 148;
    case 0x201e: return 132;
    case 0x2026: return 133;
    default: return '?';
    }
}
