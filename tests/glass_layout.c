// SPDX-License-Identifier: GPL-3.0-or-later
#include "zilla_glass.h"
#include <assert.h>
#include <stdio.h>
static int intersects(ZgRect a,ZgRect b){
  return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;
}
static void check(ZgLayout l,int grid){
  for(int n=0;n<640;n++){
    int base=0,rel=0;
    for(int idx=-1;idx<=n;idx++){
      zg_focus(l,n,idx,&base,&rel);
      assert(rel>=0&&rel<l.visible&&base>=0&&base<=zg_max_base(l,n)&&base%l.cols==0);
      if(!n){assert(!base&&!rel);continue;}
      int target=zg_clamp(idx,0,n-1);
      assert(base+rel==target);
      ZgRect cell=zg_cell(l,rel,grid);
      assert(cell.y+cell.h<=l.dialogTop&&cell.x+cell.w<=l.width-20);
      assert(zg_hit_row(l,grid,n,base,cell.x+cell.w*.5,cell.y+cell.h*.5)==rel);
      if(grid){
        assert(!intersects(zg_grid_icon(cell),zg_grid_badge(cell)));
        assert(!intersects(zg_grid_label(cell),zg_grid_badge(cell)));
        assert(!intersects(zg_grid_label(cell),zg_grid_icon(cell)));
      }else{
        ZgRect icon=zg_list_icon(cell),badge=zg_list_badge(cell);
        assert(!intersects(icon,badge)&&badge.x>icon.x+icon.w);
        assert(zg_hit(cell,icon.x+icon.w/2,icon.y+icon.h/2)&&zg_hit(cell,badge.x+badge.w/2,badge.y+badge.h/2));
      }
    }
    for(int jump=-1;jump<=n+2;jump+=3){
      zg_scroll(l,n,jump,&base,&rel);
      assert(base>=0&&base<=zg_max_base(l,n)&&base%l.cols==0);
      assert(rel>=0&&rel<l.visible&&(!n||base+rel<n));
    }
  }
  for(int i=0;i<6;i++){
    const ZgRect a=zg_action(l,i);
    assert(zg_action_at(l,a.x+a.w/2,a.y+a.h/2)==i);
    for(int j=0;j<i;j++)assert(!intersects(a,zg_action(l,j)));
  }
  assert(!intersects(l.view,l.search)&&!intersects(l.palette,l.search));
  const ZgRect usb=zg_header_usb(l),battery=zg_header_battery(l);
  assert(usb.x+usb.w+12<=battery.x&&usb.y+usb.h/2==battery.y+battery.h/2);
  for(int row=0;row<ZG_BOLT_ROWS;row++){
    ZgRect bolt=zg_battery_bolt_row(battery,row);
    assert(bolt.w>0&&bolt.x-1>battery.x&&bolt.x+bolt.w+1<battery.x+battery.w);
    assert(bolt.y-1>battery.y&&bolt.y+bolt.h+1<battery.y+battery.h);
  }
  assert(usb.x>=200&&battery.x+battery.w+3<l.width-16&&!intersects(l.view,usb));
  assert(zg_list_info_width(l,0)>=200&&zg_list_info_width(l,0)>zg_list_info_width(l,1));
}
int main(void){
  for(int portrait=0;portrait<=1;portrait++){
    const int w=portrait?544:960,h=portrait?960:544;
    ZgLayout list=zg_layout(w,h,portrait,0),grid=zg_layout(w,h,portrait,1);
    check(list,0);check(grid,1);
    int base=0,rel=0;
    zg_focus(grid,68,31,&base,&rel);
    zg_focus(list,68,base+rel,&base,&rel);
    assert(base+rel==31&&rel<list.visible);
    zg_focus(list,68,0,&base,&rel);zg_focus(list,68,-1,&base,&rel);
    assert(base==0&&rel==0);
    zg_focus(list,3,200,&base,&rel);assert(base==0&&rel==2);
  }
  puts("Grid and List artwork/checkmark separation; List focus, scrolling, refresh/rotation clamps and toolbar touch geometry PASS");
}
