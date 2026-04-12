#ifndef RUFUS_IMAGE_WRITER_H
#define RUFUS_IMAGE_WRITER_H

#include "platform_disk.h"

typedef bool (*rufus_image_writer_progress_cb)(uint64_t written_bytes, uint64_t total_bytes, void* context);

rufus_platform_status rufus_write_image_to_device(const char* image_path, const char* device_path,
	rufus_image_writer_progress_cb progress_cb, void* context);

#endif
