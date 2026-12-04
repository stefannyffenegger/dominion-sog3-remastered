/* The game's InstallShield 5 cabinet */
#ifndef SETUP_CAB_H
#define SETUP_CAB_H

#include <stddef.h>
#include <stdint.h>

/* writes every file of the cabinet under out (its folders kept) except those skip() returns
 * nonzero for (paths with '/'); 1 if all went well, the number of files in *files */
int cab_extract(const uint8_t *cab, size_t size, const char *out, int (*skip)(const char *path), int *files);

#endif
