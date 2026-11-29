#ifndef CATALOG_LOADER_H
#define CATALOG_LOADER_H

#include <stdint.h>

#define MAX_CATALOG_ITEMS 64

typedef struct {
    char id[32];
    char title[96];
    char category[32];
    char filename[96];
    char download_url[256];
    uint64_t size_bytes;
} CatalogItem;

typedef struct {
    CatalogItem items[MAX_CATALOG_ITEMS];
    int count;
} Catalog;

int Catalog_LoadFromFile(const char *filepath, Catalog *cat);

#endif
