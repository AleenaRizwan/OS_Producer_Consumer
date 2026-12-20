// prodcon.c - kernel side of the Producer-Consumer project (CS311, GIKI)
//
// Three new system calls:
//   sys_pc_produce_log(producer_id, item, priority)  -> log + count a produced item
//   sys_pc_consume_log(consumer_id, item, priority)  -> log + count a consumed item
//   sys_pc_get_stats(stats, reset)                   -> copy 4 counters to user space
//
// priority: 1 = HIGH, 0 = NORMAL
// stats[0] = HIGH produced     stats[1] = NORMAL produced
// stats[2] = HIGH consumed     stats[3] = NORMAL consumed

#include <linux/kernel.h>
#include <linux/syscalls.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>

static int pc_stats[4];
static DEFINE_SPINLOCK(pc_lock);

SYSCALL_DEFINE3(pc_produce_log, int, producer_id, int, item, int, priority)
{
	spin_lock(&pc_lock);
	if (priority == 1)
		pc_stats[0]++;
	else
		pc_stats[1]++;
	spin_unlock(&pc_lock);

	printk(KERN_INFO "prodcon: Producer %d produced item %d [%s]\n",
	       producer_id, item, priority == 1 ? "HIGH" : "NORMAL");
	return 0;
}

SYSCALL_DEFINE3(pc_consume_log, int, consumer_id, int, item, int, priority)
{
	spin_lock(&pc_lock);
	if (priority == 1)
		pc_stats[2]++;
	else
		pc_stats[3]++;
	spin_unlock(&pc_lock);

	printk(KERN_INFO "prodcon: Consumer %d consumed item %d [%s]\n",
	       consumer_id, item, priority == 1 ? "HIGH" : "NORMAL");
	return 0;
}

SYSCALL_DEFINE2(pc_get_stats, int __user *, stats, int, reset)
{
	int copy[4];
	int i;

	spin_lock(&pc_lock);
	for (i = 0; i < 4; i++) {
		copy[i] = pc_stats[i];
		if (reset)
			pc_stats[i] = 0;
	}
	spin_unlock(&pc_lock);

	if (copy_to_user(stats, copy, sizeof(copy)))
		return -EFAULT;
	return 0;
}
