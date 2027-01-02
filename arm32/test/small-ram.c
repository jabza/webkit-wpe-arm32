// SPDX-License-Identifier: MIT
/* Tells a program that this computer has only so much memory, for tests of what WebKit does on a small device.
 *
 *     arm-linux-gcc -shared -fPIC -O1 -o small-ram.so arm32/test/small-ram.c
 *     SMALL_RAM_MB=392 LD_PRELOAD=/where/small-ram.so BROWSER ...
 *
 * A browser must pass both on to its web processes. WebKit asks sysinfo() for its limits and caches.
 * With big-page.html beside this, a program that set webkit_memory_pressure_settings_set_kill_threshold()
 * to 0 must still show "440 MB held" at the end. */
#include <stdlib.h>
#include <string.h>
#include <sys/sysinfo.h>

int sysinfo(struct sysinfo *info)
{
    const char *megabytes = getenv("SMALL_RAM_MB");
    memset(info, 0, sizeof *info);
    info->mem_unit = 1 << 20;
    info->totalram = megabytes ? strtoul(megabytes, NULL, 10) : 392;
    info->freeram = info->totalram / 2;
    info->procs = 60;
    return 0;
}
