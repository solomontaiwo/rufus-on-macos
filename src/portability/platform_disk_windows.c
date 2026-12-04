#include "platform_disk.h"

static rufus_platform_status windows_enumerate(rufus_disk_enumerate_cb callback, void* context)
{
	(void)callback;
	(void)context;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status windows_unmount(const char* device_path)
{
	(void)device_path;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status windows_open_raw_write(const char* device_path, void** out_handle)
{
	(void)device_path;
	if (out_handle != NULL)
		*out_handle = NULL;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status windows_write_raw(void* handle, const void* buffer, size_t bytes_to_write, size_t* bytes_written)
{
	(void)handle;
	(void)buffer;
	(void)bytes_to_write;
	if (bytes_written != NULL)
		*bytes_written = 0;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status windows_close_raw(void* handle)
{
	(void)handle;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status windows_ensure_elevated(void)
{
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static const rufus_platform_disk_ops windows_ops = {
	windows_enumerate,
	windows_unmount,
	windows_open_raw_write,
	windows_write_raw,
	windows_close_raw,
	windows_ensure_elevated
};

const rufus_platform_disk_ops* rufus_platform_get_disk_ops_windows(void)
{
	return &windows_ops;
}
