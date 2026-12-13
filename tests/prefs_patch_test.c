/* SPDX-License-Identifier: MIT
 * Checks prefs_json_patch() (src/prefs_patch.c). Runs on qemu_cortex_m3, see tests/qemu_prefs.
 * Also builds with a host compiler: cc -I src -o /tmp/t tests/prefs_patch_test.c src/prefs_patch.c
 */
#include <stdio.h>
#include <string.h>
#include "prefs_patch.h"

#define ZC ",\"zc\":{\"gps_set\":1,\"pwr_sav_set\":1}"
static int fails;

static void check(const char *name, const char *in, const char *want)
{
	static uint8_t buf[512];
	size_t n = strlen(in);
	int rc;

	memcpy(buf, in, n);
	rc = prefs_json_patch(buf, n, sizeof(buf));
	if (!want) {
		if (rc != -1 || memcmp(buf, in, n)) {
			printf("FAIL %s: expected rejection (rc=%d)\n", name, rc);
			fails++;
		}
		return;
	}
	buf[rc > 0 ? rc : 0] = 0;
	if (rc < 0 || strcmp((char *)buf, want)) {
		printf("FAIL %s\n  got : %s\n  want: %s\n", name, rc < 0 ? "(rejected)" : (char *)buf, want);
		fails++;
		return;
	}
	/* idempotent: a second pass changes nothing */
	static uint8_t again[512];

	memcpy(again, buf, rc);
	int rc2 = prefs_json_patch(again, rc, sizeof(again));

	if (rc2 != rc || memcmp(again, buf, rc)) {
		printf("FAIL %s: not idempotent\n", name);
		fails++;
	}
}

int main(void)
{
	/* what MeshCore writes on a repeater that never touched the GPS */
	check("meshcore-default",
	      "{\"name\":\"R\",\"gps\":{\"en\":0,\"int\":0,\"period\":0,\"adv_loc\":1,\"ffix\":-1},\"power\":{\"adc_mult\":0.000}}",
	      "{\"name\":\"R\",\"gps\":{\"en\":0,\"period\":0,\"adv_loc\":1,\"ffix\":-1},\"power\":{\"adc_mult\":0.000}" ZC "}");
	check("period-copied",
	      "{\"gps\":{\"en\":1,\"int\":0,\"period\":3600,\"adv_loc\":1}}",
	      "{\"gps\":{\"en\":1,\"int\":3600,\"period\":3600,\"adv_loc\":1}" ZC "}");
	check("period-longer-than-int",
	      "{\"gps\":{\"int\":5,\"period\":86400}}",
	      "{\"gps\":{\"int\":86400,\"period\":86400}" ZC "}");
	check("int-absent-period-set",
	      "{\"gps\":{\"en\":1,\"period\":600}}",
	      "{\"gps\":{\"int\":600,\"en\":1,\"period\":600}" ZC "}");
	check("int-last-member-dropped",
	      "{\"gps\":{\"en\":0,\"int\":0}}",
	      "{\"gps\":{\"en\":0}" ZC "}");
	check("int-only-member-dropped",
	      "{\"gps\":{\"int\":0}}",
	      "{\"gps\":{}" ZC "}");
	check("int-first-dropped-with-spaces",
	      "{ \"gps\" : { \"int\" : 0 , \"period\" : 0 } }",
	      "{ \"gps\" : { \"period\" : 0 }" ZC " }");
	check("no-gps-object", "{\"name\":\"R\"}", "{\"name\":\"R\"" ZC "}");
	check("empty-object", "{}", "{\"zc\":{\"gps_set\":1,\"pwr_sav_set\":1}}");
	check("int-in-string-untouched",
	      "{\"owner\":\"a \\\"int\\\":0, \\\"gps\\\":{} x\",\"gps\":{\"int\":0,\"en\":1}}",
	      "{\"owner\":\"a \\\"int\\\":0, \\\"gps\\\":{} x\",\"gps\":{\"en\":1}" ZC "}");
	check("existing-zc-left-alone",
	      "{\"gps\":{\"int\":0},\"zc\":{\"gps_set\":0}}",
	      "{\"gps\":{},\"zc\":{\"gps_set\":0}}");
	check("not-json", "hello", NULL);
	check("array", "[1,2]", NULL);
	check("truncated", "{\"gps\":{\"int\":0", NULL);

	if (fails) {
		printf("FAILED: %d\n", fails);
		return 1;
	}
	puts("PASS: prefs_json_patch OK");
	return 0;
}
