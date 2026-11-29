#include "catalog_loader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int extract_json_string(const char *block, const char *key, char *out, size_t out_size) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(block, pattern);
    if (!p) return 0;
    p = strchr(p + strlen(pattern), ':');
    if (!p) return 0;
    p = strchr(p, '"');
    if (!p) return 0;
    p++;
    const char *end = strchr(p, '"');
    if (!end) return 0;

    size_t len = (size_t)(end - p);
    if (len >= out_size) len = out_size - 1;
    memcpy(out, p, len);
    out[len] = '\0';
    return 1;
}

static uint64_t extract_json_uint64(const char *block, const char *key) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(block, pattern);
    if (!p) return 0;
    p = strchr(p + strlen(pattern), ':');
    if (!p) return 0;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    return strtoull(p, NULL, 10);
}

int Catalog_LoadFromFile(const char *filepath, Catalog *cat) {
    memset(cat, 0, sizeof(Catalog));
    FILE *f = fopen(filepath, "r");
    if (!f) return -1;

    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize <= 0 || fsize > 262144) {
        fclose(f);
        return -2;
    }

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (!buf) {
        fclose(f);
        return -3;
    }

    size_t read_len = fread(buf, 1, (size_t)fsize, f);
    buf[read_len] = '\0';
    fclose(f);

    const char *cursor = buf;
    while (cat->count < MAX_CATALOG_ITEMS) {
        const char *obj_start = strchr(cursor, '{');
        if (!obj_start) break;
        const char *obj_end = strchr(obj_start, '}');
        if (!obj_end) break;

        size_t block_len = (size_t)(obj_end - obj_start + 1);
        char *block = (char *)malloc(block_len + 1);
        if (!block) break;
        memcpy(block, obj_start, block_len);
        block[block_len] = '\0';

        CatalogItem *item = &cat->items[cat->count];
        if (extract_json_string(block, "title", item->title, sizeof(item->title)) &&
            extract_json_string(block, "download_url", item->download_url, sizeof(item->download_url))) {
            extract_json_string(block, "id", item->id, sizeof(item->id));
            extract_json_string(block, "category", item->category, sizeof(item->category));
            if (!extract_json_string(block, "filename", item->filename, sizeof(item->filename))) {
                snprintf(item->filename, sizeof(item->filename), "download_%d.bin", cat->count + 1);
            }
            item->size_bytes = extract_json_uint64(block, "size_bytes");
            cat->count++;
        }

        free(block);
        cursor = obj_end + 1;
    }

    free(buf);
    return cat->count > 0 ? 0 : -4;
}
