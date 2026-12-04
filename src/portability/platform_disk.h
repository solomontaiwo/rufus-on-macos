#ifndef RUFUS_PLATFORM_DISK_H
#define RUFUS_PLATFORM_DISK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
	RUFUS_PLATFORM_OK = 0,
	RUFUS_PLATFORM_UNSUPPORTED,
	RUFUS_PLATFORM_PERMISSION_DENIED,
	RUFUS_PLATFORM_INVALID_ARGUMENT,
	RUFUS_PLATFORM_CANCELLED,
	RUFUS_PLATFORM_OUT_OF_MEMORY,
	RUFUS_PLATFORM_IO_ERROR,
	RUFUS_PLATFORM_NOT_FOUND
} rufus_platform_status;

typedef struct {
	char id[128];
	char path[256];
	uint64_t size_bytes;
	bool removable;
	bool writable;
} rufus_disk_info;

typedef bool (*rufus_disk_enumerate_cb)(const rufus_disk_info* disk, void* context);

typedef struct {
	rufus_platform_status (*enumerate)(rufus_disk_enumerate_cb callback, void* context);
	rufus_platform_status (*unmount_device)(const char* device_path);
	rufus_platform_status (*open_raw_write)(const char* device_path, void** out_handle);
	rufus_platform_status (*write_raw)(void* handle, const void* buffer, size_t bytes_to_write, size_t* bytes_written);
	rufus_platform_status (*close_raw)(void* handle);
	rufus_platform_status (*ensure_elevated)(void);
} rufus_platform_disk_ops;

const rufus_platform_disk_ops* rufus_platform_get_disk_ops(void);

#endif
