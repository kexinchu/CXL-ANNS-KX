/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _NVMEX_TARGETS_H
#define _NVMEX_TARGETS_H

#define NVMEX_MAX_TARGETS 2
#define NVMEX_BDF_TEXT_LEN 12

struct nvmex_target_set {
	unsigned int count;
	char bdf[NVMEX_MAX_TARGETS][NVMEX_BDF_TEXT_LEN + 1];
};

int nvmex_target_set_parse(struct nvmex_target_set *set,
		const char *single, const char *dual);
int nvmex_target_set_index(const struct nvmex_target_set *set,
		const char *bdf);

#endif
