#include "malloc_internal.h"

static void	*alloc_large(t_arena **list, size_t aligned_size) {
	t_arena	*arena;
	t_block	*block;
	void	*ptr;

	arena = create_arena(ZONE_LARGE, aligned_size);
	if (arena == NULL)
		return (NULL);
	insert_arena_sorted(list, arena);
	block = first_block(arena);
	block->is_free = false;
	ptr = (void *)(block + 1);
	if (get_debug_config()->scribble)
		ft_memset(ptr, SCRIBBLE_ALLOC, block->size);
	return (ptr);
}

void	*malloc_unlocked(size_t size) {
	size_t		aligned_size;
	t_zone_type	type;
	t_arena		**list;
	t_arena		*arena;
	t_block		*block;
	void		*ptr;

	aligned_size = align16(size);
	if (aligned_size == 0)
		return (NULL);
	type = get_zone_type(aligned_size);
	list = get_arena_list(type);
	if (type == ZONE_LARGE)
		return (alloc_large(list, aligned_size));
	arena = *list;
	while (arena != NULL) {
		block = first_block(arena);
		while (block != NULL) {
			if (block->is_free && block->size >= aligned_size) {
				ptr = split_and_alloc(block, aligned_size);
				if (get_debug_config()->scribble)
					ft_memset(ptr, SCRIBBLE_ALLOC, block->size);
				return (ptr);
			}
			block = block->next;
		}
		arena = arena->next;
	}
	arena = create_arena(type, aligned_size);
	if (arena == NULL)
		return (NULL);
	insert_arena_sorted(list, arena);
	block = first_block(arena);
	ptr = split_and_alloc(block, aligned_size);
	if (get_debug_config()->scribble)
		ft_memset(ptr, SCRIBBLE_ALLOC, block->size);
	return (ptr);
}

void	*malloc(size_t size) {
	void	*ptr;

	malloc_lock();
	ptr = malloc_unlocked(size);
	debug_log_alloc("malloc", size, ptr);
	malloc_unlock();
	return (ptr);
}
