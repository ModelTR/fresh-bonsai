/**
 * @file compact.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief
 * @version 0.1
 * @date 2026-11-26
 * 
 * @copyright MIT License
 * 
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

#endif
