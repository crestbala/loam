// A crash handler a parent app installed (a Mach exception port, inherited)
// would see a fault before the program's own signal handler does.
#ifdef __APPLE__
#include <mach/mach.h>
void own_exceptions(void) {
    task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, MACH_PORT_NULL, EXCEPTION_DEFAULT, THREAD_STATE_NONE);
}
#else
void own_exceptions(void) {}
#endif
