#include "malloc_internal.h"

static bool	is_arena_empty(t_arena *arena) {
	t_block	*first;

	first = first_block(arena);
	/* coalesce後は空きブロックが統合されるため、空アリーナは先頭1ブロックのみになる */
	return (first->is_free && first->next == NULL);
}

void	free_unlocked(void *ptr) {
	t_arena	*arena;
	t_block	*block;
	t_arena	**list;

	if (ptr == NULL)
		return ;
	if (!find_block(ptr, &arena, &block)) {
		debug_report_invalid("free", ptr, "invalid pointer");
		return ;
	}
	if (block->is_free) {
		debug_report_invalid("free", ptr, "double free detected");
		return ;
	}
	/*
	** macOSのMallocScribble（man 3 malloc）に倣い、解放直前に0x55で上書きして
	** Use-After-Free時の不正参照を早期に顕在化させる。
	*/
	if (get_debug_config()->scribble)
		ft_memset(ptr, SCRIBBLE_FREE, block->size);
	list = get_arena_list(arena->type);
	if (arena->type == ZONE_LARGE) {
		remove_arena(list, arena);
		/* xv6にはmunmapがないためリストからの除外のみ行う */
		return ;
	}
	block->is_free = true;
	coalesce(block);
	/* xv6はsbrkベースで個別返却できないため、空きアリーナは再利用のため保持する */
	(void)is_arena_empty;
}

void	free(void *ptr) {
	malloc_lock();
	debug_log_free(ptr);
	free_unlocked(ptr);
	malloc_unlock();
}
