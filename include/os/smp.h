#ifndef SMP_H
#define SMP_H
#include <type.h>
#include <os/lock.h>

#define NR_CPUS 2
#define HART0 0
#define HART1 1
#define HART2MASK(hart_id) (1UL << (hart_id))

typedef uint64_t hartid_t;

extern spin_lock_t kernel_lock;
extern int kernel_lock_holder;

extern void smp_init();
extern void wakeup_other_hart();
extern uint64_t get_current_cpu_id();
extern void lock_kernel();
extern void unlock_kernel();

#endif /* SMP_H */
