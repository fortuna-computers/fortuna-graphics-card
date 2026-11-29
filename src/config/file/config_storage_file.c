// SDL emulator's settings storage: the blob in a file. Written to a
// temporary file and renamed over the old one, so a crash mid-write leaves
// the old settings.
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

size_t config_storage_read(uint8_t *buf, size_t max)
{
    FILE *f = fopen(path, "rb");
    if (f == nullptr) {
        if (errno != ENOENT)
            fprintf(stderr, "config: cannot read %s: %s\n", path, strerror(errno));
        return 0;
    }
    size_t n = fread(buf, 1, max, f);
    if (ferror(f)) {
        fprintf(stderr, "config: cannot read %s: %s\n", path, strerror(errno));
        n = 0;
    }
    fclose(f);
    printf("config: settings from %s\n", path);
    return n;
}

bool config_storage_write(const uint8_t *buf, size_t size)
{
    char tmp[1024];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) {
        fprintf(stderr, "config: path too long: %s\n", path);
        return false;
    }
    FILE *f = fopen(tmp, "wb");
    if (f == nullptr) {
        fprintf(stderr, "config: cannot write %s: %s\n", tmp, strerror(errno));
        return false;
    }
    bool ok = fwrite(buf, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok && rename(tmp, path) != 0)
        ok = false;
    if (!ok) {
        fprintf(stderr, "config: cannot write %s: %s\n", path, strerror(errno));
        remove(tmp);
        return false;
    }
    printf("config: settings written to %s\n", path);
    return true;
}
