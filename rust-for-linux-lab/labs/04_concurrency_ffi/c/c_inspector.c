// SPDX-License-Identifier: GPL-2.0
/*
 * Lab 04 (C): Task/time introspection, explicit ABI struct layout,
 * and SMP contention via spinlock_t on /dev/c_inspector.
 */

#include <linux/fs.h>
#include <linux/init.h>
#include <linux/ioctl.h>
#include <linux/jiffies.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>

struct inspector_snapshot {
	s32 pid;
	s32 tgid;
	u64 hits;
	u64 uptime_ns;
	u64 jiffies_now;
};

static_assert(sizeof(struct inspector_snapshot) == 32,
	      "inspector_snapshot must have no implicit padding");

#define INSPECT_IOC_MAGIC    'I'
#define INSPECT_IOC_BUMP     _IOW(INSPECT_IOC_MAGIC, 0x01, u64)
#define INSPECT_IOC_SNAPSHOT _IOR(INSPECT_IOC_MAGIC, 0x02, struct inspector_snapshot)

static DEFINE_SPINLOCK(hits_lock);
static u64 global_hits;

static long c_inspector_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	void __user *uarg = (void __user *)arg;

	switch (cmd) {
	case INSPECT_IOC_BUMP: {
		u64 delta;

		if (copy_from_user(&delta, uarg, sizeof(delta)))
			return -EFAULT;

		spin_lock(&hits_lock);
		global_hits += delta;
		spin_unlock(&hits_lock);
		return 0;
	}

	case INSPECT_IOC_SNAPSHOT: {
		struct inspector_snapshot snap = {0};

		spin_lock(&hits_lock);
		snap.hits = global_hits;
		spin_unlock(&hits_lock);

		snap.pid = current->pid;
		snap.tgid = current->tgid;
		snap.uptime_ns = ktime_get_ns();
		snap.jiffies_now = (u64)READ_ONCE(jiffies);

		if (copy_to_user(uarg, &snap, sizeof(snap)))
			return -EFAULT;
		return 0;
	}

	default:
		return -ENOTTY;
	}
}

static const struct file_operations c_inspector_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = c_inspector_ioctl,
};

static struct miscdevice c_inspector_miscdev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "c_inspector",
	.fops = &c_inspector_fops,
};

static int __init c_inspector_init(void)
{
	int ret;

	spin_lock(&hits_lock);
	global_hits = 0;
	spin_unlock(&hits_lock);

	ret = misc_register(&c_inspector_miscdev);
	if (ret)
		return ret;

	pr_info("c_inspector: registered /dev/c_inspector\n");
	return 0;
}

static void __exit c_inspector_exit(void)
{
	misc_deregister(&c_inspector_miscdev);
	pr_info("c_inspector: exit final hits=%llu\n", global_hits);
}

module_init(c_inspector_init);
module_exit(c_inspector_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Rust for Linux Lab");
MODULE_DESCRIPTION("Lab 04: C inspector for ABI layout and SMP spinlock contention");
