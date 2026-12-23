// SPDX-License-Identifier: GPL-2.0
/*
 * Lab 02 (C): Address-sensitive self-referential locks (struct mutex / spinlock_t).
 */

#include <linux/init.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/spinlock.h>

struct c_account_module {
	/*
	 * C does NOT encode in the type system that `ledger_lock` protects
	 * `balance` and `tx_count`, nor that `ledger_lock` / `anchor` cannot
	 * be moved after initialization (see `include/linux/mutex_types.h`:
	 * "a mutex object must not be initialized via memset or copying").
	 */
	struct mutex ledger_lock;
	struct list_head anchor;
	s64 balance;
	u32 tx_count;

	spinlock_t fast_lock;
	u64 irq_safe_hits;
};

static struct c_account_module *state;

static void apply_tx(struct c_account_module *st, s64 delta)
{
	/* Caller must remember to lock the right mutex. */
	mutex_lock(&st->ledger_lock);
	st->balance += delta;
	st->tx_count++;
	mutex_unlock(&st->ledger_lock);

	spin_lock(&st->fast_lock);
	st->irq_safe_hits++;
	spin_unlock(&st->fast_lock);
}

static int __init c_pin_sync_init(void)
{
	bool self_ref;
	s64 final_balance;
	u32 final_tx;
	u64 final_hits;

	state = kzalloc(sizeof(*state), GFP_KERNEL);
	if (!state)
		return -ENOMEM;

	mutex_init(&state->ledger_lock);
	INIT_LIST_HEAD(&state->anchor);
	spin_lock_init(&state->fast_lock);

	/*
	 * Linux v7.4's `struct mutex` uses `first_waiter` instead of the
	 * classic `wait_list`, yet remains address-sensitive (waiters,
	 * lockdep, debug magic). `struct list_head` shows the classic
	 * self-referential pointer invariant directly: moving `*state` by
	 * value would leave `anchor.next` pointing at the old address!
	 */
	self_ref = (&state->anchor == state->anchor.next);
	pr_info("c_pin_sync: ledger_lock=%px first_waiter=%px anchor=%px anchor.next=%px (self_ref=%d)\n",
		&state->ledger_lock,
		state->ledger_lock.first_waiter,
		&state->anchor,
		state->anchor.next,
		self_ref);

	apply_tx(state, 100);
	apply_tx(state, 50);
	apply_tx(state, -30);

	mutex_lock(&state->ledger_lock);
	final_balance = state->balance;
	final_tx = state->tx_count;
	mutex_unlock(&state->ledger_lock);

	spin_lock(&state->fast_lock);
	final_hits = state->irq_safe_hits;
	spin_unlock(&state->fast_lock);

	pr_info("c_pin_sync: init complete balance=%lld tx_count=%u hits=%llu\n",
		final_balance, final_tx, final_hits);
	return 0;
}

static void __exit c_pin_sync_exit(void)
{
	if (!state)
		return;

	mutex_lock(&state->ledger_lock);
	pr_info("c_pin_sync: exit balance=%lld tx_count=%u\n",
		state->balance, state->tx_count);
	mutex_unlock(&state->ledger_lock);

	mutex_destroy(&state->ledger_lock);
	kfree(state);
	state = NULL;
}

module_init(c_pin_sync_init);
module_exit(c_pin_sync_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Rust for Linux Lab");
MODULE_DESCRIPTION("Lab 02: C self-referential mutex and spinlock");
