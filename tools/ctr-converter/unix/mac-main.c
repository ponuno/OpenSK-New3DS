#include <mach-o/dyld.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Find our resources even if Finder relocated the application. */
int main(int argc, char **argv) {
    char path[PATH_MAX];
    uint32_t size = sizeof path;
    if (_NSGetExecutablePath(path, &size)) return 1;
    char *end = strrchr(path, '/');
    if (!end) return 1;
    *end = 0;
    if (strlcat(path, "/../Resources/desktop", sizeof path) >= sizeof path) return 1;
    argv[0] = path;
    execv(path, argv);
    return 1;
}
