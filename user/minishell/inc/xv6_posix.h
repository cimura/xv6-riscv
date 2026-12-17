#ifndef XV6_POSIX_H
# define XV6_POSIX_H

# include <limits.h>
# include <stdbool.h>
# include <stddef.h>
# include <stdint.h>
# include "kernel/types.h"
# include "kernel/stat.h"
# include "kernel/fcntl.h"
# include "user/my_malloc/includes/malloc.h"

# define STDIN_FILENO 0
# define STDOUT_FILENO 1
# define STDERR_FILENO 2

# define EXIT_SUCCESS 0
# define EXIT_FAILURE 1

# ifndef PATH_MAX
#  define PATH_MAX 256
# endif

/* POSIX open flags mapped onto xv6 fcntl.h */
# define O_CREAT O_CREATE
# define O_APPEND 0x800

/* access() modes */
# define F_OK 0
# define R_OK 4
# define W_OK 2
# define X_OK 1

/* errno values */
# define ENOENT 2
# define EACCES 13
# define ENOTDIR 20
# define EISDIR 21

extern int	errno;

typedef int	pid_t;
typedef long	ssize_t;

/* xv6 raw syscalls */
extern int	fork(void);
extern int	exit(int) __attribute__((noreturn));
extern int	wait(int *);
extern int	pipe(int *);
extern int	write(int, const void *, int);
extern int	read(int, void *, int);
extern int	close(int);
extern int	kill(int);
extern int	exec(const char *, char **);
extern int	open(const char *, int);
extern int	unlink(const char *);
extern int	fstat(int, struct stat *);
extern int	chdir(const char *);
extern int	dup(int);
extern int	getpid(void);
extern void	printf(const char *, ...);

/* waitpid macros (xv6 wait returns exit status directly in status) */
# define WIFEXITED(s) (1)
# define WEXITSTATUS(s) ((s) & 0xff)
# define WIFSIGNALED(s) (0)
# define WTERMSIG(s) (0)

/* POSIX stat compatibility */
# define st_mode type
# define S_ISDIR(m) ((m) == T_DIR)

/* Signal stubs (xv6 has no POSIX signals) */
# define SIGINT 2
# define SIGQUIT 3
# define SIG_IGN ((void (*)(int))1)
# define SIG_DFL ((void (*)(int))0)
# define SA_RESTART 0

typedef int	sigset_t;

struct sigaction
{
	void		(*sa_handler)(int);
	sigset_t	sa_mask;
	int			sa_flags;
};

int			sigemptyset(sigset_t *set);
int			sigaction(int signum, const struct sigaction *act,
				struct sigaction *oldact);
void		(*signal(int signum, void (*handler)(int)))(int);

/* Readline stubs */
extern int	rl_done;
char		*readline(const char *prompt);
void		add_history(const char *line);
void		rl_on_new_line(void);
void		rl_replace_line(const char *text, int clear_undo);
void		rl_redisplay(void);

/* POSIX syscall wrappers */
int			xv6_open(const char *path, int flags, ...);
int			dup2(int oldfd, int newfd);
pid_t		waitpid(pid_t pid, int *status, int options);
int			execve(const char *path, char *const argv[], char *const envp[]);
int			access(const char *path, int mode);
int			xv6_stat(const char *path, struct stat *st);
char		*getcwd(char *buf, size_t size);
int			xv6_chdir(const char *path);
void		perror(const char *s);
char		*strerror(int errnum);
int			isatty(int fd);

# define stat(p, s) xv6_stat((p), (s))
# define open(...) xv6_open(__VA_ARGS__)
# define chdir(p) xv6_chdir((p))

#endif
