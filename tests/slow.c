/* Loaded into the program (LD_PRELOAD): the disk takes three seconds, once, for the first write of a state (SLOW=state) or as a game's save is
 * put on it (SLOW=save). It says in SLOW_FILE that it did. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void wait_for(int file, const char *what, const char *part)
{
	static int done;
	char link[64], path[4096];
	const char *slow = getenv("SLOW"), *name = getenv("SLOW_FILE");
	ssize_t size;
	if (done || !slow || strcmp(slow, what)) return;
	snprintf(link, sizeof link, "/proc/self/fd/%d", file);
	size = readlink(link, path, sizeof path - 1);
	if (size <= 0) return;
	path[size] = 0;
	if (!strstr(path, part)) return;
	done = 1;
	if (name && (file = creat(name, 0600)) >= 0) close(file);
	usleep(3000000);
}

size_t fwrite(const void *data, size_t size, size_t count, FILE *file)
{
	static size_t (*real)(const void *, size_t, size_t, FILE *);
	if (!real) real = (size_t (*)(const void *, size_t, size_t, FILE *))dlsym(RTLD_NEXT, "fwrite");
	wait_for(fileno(file), "state", ".state.new");
	return real(data, size, count, file);
}

int fsync(int file)
{
	static int (*real)(int);
	if (!real) real = (int (*)(int))dlsym(RTLD_NEXT, "fsync");
	wait_for(file, "save", "/SAVEDATA/");
	return real(file);
}
