/*
 * heartbeat.h - shared by guardd.c and guardsup.c
 *
 * guardd's safety thread sends a QNX pulse to the supervisor every HB_PERIOD_MS.
 * If the supervisor hears nothing for HB_TIMEOUT_MS, it treats guardd as hung.
 * Both values are our own assumptions.
 */
#ifndef NERVEGUARD_HEARTBEAT_H
#define NERVEGUARD_HEARTBEAT_H
#include <sys/neutrino.h>

#define HB_ENV         "NG_SUP_CHID"              /* set by guardsup: its channel id */
#define HB_PERIOD_MS   10
#ifndef HB_TIMEOUT_MS
#define HB_TIMEOUT_MS  50
#endif
#define HB_TICK        (_PULSE_CODE_MINAVAIL + 0) /* timer -> guardd safety thread */
#define HB_BEAT        (_PULSE_CODE_MINAVAIL + 1) /* guardd -> guardsup: alive */
#define HB_END         (_PULSE_CODE_MINAVAIL + 2) /* guardd -> guardsup: run over, stop watching */
#endif
