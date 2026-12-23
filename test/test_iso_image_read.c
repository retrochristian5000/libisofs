/* Public file-source API regression on real ISO images. AI-generated.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "libisofs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    IsoDataSource *src = NULL;
    IsoReadOpts *opts = NULL;
    IsoImageFilesystem *fs = NULL;
    IsoFileSource *root = NULL, *file = NULL;
    unsigned char bytes[5000];
    int i, ret, bad;

    assert(argc == 3);
    bad = strcmp(argv[2], "bad") == 0;
    assert(iso_init() >= 0);
    assert(iso_data_source_new_from_file(argv[1], &src) > 0);
    assert(iso_read_opts_new(&opts, 0) > 0);
    ret = iso_image_filesystem_new(src, opts, 0x1fffff, &fs);
    if (bad && ret < 0)
        goto done;
    assert(ret > 0);
    ret = fs->get_root(fs, &root);
    if (bad && ret < 0)
        goto done;
    assert(ret > 0);
    ret = iso_file_source_open(root);
    if (bad) {
        assert(ret == (int) ISO_WRONG_ECMA119);
        /* Failed directory opens must release and reset cached children. */
        assert(iso_file_source_open(root) == (int) ISO_WRONG_ECMA119);
        goto done;
    }
    assert(ret > 0);
    assert(iso_file_source_close(root) > 0);
    assert(fs->get_by_path(fs, "/payload.bin", &file) > 0);
    assert(iso_file_source_open(file) > 0);
    assert(iso_file_source_lseek(file, 1777, 0) == 1777);
    assert(iso_file_source_read(file, bytes, sizeof(bytes)) == sizeof(bytes));
    for (i = 0; i < sizeof(bytes); i++)
        assert(bytes[i] == (unsigned char)((1777 + i) * 13 + 7));
    assert(iso_file_source_lseek(file, 8180, 0) == 8180);
    assert(iso_file_source_read(file, bytes, sizeof(bytes)) == 12);
    assert(iso_file_source_read(file, bytes, sizeof(bytes)) == 0);
    assert(iso_file_source_close(file) > 0);
done:
    if (file) iso_file_source_unref(file);
    if (root) iso_file_source_unref(root);
    if (fs) iso_filesystem_unref(fs);
    iso_read_opts_free(opts);
    iso_data_source_unref(src);
    iso_finish();
    printf("Public ISO reader %s fixture passed\n", argv[2]);
    return 0;
}
