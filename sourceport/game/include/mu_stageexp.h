/* Stage Expansion in Squad Strike matches (shim/mu_stageexp.c; based on Squad Strike by Chris (x9x9x9x9x9),
 * https://github.com/x9x9x9x9x9/squad-strike, used with the author's permission (11-03-2026)). */
#ifndef MU_STAGEEXP_H
#define MU_STAGEEXP_H

#include <stdbool.h>
#include <melee/gr/forward.h>
#include <melee/gr/types.h>

bool grStageExp_On(void);
/// Take the setting for the stage about to load (gmvs.c, before Stage_802251E8).
void grStageExp_Latch(void);
/// Queue a dedicated offline Stadium tile's rule for the next match only.
void grStageExp_SetFrozenPick(bool picked);
bool grStageExp_PendingFrozenPick(void);
bool grStageExp_FrozenPick(void);
/// Rainbow Cruise stays unexpanded because the upstream layout crashes.
bool grStageExp_RCruiseOn(void);
/// Patch the loaded stage file for this stage (gmvs.c, right after Stage_802251E8 loads it).
void grStageExp_PatchStageFile(StKind stkind);

#endif
