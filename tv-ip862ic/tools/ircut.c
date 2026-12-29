// SPDX-License-Identifier: GPL-2.0-only
/*
 * Move the TV-IP862IC's IR-cut filter: GPIO0 20 is the direction (1: night),
 * GPIO0 6 powers the drive and must never stay on. A GPIO keeps its level when
 * the process holding it dies, so two processes hold the lines during the
 * pulse, and either of them ends it.
 *
 *	ircut day|night [pulse ms]	move the filter
 *	ircut dir 0|1			set the direction pin only, drive off
 *	ircut off			drive off
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHIP		"/dev/gpiochip0"
#define PIN_DIR		20
#define PIN_DRIVE	6
#define SETTLE_MS	150
#define PULSE_MS	2000
#define PULSE_MAX_MS	2200
#define GUARD_MS	300	/* how much later the second process acts */

enum { DIR = 1, DRIVE = 2 };	/* bits of the requested lines */

static void sleep_ms(long ms)
{
	struct timespec end;

	clock_gettime(CLOCK_MONOTONIC, &end);
	end.tv_nsec += ms % 1000 * 1000000;
	end.tv_sec += ms / 1000 + end.tv_nsec / 1000000000;
	end.tv_nsec %= 1000000000;
	while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &end, NULL) == EINTR)
		;
}

/* The drive is off from the start; asking for lines in use fails with EBUSY. */
static int request(unsigned int bits, bool night)
{
	struct gpio_v2_line_request req = { .consumer = "ircut" };
	int chip, ret;

	if (bits & DIR)
		req.offsets[req.num_lines++] = PIN_DIR;
	req.offsets[req.num_lines++] = PIN_DRIVE;
	req.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
	req.config.num_attrs = 1;
	req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
	req.config.attrs[0].attr.values = bits & DIR ? night : 0;
	req.config.attrs[0].mask = (1 << req.num_lines) - 1;

	chip = open(CHIP, O_RDWR | O_CLOEXEC);
	if (chip < 0)
		return -1;
	ret = ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &req);
	close(chip);
	return ret < 0 ? -1 : req.fd;
}

static int drive(int lines, bool on)
{
	struct gpio_v2_line_values v = { .bits = on ? DRIVE : 0, .mask = DRIVE };
	int tries;

	for (tries = 0; tries < 3; tries++)
		if (!ioctl(lines, GPIO_V2_LINE_SET_VALUES_IOCTL, &v))
			return 0;
	return -1;
}

static int move(bool night, long pulse)
{
	sigset_t all;
	pid_t guard;
	int lines, ready[2], ret;
	char c = 0;

	lines = request(DIR | DRIVE, night);
	if (lines < 0) {
		perror("ircut: lines");
		return 1;
	}
	if (pipe(ready)) {
		perror("ircut: pipe");
		return 1;
	}
	/* only SIGKILL gets through from here */
	sigfillset(&all);
	sigprocmask(SIG_BLOCK, &all, NULL);

	guard = fork();
	if (guard < 0) {
		perror("ircut: fork");
		return 1;
	}
	if (!guard) {
		setsid();
		if (write(ready[1], &c, 1) != 1)
			_exit(1);
		sleep_ms(SETTLE_MS + pulse + GUARD_MS);
		_exit(drive(lines, false) ? 1 : 0);
	}
	/* no pulse unless the guard is there to end it */
	close(ready[1]);
	if (read(ready[0], &c, 1) != 1) {
		fprintf(stderr, "ircut: no guard\n");
		return 1;
	}

	sleep_ms(SETTLE_MS);
	ret = drive(lines, true);
	if (!ret)
		sleep_ms(pulse);
	if (drive(lines, false) || ret) {
		perror("ircut: drive");
		ret = 1;
	}
	/* the lines stay taken until the guard is done, so moves can't overlap */
	if (waitpid(guard, NULL, 0) < 0)
		ret = 1;
	return ret;
}

int main(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "";
	long pulse = argc > 2 ? atol(argv[2]) : PULSE_MS;
	int lines;

	if ((!strcmp(what, "day") || !strcmp(what, "night")) &&
	    pulse > 0 && pulse <= PULSE_MAX_MS)
		return move(!strcmp(what, "night"), pulse);
	if (!strcmp(what, "off") ||
	    (!strcmp(what, "dir") && argc == 3 && (!strcmp(argv[2], "0") || !strcmp(argv[2], "1")))) {
		lines = request(*what == 'd' ? DIR | DRIVE : DRIVE, argc == 3 && *argv[2] == '1');
		if (lines < 0) {
			perror("ircut: lines");
			return 1;
		}
		return 0;
	}
	fprintf(stderr, "usage: ircut day|night [pulse ms, up to %d] | dir 0|1 | off\n", PULSE_MAX_MS);
	return 2;
}
