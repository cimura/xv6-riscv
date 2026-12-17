#include "malloc_internal.h"

t_block	*first_block(t_arena *arena) {
	if (arena == NULL)
		return (NULL);
	return ((t_block *)(arena + 1));
}

static void	merge_next(t_block *block) {
	t_block	*next;

	next = block->next;
	block->size += sizeof(t_block) + next->size;
	block->next = next->next;
	if (next->next != NULL)
		next->next->prev = block;
}

void	coalesce(t_block *block) {
	/* 右隣を先に吸収してから左隣に吸収させることで、3ブロック同時結合を安全に行う */
	if (block->next != NULL && block->next->is_free)
		merge_next(block);
	if (block->prev != NULL && block->prev->is_free)
		merge_next(block->prev);
}

void	*split_and_alloc(t_block *block, size_t aligned_size) {
	t_block	*next_block;

	block->is_free = false;
	/* 残り領域に「新ヘッダ(32B) + 最小ペイロード(16B)」が入る場合のみ分割する */
	if (block->size > aligned_size
		&& block->size - aligned_size >= sizeof(t_block) + ALIGNMENT) {
		next_block = (t_block *)((char *)(block + 1) + aligned_size);
		next_block->size = block->size - aligned_size - sizeof(t_block);
		next_block->is_free = true;
		next_block->prev = block;
		next_block->next = block->next;
		if (block->next != NULL)
			block->next->prev = next_block;
		block->next = next_block;
		block->size = aligned_size;
		/* realloc縮小時に右隣が既に空きブロックだった場合、連続空きブロックを防ぐ */
		coalesce(next_block);
	}
	return ((void *)(block + 1));
}

static bool	find_in_arena_list(t_arena *arena, void *ptr,
				t_arena **out_arena, t_block **out_block) {
	uintptr_t	addr;
	t_block		*block;

	addr = (uintptr_t)ptr;
	while (arena != NULL) {
		/* アリーナ範囲外なら内部ブロックを走査せずにスキップする */
		if (addr >= (uintptr_t)(arena + 1)
			&& addr < (uintptr_t)arena + arena->total_size) {
			block = first_block(arena);
			while (block != NULL) {
				if ((void *)(block + 1) == ptr) {
					*out_arena = arena;
					*out_block = block;
					return (true);
				}
				block = block->next;
			}
			/* アリーナ同士は重複しないため、該当アリーナ内で見つからなければ不正ポインタ */
			return (false);
		}
		arena = arena->next;
	}
	return (false);
}

bool	find_block(void *ptr, t_arena **out_arena, t_block **out_block) {
	t_heap	*heap;

	if (ptr == NULL)
		return (false);
	heap = get_heap();
	if (find_in_arena_list(heap->tiny, ptr, out_arena, out_block))
		return (true);
	if (find_in_arena_list(heap->small, ptr, out_arena, out_block))
		return (true);
	return (find_in_arena_list(heap->large, ptr, out_arena, out_block));
}
