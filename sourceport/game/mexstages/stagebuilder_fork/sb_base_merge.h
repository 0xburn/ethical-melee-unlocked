/* The in-game editor's base stage: the release's overlay joined onto the player's retail stage file
 * (sb_base_merge.c). */
#ifndef SB_BASE_MERGE_H
#define SB_BASE_MERGE_H

/* Joins overlay (StageBuilder/base_<host>.overlay.dat) onto retail (the host's file from the disc). On success
 * returns 1 and a new file in *out (free it with sb_base_merge_free); on failure returns 0 with a one-line reason in
 * *why. */
int sb_base_merge(const unsigned char* retail, unsigned int retail_size, const unsigned char* overlay,
                  unsigned int overlay_size, unsigned char** out, unsigned int* out_size, const char** why);
void sb_base_merge_free(unsigned char* data);

#endif
