/** @file storage.h SD card mount. */

#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>

#define STORAGE_MOUNT_POINT "/sdcard"

/** Mount the SD card FAT filesystem at STORAGE_MOUNT_POINT. */
bool storage_init(void);

#endif /* STORAGE_H */
