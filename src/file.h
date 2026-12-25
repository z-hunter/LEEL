#ifndef LEEL_FILE_H
#define LEEL_FILE_H

#include "value.h"

#include <stddef.h>

typedef enum {
    LEEL_FILE_READ_OK,
    LEEL_FILE_READ_INVALID_PATH,
    LEEL_FILE_READ_INVALID_SOURCE,
    LEEL_FILE_READ_TOO_LARGE,
    LEEL_FILE_READ_OUT_OF_MEMORY,
    LEEL_FILE_READ_IO
} LeelFileReadStatus;

#define LEEL_SOURCE_MAX_BYTES (16U * 1024U * 1024U)

LeelFileReadStatus leel_file_read(const unsigned char *path, size_t path_length,
                                  LeelValue *out);

#endif
