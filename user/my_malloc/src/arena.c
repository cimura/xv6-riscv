#include "malloc_internal.h"

t_heap	*get_heap(void) {
	static t_heap	heap = {NULL, NULL, NULL, {false, false, false, false}};

	return (&heap);
}

t_arena	**get_arena_list(t_zone_type type) {
	t_heap	*heap;

	heap = get_heap();
	if (type == ZONE_TINY)
		return (&heap->tiny);
	if (type == ZONE_SMALL)
		return (&heap->small);
	return (&heap->large);
}

t_arena	*create_arena(t_zone_type type, size_t aligned_size) {
	size_t	total_size;
	void	*ptr;
	t_arena	*arena;
	t_block	*block;

	total_size = get_zone_arena_size(type, aligned_size);
	if (total_size == 0)
		return (NULL);
	/* xv6にはmmapがないためsbrkでページ単位のメモリを確保する */
	ptr = sbrk((int)total_size);
	if (ptr == (void *)-1)
		return (NULL);
	arena = (t_arena *)ptr;
	arena->type = type;
	arena->total_size = total_size;
	arena->prev = NULL;
	arena->next = NULL;
	/* mmap領域の先頭t_arena直後に、残り全領域を表す1つの空きブロックを配置する */
	block = (t_block *)(arena + 1);
	block->size = total_size - sizeof(t_arena) - sizeof(t_block);
	block->is_free = true;
	block->prev = NULL;
	block->next = NULL;
	return (arena);
}

void	insert_arena_sorted(t_arena **head, t_arena *arena) {
	t_arena	*cur;

	/* show_alloc_memのアドレス昇順出力を満たすため、挿入時点で昇順を維持する */
	if (*head == NULL || (uintptr_t)arena < (uintptr_t)(*head)) {
		arena->prev = NULL;
		arena->next = *head;
		if (*head != NULL)
			(*head)->prev = arena;
		*head = arena;
		return ;
	}
	cur = *head;
	while (cur->next != NULL && (uintptr_t)cur->next < (uintptr_t)arena)
		cur = cur->next;
	arena->next = cur->next;
	arena->prev = cur;
	if (cur->next != NULL)
		cur->next->prev = arena;
	cur->next = arena;
}

void	remove_arena(t_arena **head, t_arena *arena) {
	if (arena->prev != NULL)
		arena->prev->next = arena->next;
	else
		*head = arena->next;
	if (arena->next != NULL)
		arena->next->prev = arena->prev;
	arena->prev = NULL;
	arena->next = NULL;
}
