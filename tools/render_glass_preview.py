#!/usr/bin/env python3
"""Render the production browser panels and rounded meshes using host SDL software rendering."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
src=(root/"browser.c").read_text()
def section(a,b,source=src):
    start=source.index(a)
    return source[start:source.index(b,start+len(a))]
glue=r'''
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "zilla_glass.h"
#include "glass_geometry.h"
#include "glass_pixels.h"
#define MAX(a,b) zg_max((a),(b))
#define MIN(a,b) zg_min((a),(b))
#define MAX_PATH_LENGTH 1024
#define DIR_UP "../"
typedef struct {int percent,charging;} Switch2BatteryState;
static int switch2GetBatteryState(Switch2BatteryState *b){b->percent=78;b->charging=0;return 0;}
enum {FILE_TYPE_ARCHIVE=1,FILE_TYPE_VPK,FILE_TYPE_PNG,FILE_TYPE_JPEG,FILE_TYPE_BMP,FILE_TYPE_MP3,FILE_TYPE_OGG};
typedef struct {const char *name; int is_folder,type,is_symlink; struct {const char *target_path;} *symlink;} FileListEntry;
static int palette,grid_view;
static SDL_Renderer *renderer;
static FT_Face font;
static float dpi=2;
static void vita2d_glass_fill(float x,float y,float w,float h,float r,unsigned a,unsigned b){
 if(zg_draw_rounded(renderer,x,y,w,h,r,a,b)<0){fprintf(stderr,"%s\n",SDL_GetError());exit(11);}
}
static const char* switch2ThemeName(int unused){(void)unused;return "Ocean Blue";}
static void vita2d_enable_clipping(void){}
static void vita2d_set_clip_rectangle(int x,int y,int r,int b){
 SDL_Rect rect={x,y,r-x,b-y};SDL_RenderSetClipRect(renderer,&rect);
}
static void vita2d_disable_clipping(void){SDL_RenderSetClipRect(renderer,NULL);}
static int utf8(const unsigned char **text){
 const unsigned char *p=*text;int c=*p++;
 if(c>=0xc2&&c<=0xdf&&p[0]>=128){c=((c&31)<<6)|(p[0]&63);p++;}
 else if(c>=0xe0&&c<=0xef&&p[0]&&p[1]){c=((c&15)<<12)|((p[0]&63)<<6)|(p[1]&63);p+=2;}
 else if(c>=128)c='?';
 *text=p;return c;
}
static float textCore(FT_Face f,int x,int y,unsigned color,float size,const char *label,int draw){
 FT_Set_Pixel_Sizes(f,0,zg_font_pixels(size,dpi));
 const unsigned char *p=(const unsigned char*)label;
 int advance=0;SDL_Color ink=zg_sdl_color(color);
 while(*p){
  unsigned c=utf8(&p);
  if(FT_Load_Char(f,c,draw?FT_LOAD_RENDER:FT_LOAD_DEFAULT))continue;
  FT_GlyphSlot g=f->glyph;
  if(draw&&g->bitmap.width&&g->bitmap.rows){
   const int w=g->bitmap.width,h=g->bitmap.rows;
   uint32_t *pixels=calloc((size_t)w*h,4);
   if(!pixels)exit(12);
   for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)
     pixels[yy*w+xx]=(color&0xffffff)|((unsigned)(g->bitmap.buffer[yy*g->bitmap.pitch+xx]*ink.a/255)<<24);
   SDL_Texture *img=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ABGR8888,SDL_TEXTUREACCESS_STATIC,w,h);
   SDL_UpdateTexture(img,NULL,pixels,w*4);SDL_SetTextureBlendMode(img,SDL_BLENDMODE_BLEND);
   SDL_FRect dst={zg_snap(x*dpi+advance+g->bitmap_left,dpi),zg_snap(y*dpi-g->bitmap_top,dpi),w/dpi,h/dpi};
   SDL_RenderCopyF(renderer,img,NULL,&dst);SDL_DestroyTexture(img);free(pixels);
  }
  advance+=g->advance.x>>6;
 }
 return advance/dpi;
}
static float vita2d_pgf_text_width(FT_Face f,float s,const char *t){return textCore(f,0,0,0,s,t,0);}
static void vita2d_pgf_draw_text(FT_Face f,int x,int y,unsigned c,float s,const char *t){textCore(f,x,y,c,s,t,1);}
'''
glue+=section("static const unsigned int accents[]","#define THEME_PREF")
glue+=section("static unsigned int glassMix(","static void drawGrid(void)")
glue+=section("static void drawListCell(","static void drawGlassList(")
glue+=r'''
struct {int length;} mark_list,copy_list;
static int touch_select;
static const char *vita_ip="192.0.2.10";
static unsigned vita_port=5000;
static int ftpvita_is_initialized(void){return 1;}
static int ftpvita_is_recovering(void){return 0;}
static void ftpvita_metrics_snapshot(unsigned *n,uint64_t *u,uint64_t *d){*n=1;*u=*d=0;}
static void ftpvita_metrics_rates(uint64_t *u,uint64_t *d){*u=8123492;*d=6552598;}
static ZgLayout preview_layout;
static ZgLayout browserLayout(void){return preview_layout;}
'''
glue+=r'''
#include "zilla_popup.h"
#include "zilla_usb_display.h"
static void vita2d_draw_rectangle(float x,float y,float w,float h,unsigned c){vita2d_glass_fill(x,y,w,h,0,c,c);}
enum {NO, CANCEL, YES, OK, PAD_CANCEL, PAD_ENTER};
enum {SCE_MSG_DIALOG_MODE_PROGRESS_BAR=1,SCE_MSG_DIALOG_BUTTON_TYPE_NONE=0,SCE_MSG_DIALOG_BUTTON_TYPE_YESNO=2,
      SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL=3,SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL=4,SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE=1};
static int enter_button=1;
static const char *language_container[]={"No","Cancel","Yes","OK"};
static unsigned CONTEXT_MENU_FOCUS_COLOR=0xfff6d855,DIALOG_BG_COLOR=0xff38281c;
static struct {float x,y,width,height;int mode,buttonType,progress;char msg[512],info[64];} uncommon_dialog;
static float bx[2], by, bw, bh;
static int button_count,button_keys[2];
static int popupMeasure(const char *s){return vita2d_pgf_text_width(font,1,s);}
'''
glue+=section("static void popupText(","\n#endif", (root/"uncommon_dialog.c").read_text())
glue+=section("static void drawBackdrop(","static void drawControlHints(")
glue+=section("static void drawControlHints(","\n#endif\n\nint browserMain")

glue+=r'''
int main(int argc,char **argv){
 if(argc!=4)return 2;
 FT_Library ft; if(FT_Init_FreeType(&ft)||FT_New_Face(ft,argv[2],0,&font))return 3;
 const FileListEntry fixtures[]={
  {"../",1,0,0,0},{"Documents",1,0,0,0},{"Screenshots",1,0,0,0},{"Switch projects",1,0,0,0},
  {"backup_2026-12.zip",0,FILE_TYPE_ARCHIVE,0,0},{"Landscape-preview.png",0,FILE_TYPE_PNG,0,0},
  {"Theme concept.ogg",0,FILE_TYPE_OGG,0,0},{"Notes.txt",0,0,0,0},{"Release Drafts",1,0,0,0},
  {"NAS guide and release notes.txt",0,0,0,0},{"Travel photo.jpg",0,FILE_TYPE_JPEG,0,0},{"Templates",1,0,0,0}
 };
 const int fixtureCount=sizeof(fixtures)/sizeof(fixtures[0]);
 for(int scene=0;scene<7;scene++){
  const int portrait=scene==2||scene==4,w=portrait?544:960,h=portrait?960:544;
  grid_view=scene!=1&&scene!=6;touch_select=scene!=1;mark_list.length=3;copy_list.length=1;
  preview_layout=zg_layout(w,h,portrait,grid_view);
  SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,w*2,h*2,32,SDL_PIXELFORMAT_ABGR8888);
  if(!surface)return 4;
  renderer=SDL_CreateSoftwareRenderer(surface);
  if(!renderer){fprintf(stderr,"%s\n",SDL_GetError());return 5;}
  SDL_RenderSetScale(renderer,2,2);
  SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
  const ZgLayout l=preview_layout;
  usb_view=(ZillaUsbView){.state=scene==5?ZUS_TRANSFER:scene==1?ZUS_READY:ZUS_WAITING,
     .direction=ZUD_TO_SWITCH,.max_packet=1024,.done=30ull<<30,.total=76ull<<30,.mib_s=107.2,.eta_seconds=439,
     .name="SwitchNest-archive.bin"};
  usb_owns_sd=scene==5||scene==1;
  drawBackdrop(l);drawBrowserChrome(l,scene==6?"Devices":"sdmc:/SwitchNest/Projects",scene==6?1:37,"",0);
  if(glassWidth(zilla_usb_label(ZUS_WAITING),.81f)>zg_header_usb(l).w-29)return 12;
  if(glassWidth("282.48 GB / 476.94 GB",.81f)>zg_list_info_width(l,0))return 13;
  if(scene==6){
   FileListEntry sd={"sdmc:/",1,0,0,0};
   drawListCell(l,0,&sd,1,0,0,"282.48 GB / 476.94 GB",NULL);
  }
  for(int i=0;scene!=6&&i<l.visible;i++){
   FileListEntry e=fixtures[(i+(scene==1?2:0))%fixtureCount];
   if(grid_view)drawGridCell(l,i,&e,i==5,i==1||i==5||i==8,touch_select);
   else drawListCell(l,i,&e,i==l.visible-1,i==6||i==l.visible-1,touch_select,e.is_folder?"Folder":"13.42 MiB","06 Dec 2026  04:50");
  }
  if(scene!=6)drawScrollbar(l,scene==1?zg_max_base(l,37)/2:0,37);
  drawControlHints();
  if(scene==5)drawUsbTransfer(l);
  else if(scene>=3&&scene<=4){
    SDL_SetRenderDrawColor(renderer,6,5,9,145);
    SDL_FRect veil={0,0,w,h};SDL_RenderFillRectF(renderer,&veil);
    uncommon_dialog.mode=portrait;
    uncommon_dialog.buttonType=portrait?SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL:SCE_MSG_DIALOG_BUTTON_TYPE_YESNO;
    uncommon_dialog.width=portrait?496:560;
    uncommon_dialog.height=portrait?235:180;
    uncommon_dialog.x=(w-uncommon_dialog.width)/2;
    uncommon_dialog.y=(h-uncommon_dialog.height)/2;
    uncommon_dialog.progress=64;
    snprintf(uncommon_dialog.msg,sizeof(uncommon_dialog.msg),"%s",portrait?"Copying selected files…":"Delete the selected items from the SD card?");
    snprintf(uncommon_dialog.info,sizeof(uncommon_dialog.info),"346.4 MiB / 540.0 MiB");
    zp_panel(uncommon_dialog.x,uncommon_dialog.y,uncommon_dialog.width,uncommon_dialog.height,16,
      CONTEXT_MENU_FOCUS_COLOR,DIALOG_BG_COLOR);
    drawGlassMessage();
    if(button_count!=(portrait?1:2)||button_keys[0]!=(portrait?PAD_CANCEL:PAD_ENTER))return 9;
    if(!portrait&&(button_keys[1]!=PAD_CANCEL||bx[0]+bw>=bx[1]))return 10;
  }
  SDL_RenderPresent(renderer);
  // Read back the focus rail in the final visible list row, right before scroll.
  if(scene==1){
   const ZgRect r=zg_cell(l,l.visible-1,0);
   const uint32_t *row=(uint32_t*)((char*)surface->pixels+(r.y+r.h/2)*2*surface->pitch);
   if((row[(r.x+4)*2]&0xffffff)!=(accents[palette]&0xffffff))return 6;
   const ZgRect folderRow=zg_cell(l,6,0), icon=zg_list_icon(folderRow), badge=zg_list_badge(folderRow);
   const int points[4]={icon.x+10,icon.y+11,badge.x+3,badge.y+8};
   for(int i=0;i<4;i+=2){
    const uint32_t *pixels=(uint32_t*)((char*)surface->pixels+points[i+1]*2*surface->pitch);
    unsigned c=pixels[points[i]*2];
    if(((c>>8)&255)<125 || ((c>>16)&255)<150)return 8;
   }
  }
  const char *names[]={"Grid","List","Portrait","Confirm","Progress","USB-Transfer","SD-Capacity"};
  char path[2048];snprintf(path,sizeof(path),"%s/%s.bmp",argv[3],names[scene]);
  if(SDL_SaveBMP(surface,path)<0)return 7;
  SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
 }
 FT_Done_Face(font);FT_Done_FreeType(ft);return 0;
}
'''
sdk=Path(os.environ["DEVKITPRO"])/"portlibs/switch/include"
out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"draw.c";path.write_text(glue)
    exe=path.with_name("render")
    subprocess.run(["cc","-std=c11","-O2","-I"+str(root/"switch2/include"),"-I"+str(root/"switch2/src"),
                    "-I"+str(sdk/"SDL2"),"-I"+str(sdk/"freetype2"),str(path),
                    "-l:libSDL2-2.0.so.0","-l:libfreetype.so.6","-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe),"host",str(root/"switch2/resources/NotoSans-Regular.ttf"),str(out)],check=True)
print("Actual SDL Glass geometry rendered in landscape Grid/List and portrait; checked focus, folder/checkmark spacing and confirm/progress button geometry.")
