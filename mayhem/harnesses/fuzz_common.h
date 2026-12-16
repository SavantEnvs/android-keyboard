// Shared helpers for the android-keyboard fuzz harnesses.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

// Write the input to a fresh temp file under $TMPDIR (the native loaders take a path, as the
// app's JNI glue does). Returns the path, or "" on failure. Caller unlinks.
static inline std::string fuzz_write_temp(const uint8_t *data, size_t size, const char *suffix) {
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    std::string path = std::string(tmp) + "/akfuzz-XXXXXX" + suffix;
    int fd = mkstemps(&path[0], (int)strlen(suffix));
    if (fd < 0) return "";
    size_t off = 0;
    while (off < size) {
        ssize_t n = write(fd, data + off, size - off);
        if (n <= 0) { close(fd); unlink(path.c_str()); return ""; }
        off += (size_t)n;
    }
    close(fd);
    return path;
}
