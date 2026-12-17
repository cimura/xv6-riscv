#include "malloc_internal.h"

void	*calloc(size_t count, size_t size) {
	size_t	total;
	void	*ptr;

	/* 掛け算オーバーフローを検知して安全にNULLを返す */
	if (count != 0 && size > SIZE_MAX / count)
		return (NULL);
	total = count * size;
	malloc_lock();
	ptr = malloc_unlocked(total);
	if (ptr != NULL)
		ft_memset(ptr, 0, align16(total));
	debug_log_alloc("calloc", total, ptr);
	malloc_unlock();
	return (ptr);
}
