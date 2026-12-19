#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "picture.h"

static uint8_t bmp[BMP_BYTES], frame[FRAME_BYTES];
static void put(unsigned off,uint32_t val) {
    for(int i=0;i<4;i++) bmp[off+i]=val>>(8*i);
}
static int pixel(int x,int y) {
    return (frame[y*400+x/2]>>(x%2 ? 0 : 4))&15;
}
int main(int argc,char **argv) {
    assert(delay_seconds(true,false,3,12345)==180);
    assert(delay_seconds(false,false,3,0)==600);
    assert(delay_seconds(false,true,3,0)==3600);
    assert(delay_seconds(true,true,0,86399)==1);
    assert(delay_seconds(true,true,0,0)==86400);
    assert(delay_seconds(true,true,0,600)==85800);
    assert(battery_mark(20,false) && battery_mark(0,false));
    assert(!battery_mark(21,false) && !battery_mark(20,true));
    bmp[0]='B'; bmp[1]='M'; put(2,sizeof bmp); put(10,54); put(14,40);
    put(18,480); put(22,800); put(26,0x180001);
    // BGR lower left: red, green, blue, yellow, white, black.
    uint8_t colors[]={0,0,255,0,255,0,255,0,0,0,255,255,255,255,255,0,0,0};
    memcpy(bmp+54,colors,sizeof colors);
    assert(decode(bmp,sizeof bmp,frame,false,false));
    int expected[]={3,6,5,2,1,0};
    for(int i=0;i<6;i++) assert(pixel(0,i)==expected[i]);
    assert(pixel(1,0)==0);
    assert(decode(bmp,sizeof bmp,frame,true,false));
    assert(pixel(799,479)==3);
    put(22,-800);
    assert(decode(bmp,sizeof bmp,frame,false,true));
    assert(pixel(799,0)==3 && pixel(791,436)==1 && pixel(785,442)==3);
    assert(!decode(bmp,sizeof bmp-1,frame,false,false));
    bmp[54]=7;
    assert(!decode(bmp,sizeof bmp,frame,false,false));
    bmp[54]=0;
    put(30,1); assert(!decode(bmp,sizeof bmp,frame,false,false));
    put(30,0); put(10,0xffffffff); assert(!decode(bmp,sizeof bmp,frame,false,false));
    put(10,54); put(18,800); assert(!decode(bmp,sizeof bmp,frame,false,false));
    put(18,480); put(26,0x200001); assert(!decode(bmp,sizeof bmp,frame,false,false));
    if(argc==2) {
        FILE *f=fopen(argv[1],"rb");
        assert(f && fread(bmp,1,sizeof bmp,f)==sizeof bmp && fgetc(f)==EOF);
        fclose(f);
        assert(decode(bmp,sizeof bmp,frame,false,false));
        puts("today.bmp OK");
    }
    puts("tests OK");
}
