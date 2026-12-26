#ifndef APP_TASKS_H_
#define APP_TASKS_H_

#include "fault_blackbox.h"

#include <stdint.h>

extern fault_blackbox_t g_fault_blackbox;

void app_tasks_init_and_create(void);

#endif /* APP_TASKS_H_ */
