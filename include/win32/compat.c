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

/**
 * MSVC compatibility layer: getopt_long() and wcwidth().
 *
 * getopt_long() implements the GNU subset cbonsai relies on: long options with
 * required arguments, short option clusters, "--" termination, and the
 * leading ':' in optstring (report a missing argument as ':', not '?').
 */
#include "compat.h"

#include <string.h>

#if defined(_MSC_VER)
char *optarg = NULL;
int optind = 1;
int opterr = 1;
int optopt = 0;

static const char *nextchar = NULL;

static int parse_long(int argc, char *const argv[], const char *optstring,
		const struct option *longopts, int *longindex) {
	const char *name = argv[optind] + 2;
	const char *equals = strchr(name, '=');
	size_t nameLength = equals ? (size_t) (equals - name) : strlen(name);
	const struct option *match = NULL;
	int matchIndex = 0;
	int ambiguous = 0;
	int reported = (optstring[0] == ':') ? ':' : '?';

	for (int i = 0; longopts && longopts[i].name; i++) {
		if (strncmp(longopts[i].name, name, nameLength) != 0) continue;
		if (strlen(longopts[i].name) == nameLength) {
			match = &longopts[i];
			matchIndex = i;
			ambiguous = 0;
			break;
		}
		if (!match) {
			match = &longopts[i];
			matchIndex = i;
		} else {
			ambiguous = 1;
		}
	}

	optind++;
	optarg = NULL;

	if (!match || ambiguous) {
		optopt = 0;
		return '?';
	}
	if (longindex) *longindex = matchIndex;

	if (match->has_arg == required_argument) {
		if (equals) {
			optarg = (char *) (equals + 1);
		} else if (optind < argc) {
			optarg = argv[optind++];
		} else {
			optopt = match->val;
			return reported;
		}
	} else if (equals) {
		optopt = match->val;
		return '?';
	}

	if (match->flag) {
		*match->flag = match->val;
		return 0;
	}
	return match->val;
}

static int parse_short(int argc, char *const argv[], const char *optstring) {
	if (!nextchar) nextchar = argv[optind] + 1;

	char option = *nextchar++;
	const char *spec = strchr(optstring, option);
	int reported = (optstring[0] == ':') ? ':' : '?';

	if (!spec || option == ':') {
		optopt = option;
		if (!*nextchar) {
			optind++;
			nextchar = NULL;
		}
		return '?';
	}

	optarg = NULL;
	if (spec[1] == ':') {
		if (*nextchar) {
			optarg = (char *) nextchar;
			optind++;
			nextchar = NULL;
		} else if (optind + 1 < argc) {
			optarg = argv[optind + 1];
			optind += 2;
			nextchar = NULL;
		} else {
			optind++;
			nextchar = NULL;
			optopt = option;
			return reported;
		}
	} else if (!*nextchar) {
		optind++;
		nextchar = NULL;
	}
	return option;
}

int getopt_long(int argc, char *const argv[], const char *optstring,
		const struct option *longopts, int *longindex) {
	if (optind == 0) optind = 1;
	optarg = NULL;

	if (nextchar && *nextchar)
		return parse_short(argc, argv, optstring);

	if (optind >= argc) return -1;

	const char *argument = argv[optind];
	if (argument[0] != '-' || argument[1] == '\0') return -1;
	if (argument[1] == '-' && argument[2] == '\0') {
		optind++;
		return -1;
	}
	if (argument[1] == '-') return parse_long(argc, argv, optstring, longopts, longindex);
	return parse_short(argc, argv, optstring);
}
#endif

/* ------------------------------------------------------------------------- */
/* wcwidth(): neither the UCRT nor MinGW declares it.  Ranges follow the East
 * Asian Width property and the combining-character blocks the program can
 * encounter.  Windows wchar_t is 16-bit, so only the BMP is relevant. */
static int isWide(wchar_t wc) {
	if (wc < 0x1100) return 0;
	return wc <= 0x115F
		|| wc == 0x2329 || wc == 0x232A
		|| (wc >= 0x2E80 && wc <= 0xA4CF && wc != 0x303F)
		|| (wc >= 0xAC00 && wc <= 0xD7A3)
		|| (wc >= 0xF900 && wc <= 0xFAFF)
		|| (wc >= 0xFE10 && wc <= 0xFE19)
		|| (wc >= 0xFE30 && wc <= 0xFE6F)
		|| (wc >= 0xFF00 && wc <= 0xFF60)
		|| (wc >= 0xFFE0 && wc <= 0xFFE6);
}

static int isCombining(wchar_t wc) {
	return (wc >= 0x0300 && wc <= 0x036F)
		|| (wc >= 0x1AB0 && wc <= 0x1AFF)
		|| (wc >= 0x1DC0 && wc <= 0x1DFF)
		|| (wc >= 0x20D0 && wc <= 0x20FF)
		|| (wc >= 0xFE20 && wc <= 0xFE2F);
}

int wcwidth(wchar_t wc) {
	if (wc == 0) return 0;
	if (wc < 0x20 || (wc >= 0x7F && wc < 0xA0)) return -1;
	if (isCombining(wc)) return 0;
	if (isWide(wc)) return 2;
	return 1;
}
