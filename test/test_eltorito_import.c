/* Verify El Torito import through the public API. AI-generated.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "libisofs.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    IsoImage *image = NULL;
    IsoDataSource *src = NULL;
    IsoReadOpts *opts = NULL;
    IsoReadImageFeatures *features = NULL;
    ElToritoBootImage **boots = NULL;
    IsoFile **nodes = NULL;
    int count = 0, expected;

    assert(argc == 3);
    expected = atoi(argv[2]);
    assert(iso_init() >= 0);
    assert(iso_image_new("catalog test", &image) > 0);
    assert(iso_data_source_new_from_file(argv[1], &src) > 0);
    assert(iso_read_opts_new(&opts, 0) > 0);
    assert(iso_image_import(image, src, opts, &features) > 0);
    assert(iso_read_image_features_has_eltorito(features) == !!expected);
    assert(iso_image_get_all_boot_imgs(image, &count, &boots, &nodes, 0)
           == !!expected);
    assert(count == expected);
    free(boots);
    free(nodes);
    iso_read_image_features_destroy(features);
    iso_read_opts_free(opts);
    iso_data_source_unref(src);
    iso_image_unref(image);
    iso_finish();
    printf("Public El Torito import: %d boot images passed\n", expected);
    return 0;
}
