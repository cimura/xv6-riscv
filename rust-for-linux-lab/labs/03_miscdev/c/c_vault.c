// SPDX-License-Identifier: GPL-2.0
/*
 * Lab 03 (C): miscdevice /dev/c_vault with kref-managed shared state,
 * per-fd session state via private_data, read/write, and ioctl.
 */

#include <linux/fs.h>
#include <linux/init.h>
#include <linux/ioctl.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define MAX_VAULT_LEN 4096

#define VAULT_IOC_MAGIC 'V'
#define VAULT_IOC_CLEAR _IO(VAULT_IOC_MAGIC, 0x01)
#define VAULT_IOC_ADD   _IOW(VAULT_IOC_MAGIC, 0x02, s64)
#define VAULT_IOC_STATS _IOR(VAULT_IOC_MAGIC, 0x03, u64[4])

struct vault_shared {
	struct kref refcount;
	struct mutex lock;
	u8 *buf;
	size_t len;
	u64 total_writes;
	u64 total_reads;
	s64 accumulator;
	u64 next_session_id;
};

struct vault_session {
	struct vault_shared *shared;
	u64 session_id;
	u64 ops_count;
};

static struct vault_shared *global_vault;

static void vault_shared_release(struct kref *kref)
{
	struct vault_shared *s = container_of(kref, struct vault_shared, refcount);

	pr_info("c_vault: kref reached 0, freeing shared state\n");
	mutex_destroy(&s->lock);
	kfree(s->buf);
	kfree(s);
}

static int c_vault_open(struct inode *inode, struct file *file)
{
	struct vault_session *sess;

	sess = kzalloc(sizeof(*sess), GFP_KERNEL);
	if (!sess)
		return -ENOMEM;

	kref_get(&global_vault->refcount);
	sess->shared = global_vault;

	mutex_lock(&global_vault->lock);
	sess->session_id = ++global_vault->next_session_id;
	mutex_unlock(&global_vault->lock);

	file->private_data = sess;
	pr_info("c_vault: open session=%llu\n", sess->session_id);
	return 0;
}

static int c_vault_release(struct inode *inode, struct file *file)
{
	struct vault_session *sess = file->private_data;

	pr_info("c_vault: close session=%llu (ops=%llu)\n",
		sess->session_id, sess->ops_count);
	kref_put(&sess->shared->refcount, vault_shared_release);
	kfree(sess);
	return 0;
}

static ssize_t c_vault_read(struct file *file, char __user *ubuf,
			    size_t count, loff_t *ppos)
{
	struct vault_session *sess = file->private_data;
	struct vault_shared *s = sess->shared;
	ssize_t ret;

	mutex_lock(&s->lock);
	s->total_reads++;
	sess->ops_count++;
	ret = simple_read_from_buffer(ubuf, count, ppos, s->buf, s->len);
	mutex_unlock(&s->lock);

	return ret;
}

static ssize_t c_vault_write(struct file *file, const char __user *ubuf,
			     size_t count, loff_t *ppos)
{
	struct vault_session *sess = file->private_data;
	struct vault_shared *s = sess->shared;
	u8 *new_buf;

	if (count > MAX_VAULT_LEN)
		return -EINVAL;

	new_buf = kmalloc(count ? count : 1, GFP_KERNEL);
	if (!new_buf)
		return -ENOMEM;

	if (count && copy_from_user(new_buf, ubuf, count)) {
		kfree(new_buf);
		return -EFAULT;
	}

	mutex_lock(&s->lock);
	kfree(s->buf);
	s->buf = new_buf;
	s->len = count;
	s->total_writes++;
	sess->ops_count++;
	*ppos = 0;
	mutex_unlock(&s->lock);

	return count;
}

static long c_vault_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct vault_session *sess = file->private_data;
	struct vault_shared *s = sess->shared;
	void __user *uarg = (void __user *)arg;

	switch (cmd) {
	case VAULT_IOC_CLEAR:
		mutex_lock(&s->lock);
		kfree(s->buf);
		s->buf = NULL;
		s->len = 0;
		s->accumulator = 0;
		sess->ops_count++;
		mutex_unlock(&s->lock);
		return 0;

	case VAULT_IOC_ADD: {
		s64 delta;

		if (copy_from_user(&delta, uarg, sizeof(delta)))
			return -EFAULT;

		mutex_lock(&s->lock);
		s->accumulator += delta;
		sess->ops_count++;
		mutex_unlock(&s->lock);
		return 0;
	}

	case VAULT_IOC_STATS: {
		u64 stats[4];

		mutex_lock(&s->lock);
		stats[0] = s->total_writes;
		stats[1] = s->total_reads;
		stats[2] = (u64)s->len;
		stats[3] = (u64)s->accumulator;
		sess->ops_count++;
		mutex_unlock(&s->lock);

		if (copy_to_user(uarg, stats, sizeof(stats)))
			return -EFAULT;
		return 0;
	}

	default:
		return -ENOTTY;
	}
}

static const struct file_operations c_vault_fops = {
	.owner = THIS_MODULE,
	.open = c_vault_open,
	.release = c_vault_release,
	.read = c_vault_read,
	.write = c_vault_write,
	.unlocked_ioctl = c_vault_ioctl,
};

static struct miscdevice c_vault_miscdev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "c_vault",
	.fops = &c_vault_fops,
};

static int __init c_vault_init(void)
{
	int ret;

	global_vault = kzalloc(sizeof(*global_vault), GFP_KERNEL);
	if (!global_vault)
		return -ENOMEM;

	kref_init(&global_vault->refcount);
	mutex_init(&global_vault->lock);

	ret = misc_register(&c_vault_miscdev);
	if (ret) {
		kref_put(&global_vault->refcount, vault_shared_release);
		global_vault = NULL;
		return ret;
	}

	pr_info("c_vault: registered /dev/c_vault\n");
	return 0;
}

static void __exit c_vault_exit(void)
{
	misc_deregister(&c_vault_miscdev);
	kref_put(&global_vault->refcount, vault_shared_release);
	global_vault = NULL;
	pr_info("c_vault: unregistered /dev/c_vault\n");
}

module_init(c_vault_init);
module_exit(c_vault_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Rust for Linux Lab");
MODULE_DESCRIPTION("Lab 03: C miscdevice vault with kref and file_operations");
