#include "picture.h"

static uint32_t le(const uint8_t *p) {
    return p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24;
}

static int ink(uint32_t rgb) {
    switch (rgb) {
    case 0: return 0;
    case 0xffffff: return 1;
    case 0xffff00: return 2;
    case 0xff0000: return 3;
    case 0x0000ff: return 5;
    case 0x00ff00: return 6;
    default: return -1;
    }
}

// 36 x 20 white patch in the portrait's upper right.
static int icon(int x, int y) {
    if (x>=31 && x<=33 && y>=7 && y<=12) return 0;
    if (x<2 || x>30 || y<2 || y>17) return 1;
    if (x<4 || x>28 || y<4 || y>15) return 0;
    return x>=6 && x<=9 && y>=6 && y<=13 ? 3 : 1;
}

bool decode(const uint8_t *b, size_t n, uint8_t *frame, bool reverse, bool mark) {
    if (n<54 || b[0]!='B' || b[1]!='M' || le(b+2)!=n || le(b+14)<40 ||
        le(b+18)!=480 || le(b+26)!=0x00180001 || le(b+30)!=0) return false;
    uint32_t off=le(b+10);
    int32_t h=(int32_t)le(b+22);
    if ((h!=800 && h!=-800) || off<54 || le(b+14)>off-14 ||
        off>n || n-off!=480*800*3 || (le(b+34) && le(b+34)!=n-off)) return false;
    const uint8_t *p=b+off;
    for (int row=0; row<800; row++) {
        int y=h>0 ? 799-row : row;
        for (int x=0; x<480; x++,p+=3) {
            int c=ink(p[0] | p[1]<<8 | p[2]<<16);
            if (c<0) return false;
            if (mark && x>=436 && x<472 && y>=8 && y<28) c=icon(x-436,y-8);
            int i=reverse ? (479-x)*800+y : x*800+799-y;
            uint8_t *q=frame+i/2;
            *q=(i&1) ? (*q&0xf0)|c : (*q&15)|(c<<4);
        }
    }
    return true;
}
