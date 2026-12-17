#ifndef BIOIES_PPG_SESSION_H
#define BIOIES_PPG_SESSION_H
#include <stdint.h>
#include <stdbool.h>
enum {
    PPG_FAULT_NONE, PPG_FAULT_ACQUISITION, PPG_FAULT_PIPELINE,
    PPG_FAULT_TRANSPORT, PPG_FAULT_START, PPG_FAULT_STOP
};
uint32_t ppg_session_init(void);
void ppg_session_poll(void);
void ppg_session_disconnected(void);
bool ppg_session_restart_ready(void);
#endif
