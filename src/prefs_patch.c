/* SPDX-License-Identifier: MIT
 * See prefs_patch.h. A small string-aware scanner, not a JSON parser: MeshCore writes
 * flat objects of numbers, strings and nested objects, and that is all this handles.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "prefs_patch.h"

struct span {
	size_t key;     /* first byte of the key's opening quote */
	size_t val;     /* first byte of the value */
	size_t end;     /* one past the value */
};

static bool is_ws(uint8_t c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static size_t skip_ws(const uint8_t *b, size_t i, size_t n)
{
	while (i < n && is_ws(b[i])) {
		i++;
	}
	return i;
}

/* b[i] is an opening quote; returns the index after the closing one, or n on error. */
static size_t skip_string(const uint8_t *b, size_t i, size_t n)
{
	for (i++; i < n; i++) {
		if (b[i] == '\\') {
			i++;
		} else if (b[i] == '"') {
			return i + 1;
		}
	}
	return n;
}

/* The key characters of MeshCore's ConfigSerializer. Its keys carry no quotes. */
static bool is_key_char(uint8_t c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

/* Index after the value starting at b[i], or n on error. */
static size_t skip_value(const uint8_t *b, size_t i, size_t n)
{
	if (i >= n) {
		return n;
	}
	if (b[i] == '"') {
		return skip_string(b, i, n);
	}
	if (b[i] == '{' || b[i] == '[') {
		int depth = 0;

		for (; i < n; i++) {
			if (b[i] == '"') {
				i = skip_string(b, i, n) - 1;
			} else if (b[i] == '{' || b[i] == '[') {
				depth++;
			} else if (b[i] == '}' || b[i] == ']') {
				if (--depth == 0) {
					return i + 1;
				}
			}
		}
		return n;
	}
	while (i < n && b[i] != ',' && b[i] != '}' && b[i] != ']' && !is_ws(b[i])) {
		i++;
	}
	return i;
}

/*
 * Finds a direct member of the object starting at b[obj] ('{'). Returns 1 and fills *s,
 * 0 when absent, -1 on malformed text. *close is set to the object's closing brace.
 */
static int find_member(const uint8_t *b, size_t n, size_t obj, const char *name,
		       struct span *s, size_t *close)
{
	size_t klen = strlen(name);
	size_t i = skip_ws(b, obj + 1, n);
	int found = 0;

	while (i < n && b[i] != '}') {
		size_t ks = i;

		while (i < n && is_key_char(b[i])) {
			i++;
		}
		size_t ke = i;

		if (ke == ks || ke >= n) {
			return -1;
		}
		i = skip_ws(b, ke, n);
		if (i >= n || b[i] != ':') {
			return -1;
		}
		i = skip_ws(b, i + 1, n);
		size_t vs = i;
		size_t ve = skip_value(b, i, n);

		if (ve >= n) {
			return -1;
		}
		if (!found && ke - ks == klen && memcmp(b + ks, name, klen) == 0) {
			s->key = ks;
			s->val = vs;
			s->end = ve;
			found = 1;
		}
		i = skip_ws(b, ve, n);
		if (i < n && b[i] == ',') {
			i = skip_ws(b, i + 1, n);
		}
	}
	if (i >= n) {
		return -1;
	}
	if (close) {
		*close = i;
	}
	return found;
}

static bool parse_uint(const uint8_t *b, size_t s, size_t e, unsigned long *out)
{
	unsigned long v = 0;

	if (s >= e) {
		return false;
	}
	for (; s < e; s++) {
		if (b[s] < '0' || b[s] > '9' || v > 0xFFFFFFFFul / 10) {
			return false;
		}
		v = v * 10 + (b[s] - '0');
	}
	*out = v;
	return true;
}

/* Replace b[from..to) with the text, shifting the tail. Returns the new length. */
static size_t splice(uint8_t *b, size_t n, size_t from, size_t to, const char *text)
{
	size_t tl = strlen(text);

	memmove(b + from + tl, b + to, n - to);
	memcpy(b + from, text, tl);
	return n - (to - from) + tl;
}

int prefs_json_patch(uint8_t *b, size_t n, size_t cap)
{
	size_t root = skip_ws(b, 0, n);
	struct span gps, zc;
	size_t root_close, gps_close;
	char tmp[64];
	int rc;

	if (root >= n || b[root] != '{') {
		return -1;
	}
	/* Work on a copy's worth of headroom: the edits below add at most ~80 bytes. */
	if (n + 96 > cap) {
		return -1;
	}

	rc = find_member(b, n, root, "zc", &zc, &root_close);
	if (rc < 0) {
		return -1;
	}
	bool have_zc = rc == 1;

	/* 1. gps.int <- gps.period (>0), else removed. Done first: it lies before the end. */
	rc = find_member(b, n, root, "gps", &gps, NULL);
	if (rc < 0) {
		return -1;
	}
	if (rc == 1 && b[gps.val] == '{') {
		struct span per, in;
		unsigned long period = 0;

		int rp = find_member(b, n, gps.val, "period", &per, &gps_close);
		int ri = find_member(b, n, gps.val, "int", &in, &gps_close);

		if (rp < 0 || ri < 0) {
			return -1;
		}
		if (rp == 1 && !parse_uint(b, per.val, per.end, &period)) {
			period = 0;
		}
		/* The later member first, so the earlier offsets stay valid. */
		if (period > 0) {
			snprintf(tmp, sizeof(tmp), "%lu", period);
			if (ri == 1) {
				n = splice(b, n, in.val, in.end, tmp);
			} else {
				snprintf(tmp, sizeof(tmp), "int:%lu,", period);
				size_t at = skip_ws(b, gps.val + 1, n);

				/* "{}" : no trailing comma */
				if (b[at] == '}') {
					tmp[strlen(tmp) - 1] = '\0';
				}
				n = splice(b, n, at, at, tmp);
			}
		} else if (ri == 1) {
			size_t from = in.key, to = in.end;
			size_t after = skip_ws(b, to, n);

			if (b[after] == ',') {
				to = skip_ws(b, after + 1, n);      /* drop the comma after */
			} else {
				size_t k = from;

				while (k > gps.val + 1 && is_ws(b[k - 1])) {
					k--;
				}
				if (k > gps.val + 1 && b[k - 1] == ',') {
					from = k - 1;                /* it was last: drop the one before */
				}
			}
			n = splice(b, n, from, to, "");
		}
	}

	/* 2. the markers ZephCore reads as "these settings are real choices". */
	if (!have_zc) {
		rc = find_member(b, n, root, "zc", &zc, &root_close);
		if (rc < 0) {
			return -1;
		}
		size_t k = root_close;
		bool empty;

		while (k > root + 1 && is_ws(b[k - 1])) {
			k--;
		}
		empty = k == root + 1;
		n = splice(b, n, k, k, empty ? "zc:{gps_set:1,pwr_sav_set:1}"
					      : ",zc:{gps_set:1,pwr_sav_set:1}");
	}
	return (int)n;
}
