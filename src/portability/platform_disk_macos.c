#include "platform_disk.h"

#if defined(__APPLE__)
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
	int fd;
} rufus_macos_raw_handle;

static bool is_disk_device_path(const char* device_path)
{
	if (device_path == NULL)
		return false;
	return (strncmp(device_path, "/dev/disk", 9) == 0) || (strncmp(device_path, "/dev/rdisk", 10) == 0);
}

static void copy_string(char* destination, size_t destination_size, const char* source)
{
	if ((destination == NULL) || (destination_size == 0))
		return;
	if (source == NULL)
		source = "";
	strncpy(destination, source, destination_size - 1);
	destination[destination_size - 1] = 0;
}

static void to_raw_device_path(const char* device_path, char* out_path, size_t out_path_size)
{
	if (strncmp(device_path, "/dev/rdisk", 10) == 0) {
		copy_string(out_path, out_path_size, device_path);
		return;
	}
	if (strncmp(device_path, "/dev/disk", 9) != 0) {
		copy_string(out_path, out_path_size, "");
		return;
	}
	snprintf(out_path, out_path_size, "/dev/r%s", device_path + 5);
}

static rufus_platform_status run_diskutil(char* const argv[])
{
	pid_t pid;
	int status = 0;

	pid = fork();
	if (pid < 0)
		return RUFUS_PLATFORM_IO_ERROR;
	if (pid == 0) {
		execv("/usr/sbin/diskutil", argv);
		_exit(127);
	}
	if (waitpid(pid, &status, 0) < 0)
		return RUFUS_PLATFORM_IO_ERROR;
	if (!WIFEXITED(status))
		return RUFUS_PLATFORM_IO_ERROR;
	if (WEXITSTATUS(status) == 0)
		return RUFUS_PLATFORM_OK;
	if (WEXITSTATUS(status) == 1)
		return RUFUS_PLATFORM_PERMISSION_DENIED;
	return RUFUS_PLATFORM_IO_ERROR;
}

static rufus_platform_status macos_enumerate(rufus_disk_enumerate_cb callback, void* context)
{
	int output_pipe[2];
	pid_t pid;
	bool keep_enumerating = true;
	int exit_status = 0;
	char line[512] = { 0 };
	char read_buffer[1024];
	size_t line_length = 0;
	ssize_t bytes_read;

	if (callback == NULL)
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	if (pipe(output_pipe) != 0)
		return RUFUS_PLATFORM_IO_ERROR;

	pid = fork();
	if (pid < 0) {
		close(output_pipe[0]);
		close(output_pipe[1]);
		return RUFUS_PLATFORM_IO_ERROR;
	}
	if (pid == 0) {
		dup2(output_pipe[1], STDOUT_FILENO);
		close(output_pipe[0]);
		close(output_pipe[1]);
		execl("/usr/sbin/diskutil", "diskutil", "list", "external", "physical", (char*)NULL);
		_exit(127);
	}

	close(output_pipe[1]);

	while ((bytes_read = read(output_pipe[0], read_buffer, sizeof(read_buffer))) > 0) {
		size_t i;
		for (i = 0; i < (size_t)bytes_read; i++) {
			char c = read_buffer[i];
			if (c == '\n') {
				char device_path[256];
				rufus_disk_info disk = { 0 };
				const char* id_start;

				line[line_length] = 0;
				if (sscanf(line, " %255s (external, physical):", device_path) == 1 && is_disk_device_path(device_path)) {
					copy_string(disk.path, sizeof(disk.path), device_path);
					id_start = strrchr(device_path, '/');
					id_start = (id_start == NULL) ? device_path : &id_start[1];
					copy_string(disk.id, sizeof(disk.id), id_start);
					disk.size_bytes = 0;
					disk.removable = true;
					disk.writable = true;

					if (!callback(&disk, context)) {
						keep_enumerating = false;
						break;
					}
				}
				line_length = 0;
				continue;
			}
			if (line_length < (sizeof(line) - 1))
				line[line_length++] = c;
		}
		if (!keep_enumerating)
			break;
	}

	close(output_pipe[0]);
	if (bytes_read < 0)
		return RUFUS_PLATFORM_IO_ERROR;
	if (!keep_enumerating) {
		(void)waitpid(pid, &exit_status, 0);
		return RUFUS_PLATFORM_OK;
	}
	if (waitpid(pid, &exit_status, 0) < 0)
		return RUFUS_PLATFORM_IO_ERROR;
	if (!WIFEXITED(exit_status))
		return RUFUS_PLATFORM_IO_ERROR;
	if (WEXITSTATUS(exit_status) != 0)
		return RUFUS_PLATFORM_IO_ERROR;
	return RUFUS_PLATFORM_OK;
}

static rufus_platform_status macos_unmount(const char* device_path)
{
	char* const argv[] = {
		"diskutil",
		"unmountDisk",
		"force",
		(char*)device_path,
		NULL
	};

	if (!is_disk_device_path(device_path))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	return run_diskutil(argv);
}

static rufus_platform_status macos_open_raw_write(const char* device_path, void** out_handle)
{
	rufus_macos_raw_handle* handle;
	char raw_path[256];

	if ((device_path == NULL) || (out_handle == NULL))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	if (!is_disk_device_path(device_path))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	handle = (rufus_macos_raw_handle*)malloc(sizeof(*handle));
	if (handle == NULL)
		return RUFUS_PLATFORM_OUT_OF_MEMORY;
	handle->fd = -1;

	to_raw_device_path(device_path, raw_path, sizeof(raw_path));
	handle->fd = open(raw_path, O_WRONLY | O_SYNC);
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
	rufus_platform_status status = RUFUS_PLATFORM_OK;

	if (raw_handle == NULL)
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	if ((raw_handle->fd >= 0) && (close(raw_handle->fd) != 0))
		status = RUFUS_PLATFORM_IO_ERROR;
	free(raw_handle);
	return status;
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
