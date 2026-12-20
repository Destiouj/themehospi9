#ifndef THEMEHOSPI9_MAC9_NET_GLUE_H
#define THEMEHOSPI9_MAC9_NET_GLUE_H

#include <Multiverse.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void Mac9Net_Init(bool *running_flag);
void Mac9Net_Pump(void);
bool Mac9Net_HandleEvent(EventRecord *ev);
bool Mac9Net_IsBusy(void);
void Mac9Net_CheckUpdates(void);
void Mac9Net_OpenVersions(void);
void Mac9Net_Shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
