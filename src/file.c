#include "file.h"

#include <stdio.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <errno.h>
#endif

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#pragma warning(push)
#pragma warning(disable: 5105)
#include <windows.h>
#pragma warning(pop)
#endif

static FILE *open_source(const unsigned char *path, size_t length,
                         LeelFileReadStatus *status)
{
#if defined(_WIN32)
    wchar_t *wide_path;
    int wide_length;
    FILE *file;

    if (length > INT_MAX) {
        *status = LEEL_FILE_READ_INVALID_PATH;
        return NULL;
    }
    wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                      (const char *)path, (int)length, NULL, 0);
    if (wide_length <= 0) {
        *status = LEEL_FILE_READ_INVALID_PATH;
        return NULL;
    }
    if ((size_t)wide_length > SIZE_MAX / sizeof(*wide_path) - 1) {
        *status = LEEL_FILE_READ_INVALID_PATH;
        return NULL;
    }
    wide_path = (wchar_t *)malloc(((size_t)wide_length + 1) * sizeof(*wide_path));
    if (wide_path == NULL) {
        *status = LEEL_FILE_READ_OUT_OF_MEMORY;
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path,
                            (int)length, wide_path, wide_length) != wide_length) {
        free(wide_path);
        *status = LEEL_FILE_READ_INVALID_PATH;
        return NULL;
    }
    wide_path[wide_length] = L'\0';
    if (_wfopen_s(&file, wide_path, L"rb") != 0) file = NULL;
    free(wide_path);
    if (file == NULL) *status = LEEL_FILE_READ_IO;
    return file;
#else
    char *copy;
    FILE *file;
    if (length == SIZE_MAX) {
        *status = LEEL_FILE_READ_INVALID_PATH;
        return NULL;
    }
    copy = (char *)malloc(length + 1);
    if (copy == NULL) {
        *status = LEEL_FILE_READ_OUT_OF_MEMORY;
        return NULL;
    }
    memcpy(copy, path, length);
    copy[length] = '\0';
    file = fopen(copy, "rb");
    free(copy);
    if (file == NULL) *status = LEEL_FILE_READ_IO;
    return file;
#endif
}

LeelFileReadStatus leel_file_read(const unsigned char *path, size_t path_length,
                                  LeelValue *out)
{
    unsigned char *bytes = NULL;
    size_t length = 0;
    size_t capacity = 0;
    FILE *file;
    LeelFileReadStatus status = LEEL_FILE_READ_OK;

    if (path == NULL || out == NULL || out->type != LEEL_VALUE_NONE
            || path_length == 0 || memchr(path, '\0', path_length) != NULL) {
        return LEEL_FILE_READ_INVALID_PATH;
    }
    file = open_source(path, path_length, &status);
    if (file == NULL) return status;
    for (;;) {
        size_t available;
        size_t count;
        if (length == capacity) {
            size_t next = capacity == 0 ? 4096 : capacity * 2;
            unsigned char *grown;
            if (capacity >= LEEL_SOURCE_MAX_BYTES) {
                int extra = fgetc(file);
                status = extra == EOF
                    ? (ferror(file) ? LEEL_FILE_READ_IO : LEEL_FILE_READ_OK)
                    : LEEL_FILE_READ_TOO_LARGE;
                break;
            }
            if (next > LEEL_SOURCE_MAX_BYTES) next = LEEL_SOURCE_MAX_BYTES;
            grown = (unsigned char *)realloc(bytes, next);
            if (grown == NULL) {
                status = LEEL_FILE_READ_OUT_OF_MEMORY;
                break;
            }
            bytes = grown;
            capacity = next;
        }
        available = capacity - length;
        count = fread(bytes + length, 1, available, file);
        if (memchr(bytes + length, '\0', count) != NULL) {
            status = LEEL_FILE_READ_INVALID_SOURCE;
            break;
        }
        length += count;
        if (count < available) {
            if (ferror(file)) status = LEEL_FILE_READ_IO;
            break;
        }
    }
    if (fclose(file) != 0 && status == LEEL_FILE_READ_OK) status = LEEL_FILE_READ_IO;
    if (status == LEEL_FILE_READ_OK && !leel_value_string(bytes, length, out)) {
        status = LEEL_FILE_READ_OUT_OF_MEMORY;
    }
    free(bytes);
    return status;
}
