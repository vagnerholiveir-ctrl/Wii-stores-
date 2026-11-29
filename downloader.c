#include "downloader.h"
#include <gccore.h>
#include <network.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <errno.h>

#define FAT32_MAX_FILE_SIZE 4294967295ULL
#define HTTP_BUF_SIZE 8192

int Net_InitWii(char *ip_out, int ip_out_len) {
    char localip[16] = {0};
    char gateway[16] = {0};
    char netmask[16] = {0};

    s32 ret = if_config(localip, netmask, gateway, TRUE, 10);
    if (ret < 0) {
        if (ip_out && ip_out_len > 0) strncpy(ip_out, "Offline", ip_out_len - 1);
        return -1;
    }
    if (ip_out && ip_out_len > 0) {
        strncpy(ip_out, localip, ip_out_len - 1);
        ip_out[ip_out_len - 1] = '\0';
    }
    return 0;
}

static void ensure_dir_recursive(const char *dir) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    size_t len = strlen(tmp);
    while (len > 0 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) {
        tmp[--len] = '\0';
    }

    char *colon = strstr(tmp, ":/");
    char *start = colon ? (colon + 2) : (tmp[0] == '/' ? tmp + 1 : tmp);

    for (char *p = start; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (tmp[0] != '\0') mkdir(tmp, 0777);
            *p = '/';
        }
    }
    if (tmp[0] != '\0') mkdir(tmp, 0777);
}

int Storage_CheckFreeSpace(const char *dir_path, uint64_t required_bytes, int is_fat32) {
    if (is_fat32 && required_bytes >= FAT32_MAX_FILE_SIZE) {
        return -2;
    }
    ensure_dir_recursive(dir_path);

    struct statvfs st;
    if (statvfs(dir_path, &st) != 0) {
        return -1;
    }
    uint64_t free_bytes = (uint64_t)st.f_bavail * (uint64_t)st.f_frsize;
    if (required_bytes > 0 && free_bytes < required_bytes) {
        return -3;
    }
    return 0;
}

static int parse_http_url(const char *url, char *host, size_t host_len, int *port, char *path, size_t path_len) {
    if (strncmp(url, "http://", 7) != 0) return -1;
    const char *p = url + 7;
    const char *slash = strchr(p, '/');
    const char *colon = strchr(p, ':');

    *port = 80;
    if (colon && (!slash || colon < slash)) {
        size_t hlen = (size_t)(colon - p);
        if (hlen == 0 || hlen >= host_len) return -2;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        *port = atoi(colon + 1);
    } else {
        size_t hlen = slash ? (size_t)(slash - p) : strlen(p);
        if (hlen == 0 || hlen >= host_len) return -2;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
    }

    if (slash) {
        strncpy(path, slash, path_len - 1);
        path[path_len - 1] = '\0';
    } else {
        strcpy(path, "/");
    }
    return 0;
}

static char *strcasestr_local(const char *haystack, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0) return (char *)haystack;
    for (; *haystack; haystack++) {
        size_t i = 0;
        while (i < nlen && haystack[i]) {
            char a = haystack[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = (char)(b + ('a' - 'A'));
            if (a != b) break;
            i++;
        }
        if (i == nlen) return (char *)haystack;
    }
    return NULL;
}

int Http_DownloadToFile(const char *url, const char *dest_dir, const char *final_filename,
                        uint64_t expected_size, DownloadProgressCallback cb, void *userdata,
                        char *err_msg, int err_msg_len) {
    char current_url[512];
    strncpy(current_url, url, sizeof(current_url) - 1);
    current_url[sizeof(current_url) - 1] = '\0';

    int redirects = 0;
    while (redirects < 4) {
        char host[128];
        char path[384];
        int port = 80;

        if (parse_http_url(current_url, host, sizeof(host), &port, path, sizeof(path)) != 0) {
            snprintf(err_msg, err_msg_len, "URL invalida ou HTTPS nao suportado");
            return -1;
        }

        struct hostent *he = net_gethostbyname(host);
        if (!he || !he->h_addr_list[0]) {
            snprintf(err_msg, err_msg_len, "Falha DNS para %s", host);
            return -2;
        }

        s32 sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
        if (sock < 0) {
            snprintf(err_msg, err_msg_len, "Erro ao abrir socket");
            return -3;
        }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons((uint16_t)port);
        memcpy(&addr.sin_addr, he->h_addr_list[0], (size_t)he->h_length);

        if (net_connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Falha ao conectar em %s", host);
            return -4;
        }

        char req[768];
        int req_len = snprintf(req, sizeof(req),
            "GET %s HTTP/1.0\r\n"
            "Host: %s\r\n"
            "User-Agent: Wii-Stores/1.0\r\n"
            "Connection: close\r\n\r\n",
            path, host);

        if (net_send(sock, req, req_len, 0) < 0) {
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Erro ao enviar requisicao HTTP");
            return -5;
        }

        char header_buf[2048];
        int header_len = 0;
        char *body_start = NULL;
        char leftover[2048];
        int leftover_len = 0;

        while (header_len < (int)sizeof(header_buf) - 1) {
            s32 r = net_recv(sock, header_buf + header_len, (int)sizeof(header_buf) - 1 - header_len, 0);
            if (r <= 0) break;
            header_len += r;
            header_buf[header_len] = '\0';
            body_start = strstr(header_buf, "\r\n\r\n");
            if (body_start) {
                char *data_ptr = body_start + 4;
                leftover_len = header_len - (int)(data_ptr - header_buf);
                if (leftover_len > 0 && leftover_len < (int)sizeof(leftover)) {
                    memcpy(leftover, data_ptr, (size_t)leftover_len);
                } else {
                    leftover_len = 0;
                }
                *body_start = '\0';
                break;
            }
        }

        if (!body_start) {
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Resposta HTTP incompleta");
            return -6;
        }

        int status_code = 0;
        sscanf(header_buf, "HTTP/%*d.%*d %d", &status_code);

        if (status_code == 301 || status_code == 302 || status_code == 307 || status_code == 308) {
            char *loc = strcasestr_local(header_buf, "Location:");
            net_close(sock);
            if (!loc) {
                snprintf(err_msg, err_msg_len, "Redirecionamento sem Location");
                return -7;
            }
            loc += 9;
            while (*loc == ' ' || *loc == '\t') loc++;
            char *eol = strpbrk(loc, "\r\n");
            if (eol) *eol = '\0';
            strncpy(current_url, loc, sizeof(current_url) - 1);
            current_url[sizeof(current_url) - 1] = '\0';
            redirects++;
            continue;
        }

        if (status_code != 200) {
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Erro HTTP %d", status_code);
            return -8;
        }

        uint64_t content_length = expected_size;
        char *cl = strcasestr_local(header_buf, "Content-Length:");
        if (cl) {
            content_length = strtoull(cl + 15, NULL, 10);
        }

        ensure_dir_recursive(dest_dir);

        char tmp_path[384];
        char final_path[384];
        snprintf(tmp_path, sizeof(tmp_path), "%s/%s.tmp", dest_dir, final_filename);
        snprintf(final_path, sizeof(final_path), "%s/%s", dest_dir, final_filename);

        FILE *out = fopen(tmp_path, "wb");
        if (!out) {
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Erro ao criar arquivo .tmp");
            return -9;
        }

        uint64_t total_written = 0;
        uint8_t *io_buf = (uint8_t *)malloc(HTTP_BUF_SIZE);
        if (!io_buf) {
            fclose(out);
            remove(tmp_path);
            net_close(sock);
            snprintf(err_msg, err_msg_len, "Sem memoria para buffer");
            return -10;
        }

        int cancelled = 0;
        int write_err = 0;

        if (leftover_len > 0) {
            if (fwrite(leftover, 1, (size_t)leftover_len, out) != (size_t)leftover_len) {
                write_err = 1;
            } else {
                total_written += (uint64_t)leftover_len;
                if (cb && cb(total_written, content_length, userdata) != 0) {
                    cancelled = 1;
                }
            }
        }

        while (!cancelled && !write_err) {
            s32 n = net_recv(sock, io_buf, HTTP_BUF_SIZE, 0);
            if (n < 0) {
                write_err = 1;
                break;
            }
            if (n == 0) break;

            if (fwrite(io_buf, 1, (size_t)n, out) != (size_t)n) {
                write_err = 1;
                break;
            }
            total_written += (uint64_t)n;

            if (cb && cb(total_written, content_length, userdata) != 0) {
                cancelled = 1;
                break;
            }
        }

        free(io_buf);
        fclose(out);
        net_close(sock);

        if (cancelled) {
            remove(tmp_path);
            snprintf(err_msg, err_msg_len, "Download cancelado pelo usuario");
            return 1;
        }

        if (write_err || (content_length > 0 && total_written < content_length)) {
            remove(tmp_path);
            snprintf(err_msg, err_msg_len, "Transferencia interrompida (%llu/%llu bytes)",
                     (unsigned long long)total_written, (unsigned long long)content_length);
            return -11;
        }

        remove(final_path);
        if (rename(tmp_path, final_path) != 0) {
            remove(tmp_path);
            snprintf(err_msg, err_msg_len, "Falha ao renomear .tmp para final");
            return -12;
        }

        return 0;
    }

    snprintf(err_msg, err_msg_len, "Muitos redirecionamentos HTTP");
    return -13;
}
