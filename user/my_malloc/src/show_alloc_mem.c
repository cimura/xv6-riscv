#include "malloc_internal.h"

static const char	*zone_label(t_zone_type type) {
	if (type == ZONE_TINY)
		return ("TINY");
	if (type == ZONE_SMALL)
		return ("SMALL");
	return ("LARGE");
}

static void	print_block_line(const char *prefix, t_block *block) {
	char	*start;

	start = (char *)(block + 1);
	ft_printf_fd(STDOUT_FILENO, "%s%p - %p : %zu bytes\n",
		prefix, (void *)start, (void *)(start + block->size), block->size);
}

/* 3本の昇順リストの先頭を比較し、最小アドレスのアリーナを返して走査ポインタを進める */
static t_arena	*next_min_arena(t_arena **t, t_arena **s, t_arena **l) {
	t_arena	**min;
	t_arena	*res;

	min = NULL;
	if (*t != NULL)
		min = t;
	if (*s != NULL && (min == NULL || (uintptr_t)(*s) < (uintptr_t)(*min)))
		min = s;
	if (*l != NULL && (min == NULL || (uintptr_t)(*l) < (uintptr_t)(*min)))
		min = l;
	if (min == NULL)
		return (NULL);
	res = *min;
	*min = res->next;
	return (res);
}

static size_t	print_arena(t_arena *arena) {
	t_block	*block;
	size_t	total;

	ft_printf_fd(STDOUT_FILENO, "%s : %p\n",
		zone_label(arena->type), (void *)arena);
	total = 0;
	block = first_block(arena);
	while (block != NULL) {
		if (!block->is_free) {
			print_block_line("", block);
			total += block->size;
		}
		block = block->next;
	}
	return (total);
}

void	show_alloc_mem(void) {
	t_heap	*heap;
	t_arena	*t;
	t_arena	*s;
	t_arena	*l;
	t_arena	*cur;
	size_t	total;

	malloc_lock();
	heap = get_heap();
	t = heap->tiny;
	s = heap->small;
	l = heap->large;
	total = 0;
	cur = next_min_arena(&t, &s, &l);
	while (cur != NULL) {
		total += print_arena(cur);
		cur = next_min_arena(&t, &s, &l);
	}
	ft_printf_fd(STDOUT_FILENO, "Total : %zu bytes\n", total);
	malloc_unlock();
}

static void	hexdump_row(const unsigned char *data, size_t row, size_t limit) {
	size_t	col;
	char	c;

	ft_printf_fd(STDOUT_FILENO, "    %p : ", (const void *)(data + row));
	col = 0;
	while (col < HEXDUMP_COLS) {
		if (row + col < limit) {
			write_byte_hex_fd(STDOUT_FILENO, data[row + col]);
			write(STDOUT_FILENO, " ", 1);
		} else
			ft_printf_fd(STDOUT_FILENO, "   ");
		col++;
	}
	write(STDOUT_FILENO, "|", 1);
	col = 0;
	while (col < HEXDUMP_COLS && row + col < limit) {
		c = (char)data[row + col];
		if (c < ASCII_PRINT_MIN || c > ASCII_PRINT_MAX)
			c = '.';
		write(STDOUT_FILENO, &c, 1);
		col++;
	}
	ft_printf_fd(STDOUT_FILENO, "|\n");
}

static void	hexdump_block(const void *ptr, size_t size) {
	const unsigned char	*data;
	size_t				limit;
	size_t				row;

	data = ptr;
	limit = size;
	if (limit > HEXDUMP_MAX_BYTES)
		limit = HEXDUMP_MAX_BYTES;
	row = 0;
	while (row < limit) {
		hexdump_row(data, row, limit);
		row += HEXDUMP_COLS;
	}
	if (size > limit)
		ft_printf_fd(STDOUT_FILENO, "    ... (%zu bytes omitted)\n",
			size - limit);
}

static void	print_arena_ex(t_arena *arena, size_t *total_used,
				size_t *total_free) {
	t_block	*block;

	ft_printf_fd(STDOUT_FILENO, "%s : %p (arena %zu bytes)\n",
		zone_label(arena->type), (void *)arena, arena->total_size);
	block = first_block(arena);
	while (block != NULL) {
		if (block->is_free) {
			print_block_line("  [FREE] ", block);
			*total_free += block->size;
		} else {
			print_block_line("  [USED] ", block);
			*total_used += block->size;
			hexdump_block(block + 1, block->size);
		}
		block = block->next;
	}
}

void	show_alloc_mem_ex(void) {
	t_heap	*heap;
	t_arena	*t;
	t_arena	*s;
	t_arena	*l;
	t_arena	*cur;
	size_t	total_used;
	size_t	total_free;
	size_t	arena_count;

	malloc_lock();
	heap = get_heap();
	t = heap->tiny;
	s = heap->small;
	l = heap->large;
	total_used = 0;
	total_free = 0;
	arena_count = 0;
	cur = next_min_arena(&t, &s, &l);
	while (cur != NULL) {
		print_arena_ex(cur, &total_used, &total_free);
		arena_count++;
		cur = next_min_arena(&t, &s, &l);
	}
	ft_printf_fd(STDOUT_FILENO,
		"Total used : %zu bytes | Total free : %zu bytes | Arenas : %zu\n",
		total_used, total_free, arena_count);
	malloc_unlock();
}
