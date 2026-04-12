#include "image_writer.h"

#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>

#define RUFUS_IMAGE_WRITE_BUFFER_SIZE (1024 * 1024)

rufus_platform_status rufus_write_image_to_device(const char* image_path, const char* device_path,
	rufus_image_writer_progress_cb progress_cb, void* context)
{
	const rufus_platform_disk_ops* ops;
	rufus_platform_status status;
	FILE* source = NULL;
	int open_errno = 0;
	void* raw_handle = NULL;
	uint8_t* buffer = NULL;
	uint64_t written_total = 0;
	uint64_t source_size = 0;
	struct stat source_stat;

	if ((image_path == NULL) || (device_path == NULL))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	ops = rufus_platform_get_disk_ops();
	if (ops == NULL)
		return RUFUS_PLATFORM_UNSUPPORTED;

	status = ops->ensure_elevated();
	if (status != RUFUS_PLATFORM_OK)
		return status;

	source = fopen(image_path, "rb");
	if (source == NULL) {
		open_errno = errno;
		if ((open_errno == EACCES) || (open_errno == EPERM))
			return RUFUS_PLATFORM_PERMISSION_DENIED;
		if ((open_errno == ENOENT) || (open_errno == ENOTDIR))
			return RUFUS_PLATFORM_NOT_FOUND;
		return RUFUS_PLATFORM_IO_ERROR;
	}

	if (stat(image_path, &source_stat) != 0 || !S_ISREG(source_stat.st_mode)) {
		status = RUFUS_PLATFORM_IO_ERROR;
		goto cleanup;
	}
	source_size = (uint64_t)source_stat.st_size;
	if (source_size == 0) {
		status = RUFUS_PLATFORM_INVALID_ARGUMENT;
		goto cleanup;
	}

	status = ops->unmount_device(device_path);
	if ((status != RUFUS_PLATFORM_OK) && (status != RUFUS_PLATFORM_UNSUPPORTED))
		goto cleanup;

	status = ops->open_raw_write(device_path, &raw_handle);
	if (status != RUFUS_PLATFORM_OK)
		goto cleanup;

	buffer = (uint8_t*)malloc(RUFUS_IMAGE_WRITE_BUFFER_SIZE);
	if (buffer == NULL) {
		status = RUFUS_PLATFORM_OUT_OF_MEMORY;
		goto cleanup;
	}

	status = RUFUS_PLATFORM_OK;
	while (1) {
		size_t read_bytes = fread(buffer, 1, RUFUS_IMAGE_WRITE_BUFFER_SIZE, source);
		if (read_bytes > 0) {
			size_t offset = 0;
			while (offset < read_bytes) {
				size_t just_written = 0;
				status = ops->write_raw(raw_handle, &buffer[offset], read_bytes - offset, &just_written);
				if ((status != RUFUS_PLATFORM_OK) || (just_written == 0))
					goto cleanup;
				offset += just_written;
				written_total += just_written;
			}
			if ((progress_cb != NULL) && !progress_cb(written_total, source_size, context)) {
				status = RUFUS_PLATFORM_CANCELLED;
				goto cleanup;
			}
		}

		if (read_bytes < RUFUS_IMAGE_WRITE_BUFFER_SIZE) {
			if (ferror(source))
				status = RUFUS_PLATFORM_IO_ERROR;
			break;
		}
	}

cleanup:
	if (raw_handle != NULL)
		(void)ops->close_raw(raw_handle);
	free(buffer);
	if (source != NULL)
		fclose(source);
	return status;
}
