#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

typedef uint32_t u32;
#define MU_SQUAD 1
static bool s_on;
static bool squad_live;
static bool gmSquad_Live(void) { return squad_live; }

#include "stage_table_fits_body.h"
#include "grStageExp_On_body.h"

int main(void)
{
    const u32 valid[] = { 0x20, 0xFFFFFFFFu, 0xCC000030, 0x3F,
                          0xCD000050, 16, 0xFFFFFFFFu, 0xFFFFFFFFu };
    const u32 header[] = { 0x1C, 0, 0xFFFFFFFFu };
    const u32 unaligned[] = { 0x23, 0, 0xFFFFFFFFu };
    const u32 bad_pointer[] = { 0xCC000030, 0x40, 0xFFFFFFFFu };
    const u32 partial_word[] = { 0xCD000020, 6, 0, 0xFFFFFFFFu };
    const u32 huge_fill[] = { 0xCD000020, 0xFFFFFFFCu, 0, 0xFFFFFFFFu };
    const u32 unknown[] = { 0xFE000020, 0, 0xFFFFFFFFu };
    assert(stage_table_fits(valid, 0x40));
    assert(!stage_table_fits(valid, 0x3F));
    assert(!stage_table_fits(header, 0x40));
    assert(!stage_table_fits(unaligned, 0x40));
    assert(!stage_table_fits(bad_pointer, 0x40));
    assert(!stage_table_fits(partial_word, 0x40));
    assert(!stage_table_fits(huge_fill, 0x40));
    assert(!stage_table_fits(unknown, 0x40));

    assert(!grStageExp_On());
    s_on = true;
    assert(!grStageExp_On());
    squad_live = true;
    assert(grStageExp_On());
    s_on = false;
    assert(!grStageExp_On());
    return 0;
}
