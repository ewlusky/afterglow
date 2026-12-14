/* A USB stick's image for the simulator's tests (build.sh host): fm1-base's FatFs, with f_mkfs, on a file.
 *   mkstick IMAGE MB fat|fat32|exfat [PATH=FILE ...]   the volume made (fat: FAT12/16 as the size gives; fat32 needs
 *                                                      33 MB or more), then each FILE copied in as PATH (its folders made)
 *   mkstick IMAGE ls PATH                        a folder's names and sizes (a check that the image reads back)
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fatfs/ff.h"
#include "fatfs/diskio.h"

static FILE *img;
static uint32_t nsec;

DSTATUS disk_initialize(BYTE pdrv) { return pdrv || !img ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE pdrv) { return pdrv || !img ? STA_NOINIT : 0; }
DRESULT disk_read(BYTE pdrv, BYTE *buf, LBA_t sector, UINT n)
{
    if (pdrv || sector + n > nsec || fseek(img, (long)sector * 512L, SEEK_SET) || fread(buf, 512, n, img) != n)
        return RES_ERROR;
    return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buf, LBA_t sector, UINT n)
{
    if (pdrv || sector + n > nsec || fseek(img, (long)sector * 512L, SEEK_SET) || fwrite(buf, 512, n, img) != n)
        return RES_ERROR;
    return RES_OK;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buf)
{
    if (pdrv)
        return RES_PARERR;
    switch (cmd) {
    case CTRL_SYNC: return fflush(img) ? RES_ERROR : RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buf = nsec; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buf = 512; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buf = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

static int fail(const char *what, int rc)
{
    fprintf(stderr, "mkstick: %s (FatFs %d)\n", what, rc);
    return 1;
}

static int put(const char *path, const char *from)   /* FILE in as PATH, the folders on the way made */
{
    static uint8_t b[65536];
    char dir[256];
    FILE *in = fopen(from, "rb");
    FIL f;
    UINT w;
    size_t n;
    int rc;
    const char *s;
    if (!in)
        return fail(from, -1);
    for (s = strchr(path, '/'); s; s = strchr(s + 1, '/')) {
        memcpy(dir, path, (size_t)(s - path));
        dir[s - path] = 0;
        rc = f_mkdir(dir);
        if (rc != FR_OK && rc != FR_EXIST)
            return fail(dir, rc);
    }
    if ((rc = f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS)) != FR_OK)
        return fail(path, rc);
    while ((n = fread(b, 1, sizeof b, in)) > 0)
        if ((rc = f_write(&f, b, (UINT)n, &w)) != FR_OK || w != n)
            return fail(path, rc);
    fclose(in);
    return (rc = f_close(&f)) != FR_OK ? fail(path, rc) : 0;
}

int main(int argc, char **argv)
{
    static FATFS fs;
    static uint8_t work[FF_MAX_SS * 64];
    int rc, i;
    if (argc >= 4 && !strcmp(argv[2], "ls")) {
        DIR d;
        static FILINFO fi;
        if (!(img = fopen(argv[1], "r+b")))
            return fail(argv[1], -1);
        fseek(img, 0, SEEK_END);
        nsec = (uint32_t)(ftell(img) / 512);
        if ((rc = f_mount(&fs, "", 1)) != FR_OK || (rc = f_opendir(&d, argv[3])) != FR_OK)
            return fail("ls", rc);
        printf("%s: %s\n", argv[1], fs.fs_type == FS_EXFAT ? "exFAT" : fs.fs_type == FS_FAT32 ? "FAT32" :
               fs.fs_type == FS_FAT16 ? "FAT16" : "FAT12");
        while (f_readdir(&d, &fi) == FR_OK && fi.fname[0])
            printf("  %s %lu\n", fi.fname, (unsigned long)fi.fsize);
        return 0;
    }
    if (argc < 4 || atoi(argv[2]) < 2 || (strcmp(argv[3], "fat") && strcmp(argv[3], "fat32") && strcmp(argv[3], "exfat"))) {
        fprintf(stderr, "usage: mkstick IMAGE MB fat|fat32|exfat [PATH=FILE ...] | mkstick IMAGE ls PATH\n");
        return 2;
    }
    if (!(img = fopen(argv[1], "w+b")))
        return fail(argv[1], -1);
    nsec = (uint32_t)atoi(argv[2]) * 2048u;
    if (fseek(img, (long)nsec * 512L - 1L, SEEK_SET) || fputc(0, img) == EOF)
        return fail("the image's size", -1);
    {
        MKFS_PARM opt = {(BYTE)(!strcmp(argv[3], "exfat") ? FM_EXFAT : !strcmp(argv[3], "fat32") ? FM_FAT32 : FM_FAT), 0, 0, 0, 0};
        if ((rc = f_mkfs("", &opt, work, sizeof work)) != FR_OK)
            return fail("f_mkfs", rc);
    }
    if ((rc = f_mount(&fs, "", 1)) != FR_OK)
        return fail("f_mount", rc);
    for (i = 4; i < argc; i++) {
        char path[256];
        const char *eq = strchr(argv[i], '=');
        if (!eq || (size_t)(eq - argv[i]) >= sizeof path)
            return fail(argv[i], -1);
        memcpy(path, argv[i], (size_t)(eq - argv[i]));
        path[eq - argv[i]] = 0;
        if (put(path, eq + 1))
            return 1;
    }
    f_mount(0, "", 0);
    return fclose(img) ? fail("close", -1) : 0;
}

#include "fatfs/ff.c"
#include "fatfs/ffunicode.c"
