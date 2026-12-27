#ifndef SMN_SERVICES_H
#define SMN_SERVICES_H

#include <sys/types.h>
#include <time.h>

void smn_services_start_due(pid_t (*spawn)(char *const []));
void smn_services_reaped(pid_t pid);
int smn_services_timeout(struct timespec *timeout);

#endif
