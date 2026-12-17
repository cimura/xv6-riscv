#include "malloc_internal.h"

static bool	env_is_enabled(const char *name) {
	(void)name;
	/* xv6にはgetenvがないためデバッグ設定はデフォルト無効 */
	return (false);
}

/* 初回のみ環境変数を読み込んでt_heapに保持する（毎回getenvを呼ぶコストを避ける） */
const t_debug_config	*get_debug_config(void) {
	t_heap	*heap;

	heap = get_heap();
	if (!heap->debug.initialized) {
		heap->debug.scribble = env_is_enabled("FT_MALLOC_SCRIBBLE");
		heap->debug.log = env_is_enabled("FT_MALLOC_LOG");
		heap->debug.abort_on_error = env_is_enabled("FT_MALLOC_ABORT");
		heap->debug.initialized = true;
	}
	return (&heap->debug);
}

void	debug_log_alloc(const char *op, size_t size, void *ptr) {
	if (!get_debug_config()->log)
		return ;
	ft_printf_fd(STDERR_FILENO, "[ft_malloc] %s(%zu) -> %p\n", op, size, ptr);
}

void	debug_log_free(void *ptr) {
	if (!get_debug_config()->log)
		return ;
	ft_printf_fd(STDERR_FILENO, "[ft_malloc] free(%p)\n", ptr);
}

void	debug_log_realloc(void *old_ptr, size_t size, void *new_ptr) {
	if (!get_debug_config()->log)
		return ;
	ft_printf_fd(STDERR_FILENO, "[ft_malloc] realloc(%p, %zu) -> %p\n",
		old_ptr, size, new_ptr);
}

void	debug_report_invalid(const char *op, void *ptr, const char *reason) {
	const t_debug_config	*cfg;

	cfg = get_debug_config();
	if (!cfg->log && !cfg->abort_on_error)
		return ;
	ft_printf_fd(STDERR_FILENO, "%s(): %s (%p)\n", op, reason, ptr);
	if (cfg->abort_on_error)
		exit(1);
}
