/*
 * (A)droid Bootloader — sysfs implementation of libblockdeviceid's C ABI.
 *
 * Unlike the other stubs in this directory this is a *working* backend:
 * block-device identity on Linux comes from sysfs, and Apple NVMe
 * controllers expose a serial like any other — so no RPi hardware is
 * needed. Resolution order for /dev/<name>:
 *
 *   /sys/class/block/<name>/device/serial   (NVMe, SCSI)
 *   /sys/class/block/<name>/device/cid      (MMC)
 *   strip partition suffix (nvme0n1p1 -> nvme0n1, mmcblk0p1 -> mmcblk0)
 *   /sys/class/nvme/<ctrl>/serial           (NVMe controller)
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "block_device_id.h"

const char *bdi_version(void) {
    return "0.0.0-adroid-sysfs";
}

static int read_attr(const char *path, char *out, size_t out_len) {
    FILE *f = fopen(path, "r");
    if (!f)
        return -errno;
    if (!fgets(out, (int)out_len, f)) {
        fclose(f);
        return -EIO;
    }
    fclose(f);
    out[strcspn(out, "\r\n")] = '\0';
    return (int)strlen(out);
}

int bdi_get_id(const char *device_path, char *id_out, size_t id_len) {
    if (!device_path || !id_out || !id_len)
        return -EINVAL;
    id_out[0] = '\0';

    const char *name = device_path;
    if (!strncmp(name, "/dev/", 5))
        name += 5;

    char base[64];
    snprintf(base, sizeof(base), "%s", name);
    /* strip partition suffix: nvme0n1p1 -> nvme0n1, mmcblk0p1 -> mmcblk0;
     * 'p' must sit between two digits so it can't be part of the base name */
    char *p = strrchr(base, 'p');
    if (p && p != base &&
        p[-1] >= '0' && p[-1] <= '9' &&
        p[1] >= '0' && p[1] <= '9')
        *p = '\0';

    char path[256];
    static const char *attrs[] = { "serial", "cid" };
    for (size_t i = 0; i < sizeof(attrs) / sizeof(attrs[0]); i++) {
        snprintf(path, sizeof(path), "/sys/class/block/%s/device/%s", base, attrs[i]);
        if (read_attr(path, id_out, id_len) > 0)
            return (int)strlen(id_out);
    }

    /* NVMe controller serial lives one level up from the namespace:
     * nvme0n1 -> nvme0 (the 'n' is the last one and sits between digits;
     * strchr would find the leading 'n' of "nvme" instead) */
    if (!strncmp(base, "nvme", 4)) {
        char ctrl[64];
        snprintf(ctrl, sizeof(ctrl), "%s", base);
        char *n = strrchr(ctrl, 'n');
        if (n && n != ctrl &&
            n[-1] >= '0' && n[-1] <= '9' &&
            n[1] >= '0' && n[1] <= '9')
            *n = '\0';
        snprintf(path, sizeof(path), "/sys/class/nvme/%s/serial", ctrl);
        if (read_attr(path, id_out, id_len) > 0)
            return (int)strlen(id_out);
    }

    return -ENOENT;
}
