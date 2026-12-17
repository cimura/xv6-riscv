#include "malloc_internal.h"

static void	*try_realloc_in_place(t_arena *arena, t_block *block,
				size_t aligned_size) {
	t_block	*next;

	if (arena->type != get_zone_type(aligned_size))
		return (NULL);
	if (block->size >= aligned_size) {
		/* LARGEは1アリーナ1ブロック前提のため分割しない */
		if (arena->type == ZONE_LARGE)
			return ((void *)(block + 1));
		return (split_and_alloc(block, aligned_size));
	}
	/* 右隣が空きブロックで合計サイズが足りるなら、コピーなしでin-place拡張する */
	next = block->next;
	if (arena->type != ZONE_LARGE && next != NULL && next->is_free
		&& block->size + sizeof(t_block) + next->size >= aligned_size) {
		block->size += sizeof(t_block) + next->size;
		block->next = next->next;
		if (next->next != NULL)
			next->next->prev = block;
		return (split_and_alloc(block, aligned_size));
	}
	return (NULL);
}

void	*realloc_unlocked(void *ptr, size_t size) {
	t_arena	*arena;
	t_block	*block;
	void	*new_ptr;
	size_t	old_size;
	size_t	aligned_size;
	size_t	copy_size;

	if (ptr == NULL)
		return (malloc_unlocked(size));
	if (size == 0) {
		free_unlocked(ptr);
		return (NULL);
	}
	if (!find_block(ptr, &arena, &block)) {
		debug_report_invalid("realloc", ptr, "invalid pointer");
		return (NULL);
	}
	if (block->is_free) {
		debug_report_invalid("realloc", ptr, "invalid old size / freed pointer");
		return (NULL);
	}
	aligned_size = align16(size);
	if (aligned_size == 0)
		return (NULL);
	old_size = block->size;
	new_ptr = try_realloc_in_place(arena, block, aligned_size);
	if (new_ptr != NULL) {
		if (get_debug_config()->scribble && block->size > old_size)
			ft_memset((char *)new_ptr + old_size, SCRIBBLE_ALLOC,
				block->size - old_size);
		return (new_ptr);
	}
	new_ptr = malloc_unlocked(size);
	if (new_ptr == NULL)
		return (NULL);
	/* 縮小して別ZONEへ移る場合のバッファオーバーフローを防ぐため小さい方をコピー */
	copy_size = old_size;
	if (size < copy_size)
		copy_size = size;
	ft_memcpy(new_ptr, ptr, copy_size);
	free_unlocked(ptr);
	return (new_ptr);
}

void	*realloc(void *ptr, size_t size) {
	void	*new_ptr;

	malloc_lock();
	new_ptr = realloc_unlocked(ptr, size);
	debug_log_realloc(ptr, size, new_ptr);
	malloc_unlock();
	return (new_ptr);
}
