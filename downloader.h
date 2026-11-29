#ifndef DOWNLOADER_H
#define DOWNLOADER_H

#include <stdint.h>

typedef enum {
    DL_STATUS_IDLE = 0,
    DL_STATUS_CONNECTING,
    DL_STATUS_DOWNLOADING,
    DL_STATUS_DONE,
    DL_STATUS_CANCELLED,
    DL_STATUS_ERROR
} DownloadStatus;

typedef int (*DownloadProgressCallback)(uint64_t downloaded, uint64_t total, void *userdata);

int Net_InitWii(char *ip_out, int ip_out_len);
int Storage_CheckFreeSpace(const char *dir_path, uint64_t required_bytes, int is_fat32);
int Http_DownloadToFile(const char *url, const char *dest_dir, const char *final_filename,
                        uint64_t expected_size, DownloadProgressCallback cb, void *userdata,
                        char *err_msg, int err_msg_len);

#endif
