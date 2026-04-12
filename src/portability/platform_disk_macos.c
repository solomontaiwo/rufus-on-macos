#include "platform_disk.h"

#if defined(__APPLE__)
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
	int fd;
} rufus_macos_raw_handle;

static rufus_platform_status macos_enumerate(rufus_disk_enumerate_cb callback, void* context)
{
	(void)callback;
	(void)context;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status macos_unmount(const char* device_path)
{
	(void)device_path;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status macos_open_raw_write(const char* device_path, void** out_handle)
{
	rufus_macos_raw_handle* handle;

	if ((device_path == NULL) || (out_handle == NULL))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	handle = (rufus_macos_raw_handle*)malloc(sizeof(*handle));
	if (handle == NULL)
		return RUFUS_PLATFORM_OUT_OF_MEMORY;

	handle->fd = open(device_path, O_WRONLY | O_SYNC);
	if (handle->fd < 0) {
		free(handle);
		if (errno == EACCES || errno == EPERM)
			return RUFUS_PLATFORM_PERMISSION_DENIED;
		if (errno == ENOENT)
			return RUFUS_PLATFORM_NOT_FOUND;
		return RUFUS_PLATFORM_IO_ERROR;
	}
	*out_handle = handle;
	return RUFUS_PLATFORM_OK;
}

static rufus_platform_status macos_write_raw(void* handle, const void* buffer, size_t bytes_to_write, size_t* bytes_written)
{
	rufus_macos_raw_handle* raw_handle = (rufus_macos_raw_handle*)handle;
	ssize_t written;

	if ((raw_handle == NULL) || (buffer == NULL) || (bytes_written == NULL))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	written = write(raw_handle->fd, buffer, bytes_to_write);
	if (written < 0) {
		*bytes_written = 0;
		return RUFUS_PLATFORM_IO_ERROR;
	}

	*bytes_written = (size_t)written;
	return RUFUS_PLATFORM_OK;
}

static rufus_platform_status macos_close_raw(void* handle)
{
	rufus_macos_raw_handle* raw_handle = (rufus_macos_raw_handle*)handle;
	if (raw_handle == NULL)
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	if (close(raw_handle->fd) != 0) {
		free(raw_handle);
		return RUFUS_PLATFORM_IO_ERROR;
	}
	free(raw_handle);
	return RUFUS_PLATFORM_OK;
}

static rufus_platform_status macos_ensure_elevated(void)
{
	return (geteuid() == 0) ? RUFUS_PLATFORM_OK : RUFUS_PLATFORM_PERMISSION_DENIED;
}

static const rufus_platform_disk_ops macos_ops = {
	macos_enumerate,
	macos_unmount,
	macos_open_raw_write,
	macos_write_raw,
	macos_close_raw,
	macos_ensure_elevated
};

const rufus_platform_disk_ops* rufus_platform_get_disk_ops_macos(void)
{
	return &macos_ops;
}
#else
const rufus_platform_disk_ops* rufus_platform_get_disk_ops_macos(void)
{
	return NULL;
}
#endif
