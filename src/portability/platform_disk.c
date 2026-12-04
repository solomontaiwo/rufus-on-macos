#include "platform_disk.h"

#if defined(_WIN32)
const rufus_platform_disk_ops* rufus_platform_get_disk_ops_windows(void);
#elif defined(__APPLE__)
const rufus_platform_disk_ops* rufus_platform_get_disk_ops_macos(void);
#endif

static rufus_platform_status unsupported_enumerate(rufus_disk_enumerate_cb callback, void* context)
{
	(void)callback;
	(void)context;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status unsupported_unmount(const char* device_path)
{
	(void)device_path;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status unsupported_open(const char* device_path, void** out_handle)
{
	(void)device_path;
	if (out_handle != NULL)
		*out_handle = NULL;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status unsupported_write(void* handle, const void* buffer, size_t bytes_to_write, size_t* bytes_written)
{
	(void)handle;
	(void)buffer;
	(void)bytes_to_write;
	if (bytes_written != NULL)
		*bytes_written = 0;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status unsupported_close(void* handle)
{
	(void)handle;
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static rufus_platform_status unsupported_elevation(void)
{
	return RUFUS_PLATFORM_UNSUPPORTED;
}

static const rufus_platform_disk_ops unsupported_ops = {
	unsupported_enumerate,
	unsupported_unmount,
	unsupported_open,
	unsupported_write,
	unsupported_close,
	unsupported_elevation
};

const rufus_platform_disk_ops* rufus_platform_get_disk_ops(void)
{
#if defined(_WIN32)
	return rufus_platform_get_disk_ops_windows();
#elif defined(__APPLE__)
	return rufus_platform_get_disk_ops_macos();
#else
	return &unsupported_ops;
#endif
}
