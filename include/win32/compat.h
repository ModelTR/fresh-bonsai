/*
 * Small Windows compatibility layer for cbonsai.
 *
 * Provides the parts of <getopt.h> and <wchar.h> that the program
 * uses but the Microsoft CRT does not ship: getopt_long() and wcwidth().
 * Compiled for every Windows target: MinGW lacks wcwidth() too, MSVC also
 * lacks getopt_long().
 */
#ifndef CBONSAI_WIN32_COMPAT_H
#define CBONSAI_WIN32_COMPAT_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <stddef.h>
#include <wchar.h>

#if defined(_MSC_VER)
/* <getopt.h> */
struct option {
	const char *name;
	int has_arg;
	int *flag;
	int val;
};

#define no_argument 0
#define required_argument 1
#define optional_argument 2

extern char *optarg;
extern int optind;
extern int opterr;
extern int optopt;

int getopt_long(int argc, char *const argv[], const char *optstring,
		const struct option *longopts, int *longindex);
#endif

/* <wchar.h>: neither the UCRT nor MinGW declares wcwidth(). */
int wcwidth(wchar_t wc);

#endif /* CBONSAI_WIN32_COMPAT_H */
