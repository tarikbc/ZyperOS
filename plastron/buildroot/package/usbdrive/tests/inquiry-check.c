/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the drive tells a computer it is (src/inquiry.h), as the kernel
 * answers INQUIRY with it: f_mass_storage's fsg_store_inquiry_string keeps
 * the string padded to 28 characters ("%-28s"), and do_inquiry sends its
 * first 8 as the vendor, the next 16 as the product, the last 4 as the
 * revision. The vendor must be ZyperOS, which ZyperOS Installer knows a
 * Flash Drive by, and the product whole: a longer string runs into the
 * revision and the computer shows it cut. Both drives: the games partition
 * (lun.0) and the second card's (lun.1), each with a product of its own. */
#include <stdio.h>
#include <string.h>

#include "../src/inquiry.h"

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* A field of the answer, its padding off, as a computer shows it */
static void field(const char *answer, int at, int len, char *out)
{
	memcpy(out, answer + at, (size_t)len);
	out[len] = 0;
	for (int i = len - 1; i >= 0 && out[i] == ' '; i--) out[i] = 0;
}

/* One LUN's inquiry, split as the kernel answers it: the vendor ZyperOS
 * Installer knows, and `want` as the product, whole */
static void drive(const char *what, const char *inquiry, const char *want, char *product)
{
	/* INQUIRY_STRING_LEN, 8 + 16 + 4 + 1 */
	char kept[29], vendor[9], revision[5];

	/* As fsg_store_inquiry_string takes what usbdrive writes */
	snprintf(kept, sizeof kept, "%-28s", inquiry);
	field(kept, 0, 8, vendor);
	field(kept, 8, 16, product);
	field(kept, 24, 4, revision);
	CHECK(strlen(inquiry) <= 24, "%s: \"%s\" is %zu characters: past 24 it runs into the revision", what, inquiry,
	      strlen(inquiry));
	CHECK(!strcmp(vendor, INQUIRY_VENDOR),
	      "%s: the vendor is \"%s\", not \"%s\" (ZyperOS Installer's FLASH_DRIVE_VENDOR)", what, vendor,
	      INQUIRY_VENDOR);
	CHECK(!strcmp(product, want), "%s: the product is \"%s\", not \"%s\"", what, product, want);
	CHECK(!revision[0], "%s: the revision is \"%s\": the product was cut", what, revision);
	if (!fails)
		printf("usbdrive inquiry, %s: vendor \"%s\", product \"%s\", as a computer reads them\n", what, vendor,
		       product);
}

int main(void)
{
	char first[17], second[17];

	CHECK(!strcmp(INQUIRY_VENDOR, "ZyperOS"), "the vendor ZyperOS Installer knows is ZyperOS, not \"%s\"",
	      INQUIRY_VENDOR);
	drive("lun.0", INQUIRY, INQUIRY_PRODUCT, first);
	drive("lun.1", INQUIRY_SECOND, INQUIRY_SECOND_PRODUCT, second);
	CHECK(strcmp(first, second), "both drives are \"%s\": the computer cannot tell them apart", first);
	return fails ? 1 : 0;
}
