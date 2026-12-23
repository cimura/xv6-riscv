// SPDX-License-Identifier: GPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define INSPECT_IOC_MAGIC    'I'
#define INSPECT_IOC_BUMP     _IOW(INSPECT_IOC_MAGIC, 0x01, uint64_t)
#define INSPECT_IOC_SNAPSHOT _IOR(INSPECT_IOC_MAGIC, 0x02, struct inspector_snapshot)

#define NUM_THREADS 4
#define ITERS_PER_THREAD 1000

struct inspector_snapshot {
	int32_t pid;
	int32_t tgid;
	uint64_t hits;
	uint64_t uptime_ns;
	uint64_t jiffies_now;
};

struct worker_arg {
	const char *dev;
	int failed;
};

static void *worker_fn(void *arg)
{
	struct worker_arg *w = arg;
	int fd = open(w->dev, O_RDWR);
	uint64_t step = 1;
	int i;

	if (fd < 0) {
		perror("worker open");
		w->failed = 1;
		return NULL;
	}

	for (i = 0; i < ITERS_PER_THREAD; i++) {
		if (ioctl(fd, INSPECT_IOC_BUMP, &step) < 0) {
			perror("worker ioctl BUMP");
			w->failed = 1;
			break;
		}
	}

	close(fd);
	return NULL;
}

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/rust_inspector";
	pthread_t threads[NUM_THREADS];
	struct worker_arg args[NUM_THREADS];
	struct inspector_snapshot snap = {0};
	uint64_t expected = (uint64_t)NUM_THREADS * (uint64_t)ITERS_PER_THREAD;
	int fd, i;

	printf("[concurrency_stress] testing %s (%d threads x %d bumps = %llu)\n",
	       dev, NUM_THREADS, ITERS_PER_THREAD, (unsigned long long)expected);

	for (i = 0; i < NUM_THREADS; i++) {
		args[i].dev = dev;
		args[i].failed = 0;
		if (pthread_create(&threads[i], NULL, worker_fn, &args[i]) != 0) {
			perror("pthread_create");
			return 1;
		}
	}

	for (i = 0; i < NUM_THREADS; i++) {
		pthread_join(threads[i], NULL);
		if (args[i].failed)
			return 1;
	}

	fd = open(dev, O_RDWR);
	if (fd < 0) {
		perror("open snapshot");
		return 1;
	}

	if (ioctl(fd, INSPECT_IOC_SNAPSHOT, &snap) < 0) {
		perror("ioctl SNAPSHOT");
		close(fd);
		return 1;
	}
	close(fd);

	printf("[concurrency_stress] snapshot: pid=%d tgid=%d hits=%llu uptime_ns=%llu jiffies=%llu\n",
	       snap.pid,
	       snap.tgid,
	       (unsigned long long)snap.hits,
	       (unsigned long long)snap.uptime_ns,
	       (unsigned long long)snap.jiffies_now);

	if (snap.hits != expected) {
		fprintf(stderr, "RACE DETECTED: hits=%llu expected=%llu\n",
			(unsigned long long)snap.hits,
			(unsigned long long)expected);
		return 1;
	}
	if (snap.tgid != getpid()) {
		fprintf(stderr, "tgid mismatch: kernel=%d userspace=%d\n",
			snap.tgid, getpid());
		return 1;
	}

	printf("[concurrency_stress] PASS (%s)\n", dev);
	return 0;
}
