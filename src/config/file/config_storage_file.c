// SDL emulator's settings storage: each area's blob in a file, the settings
// in the --config file (default fortuna.cfg) and the monitors in the same
// name plus ".monitors". Written to a temporary file and renamed over the
// old one, so a crash mid-write leaves the old contents.
#include "config/config_storage.h"
#include "config_storage_file.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static const char *path = "fortuna.cfg";

void config_storage_file_set_path(const char *p)
{
    path = p;
}

// The area's file name; false (logged) when it doesn't fit.
static bool area_path(ConfigArea area, const char *suffix, char *out, size_t size)
{
    const char *area_suffix = area == CONFIG_AREA_MONITORS ? ".monitors" : "";
    if (snprintf(out, size, "%s%s%s", path, area_suffix, suffix) >= (int)size) {
        fprintf(stderr, "config: path too long: %s\n", path);
        return false;
    }
    return true;
}

size_t config_storage_read(ConfigArea area, uint8_t *buf, size_t max)
{
    char name[1024];
    if (!area_path(area, "", name, sizeof name))
        return 0;
    FILE *f = fopen(name, "rb");
    if (f == nullptr) {
        if (errno != ENOENT)
            fprintf(stderr, "config: cannot read %s: %s\n", name, strerror(errno));
        return 0;
    }
    size_t n = fread(buf, 1, max, f);
    if (ferror(f)) {
        fprintf(stderr, "config: cannot read %s: %s\n", name, strerror(errno));
        n = 0;
    }
    fclose(f);
    printf("config: read %s\n", name);
    return n;
}

bool config_storage_write(ConfigArea area, const uint8_t *buf, size_t size)
{
    char name[1024], tmp[1024];
    if (size > config_storage_max(area) || !area_path(area, "", name, sizeof name) ||
        !area_path(area, ".tmp", tmp, sizeof tmp))
        return false;
    FILE *f = fopen(tmp, "wb");
    if (f == nullptr) {
        fprintf(stderr, "config: cannot write %s: %s\n", tmp, strerror(errno));
        return false;
    }
    bool ok = fwrite(buf, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok && rename(tmp, name) != 0)
        ok = false;
    if (!ok) {
        fprintf(stderr, "config: cannot write %s: %s\n", name, strerror(errno));
        remove(tmp);
        return false;
    }
    printf("config: written to %s\n", name);
    return true;
}
