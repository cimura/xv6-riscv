// SPDX-License-Identifier: GPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define VAULT_IOC_MAGIC 'V'
#define VAULT_IOC_CLEAR _IO(VAULT_IOC_MAGIC, 0x01)
#define VAULT_IOC_ADD   _IOW(VAULT_IOC_MAGIC, 0x02, int64_t)
#define VAULT_IOC_STATS _IOR(VAULT_IOC_MAGIC, 0x03, uint64_t[4])
#define VAULT_IOC_BOGUS _IO(VAULT_IOC_MAGIC, 0x7f)

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/rust_vault";
	const char *payload = "Hello, side-by-side vault!";
	size_t payload_len = strlen(payload);
	char buf[128] = {0};
	uint64_t stats[4] = {0};
	int64_t delta;
	ssize_t n;
	int fd1, fd2;

	printf("[vault_ctl] testing %s\n", dev);

	fd1 = open(dev, O_RDWR);
	if (fd1 < 0) {
		perror("open fd1");
		return 1;
	}

	if (ioctl(fd1, VAULT_IOC_CLEAR) < 0) {
		perror("ioctl CLEAR");
		close(fd1);
		return 1;
	}

	n = write(fd1, payload, payload_len);
	if (n != (ssize_t)payload_len) {
		fprintf(stderr, "write failed: got %zd expected %zu (errno=%d)\n",
			n, payload_len, errno);
		close(fd1);
		return 1;
	}

	/* Open a second independent fd to verify shared state (kref vs Arc). */
	fd2 = open(dev, O_RDWR);
	if (fd2 < 0) {
		perror("open fd2");
		close(fd1);
		return 1;
	}

	n = read(fd2, buf, sizeof(buf) - 1);
	if (n != (ssize_t)payload_len || strcmp(buf, payload) != 0) {
		fprintf(stderr, "read mismatch: got %zd '%s', expected '%s'\n",
			n, buf, payload);
		close(fd2);
		close(fd1);
		return 1;
	}
	printf("[vault_ctl] shared read via fd2 OK: \"%s\"\n", buf);

	delta = 42;
	if (ioctl(fd1, VAULT_IOC_ADD, &delta) < 0) {
		perror("ioctl ADD +42");
		close(fd2);
		close(fd1);
		return 1;
	}

	delta = -12;
	if (ioctl(fd2, VAULT_IOC_ADD, &delta) < 0) {
		perror("ioctl ADD -12");
		close(fd2);
		close(fd1);
		return 1;
	}

	if (ioctl(fd2, VAULT_IOC_STATS, stats) < 0) {
		perror("ioctl STATS");
		close(fd2);
		close(fd1);
		return 1;
	}

	printf("[vault_ctl] stats: writes=%llu reads=%llu len=%llu acc=%lld\n",
	       (unsigned long long)stats[0],
	       (unsigned long long)stats[1],
	       (unsigned long long)stats[2],
	       (long long)(int64_t)stats[3]);

	if (stats[0] != 1 || stats[1] != 1 || stats[2] != payload_len ||
	    (int64_t)stats[3] != 30) {
		fprintf(stderr, "unexpected stats values!\n");
		close(fd2);
		close(fd1);
		return 1;
	}

	if (ioctl(fd1, VAULT_IOC_CLEAR) < 0) {
		perror("ioctl CLEAR final");
		close(fd2);
		close(fd1);
		return 1;
	}

	errno = 0;
	if (ioctl(fd1, VAULT_IOC_BOGUS) == 0 || errno != ENOTTY) {
		fprintf(stderr, "expected ENOTTY for bogus ioctl, got errno=%d\n", errno);
		close(fd2);
		close(fd1);
		return 1;
	}
	printf("[vault_ctl] bogus ioctl correctly returned ENOTTY\n");

	close(fd2);
	close(fd1);
	printf("[vault_ctl] PASS (%s)\n", dev);
	return 0;
}
