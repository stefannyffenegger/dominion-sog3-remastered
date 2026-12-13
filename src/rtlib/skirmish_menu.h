/* (ours) Single Player -> SKIRMISH (skirmish_menu.c) */
#ifndef DOMINION_RTLIB_SKIRMISH_MENU_H
#define DOMINION_RTLIB_SKIRMISH_MENU_H

#include <stdint.h>
#include "res.h"

/* the label's bitmap when id is its copy, else bm (ResLoadResource) */
uint8_t *skirmish_menu_bitmap(ResFile *rf, uint32_t id, uint8_t *bm, uint32_t *size);
/* 1 if id is the SKIRMISH button's handler: then the hosting menus are walked */
int skirmish_menu_action(uint32_t id);
/* after each handler run from the queue (script_run, depth 0) */
void skirmish_menu_after(void);
/* NETPLAY: whether the session being created is the skirmish's (exported, once) */
int __cdecl RtTakeLocalSession(void);
int __cdecl RtMapEditorMode(void); /* (ours, exported) 1: MAP MAKER was chosen */

#endif
