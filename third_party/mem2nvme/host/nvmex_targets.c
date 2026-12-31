// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "nvmex_targets.h"

static int nvmex_parse_bdf(const char *text,
		char canonical[NVMEX_BDF_TEXT_LEN + 1])
{
	unsigned int domain, bus, slot, function;
	int consumed = 0;

	if (!text || strlen(text) != NVMEX_BDF_TEXT_LEN ||
	    sscanf(text, "%4x:%2x:%2x.%1x%n", &domain, &bus, &slot,
		   &function, &consumed) != 4 ||
	    consumed != NVMEX_BDF_TEXT_LEN || bus > 0xff || slot > 0x1f ||
	    function > 7)
		return -EINVAL;

	snprintf(canonical, NVMEX_BDF_TEXT_LEN + 1, "%04x:%02x:%02x.%x",
		  domain, bus, slot, function);
	return strcmp(text, canonical) ? -EINVAL : 0;
}

int nvmex_target_set_parse(struct nvmex_target_set *set,
		const char *single, const char *dual)
{
	struct nvmex_target_set parsed = { };
	bool have_single = single && single[0];
	bool have_dual = dual && dual[0];
	char *cursor, *copy, *token;
	int ret = -EINVAL;

	if (!set || have_single == have_dual)
		return -EINVAL;

	if (have_single) {
		ret = nvmex_parse_bdf(single, parsed.bdf[0]);
		if (ret)
			return ret;
		parsed.count = 1;
		*set = parsed;
		return 0;
	}

	copy = kstrdup(dual, GFP_KERNEL);
	if (!copy)
		return -ENOMEM;
	cursor = copy;
	while ((token = strsep(&cursor, ",")) != NULL) {
		if (!token[0] || parsed.count == NVMEX_MAX_TARGETS)
			goto out;
		ret = nvmex_parse_bdf(token, parsed.bdf[parsed.count]);
		if (ret)
			goto out;
		parsed.count++;
	}

	ret = -EINVAL;
	if (parsed.count != NVMEX_MAX_TARGETS)
		goto out;
	if (!strcmp(parsed.bdf[0], parsed.bdf[1]))
		goto out;

	*set = parsed;
	ret = 0;
out:
	kfree(copy);
	return ret;
}

int nvmex_target_set_index(const struct nvmex_target_set *set,
		const char *bdf)
{
	unsigned int i;

	if (!set || !bdf)
		return -ENODEV;
	for (i = 0; i < set->count; i++)
		if (!strcmp(set->bdf[i], bdf))
			return i;
	return -ENODEV;
}
