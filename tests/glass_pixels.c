#include <assert.h>
#include <stdio.h>
#include "glass_pixels.h"
static void vita2d_glass_fill(float x,float y,float w,float h,float r,unsigned a,unsigned b) {
  (void)x;(void)y;(void)w;(void)h;(void)r;(void)a;(void)b;
}
#include "zilla_popup.h"
static int bytes(const char *s){return (int)strlen(s);}
int main(void){
  for(int d=1;d<=4;d++){
    float s;
    for(int q=1;q<=3;q++){
      int tw,th;zg_rotation_target(d*960,d*544,q,&tw,&th,&s);
      assert(s==d&&tw==d*(q%2?544:960)&&th==d*(q%2?960:544));
    }
    assert(zg_font_pixels(.8f,s)==16*d);
    assert(zg_font_pixels(1.15f,s)==23*d);
    assert(fabsf(zg_snap(115.7f,s)*s-116)<.0001f);
  }
  for(int q=1;q<=3;q++){
    int tw,th;float s;zg_rotation_target(1920,1080,q,&tw,&th,&s);
    assert((q%2?tw:th)==1080&&(q%2?th:tw)<=1920);
    assert(zg_font_pixels(.81f,s)==32);
  }
  char out[512];const char *r=zp_line("Select two folders",out,11,bytes);
  assert(!strcmp(out,"Select two")&&!strcmp(r,"folders"));
  r=zp_line("界界界A",out,4,bytes);
  assert(!strcmp(out,"界")&&!strcmp(r,"界界A"));
  r=zp_line("\nNext",out,20,bytes);
  assert(!strcmp(out,"")&&!strcmp(r,"Next"));
  r=zp_line("abcdefgh",out,1,bytes);
  assert(!strcmp(out,"a")&&!strcmp(r,"bcdefgh"));
  puts("Font pixel sizing, native rotation, pixel snapping and UTF-8 popup wrapping PASS");
}
