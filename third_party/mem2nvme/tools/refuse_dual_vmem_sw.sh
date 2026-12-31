#!/usr/bin/env bash
# Exit 0 only if it is safe to consider a dual-disk vmem_sw load.
# The live 420/460 GiB pagebin+bundle is a *single-disk* image on d9.
# Loading nvme_devs=nvme1n1,nvme2n1 onto that image stripes the old
# offsets and turns pagebin magic into garbage.
set -euo pipefail

live_dev="/sys/class/vmem/vmem0/nvme_dev"
live_count="/sys/class/vmem/vmem0/backing_count"
srcversion="/sys/module/vmem_sw/srcversion"
force="${REFUSE_DUAL_FORCE:-0}"

if [[ "$force" == "1" ]]; then
	echo "REFUSE_DUAL_FORCE=1: caller accepts restage of 9.6+267 GiB" >&2
	exit 0
fi

if [[ -e "$live_dev" ]]; then
	devs="$(tr -d ' \n' < "$live_dev")"
	echo "live nvme_dev=${devs}"
	if [[ "$devs" == *","* ]]; then
		echo "already dual-backed; do not reload another dual .ko" >&2
		exit 1
	fi
	if [[ -e "$live_count" ]]; then
		count="$(cat "$live_count")"
		if [[ "$count" != "1" ]]; then
			echo "backing_count=${count}: refuse dual reload" >&2
			exit 1
		fi
	fi
	echo "single-disk live image is the hide pagebin/bundle. refuse dual insmod." >&2
	echo "restage onto empty dual layout first, then: REFUSE_DUAL_FORCE=1" >&2
	exit 1
fi

if [[ -e "$srcversion" ]]; then
	echo "vmem_sw loaded without /sys/class/vmem/vmem0; refuse" >&2
	exit 1
fi

echo "no live vmem0; dual insmod still requires an empty dual layout + restage"
echo "set REFUSE_DUAL_FORCE=1 only after the single-disk image is abandoned"
exit 1
