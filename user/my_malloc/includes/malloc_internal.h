#ifndef MALLOC_INTERNAL_H
# define MALLOC_INTERNAL_H

# include "malloc.h"
# include <stdbool.h>
# include <stddef.h>
# include <stdint.h>

/* xv6ユーザー空間システムコール宣言（user.hのmalloc(uint)と衝突を避けるため個別宣言） */
extern int	write(int, const void *, int);
extern char	*sbrk(int);
extern int	exit(int) __attribute__((noreturn));

# ifndef STDOUT_FILENO
#  define STDOUT_FILENO 1
# endif
# ifndef STDERR_FILENO
#  define STDERR_FILENO 2
# endif

# define TINY_MAX_SIZE		128
# define SMALL_MAX_SIZE		1024
# define MIN_ALLOC_COUNT	100
# define ALIGNMENT			16

/*
** macOSのMallocScribble（man 3 malloc）に倣い、全ビット交互パターンで塗りつぶす。
** 確保時の0xAAで未初期化参照、解放時の0x55でUse-After-Freeを検出しやすくする。
*/
# define SCRIBBLE_ALLOC		0xAA
# define SCRIBBLE_FREE		0x55

# define HEX_BUF_SIZE		18
# define DEC_BUF_SIZE		20
# define HEXDUMP_MAX_BYTES	64
# define HEXDUMP_COLS		16
# define ASCII_PRINT_MIN	32
# define ASCII_PRINT_MAX	126

typedef enum e_zone_type {
	ZONE_TINY,
	ZONE_SMALL,
	ZONE_LARGE
}	t_zone_type;

/* mmap 1枚（1アリーナ）の先頭ヘッダ: 32 bytes (16の倍数) */
typedef struct s_arena {
	t_zone_type		type;
	size_t			total_size;
	struct s_arena	*prev;
	struct s_arena	*next;
}	t_arena;

/* アリーナ内の各ブロックヘッダ: 32 bytes (16の倍数) */
typedef struct s_block {
	size_t			size;
	bool			is_free;
	struct s_block	*prev;
	struct s_block	*next;
}	t_block;

typedef struct s_debug_config {
	bool	initialized;
	/* 確保領域を0xAA・解放領域を0x55で塗りつぶすデバッグ機能（macOS MallocScribble相当） */
	bool	scribble;
	bool	log;
	bool	abort_on_error;
}	t_debug_config;

typedef struct s_heap {
	t_arena			*tiny;
	t_arena			*small;
	t_arena			*large;
	t_debug_config	debug;
}	t_heap;

/* ヘッダサイズが16バイトの倍数であることをコンパイル時に保証 */
_Static_assert(sizeof(t_arena) % ALIGNMENT == 0,
	"t_arena must be 16-byte aligned");
_Static_assert(sizeof(t_block) % ALIGNMENT == 0,
	"t_block must be 16-byte aligned");

/* lock.c */
void					malloc_lock(void);
void					malloc_unlock(void);

/* unlocked internal API */
void					*malloc_unlocked(size_t size);
void					free_unlocked(void *ptr);
void					*realloc_unlocked(void *ptr, size_t size);

/* arena.c */
t_heap				*get_heap(void);
t_arena				**get_arena_list(t_zone_type type);
t_arena				*create_arena(t_zone_type type, size_t aligned_size);
void					insert_arena_sorted(t_arena **head, t_arena *arena);
void					remove_arena(t_arena **head, t_arena *arena);

/* block.c */
t_block				*first_block(t_arena *arena);
void					*split_and_alloc(t_block *block, size_t aligned_size);
void					coalesce(t_block *block);
bool					find_block(void *ptr, t_arena **out_arena,
							t_block **out_block);

/* utils.c */
size_t				get_page_size(void);
size_t				align16(size_t size);
size_t				align_page(size_t size);
t_zone_type		get_zone_type(size_t aligned_size);
size_t				get_zone_arena_size(t_zone_type type,
							size_t aligned_size);
void					*ft_memcpy(void *dst, const void *src, size_t n);
void					*ft_memset(void *dst, int c, size_t n);

/* write_fd.c */
void					ft_printf_fd(int fd, const char *fmt, ...)
							__attribute__((format(printf, 2, 3)));
void					write_byte_hex_fd(int fd, unsigned char b);

/* debug.c */
const t_debug_config	*get_debug_config(void);
void					debug_log_alloc(const char *op, size_t size, void *ptr);
void					debug_log_free(void *ptr);
void					debug_log_realloc(void *old_ptr, size_t size,
							void *new_ptr);
void					debug_report_invalid(const char *op, void *ptr,
							const char *reason);

#endif
