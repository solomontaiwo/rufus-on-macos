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

#define DISKUTIL_PATH "/usr/sbin/diskutil"

static bool is_disk_device_path(const char* device_path)
{
	const char* suffix;

	if (device_path == NULL)
		return false;

	if (strncmp(device_path, "/dev/rdisk", 10) == 0) {
		suffix = device_path + 10;
	} else if (strncmp(device_path, "/dev/disk", 9) == 0) {
		suffix = device_path + 9;
	} else {
		return false;
	}

	if ((*suffix < '0') || (*suffix > '9'))
		return false;

	while ((*suffix >= '0') && (*suffix <= '9'))
		suffix++;

	return (*suffix == '\0');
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

static bool line_has_yes_value(const char* line)
{
	const char* value;
	if (line == NULL)
		return false;
	value = strchr(line, ':');
	if (value == NULL)
		return false;
	value++;
	while (*value == ' ' || *value == '\t')
		value++;
	return (strncmp(value, "Yes", 3) == 0);
}

static const char* skip_leading_spaces(const char* text)
{
	if (text == NULL)
		return "";
	while (*text == ' ' || *text == '\t')
		text++;
	return text;
}

static bool line_has_removable_value(const char* line)
{
	const char* value;
	if (line == NULL)
		return false;
	value = strchr(line, ':');
	if (value == NULL)
		return false;
	value++;
	while (*value == ' ' || *value == '\t')
		value++;
	if (strncmp(value, "Removable", 9) == 0)
		return true;
	return (strncmp(value, "Yes", 3) == 0);
}

static bool parse_size_bytes_from_line(const char* line, uint64_t* out_size)
{
	const char* open_parenthesis;
	const char* start_digits;
	char* end_digits;
	unsigned long long parsed;

	if ((line == NULL) || (out_size == NULL))
		return false;
	open_parenthesis = strchr(line, '(');
	if (open_parenthesis == NULL)
		return false;
	start_digits = open_parenthesis + 1;
	while (*start_digits == ' ')
		start_digits++;
	if (*start_digits < '0' || *start_digits > '9')
		return false;
	errno = 0;
	parsed = strtoull(start_digits, &end_digits, 10);
	if ((errno != 0) || (end_digits == start_digits))
		return false;
	while (*end_digits == ' ')
		end_digits++;
	if (strncmp(end_digits, "Bytes", 5) != 0)
		return false;
	*out_size = (uint64_t)parsed;
	return true;
}

static rufus_platform_status map_diskutil_failure_output(const char* output)
{
	if (output == NULL)
		return RUFUS_PLATFORM_IO_ERROR;
	if ((strstr(output, "not permitted") != NULL) ||
		(strstr(output, "Permission denied") != NULL))
		return RUFUS_PLATFORM_PERMISSION_DENIED;
	if ((strstr(output, "Could not find disk") != NULL) ||
		(strstr(output, "Unable to find disk") != NULL) ||
		(strstr(output, "does not appear to be valid") != NULL))
		return RUFUS_PLATFORM_NOT_FOUND;
	return RUFUS_PLATFORM_IO_ERROR;
}

static rufus_platform_status run_diskutil_capture(const char* const argv[], char* output, size_t output_size)
{
	int output_pipe[2];
	pid_t pid;
	int status = 0;
	char chunk[512];
	bool output_truncated = false;
	size_t output_used = 0;
	ssize_t bytes_read;

	if ((argv == NULL) || (output == NULL) || (output_size == 0))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	output[0] = 0;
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
		dup2(output_pipe[1], STDERR_FILENO);
		close(output_pipe[0]);
		close(output_pipe[1]);
		execv(DISKUTIL_PATH, (char* const*)argv);
		_exit(127);
	}

	close(output_pipe[1]);
	for (;;) {
		size_t copy_bytes;

		bytes_read = read(output_pipe[0], chunk, sizeof(chunk));
		if (bytes_read < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (bytes_read == 0)
			break;
		if (output_used >= (output_size - 1)) {
			output_truncated = true;
			continue;
		}
		copy_bytes = (size_t)bytes_read;
		if (copy_bytes > ((output_size - 1) - output_used)) {
			copy_bytes = (output_size - 1) - output_used;
			output_truncated = true;
		}
		memcpy(&output[output_used], chunk, copy_bytes);
		output_used += copy_bytes;
		output[output_used] = 0;
	}
	close(output_pipe[0]);

	for (;;) {
		int saved_errno;
		if (waitpid(pid, &status, 0) >= 0)
			break;
		saved_errno = errno;
		if (saved_errno != EINTR)
			return RUFUS_PLATFORM_IO_ERROR;
	}
	if (bytes_read < 0)
		return RUFUS_PLATFORM_IO_ERROR;
	if (!WIFEXITED(status))
		return RUFUS_PLATFORM_IO_ERROR;
	if (output_truncated)
		return RUFUS_PLATFORM_IO_ERROR;
	if (WEXITSTATUS(status) == 0)
		return RUFUS_PLATFORM_OK;
	return map_diskutil_failure_output(output);
}

static void enrich_disk_info(const char* device_path, rufus_disk_info* disk)
{
	char output[8192];
	char* line_start;
	rufus_platform_status status;
	const char* const argv[] = {
		"diskutil",
		"info",
		device_path,
		NULL
	};

	if ((disk == NULL) || !is_disk_device_path(device_path))
		return;

	status = run_diskutil_capture(argv, output, sizeof(output));
	if (status != RUFUS_PLATFORM_OK)
		return;

	line_start = output;
	while (*line_start != 0) {
		char* line_end = strchr(line_start, '\n');
		const char* trimmed_line;
		if (line_end != NULL)
			*line_end = 0;
		trimmed_line = skip_leading_spaces(line_start);

		if ((strncmp(trimmed_line, "Disk Size:", 10) == 0) ||
			(strncmp(trimmed_line, "Total Size:", 11) == 0)) {
			uint64_t parsed_size = 0;
			if (parse_size_bytes_from_line(trimmed_line, &parsed_size))
				disk->size_bytes = parsed_size;
		} else if (strncmp(trimmed_line, "Removable Media:", 16) == 0) {
			disk->removable = line_has_removable_value(trimmed_line);
		} else if ((strncmp(trimmed_line, "Read-Only Media:", 16) == 0) ||
			(strncmp(trimmed_line, "Read-Only Volume:", 17) == 0)) {
			if (line_has_yes_value(trimmed_line))
				disk->writable = false;
		}

		if (line_end == NULL)
			break;
		line_start = line_end + 1;
	}
}

static rufus_platform_status run_diskutil(const char* const argv[])
{
	/* Capture output so diskutil error text can be classified into platform statuses. */
	char output[1024];
	return run_diskutil_capture(argv, output, sizeof(output));
}

static rufus_platform_status macos_enumerate(rufus_disk_enumerate_cb callback, void* context)
{
	char output[8192];
	char* line_start;
	rufus_platform_status status;
	const char* const argv[] = {
		"diskutil",
		"list",
		"external",
		"physical",
		NULL
	};

	if (callback == NULL)
		return RUFUS_PLATFORM_INVALID_ARGUMENT;

	status = run_diskutil_capture(argv, output, sizeof(output));
	if (status != RUFUS_PLATFORM_OK)
		return status;

	line_start = output;
	while (*line_start != 0) {
		char* line_end = strchr(line_start, '\n');
		char device_path[256];
		rufus_disk_info disk = { 0 };
		const char* id_start;

		if (line_end != NULL)
			*line_end = 0;

		if (sscanf(line_start, " %255s (external, physical):", device_path) == 1 && is_disk_device_path(device_path)) {
			copy_string(disk.path, sizeof(disk.path), device_path);
			id_start = strrchr(device_path, '/');
			id_start = (id_start == NULL) ? device_path : &id_start[1];
			copy_string(disk.id, sizeof(disk.id), id_start);
			disk.size_bytes = 0;
			disk.removable = false;
			disk.writable = false;
			enrich_disk_info(device_path, &disk);

			if (!callback(&disk, context))
				return RUFUS_PLATFORM_OK;
		}

		if (line_end == NULL)
			break;
		line_start = line_end + 1;
	}

	return RUFUS_PLATFORM_OK;
}

static rufus_platform_status macos_unmount(const char* device_path)
{
	const char* const unmount_argv[] = {
		"diskutil",
		"unmountDisk",
		device_path,
		NULL
	};
	const char* const force_unmount_argv[] = {
		"diskutil",
		"unmountDisk",
		"force",
		device_path,
		NULL
	};
	rufus_platform_status status;

	if (!is_disk_device_path(device_path))
		return RUFUS_PLATFORM_INVALID_ARGUMENT;
	status = run_diskutil(unmount_argv);
	if (status == RUFUS_PLATFORM_OK)
		return status;
	return run_diskutil(force_unmount_argv);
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

	do {
		written = write(raw_handle->fd, buffer, bytes_to_write);
	} while ((written < 0) && (errno == EINTR));
	if (written < 0) {
		*bytes_written = 0;
		if ((errno == EACCES) || (errno == EPERM))
			return RUFUS_PLATFORM_PERMISSION_DENIED;
		if ((errno == ENOENT) || (errno == ENODEV) || (errno == ENXIO))
			return RUFUS_PLATFORM_NOT_FOUND;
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
