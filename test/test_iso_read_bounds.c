/* ISO 9660 file-source regression tests. AI-generated.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../libisofs/fs_image.c"
#include <assert.h>

static unsigned reads;
static uint32_t failed_lba = UINT32_MAX;

static int test_read_block(IsoDataSource *src, uint32_t lba, uint8_t *buf)
{
    unsigned i;
    (void) src;
    reads++;
    for (i = 0; i < BLOCK_SIZE; i++)
        buf[i] = (uint8_t)(17 * lba + i);
    return lba == failed_lba ? (int) ISO_FILE_READ_ERROR : 1;
}

int main(void)
{
    uint8_t record[255], cache[BLOCK_SIZE], out[4096];
    uint32_t lba, in_block, available;
    struct iso_file_section sections[] = {{10, 2048}, {12, 0}, {42, 2060}};
    IsoDataSource source = {.read_block = test_read_block};
    _ImageFsData fsdata = {.src = &source};
    IsoImageFilesystem fs = {.data = &fsdata};
    ImageFileSourceData data = {
        .fs = &fs, .sections = sections, .nsections = 3,
        .opened = 1, .data.content = cache
    };
    IsoFileSource file = {.data = &data};
    unsigned int checks = 0;
    data.info.st_size = 4108;

    /* Exhaustively validate record lengths and identifier sizes. */
    for (unsigned len = 0; len <= 255; len++) {
        for (unsigned id = 0; id <= 255; id++) {
            memset(record, 0, sizeof(record));
            record[0] = len;
            record[32] = id;
            unsigned min_len = 33 + id + !(id & 1);
            assert(dir_record_fits(record, sizeof(record)) ==
                   (id != 0 && len >= min_len && len >= 34));
            assert(!dir_record_fits(record, len == 0 ? 0 : len - 1));
            checks += 2;
        }
    }
    for (unsigned n = 0; n < 34; n++) {
        assert(!dir_record_fits(record + sizeof(record) - n, n));
        checks++;
    }

    /* Multi-extent data: zero-length extent is skipped, and blocks need not
       be adjacent on disc. Test each byte offset, not just sector starts. */
    for (off_t off = 0; off < data.info.st_size; off++) {
        uint32_t rel = off < 2048 ? off : off - 2048;
        uint32_t expected = (off < 2048 ? 10 : 42) + rel / BLOCK_SIZE;
        assert(map_file_offset(3, sections, off, &lba, &in_block,
                               &available) > 0);
        assert(lba == expected && in_block == rel % BLOCK_SIZE);
        assert(available == MIN(BLOCK_SIZE - in_block,
                               (uint64_t)(data.info.st_size - off)));
        checks++;
    }
    assert(map_file_offset(3, sections, 4108, &lba, &in_block,
                           &available) < 0);
    assert(map_file_offset(0, sections, 0, &lba, &in_block, &available) < 0);
    assert(map_file_offset(3, NULL, 0, &lba, &in_block, &available) < 0);
    struct iso_file_section overflow = {UINT32_MAX, 4096};
    assert(map_file_offset(1, &overflow, 2048, &lba, &in_block,
                           &available) < 0);

    /* Read across sectors and non-contiguous extents. */
    assert(ifs_lseek(&file, 2040, 0) == 2040);
    assert(ifs_read(&file, out, sizeof(out)) == 2068);
    for (unsigned i = 0; i < 2068; i++) {
        unsigned rel = i < 8 ? i + 2040 : i - 8;
        unsigned sector = (i < 8 ? 10 : 42) + rel / BLOCK_SIZE;
        assert(out[i] == (uint8_t)(17 * sector + rel % BLOCK_SIZE));
        checks++;
    }
    assert(ifs_read(&file, out, 1) == 0);

    /* Failed unaligned seek can partially overwrite the destination buffer.
       Neither the previous file position nor its cached bytes may change. */
    assert(ifs_lseek(&file, 5, 0) == 5);
    failed_lba = 42;
    assert(ifs_lseek(&file, 2049, 0) == (int) ISO_FILE_READ_ERROR);
    assert(data.data.offset == 5);
    assert(ifs_read(&file, out, 4) == 4);
    for (unsigned i = 0; i < 4; i++)
        assert(out[i] == (uint8_t)(170 + 5 + i));
    failed_lba = UINT32_MAX;
    assert(ifs_lseek(&file, 2049, 0) == 2049);
    assert(ifs_read(&file, out, 1) == 1 && out[0] == (uint8_t)(42 * 17 + 1));

    /* Past EOF is legal, overflowing relative seek is not. Missing extent
       metadata cannot read sector 0 or spin forever. */
    off_t max = (off_t)((UINTMAX_C(1) << (sizeof(off_t) * CHAR_BIT - 1)) - 1);
    assert(ifs_lseek(&file, max, 0) == max);
    assert(ifs_lseek(&file, 1, 1) == (int) ISO_WRONG_ARG_VALUE);
    assert(data.data.offset == max && ifs_read(&file, out, 1) == 0);
    data.info.st_size++;
    data.data.offset = 4108;
    unsigned before = reads;
    assert(ifs_read(&file, out, 1) == (int) ISO_WRONG_ECMA119);
    assert(reads == before);
    printf("%u ISO directory and extent checks passed; seek/read recovery passed\n",
           checks + 4);
    return 0;
}
