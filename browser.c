#include <math.h>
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

  Modified for Switch 2: device roots are "sdmc:/", VPK packages open as
  archives, the Vita-only USB/FTP, QR, ad hoc and core dump features are
  left out, the browser returns when the system asks the program to exit,
  and an unreadable last-directory file no longer leaves garbage in the path.
*/

#include "main.h"
#include "main_context.h"
#include "browser.h"
#include "init.h"
#include "io_process.h"
#include "refresh.h"
#include "makezip.h"
#include "package_installer.h"
#include "context_menu.h"
#include "archive.h"
#include "photo.h"
#include "audioplayer.h"
#include "file.h"
#include "text.h"
#include "hex.h"
#include "settings.h"
#include "adhoc_dialog.h"
#include "property_dialog.h"
#include "message_dialog.h"
#include "netcheck_dialog.h"
#include "ime_dialog.h"
#include "theme.h"
#include "language.h"
#include "utils.h"
#include "sfo.h"
#include "coredump.h"
#include "usb.h"
#include "qr.h"
#include "pfs.h"

#ifdef __SWITCH2__
#include <switch2_platform.h>
#include "zilla_glass.h"
#include "zilla_popup.h"
#include "zilla_usb_display.h"
#endif

// File lists
FileList file_list, mark_list, copy_list, install_list;

// Paths
char cur_file[MAX_PATH_LENGTH];
char archive_copy_path[MAX_PATH_LENGTH];
char archive_path[MAX_PATH_LENGTH];

static char focus_name[MAX_NAME_LENGTH];

// Position
int base_pos = 0, rel_pos = 0;
static int base_pos_list[MAX_DIR_LEVELS];
static int rel_pos_list[MAX_DIR_LEVELS];
static int dir_level = 0;
#ifdef __SWITCH2__
static int grid_view, touch_select, search_pending;
static void changeView(int grid);
static uint64_t last_tap_time;
static int last_tap_pos=-1;
static char search_query[128];
static char last_tap_path[MAX_PATH_LENGTH];
static int search_found;
static int palette;
/* ABGR. Retain all eight persisted palette slots. */
static const unsigned int accents[]={0xfff6d855,0xffe98eba,0xff94e47f,0xff70acff,0xff9690ff,0xfff6e68e,0xff7dd9ff,0xffeee0c9};
static const unsigned int backgrounds[]={0xff1a1008,0xff271326,0xff201a0e,0xff221511,0xff25121e,0xff251c0b,0xff231b0b,0xff241a15};
static const unsigned int panels[]={0xff382617,0xff452942,0xff383022,0xff423023,0xff412a3b,0xff403318,0xff493820,0xff3f332d};
#define THEME_PREF VITASHELL_DATA_PATH "internal/palette.txt"
static void applyPalette(void) { BACKGROUND_COLOR=backgrounds[palette]; CONTROL_HINTS_BAR_COLOR=panels[palette]; FOLDER_COLOR=accents[palette]; SCROLL_BAR_COLOR=accents[palette]; CONTEXT_MENU_FOCUS_COLOR=accents[palette]; SETTINGS_MENU_OPTION_COLOR=accents[palette]; MARKED_COLOR=(accents[palette]&0xffffff)|0x50000000; DIALOG_BG_COLOR=panels[palette]; DIALOG_COLOR=0xFFFFFFFF; CONTEXT_MENU_COLOR=panels[palette]; CONTEXT_MENU_MORE_COLOR=backgrounds[palette]; CONTEXT_MENU_TEXT_COLOR=0xFFFFFFFF; SETTINGS_MENU_COLOR=backgrounds[palette]; SETTINGS_MENU_ITEM_COLOR=0xFFFFFFFF; SETTINGS_MENU_TITLE_COLOR=accents[palette]; SETTINGS_MENU_FOCUS_COLOR=panels[palette]; }
const char *switch2ThemeName(int i){static const char *names[]={"Ocean Blue","Midnight Purple","Emerald Green","Sunset Orange","Crimson Red","Arctic Cyan","Royal Gold","Titanium Silver"};return names[i>=0&&i<8?i:0];}
unsigned int switch2ThemeColor(int i){return accents[i>=0&&i<8?i:0];}
int switch2ThemeIndex(void){return palette;}
void switch2SetTheme(int i) { if(i<0||i>=8)return;palette=i; applyPalette(); char v='0'+palette; WriteFile(THEME_PREF,&v,1); }
static void nextPalette(void){switch2SetTheme((palette+1)%8);}
#define VIEW_PREF VITASHELL_DATA_PATH "internal/view.txt"
static void saveView(void) { char v=grid_view?'1':'0'; WriteFile(VIEW_PREF,&v,1); }
static ZgLayout browserLayout(void) {
  return zg_layout(SCREEN_WIDTH,SCREEN_HEIGHT,switch2Portrait(),grid_view);
}
#define HINT_BAR_TOP (browserLayout().dialogTop)
#define BROWSER_TOP ZG_TOP
static void browserFocus(int pos){zg_focus(browserLayout(),file_list.length,pos,&base_pos,&rel_pos);}
static void changeView(int grid){
  int pos=base_pos+rel_pos;
  if(grid_view==grid)return;
  grid_view=grid;browserFocus(pos);saveView();last_tap_pos=-1;
}
#endif

// Modes
int sort_mode = SORT_BY_NAME;
int last_set_sort_mode = SORT_BY_NAME;
int copy_mode = COPY_MODE_NORMAL;
int file_type = FILE_TYPE_UNKNOWN;

// Archive
static int is_in_archive = 0;
static char dir_level_archive = -1;

// Scrolling filename
static int scroll_count = 0;
static float scroll_x = FILE_X;

SceInt64 time_last_recent_files, time_last_bookmarks;

static void fileBrowserHandleSymlink(FileListEntry* file_entry);
static void fileBrowserHandleFolder(FileListEntry* file_entry);
static void fileBrowserHandleFile(FileListEntry* file_entry);

static void create_recent_symlink(FileListEntry *file_entry);

// escape from dir hierarchy with a symlink
typedef struct SymlinkDirectoryPath {
  struct SymlinkDirectoryPath* previous;
  // contains / at the end, is directory where jumped from
  char last_path[MAX_PATH_LENGTH];
  // contains / at the end, is directory where jumped to
  char last_hook[MAX_PATH_LENGTH];
} SymlinkDirectoryPath;

static SymlinkDirectoryPath* symlink_directory_path = NULL;
static SymlinkDirectoryPath* symlink_directory_path_head = NULL;

static void storeSymlinkPath(SymlinkDirectoryPath * path) {
  if (!symlink_directory_path) {
    symlink_directory_path = path;
    symlink_directory_path_head = path;
    symlink_directory_path->previous = 0;
  } else {
    SymlinkDirectoryPath *prev = symlink_directory_path;
    symlink_directory_path = path;
    symlink_directory_path->previous = prev;
  }
}

void dirLevelUp() {
  if (dir_level < MAX_DIR_LEVELS - 1) {
    base_pos_list[dir_level] = base_pos;
    rel_pos_list[dir_level] = rel_pos;
    dir_level++;
    base_pos_list[dir_level] = 0;
    rel_pos_list[dir_level] = 0;
  }

  base_pos = 0;
  rel_pos = 0;
}

void setDirArchiveLevel() {
  dir_level_archive = dir_level;
}

void setInArchive() {
  is_in_archive = 1;
}

int isInArchive() {
  return is_in_archive;
}

void dirUpCloseArchive() {
  if (isInArchive() && dir_level_archive >= dir_level) {
    is_in_archive = 0;
    archiveClose();
    dir_level_archive = -1;
  }
}

int change_to_directory(char *lastdir) {
  if (!checkFolderExist(lastdir)) {
    return VITASHELL_ERROR_NAVIGATION;
  } else {
    if (isInArchive()) {
      dirUpCloseArchive();
    }
    int i;
    for (i = 0; i < strlen(lastdir) + 1; i++) {
#ifdef __SWITCH2__
      // A Switch device root is "sdmc:/": its colon and slash are one level.
      if (lastdir[i] == ':' && lastdir[i + 1] == '/')
        continue;
#endif
      if (lastdir[i] == ':' || lastdir[i] == '/') {
        char ch = lastdir[i + 1];
        lastdir[i + 1] = '\0';

        char ch2 = lastdir[i];
        lastdir[i] = '\0';

        char *p = strrchr(lastdir, '/');
        if (!p)
          p = strrchr(lastdir, ':');
        if (!p)
          p = lastdir - 1;
#ifdef __SWITCH2__
        // Focus the whole device entry "sdmc:/" at the root level.
        if (*p == ':' && p + 1 == lastdir + i)
          p = lastdir - 1;
#endif

        lastdir[i] = ch2;

        refreshFileList();
        setFocusOnFilename(p + 1);

        strcpy(file_list.path, lastdir);

        lastdir[i + 1] = ch;

        dirLevelUp();
      }
    }
  }
  refreshFileList();
  return 0;
}

static void dirUp() {
  if (pfs_mounted_path[0] &&
      strcmp(file_list.path, pfs_mounted_path) == 0 && // we're about to leave the pfs path
      !strstr(copy_list.path, pfs_mounted_path)) { // nothing has been copied from pfs path
    // Then umount
    pfsUmount();
  }

  // skip all symlink hierarchies when pressing O in bookmarks/ recent files
  if (symlink_directory_path_head &&
      ((strncmp(file_list.path, VITASHELL_BOOKMARKS_PATH, MAX_PATH_LENGTH) == 0)
       || strncmp(file_list.path, VITASHELL_RECENT_PATH, MAX_PATH_LENGTH) == 0)) {
    strcpy(file_list.path, symlink_directory_path_head->last_path);
    SymlinkDirectoryPath *e = symlink_directory_path;
    while(e != NULL) {
      SymlinkDirectoryPath *prev = e->previous;
      free(e);
      dir_level--;
      e = prev;
    }
    symlink_directory_path_head = 0;
    symlink_directory_path = 0;
    goto DIR_UP_RETURN;
  }

  if (symlink_directory_path
      && strncmp(file_list.path, symlink_directory_path->last_hook, MAX_PATH_LENGTH) == 0) {
    strcpy(file_list.path, symlink_directory_path->last_path);
    SymlinkDirectoryPath* prev = symlink_directory_path->previous;
    free(symlink_directory_path);
    symlink_directory_path = prev;
    dir_level--;
    goto DIR_UP_RETURN;
  }

  removeEndSlash(file_list.path);

  char *p;
  p = strrchr(file_list.path, '/');
  if (p) {
    p[1] = '\0';
    dir_level--;
    goto DIR_UP_RETURN;
  }

  p = strrchr(file_list.path, ':');
  if (p) {
    if (strlen(file_list.path) - ((p + 1) - file_list.path) > 0) {
      p[1] = '\0';
      dir_level--;
      goto DIR_UP_RETURN;
    }
  }

  strcpy(file_list.path, HOME_PATH);
  dir_level = 0;

DIR_UP_RETURN:
  if (dir_level < 0)
    dir_level = 0;

  base_pos = (int)base_pos_list[dir_level];
  rel_pos = (int)rel_pos_list[dir_level];
  dirUpCloseArchive();
}

void setFocusName(const char *name) {
  strncpy(focus_name, name, MAX_NAME_LENGTH-1);
  focus_name[MAX_NAME_LENGTH-1] = '\0';
}

void setFocusOnFilename(const char *name) {
  int name_pos = fileListGetNumberByName(&file_list, name);
  if (name_pos < 0 || name_pos >= file_list.length)
    return;
  
#ifdef __SWITCH2__
  browserFocus(name_pos);
#else
  if (name_pos >= base_pos && name_pos < (base_pos + MAX_POSITION)) {
    rel_pos = name_pos - base_pos;
  } else if (name_pos < base_pos) {
    base_pos = name_pos;
    rel_pos = 0;
  } else if (name_pos >= (base_pos + MAX_POSITION)) {
    rel_pos = MAX_POSITION - 1;
    base_pos = name_pos - rel_pos;
  }
#endif
}

int refreshFileList() {
  int ret = 0, res = 0;

  // always sort recent files by date
  char *contains = strstr(file_list.path, VITASHELL_RECENT_PATH);
  if (contains) {
    sort_mode = SORT_BY_DATE;
  } else {
    sort_mode = last_set_sort_mode;
  }

  do {
    fileListEmpty(&file_list);

    res = fileListGetEntries(&file_list, file_list.path, sort_mode);

    if (res < 0) {
      ret = res;
      dirUp();
    }
  } while (res < 0);
    
  // Position correction
#ifdef __SWITCH2__
  browserFocus(base_pos+rel_pos);
#else
  if (file_list.length >= MAX_POSITION) {
    if ((base_pos + rel_pos) >= file_list.length) {
      rel_pos = MAX_POSITION - 1;
    }
    
    if ((base_pos + MAX_POSITION - 1) >= file_list.length) {
      base_pos = file_list.length - MAX_POSITION;
    }
  } else {
    if ((base_pos + rel_pos) >= file_list.length) {
      rel_pos = file_list.length - 1;
    }
    
    base_pos = 0;
  }
  
#endif
  return ret;
}

static void refreshMarkList() {
  if (isInArchive())
    return;
  
  FileListEntry *entry = mark_list.head;

  int length = mark_list.length;

  int i;
  for (i = 0; i < length; i++) {
    // Get next entry already now to prevent crash after entry is removed
    FileListEntry *next = entry->next;

    char path[MAX_PATH_LENGTH];
    snprintf(path, MAX_PATH_LENGTH, "%s%s", file_list.path, entry->name);

    // Check if the entry still exits. If not, remove it from list
    SceIoStat stat;
    memset(&stat, 0, sizeof(SceIoStat));
    if (sceIoGetstat(path, &stat) < 0)
      fileListRemoveEntry(&mark_list, entry);

    // Next
    entry = next;
  }
}

static void refreshCopyList() {
  if (copy_list.is_in_archive)
    return;
  
  FileListEntry *entry = copy_list.head;

  int length = copy_list.length;

  int i;
  for (i = 0; i < length; i++) {
    // Get next entry already now to prevent crash after entry is removed
    FileListEntry *next = entry->next;

    char path[MAX_PATH_LENGTH];
    snprintf(path, MAX_PATH_LENGTH, "%s%s", copy_list.path, entry->name);

    // Check if the entry still exits. If not, remove it from list
    SceIoStat stat;
    memset(&stat, 0, sizeof(SceIoStat));
    if (sceIoGetstat(path, &stat) < 0)
      fileListRemoveEntry(&copy_list, entry);

    // Next
    entry = next;
  }
}

static int handleFile(const char *file, FileListEntry *entry) {
  int res = 0;

	// try to fix GPU freeze
	vita2d_wait_rendering_done();

  int type = getFileType(file);

#ifdef __SWITCH2__
  // A VPK is a zip archive; Vita core dumps open in the text/hex viewer.
  if (type == FILE_TYPE_VPK)
    type = FILE_TYPE_ARCHIVE;
  if (type == FILE_TYPE_PSP2DMP)
    type = FILE_TYPE_UNKNOWN;
#endif

  switch (type) {
    case FILE_TYPE_PSP2DMP:
    case FILE_TYPE_MP3:
    case FILE_TYPE_OGG:
    case FILE_TYPE_VPK:
    case FILE_TYPE_ARCHIVE:
      if (isInArchive())
        type = FILE_TYPE_UNKNOWN;

      break;
  }

  switch (type) {
#ifndef __SWITCH2__
    case FILE_TYPE_PSP2DMP:
      res = coredumpViewer(file);
      break;
#endif
      
    case FILE_TYPE_INI:
    case FILE_TYPE_TXT:
    case FILE_TYPE_XML:
    case FILE_TYPE_UNKNOWN:
      res = textViewer(file);
      break;
      
    case FILE_TYPE_BMP:
    case FILE_TYPE_PNG:
    case FILE_TYPE_JPEG:
      res = photoViewer(file, type, &file_list, entry, &base_pos, &rel_pos);
      break;

    case FILE_TYPE_MP3:
    case FILE_TYPE_OGG:
      res = audioPlayer(file, type, &file_list, entry, &base_pos, &rel_pos);
      break;
      
    case FILE_TYPE_SFO:
      res = SFOReader(file);
      break;
      
#ifndef __SWITCH2__
    case FILE_TYPE_VPK:
      initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[INSTALL_QUESTION]);
      setDialogStep(DIALOG_STEP_INSTALL_QUESTION);
      break;
#endif
      
    case FILE_TYPE_ARCHIVE:
      archiveClearPassword();
      res = archiveOpen(file);
      if (res >= 0 && archiveNeedPassword()) {
        initImeDialog(language_container[ENTER_PASSWORD], "", 128, SCE_IME_TYPE_BASIC_LATIN, 0, 1);
        setDialogStep(DIALOG_STEP_ENTER_PASSWORD);
      }
      break;
      
    default:
      res = textViewer(file);
      break;
  }

  if (res < 0) {
    errorDialog(res);
    return res;
  }

  return type;
}

int shortCuts() {
  // bookmarks shortcut
  if (current_pad[PAD_SQUARE]) {
    SceInt64 now = sceKernelGetSystemTimeWide();

    // switching too quickly back and forth between recent and bookmarks
    // causes VS to crash
    if (now - time_last_bookmarks > THRESHOLD_LAST_PAD_BOOKMARKS_WAIT) {
      if (strncmp(file_list.path, VITASHELL_BOOKMARKS_PATH, MAX_PATH_LENGTH) != 0) {
        char path[MAX_PATH_LENGTH] = VITASHELL_BOOKMARKS_PATH;
        sort_mode = last_set_sort_mode;
        jump_to_directory_track_current_path(path);
        time_last_bookmarks = now;
        return 0;
      }
    }
  }

  // recent files shortcut
  if (current_pad[PAD_TRIANGLE]) {
    SceInt64 now = sceKernelGetSystemTimeWide();
    if (now - time_last_recent_files > THRESHOLD_LAST_PAD_RECENT_FILES_WAIT) {
      if (strncmp(file_list.path, VITASHELL_RECENT_PATH, MAX_PATH_LENGTH) != 0) {
        char path[MAX_PATH_LENGTH] = VITASHELL_RECENT_PATH;
        sort_mode = SORT_BY_DATE;
        jump_to_directory_track_current_path(path);
        time_last_recent_files = now;
        return 0;
      }
    }
  }

#ifndef __SWITCH2__
  // QR
  if (current_pad[PAD_CIRCLE] && enabledQR()) {
    startQR();
    initMessageDialog(MESSAGE_DIALOG_QR_CODE, language_container[QR_SCANNING]);
    setDialogStep(DIALOG_STEP_QR);
  }
#endif

  return 0;
}

static int fileBrowserMenuCtrl() {
  int refresh = 0;

  // Short cuts combo
#ifdef __SWITCH2__
  extern int switch2TakeViewToggle(void);
  if(switch2TakeViewToggle()) changeView(!grid_view);
  const ZgLayout l=browserLayout();
  int old=base_pos+rel_pos,target=old;
  if(hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]){
    if(old>=l.cols)target=old-l.cols;
  }else if(hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]){
    if(old/l.cols<(file_list.length-1)/l.cols)target=old+l.cols;
  }else if(grid_view && (hold_pad[PAD_LEFT] || hold2_pad[PAD_LEFT_ANALOG_LEFT]))target=old-1;
  else if(grid_view && (hold_pad[PAD_RIGHT] || hold2_pad[PAD_LEFT_ANALOG_RIGHT]))target=old+1;
  browserFocus(target);
  if(old!=base_pos+rel_pos)scroll_count=0;
  if (!grid_view && current_pad[PAD_LEFT])
#else
  if (current_pad[PAD_LEFT])
#endif
    return shortCuts();

  // Settings menu
  if (pressed_pad[PAD_START]) {
    openSettingsMenu();
  }

  // SELECT button
  if (pressed_pad[PAD_SELECT]) {
#ifndef __SWITCH2__
    if (vitashell_config.select_button == SELECT_BUTTON_MODE_USB &&
        sceKernelGetModel() == SCE_KERNEL_MODEL_VITA) {
      if (isSafeMode()) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        SceUdcdDeviceState state;
        sceUdcdGetDeviceState(&state);

        if (state.cable & SCE_UDCD_STATUS_CABLE_CONNECTED) {
          initUsb();
        } else {
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL,
                            language_container[USB_NOT_CONNECTED]);
          setDialogStep(DIALOG_STEP_USB_WAIT);
        }
      }
    } else if (vitashell_config.select_button == SELECT_BUTTON_MODE_FTP ||
               sceKernelGetModel() == SCE_KERNEL_MODEL_VITATV) {
#else
    // The Switch 2 browser intercepts SELECT for USB eject when connected.
    // Otherwise keep the normal FTP action.
    {
#endif
      // Init FTP
      if (!ftpvita_is_initialized()) {
        int res = ftpvita_init(vita_ip, &vita_port);
        if (res < 0) {
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL, language_container[PLEASE_WAIT]);
          setDialogStep(DIALOG_STEP_FTP_WAIT);
        } else {
          initFtp();
        }

        // Lock power timers
        powerLock();
      }

      // Dialog
      if (ftpvita_is_initialized()) {
        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL, language_container[FTP_SERVER],
                          vita_ip, vita_port);
        setDialogStep(DIALOG_STEP_FTP);
      }
    }
  }

  // Move
#ifndef __SWITCH2__
  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) {
    int old_pos = base_pos + rel_pos;

    if (rel_pos > 0) {
      rel_pos--;
    } else if (base_pos > 0) {
      base_pos--;
    }

    if (old_pos != base_pos + rel_pos) {
      scroll_count = 0;
    }
  } else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) {
    int old_pos = base_pos + rel_pos;

    if ((old_pos + 1) < file_list.length) {
      if ((rel_pos + 1) < MAX_POSITION) {
        rel_pos++;
      } else if ((base_pos + rel_pos + 1) < file_list.length) {
        base_pos++;
      }
    }

    if (old_pos != base_pos + rel_pos) {
      scroll_count = 0;
    }
  }

#endif

  // Page skip
  if (
#ifdef __SWITCH2__
      0
#else
      hold_pad[PAD_LTRIGGER] || hold_pad[PAD_RTRIGGER]
#endif
  ) {
    int old_pos = base_pos + rel_pos;

    if (hold_pad[PAD_LTRIGGER]) { // Skip page up
      base_pos = base_pos - MAX_ENTRIES;
      if (base_pos < 0) {
        base_pos = 0;
        rel_pos = 0;
      }
    } else { // Skip page down
      base_pos = base_pos + MAX_ENTRIES;
      if (base_pos >= file_list.length - MAX_POSITION) {
        base_pos = MAX(file_list.length - MAX_POSITION, 0);
        rel_pos = MIN(MAX_POSITION - 1, file_list.length - 1);
      }
    }

    if (old_pos != base_pos + rel_pos) {
      scroll_count = 0;
    }
  }

  // Context menu trigger
  if (pressed_pad[PAD_TRIANGLE]) {
    if (getContextMenuMode() == CONTEXT_MENU_CLOSED) {
      if (dir_level > 0) {
        setContextMenu(&context_menu_main);
        setContextMenuMainVisibilities();
        setContextMenuMode(CONTEXT_MENU_OPENING);
      } else {
        // Switch 2: every 'home' menu entry is a Vita mount or refresh.
#ifndef __SWITCH2__
        setContextMenu(&context_menu_home);
        setContextMenuHomeVisibilities();
        setContextMenuMode(CONTEXT_MENU_OPENING);
#endif
      }
    }
  }

  // Not at 'home'
  if (dir_level > 0) {
    // Mark entry    
    if (pressed_pad[PAD_SQUARE]) {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry && strcmp(file_entry->name, DIR_UP) != 0) {
        if (!fileListFindEntry(&mark_list, file_entry->name)) {
          fileListAddEntry(&mark_list, fileListCopyEntry(file_entry), SORT_NONE);
        } else {
          fileListRemoveEntryByName(&mark_list, file_entry->name);
        }
      }
    }

    // Back
    if (pressed_pad[PAD_CANCEL]) {
      scroll_count = 0;
      fileListEmpty(&mark_list);
      dirUp();
      WriteFile(VITASHELL_LASTDIR, file_list.path, strlen(file_list.path) + 1);
      refreshFileList();
    }
  }

  // Handle
  if (pressed_pad[PAD_ENTER]) {
    scroll_count = 0;

    fileListEmpty(&mark_list);

    // Handle file, symlink or folder
    FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
    if (file_entry) {
      if (file_entry->is_symlink) {
        fileBrowserHandleSymlink(file_entry);
      } else if (file_entry->is_folder) {
        fileBrowserHandleFolder(file_entry);
      } else {
        fileBrowserHandleFile(file_entry);
        create_recent_symlink(file_entry);
      }
    }
  }
  return refresh;
}

static void create_recent_symlink(FileListEntry *file_entry) {
  if (isInArchive()) return;

  char target[MAX_PATH_LENGTH];
  snprintf(target, MAX_PATH_LENGTH, "%s%s."SYMLINK_EXT, VITASHELL_RECENT_PATH,
               file_entry->name);
  snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);

  // create file recent symlink
  createSymLink(target, cur_file);
}

static void fileBrowserHandleFile(FileListEntry *file_entry) {
  snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
  int type = handleFile(cur_file, file_entry);

  // Archive mode
  if (type == FILE_TYPE_ARCHIVE && getDialogStep() != DIALOG_STEP_ENTER_PASSWORD) {
    is_in_archive = 1;
    dir_level_archive = dir_level;

    snprintf(archive_path, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);

    strcat(file_list.path, file_entry->name);
    addEndSlash(file_list.path);

    dirLevelUp();
    refreshFileList();
  }
}

static void fileBrowserHandleFolder(FileListEntry *file_entry) {
  if (strcmp(file_entry->name, DIR_UP) == 0) {
    dirUp();
  } else {
    if (dir_level == 0) {
      strcpy(file_list.path, file_entry->name);
    } else {
      if (dir_level > 1)
        addEndSlash(file_list.path);
      strcat(file_list.path, file_entry->name);
    }
    dirLevelUp();
  }

  // Save last dir
  WriteFile(VITASHELL_LASTDIR, file_list.path, strlen(file_list.path) + 1);

  // Open folder
  int res = refreshFileList();
  if (res < 0)
    errorDialog(res);
}

// escape from dir level structure so that parent directory is browsed
// where this jump came from and not the hierarchically higher folder
int jump_to_directory_track_current_path(char *path) {
  SymlinkDirectoryPath *symlink_path = malloc(sizeof(SymlinkDirectoryPath));

  int archive = 0;
  while(isInArchive()) {
    archive = 1;
    dirUp();
  }
  if (archive) {
    dirUpCloseArchive();
  }

  if (symlink_path) {
    strncpy(symlink_path->last_path, file_list.path, MAX_PATH_LENGTH);
    strncpy(symlink_path->last_hook, path, MAX_PATH_LENGTH);
    dirLevelUp();
    int _dir_level = dir_level; // we escape from hierarchical dir level structure
    if (change_to_directory(path) < 0) {
      free(symlink_path);
      return VITASHELL_ERROR_NAVIGATION;
    }
    WriteFile(VITASHELL_LASTDIR, file_list.path, strlen(file_list.path) + 1);
    storeSymlinkPath(symlink_path);
    dir_level = _dir_level;
    refreshFileList();
  }
  return 0;
}

static void fileBrowserHandleSymlink(FileListEntry *file_entry) {
  if ((file_entry->symlink->to_file == 1 && !checkFileExist(file_entry->symlink->target_path))
      || (file_entry->symlink->to_file == 0 && !checkFolderExist(file_entry->symlink->target_path))) {
    // TODO: What if in archive?
    snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
    textViewer(cur_file);
    return;
  }
  if (file_entry->symlink->to_file == 0) {
    if (jump_to_directory_track_current_path(file_entry->symlink->target_path) < 0) {
      errorDialog(VITASHELL_ERROR_SYMLINK_INVALID_PATH);
    }
  } else {
    char *target_base_directory = getBaseDirectory(file_entry->symlink->target_path);
    if (!target_base_directory) {
      errorDialog(VITASHELL_ERROR_SYMLINK_CANT_RESOLVE_BASEDIR);
      return;
    }
    char *target_file_name = getFilename(file_entry->symlink->target_path);
    if (!target_file_name) {
      errorDialog(VITASHELL_ERROR_SYMLINK_CANT_RESOLVE_FILENAME);
      return;
    }
    if (jump_to_directory_track_current_path(target_base_directory) < 0) {
      errorDialog(VITASHELL_ERROR_SYMLINK_INVALID_PATH);
      return;
    }
    FileListEntry *resolved_file_entry = fileListFindEntry(&file_list, target_file_name);
    if (!resolved_file_entry) {
      errorDialog(VITASHELL_ERROR_SYMLINK_INVALID_PATH);
      return;
    }
    fileBrowserHandleFile(resolved_file_entry);
    dirUp();

    free(target_file_name);
    free(target_base_directory);
  }
  int res = refreshFileList();
  if (res < 0)
    errorDialog(res);
}

#ifdef __SWITCH2__
// Added for Switch 2: a row of button hints under the file list, so that
// actions such as - (SELECT) starting the FTP server can be found. The
// symbols are the Nintendo extension font's controller buttons, as in the
// dialogs (uncommon_dialog.h).
#define HINT_BUTTON_A "\xEE\x83\xA0"
#define HINT_BUTTON_B "\xEE\x83\xA1"
#define HINT_BUTTON_X "\xEE\x83\xA2"
#define HINT_BUTTON_Y "\xEE\x83\xA3"
#define HINT_BUTTON_L "\xEE\x83\xA4"
#define HINT_BUTTON_R "\xEE\x83\xA5"
#define HINT_BUTTON_PLUS "\xEE\x83\xAF"
#define HINT_BUTTON_MINUS "\xEE\x83\xB0"

// Space between a button and its action, and between two hints.
#define HINT_BUTTON_SPACE 6.0f
#define HINT_SPACE 26.0f

// The bar behind the hints, from below the file list (which ends at 478)
// to the bottom of the screen.
// Browser footer geometry is shared by drawing, scrolling and touch.

// A theme with a browser background but no CONTROL_HINTS_BAR_COLOR most
// likely paints the Vita's button legend there; this bar covers it.
#define HINT_BAR_FALLBACK_COLOR 0xD0000000

typedef struct {
  const char *button;
  const char *action;
} ControlHint;

static int browserHasFocus(void) {
  return getDialogStep() == DIALOG_STEP_NONE &&
         getPropertyDialogStatus() == PROPERTY_DIALOG_CLOSED &&
         getSettingsMenuStatus() == SETTINGS_MENU_CLOSED &&
         getContextMenuMode() == CONTEXT_MENU_CLOSED;
}

static unsigned int glassMix(unsigned int a,unsigned int b,unsigned int t){
  unsigned int out=0;
  for(unsigned int shift=0;shift<32;shift+=8)
    out|=((((a>>shift)&255)*(255-t)+((b>>shift)&255)*t+127)/255)<<shift;
  return out;
}
static void fill(ZgRect r,float radius,unsigned top,unsigned bottom){
  vita2d_glass_fill(r.x,r.y,r.w,r.h,radius,top,bottom);
}
static void roundedBox(float x,float y,float w,float h,int radius,unsigned color){
  vita2d_glass_fill(x,y,w,h,radius,color,color);
}
static void glassPanel(ZgRect r,int radius,int focus,int marked){
  const unsigned ac=accents[palette], bg=backgrounds[palette], pane=panels[palette];
  const unsigned rim=focus?ac:glassMix(pane,0xffcbbaa0,marked?100:67);
  const unsigned body=focus?glassMix(pane,ac,45):marked?glassMix(pane,ac,18):pane;
  fill((ZgRect){r.x,r.y+2,r.w,r.h},radius,0x51000000,0x16000000);
  fill(r,radius,rim,glassMix(rim,bg,focus?105:145));
  fill((ZgRect){r.x+1,r.y+1,r.w-2,r.h-2},radius-1,glassMix(body,0xfffff5e1,focus?42:25),glassMix(body,bg,104));
  if(focus)roundedBox(r.x+3,r.y+4,3,r.h-8,2,ac);
}
static float glassWidth(const char* txt,float size){return vita2d_pgf_text_width(font,size,txt);}
static void glassText(int x,int y,float size,unsigned color,const char* text){
  vita2d_pgf_draw_text(font,x,y+(int)(20*size),color,size,text);
}
static void fitText(ZgRect r,float size,unsigned color,const char* text,int align){
  if(r.w<8)return;
  char value[MAX_PATH_LENGTH+8];
  size_t bounds[MAX_PATH_LENGTH+8],n=0;
  snprintf(value,sizeof(value),"%s",text);
  float w=glassWidth(value,size);
  if(w>r.w){
    for(size_t i=0;value[i];i++)if(((unsigned char)value[i]&0xc0)!=0x80)bounds[n++]=i;
    bounds[n]=strlen(value);
    const float ell=glassWidth("…",size);
    size_t lo=0,hi=n;
    while(lo<hi){
      size_t mid=(lo+hi+1)/2;
      char ending=value[bounds[mid]];value[bounds[mid]]=0;
      float left=glassWidth(value,size);value[bounds[mid]]=ending;
      if(left+ell<=r.w&&bounds[mid]+sizeof("…")<=sizeof(value))lo=mid;
      else hi=mid-1;
    }
    value[bounds[lo]]=0;strcat(value,"…");w=glassWidth(value,size);
  }
  vita2d_enable_clipping();vita2d_set_clip_rectangle(r.x,r.y,r.x+r.w,r.y+r.h);
  glassText(r.x+(align==1?MAX(0,(int)((r.w-w)/2)):align==2?MAX(0,(int)(r.w-w)):0),
            r.y,size,color,value);
  vita2d_disable_clipping();
}
static void drawMark(ZgRect r,int marked){
  const unsigned ac=accents[palette];
  fill(r,5,marked?glassMix(ac,0xffffffff,72):0xffa09381,marked?ac:0xff6d5f4e);
  if(!marked){fill((ZgRect){r.x+1,r.y+1,r.w-2,r.h-2},4,0xff34281c,0xff211810);return;}
  /* Check uses only this dedicated cell. A low node and two discrete strokes
     stay legible in the small list badge without relying on glyph availability. */
  for(int n=0;n<4;n++)roundedBox(r.x+4+n,r.y+8+n,2.4f,2.4f,1,0xff1a120b);
  for(int n=0;n<7;n++)roundedBox(r.x+7+n,r.y+11-n,2.4f,2.4f,1,0xff1a120b);
}
static void drawModernIcon(FileListEntry *e,ZgRect r){
  float x=r.x,y=r.y,s=r.w;
  int rad=s>=40?6:3;
  const unsigned ac=accents[palette], paper=0xfff6eee1;
  if(e->is_folder){
    fill((ZgRect){x+s*.05f,y+s*.12f,s*.49f,s*.43f},rad,glassMix(ac,0xffffffff,76),glassMix(ac,0xff382617,80));
    fill((ZgRect){x+s*.04f,y+s*.30f,s*.92f,s*.59f},rad,glassMix(ac,0xffffffff,80),glassMix(ac,0xff5b4326,100));
    if(s>=38&&strcmp(e->name,DIR_UP)==0)glassText(x+s*.36f,y+s*.33f,1.0f,0xff262012,"‹");
  }else{
    unsigned ribbon=0xffe6bc8b;
    if(e->type==FILE_TYPE_ARCHIVE||e->type==FILE_TYPE_VPK)ribbon=0xfff5ba66;
    else if(e->type==FILE_TYPE_PNG||e->type==FILE_TYPE_JPEG||e->type==FILE_TYPE_BMP)ribbon=0xffa0e193;
    else if(e->type==FILE_TYPE_MP3||e->type==FILE_TYPE_OGG)ribbon=0xffe5a89e;
    fill((ZgRect){x+s*.19f,y+s*.06f,s*.62f,s*.85f},rad,paper,0xffab9986);
    fill((ZgRect){x+s*.57f,y+s*.06f,s*.23f,s*.23f},2,0xfffff9f1,0xffb5a695);
    fill((ZgRect){x+s*.19f,y+s*.60f,s*.62f,s*.17f},2,ribbon,ribbon);
  }
}
static void drawGridCell(ZgLayout l,int i,FileListEntry *e,int focus,int marked,int selecting){
  const ZgRect r=zg_cell(l,i,1);
  glassPanel(r,12,focus,marked);
  drawModernIcon(e,zg_grid_icon(r));
  const int back=strcmp(e->name,DIR_UP)==0;
  if(!back&&(selecting||marked))drawMark(zg_grid_badge(r),marked);
  fitText(zg_grid_label(r),.85f,0xfff8f3ec,back?"Parent folder":e->name,1);
}
static void drawGrid(void){
  const ZgLayout l=browserLayout();
  FileListEntry *e=fileListGetNthEntry(&file_list,base_pos);
  for(int i=0;e&&i<l.visible;i++,e=e->next)
    drawGridCell(l,i,e,i==rel_pos,mark_list.length&&fileListFindEntry(&mark_list,e->name),touch_select);
}
static void drawListCell(ZgLayout l,int i,FileListEntry *e,int focus,int marked,int selecting,
                         const char* size,const char* modified){
  const ZgRect r=zg_cell(l,i,0);
  glassPanel(r,7,focus,marked);
  drawModernIcon(e,zg_list_icon(r));
  const int back=strcmp(e->name,DIR_UP)==0;
  const ZgRect badge=zg_list_badge(r);
  const int markX=badge.x,infoW=zg_list_info_width(l,modified!=NULL);
  const int dateW=modified?(l.portrait?82:163):0;
  const int metaEnd=markX-10,infoEnd=metaEnd-(modified?dateW+8:0),nameX=r.x+40;
  const unsigned ink=0xfff8f3ec, sub=0xffe7dacc;
  char name[MAX_PATH_LENGTH+8];
  if(back)snprintf(name,sizeof(name),"Parent folder");
  else if(e->is_symlink&&e->symlink)snprintf(name,sizeof(name),"%s → %s",e->name,e->symlink->target_path);
  else snprintf(name,sizeof(name),"%s",e->name);
  fitText((ZgRect){nameX,r.y+2,infoEnd-infoW-nameX-8,r.h-4},.93f,ink,name,0);
  if(!back){
    fitText((ZgRect){infoEnd-infoW,r.y+3,infoW,r.h-5},.81f,sub,size,2);
    if(modified)fitText((ZgRect){metaEnd-dateW,r.y+3,dateW,r.h-5},.81f,sub,modified,2);
    if(selecting||marked)drawMark(badge,marked);
  }
}
static void drawGlassList(void){
  const ZgLayout l=browserLayout();
  FileListEntry *e=fileListGetNthEntry(&file_list,base_pos);
  for(int i=0;e&&i<l.visible;i++,e=e->next){
    char size[40],date[64];
    if(dir_level==0&&e->size&&e->size2){
      char used[16],total[16];getSizeString(used,e->size2-e->size);getSizeString(total,e->size2);
      snprintf(size,sizeof(size),"%s / %s",used,total);
    }else if(e->is_folder)snprintf(size,sizeof(size),"%s",language_container[FOLDER]);
    else getSizeString(size,e->size);
    if(e->mtime.year>1970){
      char d[24],t[24];getDateString(d,date_format,&e->mtime);getTimeString(t,time_format,&e->mtime);
      if(l.portrait)snprintf(date,sizeof(date),"%s",d);
      else snprintf(date,sizeof(date),"%s %s",d,t);
    }else snprintf(date,sizeof(date),"–");
    drawListCell(l,i,e,i==rel_pos,mark_list.length&&fileListFindEntry(&mark_list,e->name),touch_select,
                 size,dir_level==0?NULL:date);
  }
}
static void browserFileAction(int name){
  if(dir_level<=0||isInArchive()||(name==PASTE&&!copy_list.length))return;
  FileListEntry *e=fileListGetNthEntry(&file_list,base_pos+rel_pos);
  if(name==COPY){if(mark_list.length)setFocusOnFilename(mark_list.head->name);else if(!e||!strcmp(e->name,DIR_UP))return;}
  setContextMenuMainVisibilities();
  for(int j=0;j<context_menu_main.n_entries;j++)if(context_menu_main.entries[j].name==name&&context_menu_main.entries[j].visibility==CTX_VISIBLE){
    context_menu_main.callback(j,context_menu_main.context);
    if(name==COPY){touch_select=0;fileListEmpty(&mark_list);}break;
  }
}
static int drag_mode,drag_start_base;
static float drag_last_y,drag_velocity,drag_fraction;
static uint64_t drag_time;
static void scrollToBase(int pos){
  zg_scroll(browserLayout(),file_list.length,pos,&base_pos,&rel_pos);
  last_tap_pos=-1;scroll_count=0;
}
static void scrollTouch(ZgLayout l,float y){
  const int range=zg_max_base(l,file_list.length);
  const float pct=fmaxf(0,fminf(1,(y-l.files.y)/(float)l.files.h));
  scrollToBase((int)lroundf(pct*(range/l.cols))*l.cols);
}
static void drawBackdrop(ZgLayout l){
  const unsigned ac=accents[palette],bg=backgrounds[palette],pane=panels[palette];
  fill((ZgRect){0,0,l.width,l.height},0,glassMix(pane,ac,22),glassMix(bg,0xff0e0805,95));
  fill((ZgRect){0,0,l.width,l.height*2/3},0,(glassMix(pane,ac,30)&0xffffff)|0x45000000,
                                      (glassMix(bg,ac,15)&0xffffff));
}
static ZillaUsbView usb_view;
static int usb_owns_sd;
static uint64_t usb_busy_until;
static bool usbCanEject(int state){
  return state==ZUS_STARTING||state==ZUS_WAITING||state==ZUS_LINK||state==ZUS_READY||state==ZUS_TRANSFER;
}
static void usbEject(void){
  usb_busy_until=zillaUsbRequestEject()?0:sceKernelGetProcessTimeWide()+3500000;
}
static bool usbEjectBusy(void){return usb_busy_until>sceKernelGetProcessTimeWide();}

static void drawBrowserChrome(ZgLayout l,const char *path,int count,const char *query,int found){
  const unsigned accent=accents[palette], ink=0xfff8f3ec,sub=0xffe7dacc;
  glassPanel((ZgRect){16,9,l.width-32,32},11,0,0);
  fill((ZgRect){23,14,24,22},7,glassMix(accent,0xffffffff,97),accent);
  roundedBox(28,20,13,10,2,0xff342617);
  roundedBox(28,18,6,5,2,0xff342617);
  glassText(53,12,1.14f,ink,"NS2xZilla");
  if(!l.portrait)glassText(164,16,.72f,sub,"/  SWITCHNEST FILE MANAGER");
  if(zilla_usb_header_visible(usb_view.state)){
    const ZgRect usb=zg_header_usb(l);
    const unsigned led=usb_view.state==ZUS_EJECTED?0xfff6d855:0xff93eb80;
    glassPanel(usb,9,0,0);
    roundedBox(usb.x+10,usb.y+8,8,8,4,led);
    fitText((ZgRect){usb.x+24,usb.y+1,usb.w-29,22},.81f,ink,zilla_usb_label(usb_view.state),0);
  }
  Switch2BatteryState battery;
  if(switch2GetBatteryState(&battery)==0){
    const ZgRect b=zg_header_battery(l);
    roundedBox(b.x+b.w,b.y+(b.h-4)/2,3,4,1,sub);
    roundedBox(b.x,b.y,b.w,b.h,4,sub);
    roundedBox(b.x+1,b.y+1,b.w-2,b.h-2,3,panels[palette]);
    const int charge=(b.w-4)*zg_clamp(battery.percent,0,100)/100;
    if(charge)roundedBox(b.x+2,b.y+2,charge,b.h-4,2,battery.charging?0xff93eb80:
                         battery.percent<=15?0xff7b81ff:ink);
    if(battery.charging){
      /* Draw a dark outline so the bolt is readable over both the
       * green charge fill and the empty part of the battery. */
      for(int pass=0;pass<2;pass++)for(int row=0;row<ZG_BOLT_ROWS;row++){
        const ZgRect bolt=zg_battery_bolt_row(b,row);
        const int edge=pass==0;
        vita2d_draw_rectangle(bolt.x-edge,bolt.y-edge,bolt.w+2*edge,bolt.h+2*edge,
                             edge?0xff180f09:0xff80eaff);
      }
    }
  }
  glassPanel(l.palette,9,0,0);
  roundedBox(l.palette.x+10,l.palette.y+10,9,9,5,accent);
  fitText((ZgRect){l.palette.x+25,l.palette.y+3,l.palette.w-32,25},.83f,ink,switch2ThemeName(palette),0);
  glassPanel(l.search,9,0,0);
  roundedBox(l.search.x+10,l.search.y+9,10,10,5,accent);
  roundedBox(l.search.x+12,l.search.y+11,6,6,3,panels[palette]);
  roundedBox(l.search.x+18,l.search.y+17,5,2,1,accent);
  fitText((ZgRect){l.search.x+28,l.search.y+4,l.search.w-61,24},.85f,query[0]?ink:sub,query[0]?query:"Search files",0);
  if(query[0])fitText(l.clear,.85f,accent,"×",1);
  glassPanel(l.view,9,1,0);
  fitText((ZgRect){l.view.x+10,l.view.y+3,l.view.w-19,25},.87f,ink,grid_view?"+  Grid":"+  List",1);
  const ZgRect pathbar={20,88,l.width-44,32};
  glassPanel(pathbar,9,0,0);
  char summary[32];snprintf(summary,sizeof(summary),"%d %s",count,count==1?"item":"items");
  fitText((ZgRect){pathbar.x+10,pathbar.y+4,pathbar.w-(l.portrait?124:232),25},.92f,ink,path,0);
  fitText((ZgRect){pathbar.x+pathbar.w-100,pathbar.y+5,91,24},.81f,accent,summary,2);
  if(!l.portrait)fitText((ZgRect){pathbar.x+pathbar.w-223,pathbar.y+5,119,24},.70f,sub,
                       query[0]&&!found?"No match":"ZL / ZR   Rotate",2);
}
static void drawUsbTransfer(ZgLayout l) {
  if(usb_view.state!=ZUS_TRANSFER)return;
  const ZillaUsbProgress p=zilla_usb_progress(usb_view);
  const int w=l.portrait?l.width-46:612,h=194,x=(l.width-w)/2,y=(l.height-h)/2;
  const unsigned ac=accents[palette],base=panels[palette],ink=0xfffaf7f0,sub=0xffe6d9cd;
  vita2d_draw_rectangle(0,0,l.width,l.height,0x91090506);
  zp_panel(x,y,w,h,16,ac,base);
  roundedBox(x+21,y+22,5,21,2,ac);
  const char *title=usb_view.direction==ZUD_TO_PC?"USB transfer  ·  Switch 2 to PC":
                    usb_view.direction==ZUD_TO_SWITCH?"USB transfer  ·  PC to Switch 2":"USB file operation";
  fitText((ZgRect){x+34,y+19,w-58,27},1.04f,ink,title,0);
  fitText((ZgRect){x+22,y+54,w-44,24},.95f,ink,usb_view.name[0]?usb_view.name:p.state,0);
  const int rail=w-44;
  zp_progress(x+22,y+94,rail,p.percent<0?0:p.percent,ac,base);
  if(p.percent<0){
    const int slide=(int)((usb_view.elapsed_ms/14)%(unsigned)(rail-60));
    vita2d_glass_fill(x+22+slide,y+94,60,8,4,zp_mix(ac,0xffffffff,45),ac);
  }
  fitText((ZgRect){x+22,y+113,rail/2,24},.84f,ink,p.left,0);
  fitText((ZgRect){x+22+rail/2,y+113,rail/2,24},.84f,ink,p.right,2);
  const char *help=usbEjectBusy()?"USB busy. Wait for the copy to finish before unplugging.":p.percent==100?"Finishing… keep the cable connected.":
                             "Leave NS2xZilla open. To cancel, use your computer.";
  fitText((ZgRect){x+22,y+150,rail,26},.81f,sub,help,0);
}
static void drawScrollbar(ZgLayout l,int first,int count){
  const int range=zg_max_base(l,count);
  if(!range)return;
  const int h=l.files.h,thumb=MAX(22,h*l.visible/count);
  const int y=l.files.y+(h-thumb)*MIN(first,range)/range;
  roundedBox(l.width-13,l.files.y,5,h,3,panels[palette]);
  roundedBox(l.width-13,y,5,thumb,3,accents[palette]);
}
static void drawControlHints(void){
  const ZgLayout l=browserLayout();
  const unsigned ink=0xfff8f3ec,sub=0xffe1d3c4,ac=accents[palette];
  const char *normal[]={"FTP","R3 Settings","X Copy","Y Paste","L More","R Select"};
  const char *select[]={"Copy","Move","Rename","Delete","All","Done"};
  const int running=ftpvita_is_initialized(), recovering=running&&ftpvita_is_recovering();
  glassPanel((ZgRect){16,l.dialogTop,l.width-32,l.height-l.dialogTop-8},12,0,0);
  roundedBox(27,l.dialogTop+12,7,7,3,running?(recovering?0xff61bfff:0xff9fdf77):0xff8e8277);
  char info[112],count[64]="",rates[64]="";
  if(running){
    unsigned clients;uint64_t up,down,ur,dr;
    ftpvita_metrics_snapshot(&clients,&up,&down);ftpvita_metrics_rates(&ur,&dr);
    snprintf(info,sizeof(info),"FTP %s  %s:%u  ·  %u %s",recovering?"reconnecting":"active",
             vita_ip,(unsigned)vita_port,clients,clients==1?"client":"clients");
    snprintf(rates,sizeof(rates),"↑ %.1f  ↓ %.1f MiB/s",(double)ur/1048576.0,(double)dr/1048576.0);
    if(!l.portrait)snprintf(count,sizeof(count),"%s",rates);
  }else snprintf(info,sizeof(info),"FTP offline");
  if(mark_list.length||touch_select)snprintf(count,sizeof(count),"%d selected",mark_list.length);
  if(usb_view.state==ZUS_EJECTING){
    fitText((ZgRect){43,l.dialogTop+5,l.width-67,25},.92f,ink,"Ejecting Bottom USB…",0);
    fitText((ZgRect){43,l.dialogTop+33,l.width-67,27},.86f,sub,"Keep the cable connected for now.",0);
    return;
  }
  if(usb_owns_sd){
    const char *link=usb_view.max_packet>=1024?"USB 3 SuperSpeed":"USB file access";
    fitText((ZgRect){43,l.dialogTop+5,l.width-67,25},.92f,ink,link,0);
    fitText((ZgRect){43,l.dialogTop+33,l.width-67,27},.86f,sub,
            usbEjectBusy()?"USB busy. Finish the copy and try again.":"Press (−) to safely eject USB    ·    R3  Settings",0);
    return;
  }
  if(usbEjectBusy())snprintf(info,sizeof(info),"USB busy. Finish the copy and try again.");
  fitText((ZgRect){43,l.dialogTop+4,l.width-(l.portrait?176:242),24},.81f,ink,info,0);
  fitText((ZgRect){l.width-(l.portrait?126:192),l.dialogTop+4,l.portrait?99:164,24},.78f,sub,count,2);
  if(l.portrait&&rates[0])fitText((ZgRect){43,l.dialogTop+24,l.width-67,22},.76f,sub,rates,0);
  for(int n=0;n<6;n++){
    const ZgRect r=zg_action(l,n);
    const int disabled=touch_select?(n<4&&(!mark_list.length||(n==2&&mark_list.length!=1))):(n==3&&!copy_list.length);
    glassPanel(r,8,!disabled&&(n==5||(!touch_select&&n==0&&running)),touch_select&&n==3&&!disabled);
    fitText((ZgRect){r.x+5,r.y+(l.portrait?6:5),r.w-10,23},.91f,disabled?0xff9f9388:n==5?ac:ink,
            touch_select?select[n]:n==0&&usbCanEject(usb_view.state)?"Press (−) to eject":normal[n],1);
  }
}

#endif

int browserMain() {
  // Position
  memset(base_pos_list, 0, sizeof(base_pos_list));
  memset(rel_pos_list, 0, sizeof(rel_pos_list));

  // Paths
  memset(cur_file, 0, sizeof(cur_file));
  memset(archive_path, 0, sizeof(archive_path));

  // File lists
  memset(&file_list, 0, sizeof(FileList));
  memset(&mark_list, 0, sizeof(FileList));
  memset(&copy_list, 0, sizeof(FileList));
  memset(&install_list, 0, sizeof(FileList));

  // Current path is 'home'
  strcpy(file_list.path, HOME_PATH);

  if (use_custom_config) {
    // Last dir
    char lastdir[MAX_PATH_LENGTH];
    memset(lastdir, 0, sizeof(lastdir));
    ReadFile(VITASHELL_LASTDIR, lastdir, sizeof(lastdir) - 1);
    change_to_directory(lastdir);
  }

  // Refresh file list
  refreshFileList();

  // Init settings menu
  initSettingsMenu();
#ifdef __SWITCH2__
  char theme_pref='3'; ReadFile(THEME_PREF,&theme_pref,1); palette=theme_pref>='0'&&theme_pref<='7'?theme_pref-'0':3; applyPalette();
  char view_pref='1'; ReadFile(VIEW_PREF,&view_pref,1); grid_view=view_pref=='1';
  browserFocus(base_pos+rel_pos);
  int local_lease=0;
  unsigned usb_revision=0;
#endif

  while (1) {
    readPad();

#ifdef __SWITCH2__
    // HOME's "close software": nested viewers have already returned.
    if (switch2QuitRequested())
      break;
    if(!local_lease)local_lease=zillaUsbTryLocal();
    usb_owns_sd=!local_lease;
    settingsMenuUsbLock(usb_owns_sd);
    const int usb_state=zillaUsbView().state;
    if(pressed_pad[PAD_SELECT]&&(usb_owns_sd||((browserHasFocus()||getSettingsMenuStatus()!=SETTINGS_MENU_CLOSED)&&!isImeDialogRunning())) &&
       (usbCanEject(usb_state)||usb_state==ZUS_EJECTING)){
      pressed_pad[PAD_SELECT]=0;
      if(usbCanEject(usb_state))usbEject();
    }
    if(usb_owns_sd){
      // Use the cached file list while Explorer owns the SD session.
      // Scrolling only moves the in-memory selection; no files are opened.
      float x,y;
      const int gesture=switch2TakeTap(&x,&y);
      extern int switch2TakeRotation(void),switch2TakeRoot(void),switch2TakeFileAction(void);
      switch2TakeRotation();switch2TakeRoot();switch2TakeFileAction();
      drag_mode=0;drag_velocity=0;last_tap_pos=-1;
      if(getSettingsMenuStatus()!=SETTINGS_MENU_CLOSED){
        if(gesture==1)settingsMenuTap(x,y);
        settingsMenuCtrl();
      }else if(usb_state!=ZUS_TRANSFER){
        if(pressed_pad[PAD_START])openSettingsMenu();
        if(hold_pad[PAD_DOWN]||hold2_pad[PAD_LEFT_ANALOG_DOWN])browserFocus(base_pos+rel_pos+browserLayout().cols);
        if(hold_pad[PAD_UP]||hold2_pad[PAD_LEFT_ANALOG_UP])browserFocus(base_pos+rel_pos-browserLayout().cols);
      }
    }else{
#endif

    int refresh = REFRESH_MODE_NONE;
#ifdef __SWITCH2__
    unsigned revision=zillaUsbRevision();
    if(revision!=usb_revision){
      usb_revision=revision;
      refresh=REFRESH_MODE_NORMAL;
    }
    float tx, ty;
    int gesture=switch2TakeTap(&tx,&ty);
    extern int switch2KeyboardActive(void);extern void switch2KeyboardInput(int,float,float);extern void switch2DrawKeyboard(void);
    if(switch2KeyboardActive()){switch2KeyboardInput(gesture,tx,ty);gesture=0;memset(pressed_pad,0,sizeof(pressed_pad));}
    extern int switch2TakeRotation(void); extern void settingsMenuTap(float,float); extern void saveSettingsConfig(void);
    int rotation=switch2TakeRotation();
    if(rotation&&browserHasFocus()&&!isImeDialogRunning()){switch2_orientation=(switch2_orientation+rotation+4)%4;saveSettingsConfig();gesture=0;}
    if(gesture==1&&getSettingsMenuStatus()!=SETTINGS_MENU_CLOSED&&!isImeDialogRunning()){settingsMenuTap(tx,ty);gesture=0;}
    if(strcmp(last_tap_path,file_list.path)!=0) { last_tap_pos=-1; touch_select=0; search_query[0]=0; snprintf(last_tap_path,sizeof(last_tap_path),"%s",file_list.path); }
    for(int k=0;k<PAD_N_BUTTONS;k++) if(pressed_pad[k]) { last_tap_pos=-1; break; }
    if (!browserHasFocus() || isImeDialogRunning()) { if(gesture==1 && isMessageDialogRunning() && !isImeDialogRunning()) { extern void uncommonDialogTap(float,float); uncommonDialogTap(tx,ty); } else if(gesture==1 && getContextMenuMode()!=CONTEXT_MENU_CLOSED && !isImeDialogRunning() && getDialogStep()==DIALOG_STEP_NONE) contextMenuTap(tx,ty); gesture=0; last_tap_pos=-1; }
    if(search_pending) {
      int result=updateImeDialog();
      if(result==IME_DIALOG_RESULT_FINISHED) {
        snprintf(search_query,sizeof(search_query),"%s",(char*)getImeDialogInputTextUTF8());
        search_found=0; if(search_query[0]) { FileListEntry *e=fileListGetNthEntry(&file_list,0); for(;e;e=e->next) if(strcasestr(e->name,search_query)) { setFocusOnFilename(e->name); search_found=1; break; } }
      }
      if(result!=IME_DIALOG_RESULT_RUNNING) search_pending=0;
      gesture=0;
    }
    extern int switch2TakeFileAction(void);
    int xy=switch2TakeFileAction();
    if(browserHasFocus()&&!isImeDialogRunning()){
      if(pressed_pad[PAD_SQUARE]) { if(!touch_select){touch_select=1;pressed_pad[PAD_SQUARE]=0;} }
      if(xy&1) browserFileAction(COPY);
      if(xy&2) browserFileAction(PASTE);
    }
    extern int switch2TakeRoot(void);extern int switch2TouchState(float*,float*,float*,float*,int*);
    int root=switch2TakeRoot();
    if(root&&browserHasFocus()&&!isImeDialogRunning()){
      if(!isInArchive()){for(int n=0;n<128&&dir_level>0&&strcmp(file_list.path,"sdmc:/");n++)dirUp();
      if(strcmp(file_list.path,"sdmc:/")){char path[]="sdmc:/";if(change_to_directory(path)<0)errorDialog(VITASHELL_ERROR_NAVIGATION);}
      base_pos=rel_pos=0;touch_select=0;fileListEmpty(&mark_list);refresh=REFRESH_MODE_NORMAL;gesture=0;}
      drag_mode=0;drag_velocity=0;
    }
    float sx0,sy0,cx,cy;int moved=0;int active=switch2TouchState(&sx0,&sy0,&cx,&cy,&moved);
    uint64_t now_drag=sceKernelGetProcessTimeWide();
    float dt=drag_time?MIN(.05f,(now_drag-drag_time)/1000000.0f):.016f;drag_time=now_drag;
    if(!browserHasFocus()||isImeDialogRunning()||root||rotation){drag_mode=0;drag_velocity=0;}
    else if(active&&sy0>=BROWSER_TOP&&sy0<HINT_BAR_TOP){
      const ZgLayout l=browserLayout();
      int step=l.cols;float rowh=grid_view?l.files.h/l.rows:ZG_ROW;
      if(!drag_mode&&(sx0>=SCREEN_WIDTH-20||moved)){drag_mode=sx0>=SCREEN_WIDTH-20?2:1;drag_start_base=base_pos;drag_last_y=sy0;drag_velocity=0;drag_fraction=0;}
      if(drag_mode==2)scrollTouch(l,cy);
      else if(drag_mode==1){scrollToBase(drag_start_base+(int)((sy0-cy)/rowh)*step);if(dt>.001f)drag_velocity=.65f*drag_velocity+.35f*(drag_last_y-cy)/rowh/dt;drag_last_y=cy;}
    }else if(!active){if(drag_mode){gesture=0;if(drag_mode==2)drag_velocity=0;drag_mode=0;drag_fraction=0;}
      if(gesture||pressed_pad[PAD_UP]||pressed_pad[PAD_DOWN]||pressed_pad[PAD_ENTER]||pressed_pad[PAD_CANCEL])drag_velocity=0;
      if(fabsf(drag_velocity)>.25f){drag_fraction+=drag_velocity*dt;int rows=(int)drag_fraction;if(rows){scrollToBase(base_pos+rows*browserLayout().cols);drag_fraction-=rows;}drag_velocity*=1.0f-MIN(.9f,dt*7);}
    }
    if(gesture && browserHasFocus()){
      const ZgLayout l=browserLayout();
      const int slot=gesture==1?zg_action_at(l,tx,ty):-1;
      if(slot>=0){
        if(touch_select){
          if(slot==5){touch_select=0;fileListEmpty(&mark_list);}
          else if(slot==4){
            fileListEmpty(&mark_list);
            for(FileListEntry *e=file_list.head;e;e=e->next)
              if(strcmp(e->name,DIR_UP)!=0&&dir_level>0)fileListAddEntry(&mark_list,fileListCopyEntry(e),SORT_NONE);
          }else if(mark_list.length>0&&dir_level>0){
            setFocusOnFilename(mark_list.head->name);
            setContextMenuMainVisibilities();
            const int names[]={COPY,MOVE,RENAME,DELETE};
            for(int j=0;j<context_menu_main.n_entries;j++)
              if(context_menu_main.entries[j].name==names[slot]&&context_menu_main.entries[j].visibility==CTX_VISIBLE&&
                 (slot!=2||mark_list.length==1)){
                context_menu_main.callback(j,context_menu_main.context);
                if(slot<2){touch_select=0;fileListEmpty(&mark_list);}
                break;
              }
          }
        }else{
          const int keys[]={PAD_SELECT,PAD_START,PAD_CANCEL,PAD_ENTER,PAD_TRIANGLE,PAD_SQUARE};
          if(slot==0&&zillaUsbView().state==ZUS_EJECTING){/* wait for teardown */}
          else if(slot==0&&usbCanEject(zillaUsbView().state))usbEject();
          else if(slot==2)browserFileAction(COPY);
          else if(slot==3)browserFileAction(PASTE);
          else if(slot==5)touch_select=1;
          else pressed_pad[keys[slot]]=1;
        }
        last_tap_pos=-1;
      }else if(gesture==1&&zg_hit(l.palette,tx,ty))nextPalette();
      else if(gesture==1&&zg_hit(l.view,tx,ty))changeView(!grid_view);
      else if(gesture==1&&tx>=SCREEN_WIDTH-20&&ty>=l.files.y&&ty<l.files.y+l.files.h)scrollTouch(l,ty);
      else if(gesture>=3){
        browserFocus(base_pos+rel_pos+(gesture==3?1:-1)*(grid_view?l.cols:4));
        last_tap_pos=-1;scroll_count=0;
      }else if(gesture==1&&zg_hit(l.search,tx,ty)){
        if(search_query[0]&&zg_hit(l.clear,tx,ty)){search_query[0]=0;search_found=0;}
        else search_pending=initImeDialog("Search files",search_query,30,0,0,0)>=0;
        last_tap_pos=-1;
      }else{
        const int row=zg_hit_row(l,grid_view,file_list.length,base_pos,tx,ty);
        if(row>=0){
          rel_pos=row;scroll_count=0;scroll_x=FILE_X;
          const int pos=base_pos+row;
          const uint64_t now=sceKernelGetProcessTimeWide();
          if(gesture==2){pressed_pad[PAD_TRIANGLE]=1;last_tap_pos=-1;}
          else if(touch_select){
            FileListEntry *selected=fileListGetNthEntry(&file_list,pos);
            if(selected&&strcmp(selected->name,DIR_UP)!=0)pressed_pad[PAD_SQUARE]=1;
            last_tap_pos=-1;
          }else if(last_tap_pos==pos&&now-last_tap_time<350000){pressed_pad[PAD_ENTER]=1;last_tap_pos=-1;}
          else{last_tap_pos=pos;last_tap_time=now;}
        }
      }
    }
#endif

    // Control
    if (getDialogStep() != DIALOG_STEP_NONE) {
      refresh = dialogSteps();
      // scroll_count = 0;
#ifndef __SWITCH2__
    } else if (getAdhocDialogStatus() != ADHOC_DIALOG_CLOSED) {
      adhocDialogCtrl();
#endif
    } else if (getPropertyDialogStatus() != PROPERTY_DIALOG_CLOSED) {
      propertyDialogCtrl();
      scroll_count = 0;
    } else if (getSettingsMenuStatus() != SETTINGS_MENU_CLOSED) {
      settingsMenuCtrl();
    } else if (getContextMenuMode() != CONTEXT_MENU_CLOSED) {
      contextMenuCtrl();
    } else {
#ifdef __SWITCH2__
      if(!search_pending)
#endif
      {int control_refresh=fileBrowserMenuCtrl();if(control_refresh!=REFRESH_MODE_NONE)refresh=control_refresh;}
    }

#ifndef __SWITCH2__
    // Receive system event
    SceAppMgrSystemEvent event;
    sceAppMgrReceiveSystemEvent(&event);

    // Refresh on app resume
    if (event.systemEvent == SCE_APPMGR_SYSTEMEVENT_ON_RESUME) {
      sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_USB_CONNECTION);
      pfsUmount(); // umount game data at resume
      refresh = REFRESH_MODE_NORMAL;
    }
#endif
    if (refresh != REFRESH_MODE_NONE) {
      // Refresh lists
      refreshFileList();
      refreshMarkList();
      refreshCopyList();

      // Focus
      if (refresh == REFRESH_MODE_SETFOCUS)
        setFocusOnFilename(focus_name);
    }

 #ifdef __SWITCH2__
      if((browserHasFocus()||getSettingsMenuStatus()!=SETTINGS_MENU_CLOSED)&&
         !isImeDialogRunning()&&!isMessageDialogRunning()&&
         !search_pending&&!isInArchive()&&!ftpvita_owns_sd()){
        zillaUsbEndLocal();
        local_lease=0;
      }
    }
    browserFocus(base_pos+rel_pos);
#endif
    // Start drawing
    startDrawing(bg_browser_image);
#ifdef __SWITCH2__
    usb_view=zillaUsbView();
    const ZgLayout l=browserLayout();
    drawBackdrop(l);
    drawBrowserChrome(l,file_list.path,MAX(0,file_list.length-(dir_level>0)),search_query,search_found);
    if(grid_view)drawGrid();else drawGlassList();
    drawScrollbar(l,base_pos,file_list.length);
    if(browserHasFocus())drawControlHints();
#else
    drawShellInfo(file_list.path);
    drawScrollBar(base_pos,file_list.length);
    // Draw legacy Vita list
    {
    FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos);
    if (file_entry) {
      int i;
      for (i = 0; i < MAX_ENTRIES && (base_pos + i) < file_list.length; i++) {
        uint32_t color = FILE_COLOR;
        #ifdef __SWITCH2__
        float y = BROWSER_TOP + (i * FONT_Y_SPACE);
        if(y+FONT_Y_SPACE>HINT_BAR_TOP) break;
#else
        float y = START_Y + (i * FONT_Y_SPACE);
#endif

        vita2d_texture *icon = NULL;
        if (file_entry->is_symlink) {
          if (file_entry->symlink->to_file) {
            color = FILE_SYMLINK_COLOR;
            icon = file_symlink_icon;
          } else {
            color = FOLDER_SYMLINK_COLOR;
            icon = folder_symlink_icon;
          }
        }
        // Folder
        else if (file_entry->is_folder) {
          color = FOLDER_COLOR;
          icon = folder_icon;
        } else {
          switch (file_entry->type) {
            case FILE_TYPE_BMP:
            case FILE_TYPE_PNG:
            case FILE_TYPE_JPEG:
              color = IMAGE_COLOR;
              icon = image_icon;
              break;
              
            case FILE_TYPE_VPK:
            case FILE_TYPE_ARCHIVE:
              color = ARCHIVE_COLOR;
              icon = archive_icon;
              break;
              
            case FILE_TYPE_MP3:
            case FILE_TYPE_OGG:
              color = IMAGE_COLOR;
              icon = audio_icon;
              break;
              
            case FILE_TYPE_SFO:
              color = SFO_COLOR;
              icon = sfo_icon;
              break;
            
            case FILE_TYPE_INI:
            case FILE_TYPE_TXT:
            case FILE_TYPE_XML:
              color = TXT_COLOR;
              icon = text_icon;
              break;
              
            default:
              color = FILE_COLOR;
              icon = file_icon;
              break;
          }
        }

#ifdef __SWITCH2__
        // A subtle full-row focus background, independent of file type.
        if (i == rel_pos) {
          vita2d_draw_rectangle(SHELL_MARGIN_X - 4.0f, y, MARK_WIDTH + 8.0f, FONT_Y_SPACE, ((accents[palette]&0xffffff)|0x50000000));
          vita2d_draw_rectangle(SHELL_MARGIN_X - 4.0f, y, 3.0f, FONT_Y_SPACE, accents[palette]);
        }
#endif
        // Draw icon
#ifdef __SWITCH2__
        drawModernIcon(file_entry,SHELL_MARGIN_X,y+2,22);
#else
        if (icon) vita2d_draw_texture(icon,SHELL_MARGIN_X,y+3.0f);
#endif

        // Current position
        if (i == rel_pos)
          color = FOCUS_COLOR;

        // Marked
        if (fileListFindEntry(&mark_list, file_entry->name))
          vita2d_draw_rectangle(SHELL_MARGIN_X, y + 3.0f, MARK_WIDTH, FONT_Y_SPACE, MARKED_COLOR);

 #ifdef __SWITCH2__
        if(touch_select && strcmp(file_entry->name,DIR_UP)!=0) { vita2d_draw_rectangle(SHELL_MARGIN_X,y+5,16,16,0xFF7C7167); vita2d_draw_rectangle(SHELL_MARGIN_X+2,y+7,12,12,fileListFindEntry(&mark_list,file_entry->name)?accents[palette]:panels[palette]); }
#endif
        // Draw file name
        vita2d_enable_clipping();
        vita2d_set_clip_rectangle(FILE_X + 1.0f, y, FILE_X + 1.0f + MAX_NAME_WIDTH, y + FONT_Y_SPACE);

        float x = FILE_X;

        char file_name[MAX_PATH_LENGTH];
        memset(file_name, 0, sizeof(file_name));

        if (file_entry->is_symlink) {
          snprintf(file_name, MAX_PATH_LENGTH, "%s  → %s",
                   file_entry->name, file_entry->symlink->target_path);
        } else {
          snprintf(file_name,sizeof(file_name),"%s",file_entry->name);
        }
        if (i == rel_pos) {
          int width = (int)pgf_text_width(file_name);
          if (width >= MAX_NAME_WIDTH) {
            if (scroll_count < 60) {
              scroll_x = x;
            } else if (scroll_count < width + 90) {
              scroll_x--;
            } else if (scroll_count < width + 120) {
              color = (color & 0x00FFFFFF) | ((((color >> 24) * (scroll_count - width - 90)) / 30) << 24); // fade-in in 0.5s
              scroll_x = x;
            } else {
              scroll_count = 0;
            }
            
            scroll_count++;
            
            x = scroll_x;
          }
        }

        pgf_draw_text(x, y, color, file_name);

        vita2d_disable_clipping();

        // File information
        if (strcmp(file_entry->name, DIR_UP) != 0) {
          if (dir_level == 0) {
            char used_size_string[16], max_size_string[16];
            int max_size_x = ALIGN_RIGHT(INFORMATION_X, pgf_text_width("0000.00 MB"));
            int separator_x = ALIGN_RIGHT(max_size_x, pgf_text_width("  /  "));
            if (file_entry->size != 0 && file_entry->size2 != 0) {
              getSizeString(used_size_string, file_entry->size2 - file_entry->size);
              getSizeString(max_size_string, file_entry->size2);
            } else {
              strcpy(used_size_string, "-");
              strcpy(max_size_string, "-");
            }
            
            float x = ALIGN_RIGHT(INFORMATION_X, pgf_text_width(max_size_string));
            pgf_draw_text(x, y, color, max_size_string);
            pgf_draw_text(separator_x, y, color, "  /");
            x = ALIGN_RIGHT(separator_x, pgf_text_width(used_size_string));
            pgf_draw_text(x, y, color, used_size_string);
          } else {
            char *str = NULL;
            char string[16];
            if (!file_entry->is_folder) {
              // Folder/size
              getSizeString(string, file_entry->size);
              str = string;
            } else {
              str = language_container[FOLDER];
            }
            pgf_draw_text(ALIGN_RIGHT(INFORMATION_X, pgf_text_width(str)), y, color, str);
          }

          // Date
          char date_string[16];
          getDateString(date_string, date_format, &file_entry->mtime);

          char time_string[24];
          getTimeString(time_string, time_format, &file_entry->mtime);

          char string[64];
          if(file_entry->mtime.year<=1970) snprintf(string,sizeof(string),"-"); else snprintf(string,sizeof(string),"%s %s",date_string,time_string);

          float x = ALIGN_RIGHT(SCREEN_WIDTH - SHELL_MARGIN_X, pgf_text_width(string));
          pgf_draw_text(x, y, color, string);
        }

        // Next
        file_entry = file_entry->next;
      }
    }

    }
#endif
    // Draw
    drawSettingsMenu();
    drawContextMenu();
#ifndef __SWITCH2__
    drawAdhocDialog();
#endif
    drawPropertyDialog();

    // End drawing
#ifdef __SWITCH2__
    extern void switch2DrawKeyboard(void);
    switch2DrawKeyboard();
    drawUsbTransfer(browserLayout());
#endif
    endDrawing();
  }

#ifdef __SWITCH2__
  zillaUsbStop();
  if(local_lease)zillaUsbEndLocal();
#endif

  // Empty lists
  fileListEmpty(&copy_list);
  fileListEmpty(&mark_list);
  fileListEmpty(&file_list);
  fileListEmpty(&install_list);

  return 0;
}
