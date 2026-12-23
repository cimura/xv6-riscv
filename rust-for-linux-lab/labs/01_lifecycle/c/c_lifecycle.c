// SPDX-License-Identifier: GPL-2.0
/*
 * Lab 01 (C): Module metadata, parameters, heap allocation, and goto unwinding.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/slab.h>

static int slots = 3;
module_param(slots, int, 0444);
MODULE_PARM_DESC(slots, "Number of heap slots to allocate (1..16)");

static int fail_at = 0;
module_param(fail_at, int, 0444);
MODULE_PARM_DESC(fail_at, "1-based step index to simulate failure (0 = succeed)");

struct slot_item {
	int id;
	u64 magic;
};

static struct slot_item **items;
static int allocated_count;

static void free_slots_reverse(int count)
{
	while (count > 0) {
		count--;
		pr_info("c_lifecycle: unwind/exit freeing slot %d (magic=0x%llx)\n",
			items[count]->id, items[count]->magic);
		kfree(items[count]);
		items[count] = NULL;
	}
}

static int __init c_lifecycle_init(void)
{
	int i;
	int ret;

	pr_info("c_lifecycle: init (slots=%d, fail_at=%d)\n", slots, fail_at);

	if (slots < 1 || slots > 16) {
		pr_err("c_lifecycle: slots must be in 1..16\n");
		return -EINVAL;
	}

	items = kcalloc(slots, sizeof(*items), GFP_KERNEL);
	if (!items)
		return -ENOMEM;

	for (i = 0; i < slots; i++) {
		if (fail_at > 0 && (i + 1) == fail_at) {
			pr_warn("c_lifecycle: simulated failure at step %d\n", i + 1);
			ret = -EINVAL;
			goto err_unwind;
		}

		items[i] = kzalloc(sizeof(*items[i]), GFP_KERNEL);
		if (!items[i]) {
			ret = -ENOMEM;
			goto err_unwind;
		}

		items[i]->id = i;
		items[i]->magic = 0xC0DE0000ULL + (u64)i;
		pr_info("c_lifecycle: allocated slot %d (magic=0x%llx)\n",
			items[i]->id, items[i]->magic);
	}

	allocated_count = slots;
	pr_info("c_lifecycle: ready with %d slot(s)\n", allocated_count);
	return 0;

err_unwind:
	/* Manual unwinding: easy to get wrong as resources grow. */
	free_slots_reverse(i);
	kfree(items);
	items = NULL;
	allocated_count = 0;
	return ret;
}

static void __exit c_lifecycle_exit(void)
{
	free_slots_reverse(allocated_count);
	kfree(items);
	items = NULL;
	allocated_count = 0;
	pr_info("c_lifecycle: exit complete\n");
}

module_init(c_lifecycle_init);
module_exit(c_lifecycle_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Rust for Linux Lab");
MODULE_DESCRIPTION("Lab 01: C lifecycle, heap allocation, and goto unwinding");
