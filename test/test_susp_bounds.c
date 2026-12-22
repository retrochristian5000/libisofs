/* Regression tests for the SUSP/Rock Ridge reader. AI-generated tests.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "libisofs.h"
#include "ecma119.h"
#include "rockridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static unsigned char disc[4][BLOCK_SIZE];
static unsigned reads, checks;
static int fail_realloc;

void *__real_realloc(void *, size_t);
void *__wrap_realloc(void *ptr, size_t size)
{
    if (fail_realloc)
        return NULL;
    return __real_realloc(ptr, size);
}

int iso_msg_submit(int imgid, int errcode, int causedby, const char *fmt, ...)
{
    (void)imgid; (void)errcode; (void)causedby; (void)fmt;
    return 1;
}

static int read_block(IsoDataSource *src, uint32_t lba, uint8_t *buf)
{
    (void)src;
    assert(lba < 4 && buf != NULL);
    reads++;
    memcpy(buf, disc[lba], BLOCK_SIZE);
    return 1;
}

static IsoDataSource source = { .read_block = read_block };

static void init_record(unsigned char *rec, unsigned size)
{
    memset(rec, 0, 255);
    rec[0] = 34 + size;
    rec[32] = 1;
    reads = 0;
}

static void header(unsigned char *p, const char *sig, unsigned len)
{
    p[0] = sig[0]; p[1] = sig[1]; p[2] = len; p[3] = 1;
}

static void both32(unsigned char *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; i++) {
        p[i] = v >> (8 * i);
        p[7 - i] = p[i];
    }
}

static void ce(unsigned char *p, uint32_t block, uint32_t off, uint32_t len)
{
    header(p, "CE", 28);
    both32(p + 4, block);
    both32(p + 12, off);
    both32(p + 20, len);
}

static SuspIterator *iterator(unsigned char *rec, unsigned skip)
{
    SuspIterator *it = susp_iter_new(&source, (void *)rec, 4, skip, 0);
    assert(it != NULL);
    return it;
}

static void expect(SuspIterator *it, int flag, int status, const char *sig)
{
    struct susp_sys_user_entry *entry = NULL;
    assert(susp_iter_next(it, &entry, flag) == status);
    if (sig)
        assert(entry != NULL && memcmp(entry->sig, sig, 2) == 0);
    checks++;
}

int main(void)
{
    unsigned char rec[255], buf[255];
    SuspIterator *it;

    /* Exact record/entry boundaries and skips, including malformed lengths. */
    for (unsigned avail = 4; avail <= 221; avail++) {
        init_record(rec, avail);
        for (unsigned len = 0; len <= 255; len++) {
            header(rec + 34, "NM", len);
            it = iterator(rec, 0);
            int valid = len >= 4 && len <= avail;
            expect(it, 0, valid ? 1 : (int)ISO_WRONG_RR,
                   valid ? "NM" : NULL);
            susp_iter_free(it);
        }
    }
    for (unsigned avail = 0; avail < 7; avail++) {
        init_record(rec, avail);
        it = iterator(rec, 0);
        expect(it, 1, 0, NULL);
        susp_iter_free(it);
    }
    init_record(rec, 7);
    header(rec + 34, "SP", 7);
    it = iterator(rec, 1);
    expect(it, 1, 0, NULL);
    susp_iter_free(it);
    it = iterator(rec, 255);
    expect(it, 0, 0, NULL);
    susp_iter_free(it);
    it = iterator(rec, 0);
    expect(it, 1, 1, "SP");
    expect(it, 0, 0, NULL);
    susp_iter_free(it);

    /* CE shorter than its required 28 bytes must not read disk data. */
    for (unsigned len = 4; len < 28; len++) {
        init_record(rec, 28);
        ce(rec + 34, 1, 0, 4);
        rec[36] = len;
        it = iterator(rec, 0);
        expect(it, 0, (int)ISO_WRONG_RR, NULL);
        assert(reads == 0);
        susp_iter_free(it);
    }

    init_record(rec, 28);
    ce(rec + 34, 1, 2046, 7);
    memcpy(disc[1] + 2046, "NM", 2);
    disc[2][0] = 7; disc[2][1] = 1;
    memcpy(disc[2] + 2, "\0ab", 3);
    it = iterator(rec, 0);
    expect(it, 0, 1, "NM");
    expect(it, 0, 0, NULL);
    assert(reads == 2);
    susp_iter_free(it);

    /* A continuation may terminate immediately, or have under four bytes. */
    for (unsigned len = 1; len < 5; len++) {
        init_record(rec, 28);
        ce(rec + 34, 1, 0, len);
        header(disc[1], "ST", 4);
        it = iterator(rec, 0);
        expect(it, 0, 0, NULL);
        assert(reads == 1);
        susp_iter_free(it);
    }

    init_record(rec, 28);
    ce(rec + 34, 3, 2047, 4);
    it = iterator(rec, 0);
    expect(it, 0, (int)ISO_SUSP_WRONG_CE_SIZE, NULL);
    assert(reads == 0);
    susp_iter_free(it);

    init_record(rec, 28);
    ce(rec + 34, 1, 0, 0xffffffffU);
    it = iterator(rec, 0);
    expect(it, 0, (int)ISO_SUSP_WRONG_CE_SIZE, NULL);
    assert(reads == 0);
    susp_iter_free(it);

    init_record(rec, 28);
    ce(rec + 34, 1, 0, 4);
    it = iterator(rec, 0);
    fail_realloc = 1;
    expect(it, 0, (int)ISO_OUT_OF_MEM, NULL);
    fail_realloc = 0;
    assert(reads == 0);
    susp_iter_free(it);

    /* ER and CL data are read by the filesystem importer, not helpers. */
    for (unsigned len = 4; len < 12; len++) {
        init_record(rec, len);
        header(rec + 34, "CL", len);
        it = iterator(rec, 0);
        expect(it, 0, (int)ISO_WRONG_RR, NULL);
        susp_iter_free(it);
    }
    init_record(rec, 12);
    header(rec + 34, "CL", 12);
    it = iterator(rec, 0);
    expect(it, 0, 1, "CL");
    susp_iter_free(it);
    for (unsigned len = 4; len <= 18; len++) {
        init_record(rec, len);
        header(rec + 34, "ER", len);
        rec[38] = 10;
        memcpy(rec + 42, "IEEE_P1282", 10);
        it = iterator(rec, 0);
        expect(it, 0, len == 18 ? 1 : (int)ISO_WRONG_RR,
               len == 18 ? "ER" : NULL);
        susp_iter_free(it);
    }

    /* Ordinary continued names and symlinks remain intact under OOM. */
    memset(buf, 0, sizeof(buf));
    header(buf, "NM", 6);
    buf[4] = 1; buf[5] = 'a';
    char *name = NULL;
    int cont = 0;
    assert(read_rr_NM((void *)buf, &name, &cont) == 1 && cont == 1);
    buf[4] = 0; buf[5] = 'b';
    fail_realloc = 1;
    assert(read_rr_NM((void *)buf, &name, &cont) == (int)ISO_OUT_OF_MEM);
    assert(strcmp(name, "a") == 0 && cont == 1);
    fail_realloc = 0;
    assert(read_rr_NM((void *)buf, &name, &cont) == 1);
    assert(strcmp(name, "ab") == 0 && !cont);
    checks += 3;
    free(name);

    header(buf, "SL", 8);
    buf[4] = 1; buf[5] = 0; buf[6] = 1; buf[7] = 'a';
    char *dest = NULL;
    cont = 0;
    int first = 1;
    assert(read_rr_SL((void *)buf, &dest, &cont, &first) == 1);
    buf[4] = 0; buf[7] = 'b';
    fail_realloc = 1;
    assert(read_rr_SL((void *)buf, &dest, &cont, &first) == (int)ISO_OUT_OF_MEM);
    assert(strcmp(dest, "a") == 0 && cont == 1);
    fail_realloc = 0;
    assert(read_rr_SL((void *)buf, &dest, &cont, &first) == 1);
    assert(strcmp(dest, "a/b") == 0 && !cont);
    checks += 3;
    free(dest);

    for (unsigned len = 4; len <= 8; len++) {
        header(buf, "SL", len);
        buf[4] = 0; buf[5] = 0; buf[6] = 5;
        dest = NULL; cont = 0; first = 1;
        int rc = read_rr_SL((void *)buf, &dest, &cont, &first);
        assert(rc == (len == 5 ? 1 : (int)ISO_WRONG_RR));
        assert(dest == NULL);
        checks++;
    }
    header(buf, "TF", 4);
    struct stat st;
    assert(read_rr_TF((void *)buf, &st) == (int)ISO_WRONG_RR);
    checks++;
    puts("SUSP and Rock Ridge bounds, valid continuations, and OOM checks passed");
    printf("%u focused assertions passed\n", checks);
    return 0;
}
