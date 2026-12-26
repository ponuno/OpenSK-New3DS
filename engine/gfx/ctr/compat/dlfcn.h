#pragma once
/* Only for asset/stream.c's optional callback profiler. A statically linked
 * 3DS executable has no dynamic loader to resolve function names. */
typedef struct { const char *dli_sname; } Dl_info;
static inline int dladdr(const void *address, Dl_info *info) {
    (void)address;
    info->dli_sname = 0;
    return 0;
}
