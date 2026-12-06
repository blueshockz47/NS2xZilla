// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NS2XZILLA_POPUP_H
#define NS2XZILLA_POPUP_H
#include <stdio.h>
#include <string.h>

static inline unsigned zp_mix(unsigned a,unsigned b,unsigned t) {
  unsigned out=0;
  for(unsigned i=0;i<32;i+=8)
    out|=((((a>>i)&255)*(255-t)+((b>>i)&255)*t+127)/255)<<i;
  return out;
}

static inline void zp_panel(float x,float y,float w,float h,float r,unsigned accent,unsigned base) {
  if(w<=2||h<=2)return;
  base|=0xff000000;
  vita2d_glass_fill(x,y+5,w,h,r,0x64000000,0x20000000);
  vita2d_glass_fill(x,y,w,h,r,zp_mix(accent,0xfffcf8f3,69),zp_mix(base,accent,104));
  vita2d_glass_fill(x+1,y+1,w-2,h-2,r-1,zp_mix(base,0xffebd8c6,39),zp_mix(base,0xff1a100b,117));
}
static inline void zp_chip(float x,float y,float w,float h,unsigned accent,unsigned base,int primary) {
  if(w<=2||h<=2)return;
  unsigned top=primary?zp_mix(base,accent,108):zp_mix(base,0xffe6d6c6,37);
  vita2d_glass_fill(x,y,w,h,9,primary?accent:zp_mix(base,accent,70),zp_mix(base,accent,45));
  vita2d_glass_fill(x+1,y+1,w-2,h-2,8,top,zp_mix(top,base,99));
}
static inline void zp_progress(float x,float y,float w,int percent,unsigned accent,unsigned base) {
  if(percent<0)percent=0;
  if(percent>100)percent=100;
  vita2d_glass_fill(x,y,w,8,4,zp_mix(base,0xff000000,90),zp_mix(base,0xff010000,151));
  if(percent>0)vita2d_glass_fill(x,y,w*percent/100.0f,8,4,zp_mix(accent,0xfffefefe,115),accent);
}

/* Read one line without modifying the source or splitting UTF-8. A long
   unbroken filename can wrap at a codepoint. Caller provides final clipping. */
typedef int (*ZpMeasure)(const char *);
static inline const char *zp_line(const char *s,char line[512],int width,ZpMeasure measure) {
  size_t end=0,space=0,valid=0;
  while(s[end]&&s[end]!='\n'&&end<507) {
    size_t start=end++;
    while(((unsigned char)s[end]&0xc0)==0x80&&end<507)end++;
    memcpy(line,s,end);line[end]=0;
    if(measure(line)>width) {
      end=space?space:(valid?valid:end);
      break;
    }
    valid=end;
    if(s[start]==' ')space=start;
  }
  memcpy(line,s,end);line[end]=0;s+=end;
  if(*s=='\n')return s+1;
  while(*s==' ')s++;
  return s;
}
#endif
