/* x9's 20XX Falcon is a character variant, unrelated to 20XX Melee 1.03.
 * Local Squad Strike and playback of local recordings. No online capability. */
#ifndef MU_SQUAD_FALCON_H
#define MU_SQUAD_FALCON_H

#if MU_SQUAD
#include <melee/ft/forward.h>
#include <sysdolphin/baselib/forward.h>

bool mu_squad_falcon_local(void);
void mu_squad_falcon_clear_picks(void);
bool mu_squad_falcon_selected(int port);
void mu_squad_falcon_toggle(int port);
void mu_squad_falcon_match_start(void);
void mu_squad_falcon_replay_setup(unsigned mask);
void mu_squad_falcon_apply(Fighter* fp);
bool mu_squad_falcon_is_variant(const Fighter* fp);
void mu_squad_falcon_interrupt(HSD_GObj* gobj);
#endif
#endif
