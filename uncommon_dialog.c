/*
  VitaShell
  Copyright (C) 2015-2018, TheFloW

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.

  Modified for Switch 2: no QR camera view.
*/

#include "main.h"
#include "init.h"
#include "theme.h"
#include "language.h"
#include "utils.h"
#include "uncommon_dialog.h"
#include "qr.h"
#ifdef __SWITCH2__
#include <switch2_platform.h>
#include "zilla_popup.h"
static int popupMeasure(const char *s){return (int)pgf_text_width(s);}
static float bx[2], by, bw, bh;
static int button_count, button_keys[2];

#endif

typedef struct {
  int dialog_status;
  int status;
  int mode;
  int buttonType;
  int buttonId;
  char msg[512];
  char info[64];
  float x;
  float y;
  float width;
  float height;
  float scale;
  int progress;
} UncommonDialog;

static UncommonDialog uncommon_dialog;
#ifdef __SWITCH2__
void uncommonDialogTap(float x,float y) {
  if(uncommon_dialog.dialog_status!=UNCOMMON_DIALOG_OPENED || uncommon_dialog.status!=SCE_COMMON_DIALOG_STATUS_RUNNING) return;
  for(int i=0;i<button_count;i++) if(x>=bx[i] && x<bx[i]+bw && y>=by && y<by+bh) { pressed_pad[button_keys[i]]=1; break; }
}
#endif

static void calculateDialogBoxSize() {
#ifdef __SWITCH2__
  int progress=uncommon_dialog.mode==SCE_MSG_DIALOG_MODE_PROGRESS_BAR;
  uncommon_dialog.width=SCREEN_WIDTH<608?SCREEN_WIDTH-48:560;
  char line[512];
  const char *rest=uncommon_dialog.msg;
  int lines=0;
  for(;*rest&&lines<6;lines++)rest=zp_line(rest,line,(int)uncommon_dialog.width-50,popupMeasure);
  if(progress)lines=2;
  if(lines<1)lines=1;
  uncommon_dialog.height=86+lines*25+(progress?55:0)+
      (uncommon_dialog.buttonType!=SCE_MSG_DIALOG_BUTTON_TYPE_NONE?44:0);
  uncommon_dialog.x=(SCREEN_WIDTH-uncommon_dialog.width)/2;
  uncommon_dialog.y=(SCREEN_HEIGHT-uncommon_dialog.height)/2;
  uncommon_dialog.scale=0;
#else
  int len = strlen(uncommon_dialog.msg);
  char *string = uncommon_dialog.msg;
  float text_width = 0;
  
  // Get width and height
  uncommon_dialog.width = 0.0f;
  uncommon_dialog.height = 0.0f;

  int i;
  for (i = 0; i < len + 1; i++) {
    if (uncommon_dialog.msg[i] == '\n') {
      uncommon_dialog.msg[i] = '\0';

      float width = pgf_text_width(string);
      if (width > uncommon_dialog.width)
        uncommon_dialog.width = width;
      
      uncommon_dialog.msg[i] = '\n';

      string = uncommon_dialog.msg + i;
    }

    if (uncommon_dialog.msg[i] == '\0') {
      float width = pgf_text_width(string);
      if (width > uncommon_dialog.width)
        uncommon_dialog.width = width;
    }

    char tmp = uncommon_dialog.msg[i + 1];
    uncommon_dialog.msg[i + 1] = '\0';
    text_width = pgf_text_width(uncommon_dialog.msg);
    uncommon_dialog.msg[i + 1] = tmp;

    if (text_width > UNCOMMON_DIALOG_MAX_WIDTH) {
      int lastSpace = i - 1;
      while (uncommon_dialog.msg[lastSpace] != ' ' && uncommon_dialog.msg[lastSpace] != '\n' && lastSpace > 0)
        lastSpace--;
      
      if (lastSpace == 0 || uncommon_dialog.msg[lastSpace] == '\n') {
        memmove(uncommon_dialog.msg + i + 1, uncommon_dialog.msg + i, strlen(uncommon_dialog.msg) - (i + 1));
        uncommon_dialog.msg[i] = '\n';
      } else {
        uncommon_dialog.msg[lastSpace] = '\n';
      }
      
      uncommon_dialog.width = text_width;
      string = uncommon_dialog.msg + i;
    }    
  }

  uncommon_dialog.height += FONT_Y_SPACE;
  for (i = 0; uncommon_dialog.msg[i]; i++)
    uncommon_dialog.height += FONT_Y_SPACE * (uncommon_dialog.msg[i] == '\n');
  
  // Margin
  uncommon_dialog.width += 2.0f * SHELL_MARGIN_X;
  uncommon_dialog.height += 2.0f * SHELL_MARGIN_Y;

  // Progress bar box width
  if (uncommon_dialog.mode == SCE_MSG_DIALOG_MODE_PROGRESS_BAR) {
    uncommon_dialog.width = UNCOMMON_DIALOG_PROGRESS_BAR_BOX_WIDTH;
    uncommon_dialog.height += 2.0f * FONT_Y_SPACE;
  }
  
  if (uncommon_dialog.mode == MSG_DIALOG_MODE_QR_SCAN) {
    uncommon_dialog.width = CAM_WIDTH + 30;
    uncommon_dialog.height += CAM_HEIGHT;
  }
  
  // More space for buttons
  if (uncommon_dialog.buttonType != SCE_MSG_DIALOG_BUTTON_TYPE_NONE)
    uncommon_dialog.height += 2.0f * FONT_Y_SPACE;

  // Position
  uncommon_dialog.x = ALIGN_CENTER(SCREEN_WIDTH, uncommon_dialog.width);
  uncommon_dialog.y = ALIGN_CENTER(SCREEN_HEIGHT, uncommon_dialog.height);

  // Align
  int y_n = (int)((float)(uncommon_dialog.y - 2.0f) / FONT_Y_SPACE);
  uncommon_dialog.y = (float)y_n * FONT_Y_SPACE + 2.0f;

  // Scale
  uncommon_dialog.scale = 0;
#endif
}

int sceMsgDialogInit(const SceMsgDialogParam *param) {
  if (!param)
    return VITASHELL_ERROR_ILLEGAL_ADDR;

  memset(&uncommon_dialog, 0, sizeof(UncommonDialog));
#ifdef __SWITCH2__
  button_count=0;
#endif

  switch (param->mode) {
    case SCE_MSG_DIALOG_MODE_USER_MSG:
    {
      if (!param->userMsgParam || !param->userMsgParam->msg)
        return VITASHELL_ERROR_ILLEGAL_ADDR;

      strncpy(uncommon_dialog.msg, (char *)param->userMsgParam->msg, sizeof(uncommon_dialog.msg) - 1);
      uncommon_dialog.buttonType = param->userMsgParam->buttonType;
      break;
    }
    
    case SCE_MSG_DIALOG_MODE_PROGRESS_BAR:
    {
      if (!param->progBarParam || !param->progBarParam->msg)
        return VITASHELL_ERROR_ILLEGAL_ADDR;

      strncpy(uncommon_dialog.msg, (char *)param->progBarParam->msg, sizeof(uncommon_dialog.msg) - 1);
      uncommon_dialog.buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL;
      break;
    }
    
    case MSG_DIALOG_MODE_QR_SCAN:
    {
      strncpy(uncommon_dialog.msg, (char *)param->userMsgParam->msg, sizeof(uncommon_dialog.msg) - 1);
       uncommon_dialog.buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL;
      break;
    }
    
    default:
      return VITASHELL_ERROR_INVALID_ARGUMENT;
  }

  uncommon_dialog.dialog_status = UNCOMMON_DIALOG_OPENING;
  uncommon_dialog.mode = param->mode;
  uncommon_dialog.status = SCE_COMMON_DIALOG_STATUS_RUNNING;

  calculateDialogBoxSize();

  return 0;
}

SceCommonDialogStatus sceMsgDialogGetStatus(void) {
  if (uncommon_dialog.status == SCE_COMMON_DIALOG_STATUS_RUNNING) {
    switch (uncommon_dialog.buttonType) {
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK:
      {
        if (pressed_pad[PAD_ENTER]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
          uncommon_dialog.buttonId = SCE_MSG_DIALOG_BUTTON_ID_OK;
        }

        break;
      }
      
      case SCE_MSG_DIALOG_BUTTON_TYPE_YESNO:
      {
        if (pressed_pad[PAD_ENTER]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
          uncommon_dialog.buttonId = SCE_MSG_DIALOG_BUTTON_ID_YES;
        }

        if (pressed_pad[PAD_CANCEL]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
          uncommon_dialog.buttonId = SCE_MSG_DIALOG_BUTTON_ID_NO;
        }

        break;
      }
      
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL:
      {
        if (pressed_pad[PAD_ENTER]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
          uncommon_dialog.buttonId = SCE_MSG_DIALOG_BUTTON_ID_YES;
        }

        if (pressed_pad[PAD_CANCEL]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
          uncommon_dialog.buttonId = SCE_MSG_DIALOG_BUTTON_ID_NO;
        }

        break;
      }
      
      case SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL:
      {
        if (pressed_pad[PAD_CANCEL]) {
          uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
        }

        break;
      }
    }
  }

  return uncommon_dialog.status;
}

int sceMsgDialogClose(void) {
  if (uncommon_dialog.status != SCE_COMMON_DIALOG_STATUS_RUNNING)
    return VITASHELL_ERROR_NOT_RUNNING;

  uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSING;
  return 0;
}

int sceMsgDialogTerm(void) {
  if (uncommon_dialog.status == SCE_COMMON_DIALOG_STATUS_NONE)
    return VITASHELL_ERROR_NOT_RUNNING;

  uncommon_dialog.status = SCE_COMMON_DIALOG_STATUS_NONE;
  return 0;
}

int sceMsgDialogGetResult(SceMsgDialogResult *result) {
  if (!result)
    return VITASHELL_ERROR_ILLEGAL_ADDR;

  result->buttonId = uncommon_dialog.buttonId;
  return 0;
}

int sceMsgDialogProgressBarSetInfo(SceMsgDialogProgressBarTarget target, const SceChar8 *barInfo) {
  strncpy(uncommon_dialog.info, (char *)barInfo, sizeof(uncommon_dialog.info) - 1);
  return 0;
}

int sceMsgDialogProgressBarSetMsg(SceMsgDialogProgressBarTarget target, const SceChar8 *barMsg) {
  strncpy(uncommon_dialog.msg, (char *)barMsg, sizeof(uncommon_dialog.msg) - 1);
  return 0;
}

int sceMsgDialogProgressBarSetValue(SceMsgDialogProgressBarTarget target, SceUInt32 rate) {
  if (rate > 100)
    return VITASHELL_ERROR_INVALID_ARGUMENT;

  uncommon_dialog.progress = rate;
  return 0;
}

#ifdef __SWITCH2__
static void popupText(float x,float y,float w,float scale,unsigned color,const char *label,int center) {
  int textw=vita2d_pgf_text_width(font,scale,label);
  vita2d_enable_clipping();
  vita2d_set_clip_rectangle(x,y,x+w,y+26);
  vita2d_pgf_draw_text(font,x+(center&&textw<w?(w-textw)/2:0),y+20,color,scale,label);
  vita2d_disable_clipping();
}
static void drawGlassMessage(void) {
  const float x=uncommon_dialog.x,y=uncommon_dialog.y,w=uncommon_dialog.width,h=uncommon_dialog.height;
  const unsigned ac=CONTEXT_MENU_FOCUS_COLOR,base=DIALOG_BG_COLOR,ink=0xfffaf7f0,sub=0xffe2d6c8;
  const int type=uncommon_dialog.buttonType;
  const int progress=uncommon_dialog.mode==SCE_MSG_DIALOG_MODE_PROGRESS_BAR;
  const int two=type==SCE_MSG_DIALOG_BUTTON_TYPE_YESNO||type==SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL;
  const char *title=progress?"File operation":two?"Confirm action":"NS2xZilla";
  vita2d_glass_fill(x+22,y+21,4,22,2,0xfffaf8f3,ac);
  popupText(x+35,y+19,w-58,1.14f,ink,title,0);
  vita2d_glass_fill(x+22,y+55,w-44,1,0,zp_mix(base,ac,74),zp_mix(base,ac,35));

  char msg[512],line[512];
  memcpy(msg,uncommon_dialog.msg,sizeof(msg)-1);msg[sizeof(msg)-1]=0;
  const char *rest=msg;
  float textY=y+66;
  const int lines=progress?2:(int)((h-86-(type!=SCE_MSG_DIALOG_BUTTON_TYPE_NONE?44:0))/25);
  for(int i=0;*rest&&i<lines;i++){
    rest=zp_line(rest,line,(int)w-50,popupMeasure);
    if(i==lines-1&&*rest)strcat(line,"…");
    popupText(x+23,textY,w-46,1.0f,ink,line,0);
    textY+=25;
  }
  if(progress){
    const float barY=y+116;
    char pct[16],info[64];
    int value=uncommon_dialog.progress;
    snprintf(pct,sizeof(pct),"%d%%",value);
    memcpy(info,uncommon_dialog.info,sizeof(info)-1);info[sizeof(info)-1]=0;
    popupText(x+23,barY,w-105,.87f,sub,info,0);
    popupText(x+w-70,barY,48,.94f,ink,pct,1);
    zp_progress(x+23,barY+31,w-46,value,ac,base);
  }
  button_count=type==SCE_MSG_DIALOG_BUTTON_TYPE_NONE?0:two?2:1;
  bw=(w-60)/2;bh=36;by=y+h-52;
  for(int b=0;b<button_count;b++){
    int negative=type==SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL||b==1;
    const char *label=negative?(type==SCE_MSG_DIALOG_BUTTON_TYPE_YESNO?language_container[NO]:language_container[CANCEL]):
                               (type==SCE_MSG_DIALOG_BUTTON_TYPE_YESNO?language_container[YES]:language_container[OK]);
    bx[b]=button_count==2?x+24+b*(bw+12):x+w-bw-24;
    button_keys[b]=negative?PAD_CANCEL:PAD_ENTER;
    zp_chip(bx[b],by,bw,bh,ac,base,!negative&&!two);
    vita2d_glass_fill(bx[b]+10,by+7,22,22,7,zp_mix(base,ac,104),zp_mix(base,ac,58));
    const int circle=enter_button==SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;
    popupText(bx[b]+10,by+6,22,.80f,ink,negative?(circle?"B":"A"):(circle?"A":"B"),1);
    popupText(bx[b]+43,by+6,bw-51,.95f,ink,label,0);
  }
}
#endif

int drawUncommonDialog() {
  if (uncommon_dialog.status == SCE_COMMON_DIALOG_STATUS_NONE)
    return 0;

  // Dialog background
#ifdef __SWITCH2__
  const int fully_open=uncommon_dialog.dialog_status==UNCOMMON_DIALOG_OPENED;
  float w=uncommon_dialog.width*uncommon_dialog.scale,h=uncommon_dialog.height*uncommon_dialog.scale;
  float x=uncommon_dialog.x+(uncommon_dialog.width-w)/2,y=uncommon_dialog.y+(uncommon_dialog.height-h)/2;
  vita2d_draw_rectangle(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,0x91090506);
  zp_panel(x,y,w,h,16,CONTEXT_MENU_FOCUS_COLOR,DIALOG_BG_COLOR);
#else
  vita2d_draw_texture_scale_rotate_hotspot(dialog_image, uncommon_dialog.x + uncommon_dialog.width / 2.0f,
                                           uncommon_dialog.y + uncommon_dialog.height / 2.0f,
                                           uncommon_dialog.scale * (uncommon_dialog.width / vita2d_texture_get_width(dialog_image)),
                                           uncommon_dialog.scale * (uncommon_dialog.height / vita2d_texture_get_height(dialog_image)),
                                           0.0f, vita2d_texture_get_width(dialog_image) / 2.0f, vita2d_texture_get_height(dialog_image) / 2.0f);
#endif

  // Easing out
  if (uncommon_dialog.dialog_status == UNCOMMON_DIALOG_CLOSING) {
    if (uncommon_dialog.scale > 0.0f) {
      uncommon_dialog.scale -= easeOut(0.0f, uncommon_dialog.scale, 0.25f, 0.01f);
    } else {
      uncommon_dialog.dialog_status = UNCOMMON_DIALOG_CLOSED;
      uncommon_dialog.status = SCE_COMMON_DIALOG_STATUS_FINISHED;
    }
  }

  if (uncommon_dialog.dialog_status == UNCOMMON_DIALOG_OPENING) {
    if (uncommon_dialog.scale < 1.0f) {
      uncommon_dialog.scale += easeOut(uncommon_dialog.scale, 1.0f, 0.25f, 0.01f);
    } else {
      uncommon_dialog.dialog_status = UNCOMMON_DIALOG_OPENED;
    }
  }

  if (uncommon_dialog.dialog_status == UNCOMMON_DIALOG_OPENED) {
#ifdef __SWITCH2__
    if(fully_open)drawGlassMessage();
#else
    float string_y = uncommon_dialog.y + SHELL_MARGIN_Y - 2.0f;

    // Draw info
    if (uncommon_dialog.mode == SCE_MSG_DIALOG_MODE_PROGRESS_BAR) {
      if (uncommon_dialog.info[0] != '\0') {
        float x = ALIGN_RIGHT(uncommon_dialog.x + uncommon_dialog.width - SHELL_MARGIN_X, pgf_text_width(uncommon_dialog.info));
        pgf_draw_text(x, string_y, DIALOG_COLOR, uncommon_dialog.info);
      }
    }

    // Draw message
    int len = strlen(uncommon_dialog.msg);
    char *string = uncommon_dialog.msg;

    int i;
    for (i = 0; i < len + 1; i++) {
      if (uncommon_dialog.msg[i] == '\n') {
        uncommon_dialog.msg[i] = '\0';
        pgf_draw_text(uncommon_dialog.x + SHELL_MARGIN_X, string_y, DIALOG_COLOR, string);
        uncommon_dialog.msg[i] = '\n';

        string = uncommon_dialog.msg+i + 1;
        string_y += FONT_Y_SPACE;
      }

      if (uncommon_dialog.msg[i] == '\0') {
        pgf_draw_text(uncommon_dialog.x + SHELL_MARGIN_X, string_y, DIALOG_COLOR, string);
        string_y += FONT_Y_SPACE;
      }
    }
    
    // Dialog type
    char button_string[128];

    switch (uncommon_dialog.buttonType) {
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK:
        sprintf(button_string, "%s %s", enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CIRCLE : CROSS, language_container[OK]);
        break;
      
      case SCE_MSG_DIALOG_BUTTON_TYPE_YESNO:
        sprintf(button_string, "%s %s    %s %s", enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CIRCLE : CROSS, language_container[YES],
                                                 enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CROSS : CIRCLE, language_container[NO]);
        break;
        
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL:
        sprintf(button_string, "%s %s    %s %s", enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CIRCLE : CROSS, language_container[OK],
                                                 enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CROSS : CIRCLE, language_container[CANCEL]);
        break;
        
      case SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL:
        sprintf(button_string, "%s %s", enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? CROSS : CIRCLE, language_container[CANCEL]);
        break;
    }

    // Progress bar
    if (uncommon_dialog.mode == SCE_MSG_DIALOG_MODE_PROGRESS_BAR) {
      float width = uncommon_dialog.width - 2.0f * SHELL_MARGIN_X;
      float x = uncommon_dialog.x + SHELL_MARGIN_X;
      vita2d_draw_rectangle(x, string_y + 10.0f, width, UNCOMMON_DIALOG_PROGRESS_BAR_HEIGHT, PROGRESS_BAR_BG_COLOR);
      vita2d_draw_rectangle(x, string_y + 10.0f, uncommon_dialog.progress * width / 100.0f, UNCOMMON_DIALOG_PROGRESS_BAR_HEIGHT, PROGRESS_BAR_COLOR);

      char string[8];
      sprintf(string, "%d%%", uncommon_dialog.progress);
      pgf_draw_text(ALIGN_CENTER(SCREEN_WIDTH, pgf_text_width(string)), string_y + FONT_Y_SPACE, DIALOG_COLOR, string);

      string_y += 2.0f * FONT_Y_SPACE;
    }
    
#ifndef __SWITCH2__
    if (uncommon_dialog.mode == MSG_DIALOG_MODE_QR_SCAN) {
      renderCameraQR(uncommon_dialog.x + 15, string_y + 10);
      string_y += CAM_HEIGHT;
    }
#endif

    switch (uncommon_dialog.buttonType) {
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK:
      case SCE_MSG_DIALOG_BUTTON_TYPE_YESNO:
      case SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL:
      case SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL:
        pgf_draw_text(ALIGN_CENTER(SCREEN_WIDTH, pgf_text_width(button_string)), string_y + FONT_Y_SPACE, DIALOG_COLOR, button_string);
        break;
    }
#endif
  }

  return 0;
}
