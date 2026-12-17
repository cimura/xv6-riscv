#include "malloc_internal.h"
#include <stdarg.h>

/* printfは内部でmallocを呼ぶため、出力処理はすべてwriteベースで実装する */
static void	write_str_fd(int fd, const char *s) {
	size_t	len;

	if (s == NULL)
		s = "(null)";
	len = 0;
	while (s[len] != '\0')
		len++;
	write(fd, s, len);
}

static void	write_hex_fd(int fd, uintptr_t val) {
	const char	*digits;
	char		buf[HEX_BUF_SIZE];
	size_t		i;

	digits = "0123456789ABCDEF";
	if (val == 0) {
		write_str_fd(fd, "0x0");
		return ;
	}
	i = sizeof(buf);
	while (val > 0) {
		buf[--i] = digits[val % 16];
		val /= 16;
	}
	buf[--i] = 'x';
	buf[--i] = '0';
	write(fd, &buf[i], sizeof(buf) - i);
}

static void	write_dec_fd(int fd, size_t val) {
	char	buf[DEC_BUF_SIZE];
	size_t	i;

	if (val == 0) {
		write(fd, "0", 1);
		return ;
	}
	i = sizeof(buf);
	while (val > 0) {
		buf[--i] = (char)('0' + (val % 10));
		val /= 10;
	}
	write(fd, &buf[i], sizeof(buf) - i);
}

void	write_byte_hex_fd(int fd, unsigned char b) {
	const char	*digits;
	char		buf[2];

	digits = "0123456789ABCDEF";
	buf[0] = digits[(b >> 4) & 0x0F];
	buf[1] = digits[b & 0x0F];
	write(fd, buf, sizeof(buf));
}

static const char	*handle_specifier(int fd, const char *p, va_list *ap) {
	char	c;

	if (*p == 's')
		write_str_fd(fd, va_arg(*ap, const char *));
	else if (*p == 'p')
		write_hex_fd(fd, (uintptr_t)va_arg(*ap, void *));
	else if (*p == 'z' && p[1] == 'u') {
		write_dec_fd(fd, va_arg(*ap, size_t));
		return (p + 2);
	} else if (*p == 'c') {
		c = (char)va_arg(*ap, int);
		write(fd, &c, 1);
	} else if (*p == '%')
		write(fd, "%", 1);
	else
		return (p);
	return (p + 1);
}

void	ft_printf_fd(int fd, const char *fmt, ...) {
	va_list		ap;
	const char	*start;

	va_start(ap, fmt);
	while (*fmt != '\0') {
		if (*fmt == '%' && fmt[1] != '\0') {
			fmt = handle_specifier(fd, fmt + 1, &ap);
			continue ;
		}
		start = fmt;
		while (*fmt != '\0' && *fmt != '%')
			fmt++;
		write(fd, start, (size_t)(fmt - start));
	}
	va_end(ap);
}
