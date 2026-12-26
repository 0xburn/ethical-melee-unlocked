/* Controllers. The host's input layer (every device kind, rebinding, auto L-cancel) produces the four
 * pads; this copies them into the game's structures. */
#include <dolphin/pad.h>

#include "mu_shim.h"
#include <string.h>

BOOL PADInit(void) { return 1; }
int PADReset(u32 mask) { (void) mask; return 1; }
BOOL PADRecalibrate(u32 mask) { (void) mask; return 1; }
void PADSetSamplingRate(u32 msec) { (void) msec; }
void PADSetSpec(u32 spec) { (void) spec; }

/* PADControlMotor(chan, command): 0 stop, 1 rumble, 2 stop hard. */
void PADControlMotor(s32 chan, u32 command)
{
    /* Online, only the local player's port rumbles, on its physical port (shim/mu_online_audio.c). */
    s32 port = mu_online_motor_port(chan, command);
    if (port >= 0) {
        mu_pad_motor(port, command == 1);
    }
}

/* Options > Rumble is the last word for the controller in that port (owner 2026-12-05: rumble
 * ignored the setting). The game asks a name tag's own switch instead when the player uses one
 * (gm_RumbleEnabledForPlayer), and new tags start on; online it asks the match slot, which need not
 * be the controller's port. Here the port is the physical one in both cases, so Off is Off. Stops
 * always pass. Triples' pads 5 and 6 have no Options switch. */
int GetRumbleSettingOfPort(int port);   /* gm/gmmain_lib.c (its ssize_t is int here) */
static int mu_pad_rumble_allowed(int port)
{
    return port < 0 || port >= 4 || GetRumbleSettingOfPort(port) != 0;
}

/* A motor the online code sets itself, when a rollback or the match ends. */
void mu_pad_motor(int port, int on) { mu_host->pad_rumble(port, on && mu_pad_rumble_allowed(port)); }

/* The controller last used, from the pads as they are plugged in (before the Friends lobby moves them to a seat):
 * a button pressed or the stick pushed that was not on the read before. -1 until one is. A select opened without
 * a press (the launcher's rooms) asks which controller is the player's (mu_slippi_menu.c). */
static unsigned short pad_seen[4];
static int pad_last = -1;
int mu_pad_last_used(void) { return pad_last; }
static void mu_pad_note_use(const MuPadStatus pads[4])
{
    int i;
    for (i = 0; i < 4; i++) {
        /* 0x2000: a bit PADStatus.button never carries, here the stick off its middle */
        const int push = pads[i].stick_x > 40 || pads[i].stick_x < -40 || pads[i].stick_y > 40 || pads[i].stick_y < -40;
        const unsigned short now = pads[i].err == 0 ? (unsigned short) ((pads[i].button & 0x1FFF) | (push ? 0x2000 : 0)) : 0;
        if (now & ~pad_seen[i]) pad_last = i;
        pad_seen[i] = now;
    }
}

u32 PADRead(PADStatus* status)
{
    MuPadStatus pads[4];
    u32 mask = 0;
    int i;
    mu_host->pad_read(pads);
    mu_pad_note_use(pads);
    for (i = 0; i < 4; i++) {
        /* The padding byte after err too: copied into the pad queues, it would hold stack bytes. */
        memset(&status[i], 0, sizeof status[i]);
        status[i].button = pads[i].button;
        status[i].stickX = pads[i].stick_x;
        status[i].stickY = pads[i].stick_y;
        status[i].substickX = pads[i].sub_x;
        status[i].substickY = pads[i].sub_y;
        status[i].triggerLeft = pads[i].trigger_l;
        status[i].triggerRight = pads[i].trigger_r;
        status[i].analogA = pads[i].analog_a;
        status[i].analogB = pads[i].analog_b;
        status[i].err = pads[i].err;
        if (pads[i].err == 0)
            mask |= 0x80000000u >> i;
    }
    return mask;
}

/* PADClamp is the SDK's own (pad/PadClamp.c), compiled with the game. */
