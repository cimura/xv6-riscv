#include "malloc_internal.h"

size_t	get_page_size(void) {
	/* xv6-riscvのページサイズは4096バイト固定 */
	return (4096);
}

size_t	align16(size_t size) {
	if (size == 0)
		return (ALIGNMENT);
	/* オーバーフロー時は0を返して呼び出し元でNULL返却させる */
	if (size > SIZE_MAX - (ALIGNMENT - 1))
		return (0);
	return ((size + (ALIGNMENT - 1)) & ~((size_t)(ALIGNMENT - 1)));
}

size_t	align_page(size_t size) {
	size_t	page_size;

	page_size = get_page_size();
	if (size > SIZE_MAX - (page_size - 1))
		return (0);
	return ((size + page_size - 1) & ~(page_size - 1));
}

t_zone_type	get_zone_type(size_t aligned_size) {
	if (aligned_size <= TINY_MAX_SIZE)
		return (ZONE_TINY);
	if (aligned_size <= SMALL_MAX_SIZE)
		return (ZONE_SMALL);
	return (ZONE_LARGE);
}

size_t	get_zone_arena_size(t_zone_type type, size_t aligned_size) {
	size_t	max_size;
	size_t	raw_size;
	size_t	header_size;

	if (type == ZONE_TINY || type == ZONE_SMALL) {
		if (type == ZONE_TINY)
			max_size = TINY_MAX_SIZE;
		else
			max_size = SMALL_MAX_SIZE;
		raw_size = sizeof(t_arena)
			+ (sizeof(t_block) + max_size) * MIN_ALLOC_COUNT;
		return (align_page(raw_size));
	}
	if (type == ZONE_LARGE) {
		header_size = sizeof(t_arena) + sizeof(t_block);
		if (aligned_size > SIZE_MAX - header_size)
			return (0);
		return (align_page(header_size + aligned_size));
	}
	return (0);
}

void	*ft_memcpy(void *dst, const void *src, size_t n) {
	unsigned char		*d;
	const unsigned char	*s;
	size_t				i;

	d = (unsigned char *)dst;
	s = (const unsigned char *)src;
	i = 0;
	while (i < n) {
		d[i] = s[i];
		i++;
	}
	return (dst);
}

void	*ft_memset(void *dst, int c, size_t n) {
	unsigned char	*d;
	size_t			i;

	d = (unsigned char *)dst;
	i = 0;
	while (i < n) {
		d[i] = (unsigned char)c;
		i++;
	}
	return (dst);
}
