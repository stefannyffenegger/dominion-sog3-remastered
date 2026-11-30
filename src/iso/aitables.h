/* Game logic: the computer player's three record tables (aitables.c) */
#ifndef DOMINION_ISO_AITABLES_H
#define DOMINION_ISO_AITABLES_H

#include <stdint.h>

int32_t __cdecl ai_tables_init(void);

void __cdecl ai_tables_free(void);
void __cdecl ai_shutdown(void);

int32_t __cdecl ai_data_write(int32_t f);
int32_t __cdecl ai_data_read(int32_t f);

#endif
