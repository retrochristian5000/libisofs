/* El Torito catalog reader/writer regression. AI-generated.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../libisofs/fs_image.c"
#include "../libisofs/eltorito.c"
#include <assert.h>

static unsigned char disk[10 * BLOCK_SIZE];
static unsigned read_count, warnings;
static uint32_t first_lba = 20;

int iso_msg_submit(int id, int code, int causedby, const char *fmt, ...)
{
    (void) id; (void) causedby; (void) fmt;
    if (code == (int) ISO_EL_TORITO_WARN)
        warnings++;
    return 1;
}

static int read_test_block(IsoDataSource *src, uint32_t lba, uint8_t *buf)
{
    (void) src;
    assert(lba >= first_lba && lba - first_lba < 10);
    memcpy(buf, disk + (lba - first_lba) * BLOCK_SIZE, BLOCK_SIZE);
    read_count++;
    return 1;
}

static IsoDataSource source = {.read_block = read_test_block};
static _ImageFsData image = {.src = &source, .nblocks = 30};

static void init_catalog(void)
{
    uint8_t id[24] = {0};
    memset(disk, 0, sizeof(disk));
    write_validation_entry(disk, 0xef, id);
    disk[32] = 0x88;
    iso_lsb(disk + 38, 4, 2);
    iso_lsb(disk + 40, 21, 4);
    read_count = warnings = 0;
}

static void set_header(unsigned int offset, int final, unsigned count)
{
    disk[offset] = final ? 0x91 : 0x90;
    disk[offset + 1] = 0;
    iso_lsb(disk + offset + 2, count, 2);
}

static void set_entry(unsigned int offset, uint8_t media, uint32_t lba)
{
    disk[offset] = 0x88;
    disk[offset + 1] = media;
    iso_lsb(disk + offset + 6, 65535, 2);
    iso_lsb(disk + offset + 8, lba, 4);
}

static void expect_bad(int status)
{
    assert(read_el_torito_boot_catalog(&image, first_lba) == status);
    assert(!image.eltorito && image.num_bootimgs == 0 &&
           image.catsize == 0 && image.catcontent == NULL);
}

int main(void)
{
    unsigned checks = 0;
    init_catalog();
    assert(read_el_torito_boot_catalog(&image, first_lba) > 0);
    assert(read_count == 1 && image.num_bootimgs == 1 &&
           image.catsize == 64 && image.platform_ids[0] == 0xef);
    assert(image.load_sizes[0] == 4);
    /* Any single bit change in the 32-byte validation entry is detected. */
    for (unsigned byte = 0; byte < 32; byte++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            init_catalog();
            disk[byte] ^= 1u << bit;
            expect_bad((int) ISO_WRONG_EL_TORITO);
            assert(read_count == 1);
            checks++;
        }
    }
    /* Every reserved boot indicator is rejected, not treated as bootable. */
    for (unsigned value = 0; value < 256; value++) {
        init_catalog();
        disk[32] = value;
        if (value == 0 || value == 0x88) {
            assert(read_el_torito_boot_catalog(&image, first_lba) > 0);
            assert(image.boot_flags[0] == (value == 0x88));
        } else
            expect_bad((int) ISO_WRONG_EL_TORITO);
        checks++;
    }
    /* Max 32 images with 31 section headers ends exactly at byte 2048. */
    init_catalog();
    for (unsigned i = 0; i < 31; i++) {
        set_header(64 + i * 64, i == 30, 1);
        set_entry(96 + i * 64, 0xc2, 21 + i);
    }
    assert(read_el_torito_boot_catalog(&image, first_lba) > 0);
    assert(image.num_bootimgs == 32 && image.catsize == BLOCK_SIZE &&
           read_count == 1 && image.media_types[31] == 0xc2 &&
           image.load_sizes[31] == 65535);
    assert(!memcmp(image.catcontent, disk, BLOCK_SIZE));

    /* A 16-bit section count must not be clipped to its low byte. */
    init_catalog();
    set_header(64, 1, 257);
    for (unsigned i = 0; i < 257; i++)
        set_entry(96 + i * 32, 0, 21 + i);
    assert(read_el_torito_boot_catalog(&image, first_lba) > 0);
    assert(image.num_bootimgs == 32 && image.catsize == 96 + 257 * 32 &&
           read_count == 5 && warnings == 1);
    assert(!memcmp(image.catcontent, disk, image.catsize));
    checks += 2;

    /* No read outside the known volume or the catalog's bounded scan. */
    image.nblocks = 21;
    expect_bad((int) ISO_WRONG_EL_TORITO);
    image.nblocks = 30;
    init_catalog();
    set_header(64, 1, 65535);
    expect_bad((int) ISO_WRONG_EL_TORITO);
    init_catalog();
    set_header(64, 0, 1);
    set_entry(96, 0, 21);
    expect_bad((int) ISO_WRONG_EL_TORITO);
    init_catalog();
    set_header(64, 1, 0);
    expect_bad((int) ISO_WRONG_EL_TORITO);
    init_catalog();
    set_header(64, 1, 1);
    set_entry(96, 0x20, 21);
    expect_bad((int) ISO_UNSUPPORTED_EL_TORITO);
    init_catalog();
    set_header(64, 1, 1);
    disk[96] = 0x44;
    expect_bad((int) ISO_WRONG_EL_TORITO);
    init_catalog();
    assert(read_el_torito_boot_catalog(&image, 0) == (int) ISO_WRONG_EL_TORITO);
    assert(read_count == 0);
    checks += 7;

    /* Generate a real catalog via the writer's stream, using 32 images with
       distinct section identities. Confirm short reads advance and end. */
    IsoWriteOpts opts = {0};
    struct el_torito_boot_catalog cat = {.num_bootimages = 32};
    ElToritoBootImage boots[32] = {0};
    struct iso_file_section section = {21, 4096};
    IsoFileSrc file = {.sections = &section, .nsections = 1};
    IsoFileSrc *files[32];
    int appended[32];
    uint32_t intervals[32] = {0};
    Ecma119Image target = {
        .opts = &opts, .catalog = &cat, .bootsrc = files,
        .boot_appended_idx = appended, .boot_intvl_start = intervals,
        .boot_intvl_size = intervals
    };
    struct catalog_stream state = {.target = &target, .offset = -1};
    IsoStream stream = {.data = &state};
    for (unsigned i = 0; i < 32; i++) {
        cat.bootimages[i] = &boots[i];
        boots[i].bootable = 1;
        boots[i].type = 0;
        boots[i].media_flags = 0xc0;
        boots[i].platform_id = i == 0 ? 0xef : 0;
        boots[i].id_string[0] = i;
        boots[i].selection_crit[0] = 1;
        boots[i].load_size = 8;
        files[i] = &file;
        appended[i] = -1;
    }
    assert(catalog_open(&stream) > 0);
    for (unsigned pos = 0; pos < BLOCK_SIZE; ) {
        unsigned size = MIN(17, BLOCK_SIZE - pos);
        assert(catalog_read(&stream, disk + pos, 17) == size);
        pos += size;
    }
    assert(catalog_read(&stream, disk, 1) == 0);
    assert(!memcmp(disk, state.buffer, BLOCK_SIZE));
    assert(disk[33] == 0 && disk[44] == 0); /* reserved default fields */
    read_count = 0;
    assert(read_el_torito_boot_catalog(&image, first_lba) > 0);
    assert(image.num_bootimgs == 32 && image.catsize == BLOCK_SIZE &&
           image.media_types[1] == 0xc0 && image.selection_crits[1][0] == 1 &&
           read_count == 1);
    assert(catalog_close(&stream) > 0);
    free(image.catcontent);
    printf("%u El Torito catalog checks passed; 32-image stream round-trip passed\n",
           checks);
    return 0;
}
