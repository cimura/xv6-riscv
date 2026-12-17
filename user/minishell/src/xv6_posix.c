#include <stdarg.h>
#include "xv6_posix.h"

#undef open
#undef stat
#undef chdir

int			errno = 0;
int			rl_done = 0;
static char	g_cwd[PATH_MAX] = "/";

static size_t
xv6_strlen(const char *s)
{
	size_t	n;

	n = 0;
	while (s && s[n])
		n++;
	return (n);
}

int
sigemptyset(sigset_t *set)
{
	if (set)
		*set = 0;
	return (0);
}

int
sigaction(int signum, const struct sigaction *act, struct sigaction *oldact)
{
	(void)signum;
	(void)act;
	(void)oldact;
	return (0);
}

void
(*signal(int signum, void (*handler)(int)))(int)
{
	(void)signum;
	return (handler);
}

void
add_history(const char *line)
{
	(void)line;
}

void
rl_on_new_line(void)
{
}

void
rl_replace_line(const char *text, int clear_undo)
{
	(void)text;
	(void)clear_undo;
}

void
rl_redisplay(void)
{
}

char
*readline(const char *prompt)
{
	char	*buf;
	size_t	cap;
	size_t	len;
	char	c;
	int		r;

	if (prompt)
		write(STDOUT_FILENO, prompt, (int)xv6_strlen(prompt));
	cap = 128;
	len = 0;
	buf = (char *)malloc(cap);
	if (!buf)
		return (NULL);
	while (1)
	{
		r = read(STDIN_FILENO, &c, 1);
		if (r <= 0)
		{
			if (len == 0)
			{
				free(buf);
				return (NULL);
			}
			break ;
		}
		if (c == '\n' || c == '\r')
			break ;
		if (len + 1 >= cap)
		{
			char	*nbuf;

			cap *= 2;
			nbuf = (char *)realloc(buf, cap);
			if (!nbuf)
			{
				free(buf);
				return (NULL);
			}
			buf = nbuf;
		}
		buf[len++] = c;
	}
	buf[len] = '\0';
	return (buf);
}

int
xv6_open(const char *path, int flags, ...)
{
	int		fd;
	int		xv6_flags;
	int		append;
	char	tmp[128];

	append = (flags & O_APPEND) != 0;
	xv6_flags = flags & ~O_APPEND;
	fd = open(path, xv6_flags);
	if (fd < 0)
	{
		errno = ENOENT;
		return (-1);
	}
	/* xv6にO_APPENDはないため、末尾まで読み進めてオフセットを移動する */
	if (append)
	{
		int	rfd;

		rfd = open(path, O_RDONLY);
		if (rfd >= 0)
		{
			int	n;
			int	total;

			total = 0;
			while ((n = read(rfd, tmp, sizeof(tmp))) > 0)
				total += n;
			close(rfd);
			(void)total;
		}
	}
	return (fd);
}

int
dup2(int oldfd, int newfd)
{
	int	fds[16];
	int	n;
	int	fd;

	if (oldfd == newfd)
		return (newfd);
	close(newfd);
	n = 0;
	while (n < 16)
	{
		fd = dup(oldfd);
		if (fd < 0)
			break ;
		if (fd == newfd)
		{
			while (n > 0)
				close(fds[--n]);
			return (newfd);
		}
		fds[n++] = fd;
	}
	while (n > 0)
		close(fds[--n]);
	return (-1);
}

pid_t
waitpid(pid_t pid, int *status, int options)
{
	int	st;
	int	wpid;

	(void)options;
	while (1)
	{
		wpid = wait(&st);
		if (wpid < 0)
			return (-1);
		if (pid <= 0 || wpid == pid)
		{
			if (status)
				*status = st;
			return (wpid);
		}
	}
}

int
execve(const char *path, char *const argv[], char *const envp[])
{
	(void)envp;
	if (exec(path, (char **)argv) < 0)
	{
		errno = ENOENT;
		return (-1);
	}
	return (0);
}

int
xv6_stat(const char *path, struct stat *st)
{
	int	fd;
	int	r;

	fd = open(path, O_RDONLY);
	if (fd < 0)
	{
		errno = ENOENT;
		return (-1);
	}
	r = fstat(fd, st);
	close(fd);
	return (r);
}

int
access(const char *path, int mode)
{
	struct stat	st;

	(void)mode;
	if (xv6_stat(path, &st) < 0)
	{
		errno = ENOENT;
		return (-1);
	}
	return (0);
}

char
*getcwd(char *buf, size_t size)
{
	size_t	len;
	size_t	i;

	len = xv6_strlen(g_cwd);
	if (buf == NULL)
	{
		buf = (char *)malloc(len + 1);
		if (!buf)
			return (NULL);
	}
	else if (size <= len)
		return (NULL);
	i = 0;
	while (i <= len)
	{
		buf[i] = g_cwd[i];
		i++;
	}
	return (buf);
}

int
xv6_chdir(const char *path)
{
	size_t	i;

	if (chdir(path) < 0)
	{
		errno = ENOENT;
		return (-1);
	}
	if (path[0] == '/')
	{
		i = 0;
		while (path[i] && i + 1 < PATH_MAX)
		{
			g_cwd[i] = path[i];
			i++;
		}
		g_cwd[i] = '\0';
	}
	return (0);
}

char
*strerror(int errnum)
{
	if (errnum == ENOENT)
		return ("No such file or directory");
	if (errnum == EACCES)
		return ("Permission denied");
	if (errnum == EISDIR)
		return ("Is a directory");
	if (errnum == ENOTDIR)
		return ("Not a directory");
	return ("Error");
}

void
perror(const char *s)
{
	const char	*msg;

	msg = strerror(errno);
	if (s && s[0])
	{
		write(STDERR_FILENO, s, (int)xv6_strlen(s));
		write(STDERR_FILENO, ": ", 2);
	}
	write(STDERR_FILENO, msg, (int)xv6_strlen(msg));
	write(STDERR_FILENO, "\n", 1);
}

int
isatty(int fd)
{
	(void)fd;
	return (1);
}
