// SPDX-License-Identifier: GPL-2.0-only
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <linux/tdx-guest.h>

/* Intel TDX Module 1.5 ABI, REPORTMACSTRUCT.REPORTDATA. */
#define REPORTDATA_OFFSET 128

int main(int argc, char **argv)
{
	struct tdx_report_req report = { 0 };
	FILE *input, *output;
	int fd, next;

	if (argc != 3) {
		fprintf(stderr, "Usage: %s NONCE_FILE REPORT_FILE\n", argv[0]);
		return EXIT_FAILURE;
	}

	input = fopen(argv[1], "rb");
	if (!input) {
		perror(argv[1]);
		return EXIT_FAILURE;
	}
	if (fread(report.reportdata, 1, sizeof(report.reportdata), input) !=
	    sizeof(report.reportdata)) {
		fprintf(stderr, "Expected a 64-byte challenge\n");
		fclose(input);
		return EXIT_FAILURE;
	}
	next = fgetc(input);
	if (next != EOF || ferror(input)) {
		fprintf(stderr, "Expected exactly 64 bytes\n");
		fclose(input);
		return EXIT_FAILURE;
	}
	fclose(input);

	fd = open("/dev/tdx_guest", O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		perror("/dev/tdx_guest");
		return EXIT_FAILURE;
	}
	if (ioctl(fd, _IO('T', 0), &report) != -1 || errno != ENOTTY) {
		fprintf(stderr, "Unknown ioctl did not return ENOTTY\n");
		return EXIT_FAILURE;
	}
	if (ioctl(fd, TDX_CMD_GET_REPORT0, NULL) != -1 || errno != EFAULT) {
		fprintf(stderr, "Invalid report pointer did not return EFAULT\n");
		return EXIT_FAILURE;
	}
	if (ioctl(fd, TDX_CMD_GET_REPORT0, &report)) {
		perror("TDX_CMD_GET_REPORT0");
		return EXIT_FAILURE;
	}
	close(fd);

	if (memcmp(report.tdreport + REPORTDATA_OFFSET, report.reportdata,
		   sizeof(report.reportdata))) {
		fprintf(stderr, "TDREPORT REPORTDATA differs from challenge\n");
		return EXIT_FAILURE;
	}
	output = fopen(argv[2], "wb");
	if (!output) {
		perror(argv[2]);
		return EXIT_FAILURE;
	}
	if (fwrite(report.tdreport, 1, sizeof(report.tdreport), output) !=
	    sizeof(report.tdreport)) {
		perror("Write TDREPORT");
		fclose(output);
		return EXIT_FAILURE;
	}
	if (fclose(output)) {
		perror("Close TDREPORT");
		return EXIT_FAILURE;
	}
	puts("PASS: TDREPORT0 challenge binding, ENOTTY, EFAULT");
	return EXIT_SUCCESS;
}
