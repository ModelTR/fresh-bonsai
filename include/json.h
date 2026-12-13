/**
 * @file json.h
 * @author your name (you@domain.com)
 * @brief
 * @version 0.1
 * @date 2026-12-08
 *
 * @copyright Copyright (c) 2026
 *
 */

#ifndef APP_JSON_H
#define APP_JSON_H

/* Must precede system headers when POSIX readlink() is used. */
#include <libloaderapi.h>
#include <minwindef.h>
#include <winnt.h>
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "common.h"
#include "cJSON.h"
#include <stdbool.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#include <unistd.h>
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static cJSON *config_to_json(const Config *conf) {
	cJSON *root = NULL;
	cJSON *color = NULL;
	cJSON *leave = NULL;
	char ch[2];

	if ((conf == NULL) || !isfinite(conf->time_step)) {
		return NULL;
	}

	root = cJSON_CreateObject();
	if (root == NULL) {
		return NULL;
	}

	if (cJSON_AddBoolToObject(root, "live_mode", conf->live ? 1 : 0) == NULL)
		goto fail;
	if (cJSON_AddBoolToObject(root, "infinite_mode", conf->infinite ? 1 : 0) ==
		NULL)
		goto fail;
	if (cJSON_AddBoolToObject(root, "verbose", conf->verbosity ? 1 : 0) == NULL)
		goto fail;

	if (cJSON_AddNumberToObject(root, "seed", conf->seed) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(root, "time", conf->time_step) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(root, "wait", conf->wait) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(root, "multiplier", conf->multiplier) == NULL)
		goto fail;

	color = cJSON_AddObjectToObject(root, "color");
	if (color == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(color, "leaf_drak", conf->colors[0]) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(color, "wood_drak", conf->colors[1]) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(color, "leaf_bright", conf->colors[2]) == NULL)
		goto fail;
	if (cJSON_AddNumberToObject(color, "wood_bright", conf->colors[3]) == NULL)
		goto fail;

	leave = cJSON_AddObjectToObject(root, "leave");
	if (leave == NULL)
		goto fail;

	ch[0] = conf->leaves[0][0];
	ch[1] = '\0';
	if (cJSON_AddStringToObject(leave, "leave1", ch) == NULL)
		goto fail;

	ch[0] = conf->leaves[1][0];
	ch[1] = '\0';
	if (cJSON_AddStringToObject(leave, "leave2", ch) == NULL)
		goto fail;

	ch[0] = conf->leaves[2][0];
	ch[1] = '\0';
	if (cJSON_AddStringToObject(leave, "leave3", ch) == NULL)
		goto fail;

	ch[0] = conf->leaves[3][0];
	ch[1] = '\0';
	if (cJSON_AddStringToObject(leave, "leave4", ch) == NULL)
		goto fail;

	if (cJSON_AddNumberToObject(root, "life", conf->life_start) == NULL)
		goto fail;

	return root;

fail:
	cJSON_Delete(root);
	return NULL;
}

static int get_exe_dir(char *dir, size_t dir_size) {
	if ((dir == NULL) || (dir_size == 0)) {
		return -1;
	}

#ifdef _WIN32
	{
		DWORD n = 0;
		char *p = NULL;

		if (dir_size > (size_t)MAXDWORD) {
			return -1;
		}
		n = GetModuleFileNameA(NULL, dir, (DWORD)dir_size);
		if ((n == 0) || ((size_t)n >= dir_size)) {
			return -1;
		}

		p = strrchr(dir, '\\');
		if (p == NULL) {
			p = strrchr(dir, '/');
		}
		if (p == NULL) {
			return -1;
		}

		*p = '\0';
		return 0;
	}
#else
	{
		ssize_t n = readlink("/proc/self/exe", dir, dir_size - 1);
		char *p = NULL;

		if ((n <= 0) || ((size_t)n >= (dir_size - 1))) {
			return -1;
		}

		dir[n] = '\0';
		p = strrchr(dir, '/');
		if (p == NULL) {
			return -1;
		}

		*p = '\0';
		return 0;
	}
#endif
}

static int make_exe_path(const char *filename, char *out, size_t out_size) {
	char dir[PATH_MAX];
	int n = 0;

	if ((filename == NULL) || (filename[0] == '\0') || (out == NULL) ||
		(out_size == 0)) {
		return -1;
	}

	if (get_exe_dir(dir, sizeof(dir)) != 0) {
		return -1;
	}

#ifdef _WIN32
	n = snprintf(out, out_size, "%s\\%s", dir, filename);
#else
	n = snprintf(out, out_size, "%s/%s", dir, filename);
#endif

	if ((n < 0) || ((size_t)n >= out_size)) {
		return -1;
	}

	return 0;
}

static int json_get_bool(const cJSON *object, const char *key, bool *out) {
	const cJSON *item = NULL;

	if ((object == NULL) || (key == NULL) || (out == NULL))
		return -1;
	item = cJSON_GetObjectItemCaseSensitive(object, key);
	if (cJSON_IsTrue(item)) {
		*out = true;
		return 0;
	}
	if (cJSON_IsFalse(item)) {
		*out = false;
		return 0;
	}

	return -1;
}

static int json_get_double(const cJSON *object, const char *key, double *out) {
	const cJSON *item = NULL;
	double d = 0.0;

	if ((object == NULL) || (key == NULL) || (out == NULL))
		return -1;
	item = cJSON_GetObjectItemCaseSensitive(object, key);
	if (!cJSON_IsNumber(item)) {
		return -1;
	}

	d = cJSON_GetNumberValue(item);
	if (!isfinite(d))
		return -1;

	*out = d;
	return 0;
}

static int json_get_int(const cJSON *object, const char *key, int *out) {
	const cJSON *item = NULL;
	double d = 0.0;
	int value = 0;

	if ((object == NULL) || (key == NULL) || (out == NULL))
		return -1;
	item = cJSON_GetObjectItemCaseSensitive(object, key);
	if (!cJSON_IsNumber(item)) {
		return -1;
	}

	d = cJSON_GetNumberValue(item);
	if (!isfinite(d))
		return -1;

	if ((d < (double)INT_MIN) || (d > (double)INT_MAX)) {
		return -1;
	}

	value = (int)d;
	if ((double)value != d) {
		return -1; /* 不是整数 */
	}

	*out = value;
	return 0;
}

static int json_get_single_char(const cJSON *object, const char *key,
								char out[2]) {
	const cJSON *item = NULL;
	const char *s = NULL;

	if ((object == NULL) || (key == NULL) || (out == NULL))
		return -1;
	item = cJSON_GetObjectItemCaseSensitive(object, key);
	if (!cJSON_IsString(item)) {
		return -1;
	}

	s = cJSON_GetStringValue(item);
	if ((s == NULL) || (s[0] == '\0') || (s[1] != '\0')) {
		return -1;
	}

	out[0] = s[0];
	out[1] = '\0';
	return 0;
}

static int config_from_json(const cJSON *root, Config *conf) {
	Config tmp;
	const cJSON *color = NULL;
	const cJSON *leave = NULL;

	if ((root == NULL) || (conf == NULL) || !cJSON_IsObject(root)) {
		return -1;
	}

	tmp = *conf;

	/* Missing or malformed fields keep the value already in `conf`: a preset
	 * written by an older build (or edited by hand) should still load instead
	 * of failing as a whole. */
	(void)json_get_bool(root, "live_mode", &tmp.live);
	(void)json_get_bool(root, "infinite_mode", &tmp.infinite);
	(void)json_get_bool(root, "verbose", &tmp.verbosity);

	(void)json_get_int(root, "seed", &tmp.seed);
	(void)json_get_double(root, "time", &tmp.time_step);
	(void)json_get_int(root, "wait", &tmp.wait);
	(void)json_get_int(root, "multiplier", &tmp.multiplier);

	color = cJSON_GetObjectItemCaseSensitive(root, "color");
	if (cJSON_IsObject(color)) {
		(void)json_get_int(color, "leaf_drak", &tmp.colors[0]);
		(void)json_get_int(color, "wood_drak", &tmp.colors[1]);
		(void)json_get_int(color, "leaf_bright", &tmp.colors[2]);
		(void)json_get_int(color, "wood_bright", &tmp.colors[3]);
	}

	leave = cJSON_GetObjectItemCaseSensitive(root, "leave");
	if (cJSON_IsObject(leave)) {
		(void)json_get_single_char(leave, "leave1", tmp.leaves[0]);
		(void)json_get_single_char(leave, "leave2", tmp.leaves[1]);
		(void)json_get_single_char(leave, "leave3", tmp.leaves[2]);
		(void)json_get_single_char(leave, "leave4", tmp.leaves[3]);
	}

	(void)json_get_int(root, "life", &tmp.life_start);

	*conf = tmp;
	return 0;
}

static char *read_entire_file(const char *path, size_t *out_length) {
	FILE *fp = NULL;
	long file_size = 0;
	char *buffer = NULL;
	size_t read_size = 0;

	fp = fopen(path, "rb");
	if (fp == NULL) {
		return NULL;
	}

	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		return NULL;
	}

	file_size = ftell(fp);
	if (file_size < 0) {
		fclose(fp);
		return NULL;
	}

	if (fseek(fp, 0, SEEK_SET) != 0) {
		fclose(fp);
		return NULL;
	}

	if ((uintmax_t)file_size > (uintmax_t)SIZE_MAX - 1U) {
		(void)fclose(fp);
		return NULL;
	}

	buffer = (char *)malloc((size_t)file_size + 1U);
	if (buffer == NULL) {
		fclose(fp);
		return NULL;
	}

	read_size = fread(buffer, 1, (size_t)file_size, fp);
	if ((read_size != (size_t)file_size) || (ferror(fp) != 0)) {
		(void)fclose(fp);
		free(buffer);
		return NULL;
	}
	if (fclose(fp) != 0) {
		free(buffer);
		return NULL;
	}

	buffer[(size_t)file_size] = '\0';

	if (out_length != NULL) {
		*out_length = (size_t)file_size;
	}

	return buffer;
}

static int config_load(const char *filename, Config *conf) {
	char path[PATH_MAX];
	char *text = NULL;
	size_t text_length = 0;
	cJSON *root = NULL;
	int rc = 0;

	if ((filename == NULL) || (conf == NULL))
		return -1;
	if (make_exe_path(filename, path, sizeof(path)) != 0) {
		return -1;
	}

	text = read_entire_file(path, &text_length);
	if (text == NULL) {
		return -2;
	}

	root = cJSON_ParseWithLengthOpts(text, text_length + 1U, NULL, 1);
	free(text);

	if (root == NULL) {
		return -3;
	}

	rc = config_from_json(root, conf);
	cJSON_Delete(root);

	return (rc == 0) ? 0 : -4;
}

static int config_save(const char *filename, const Config *conf) {
	char path[PATH_MAX];
	cJSON *root = NULL;
	char *json_text = NULL;
	FILE *fp = NULL;
	size_t length = 0;
	int ok = 1;

	if ((filename == NULL) || (conf == NULL))
		return -1;
	if (make_exe_path(filename, path, sizeof(path)) != 0) {
		return -1;
	}

	root = config_to_json(conf);
	if (root == NULL) {
		return -2;
	}

	json_text = cJSON_Print(root);
	cJSON_Delete(root);

	if (json_text == NULL) {
		return -3;
	}

	fp = fopen(path, "wb");
	if (fp == NULL) {
		cJSON_free(json_text);
		return -4;
	}

	length = strlen(json_text);

	if (fwrite(json_text, 1, length, fp) != length) {
		ok = 0;
	}

	if (ok && (fputc('\n', fp) == EOF)) {
		ok = 0;
	}

	if (fclose(fp) != 0) {
		ok = 0;
	}

	cJSON_free(json_text);

	return ok ? 0 : -5;
}

#endif /* APP_JSON_H */
