// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NS2XZILLA_GLASS_H
#define NS2XZILLA_GLASS_H
#include <stdint.h>
typedef struct { int x,y,w,h; } ZgRect;
typedef struct { int width,height,portrait,cols,rows,visible,dialogTop; ZgRect files,search,view,palette,clear; } ZgLayout;
static inline int zg_min(int a,int b){return a<b?a:b;}
static inline int zg_max(int a,int b){return a>b?a:b;}
static inline int zg_clamp(int n,int a,int b){return zg_min(zg_max(n,a),b);}
static inline int zg_hit(ZgRect a,float x,float y){return x>=a.x&&x<a.x+a.w&&y>=a.y&&y<a.y+a.h;}
enum { ZG_MARGIN=20, ZG_TOP=135, ZG_ROW=28, ZG_GAP=8 };
static inline ZgLayout zg_layout(int width,int height,int portrait,int grid){
  int footer=height-(portrait?146:74);
  int cols=grid?(portrait?3:4):1;
  ZgRect files={20,ZG_TOP,width-44,footer-ZG_TOP-8};
  int rows=grid?(portrait?6:3):zg_max(1,files.h/ZG_ROW);
  int paletteW=portrait?133:176,viewW=portrait?98:138;
  ZgRect p={20,49,paletteW,30}, v={width-24-viewW,49,viewW,30};
  ZgRect s={p.x+p.w+8,49,v.x-(p.x+p.w+16),30};
  return (ZgLayout){width,height,portrait,cols,rows,cols*rows,footer,files,s,v,p,{s.x+s.w-29,s.y,29,s.h}};
}
static inline int zg_max_base(ZgLayout l,int n){
  return zg_max(0,(n+l.cols-1)/l.cols-l.rows)*l.cols;
}
static inline void zg_focus(ZgLayout l,int n,int target,int *base,int *rel){
  if(n<=0){*base=*rel=0;return;}
  target=zg_clamp(target,0,n-1);
  int first=zg_clamp(*base,0,zg_max_base(l,n))/l.cols;
  int row=target/l.cols;
  if(row<first)first=row;
  if(row>=first+l.rows)first=row-l.rows+1;
  *base=first*l.cols;*rel=target-*base;
}
static inline void zg_scroll(ZgLayout l,int n,int asked,int *base,int *rel){
  int target=*base+*rel;
  *base=zg_clamp(asked,0,zg_max_base(l,n))/l.cols*l.cols;
  if(n<=0){*base=*rel=0;return;}
  target=zg_clamp(target,*base,zg_min(n-1,*base+l.visible-1));
  *rel=target-*base;
}
static inline ZgRect zg_cell(ZgLayout l,int i,int grid){
  if(!grid)return (ZgRect){l.files.x,l.files.y+i*ZG_ROW,l.files.w,ZG_ROW-2};
  int w=l.files.w/l.cols,h=l.files.h/l.rows;
  return (ZgRect){l.files.x+(i%l.cols)*w,l.files.y+(i/l.cols)*h,w-ZG_GAP,h-ZG_GAP};
}
static inline int zg_hit_row(ZgLayout l,int grid,int n,int base,float x,float y){
  if(!zg_hit(l.files,x,y))return -1;
  int col=grid?(int)(x-l.files.x)/(l.files.w/l.cols):0;
  int row=(int)(y-l.files.y)/(grid?l.files.h/l.rows:ZG_ROW);
  int i=row*l.cols+col;
  return col<l.cols&&row<l.rows&&base+i<n&&zg_hit(zg_cell(l,i,grid),x,y)?i:-1;
}
static inline ZgRect zg_grid_icon(ZgRect c){
  int s=zg_clamp(c.h-45,24,52);
  return (ZgRect){c.x+(c.w-s)/2,c.y+7,s,s};
}
static inline ZgRect zg_grid_badge(ZgRect c){return (ZgRect){c.x+c.w-26,c.y+6,18,18};}
static inline ZgRect zg_grid_label(ZgRect c){return (ZgRect){c.x+7,c.y+c.h-29,c.w-14,22};}
/* Single top-bar alignment, independent of dates, orientation and theme. */
static inline ZgRect zg_header_battery(ZgLayout l){return (ZgRect){l.width-59,18,32,14};}
/* Scanline geometry for a controller-independent battery charge glyph. */
enum { ZG_BOLT_ROWS=10 };
static inline ZgRect zg_battery_bolt_row(ZgRect b,int row){
  static const int left[ZG_BOLT_ROWS]={6,5,4,3,2,1,4,3,3,2};
  static const int width[ZG_BOLT_ROWS]={1,2,3,3,8,8,4,4,2,1};
  return (ZgRect){b.x+(b.w-10)/2+left[row],b.y+(b.h-ZG_BOLT_ROWS)/2+row,width[row],1};
}
static inline ZgRect zg_header_usb(ZgLayout l){return (ZgRect){l.width-312,13,234,24};}
static inline int zg_list_info_width(ZgLayout l,int show_date){
  return show_date?(l.portrait?72:120):(l.portrait?204:230);
}
static inline ZgRect zg_list_icon(ZgRect r){return (ZgRect){r.x+12,r.y+3,20,20};}
static inline ZgRect zg_list_badge(ZgRect r){return (ZgRect){r.x+r.w-27,r.y+4,18,18};}
static inline ZgRect zg_action(ZgLayout l,int slot){
  int cols=l.portrait?3:6,gap=5;
  int step=(l.width-2*ZG_MARGIN+gap)/cols;
  return (ZgRect){ZG_MARGIN+(slot%cols)*step,l.dialogTop+(l.portrait?47:30)+(slot/cols)*39,step-gap,l.portrait?34:32};
}
static inline int zg_action_at(ZgLayout l,float x,float y){
  for(int i=0;i<6;i++)if(zg_hit(zg_action(l,i),x,y))return i;
  return -1;
}
#endif
