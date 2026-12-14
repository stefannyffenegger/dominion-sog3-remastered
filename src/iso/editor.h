#ifndef ISO_EDITOR_H
#define ISO_EDITOR_H
#include <stdint.h>
/* (ours) the map editor (editor.c) */
int editor_active(void);
int editor_click(void);
int editor_right_click(void);
void editor_frame(void);
int editor_key(uint32_t msg, uintptr_t wp);
void editor_list_files(void);
int editor_new_info(const char *name, char *title, uint32_t *info);
void editor_map_chosen(const char *name);
#endif
