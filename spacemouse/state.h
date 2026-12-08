/* Shared between the Mac helper (bridge.m) and the Windows-side component
 * (tdxinput.c): one small file that both map into memory. The helper is the only
 * writer. seq is odd while a write is in progress (a "seqlock"). */
#ifndef SPACEMOUSE_STATE_H
#define SPACEMOUSE_STATE_H
#include <stdint.h>
#define SM_MAGIC 0x314d5357u /* "WSM1" */
struct sm_state
{
    uint32_t magic;
    volatile uint32_t seq;      /* +2 per update */
    int16_t  axis[6];           /* x, y, z, rx, ry, rz as the Mac driver reports them */
    uint32_t buttons;           /* bit n = button n+1 down */
    uint32_t active;            /* 1 while the helper has the device for Altium */
    uint32_t heartbeat;         /* helper's clock, seconds; 0 = helper not running */
    uint32_t reserved[9];
};
#endif
