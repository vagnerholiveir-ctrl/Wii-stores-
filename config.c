#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void trim_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
}

void Config_SetDefaults(AppConfig *cfg) {
    memset(cfg, 0, sizeof(AppConfig));
    strcpy(cfg->target_device, "usb");
    strcpy(cfg->download_dir, "usb:/apps/wii-stores/downloads");
    strcpy(cfg->catalog_path, "usb:/apps/wii-stores/catalog.json");
    cfg->max_retries = 3;
}

int Config_Load(const char *filepath, AppConfig *cfg) {
    Config_SetDefaults(cfg);
    FILE *f = fopen(filepath, "r");
    if (!f) return -1;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        trim_newline(line);
        if (line[0] == '#' || line[0] == ';' || line[0] == '\0' || line[0] == '[') continue;

        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;
        while (*val == ' ' || *val == '\t') val++;

        if (strcmp(key, "target_device") == 0 && val[0] != '\0') {
            strncpy(cfg->target_device, val, sizeof(cfg->target_device) - 1);
        } else if (strcmp(key, "download_dir") == 0 && val[0] != '\0') {
            strncpy(cfg->download_dir, val, sizeof(cfg->download_dir) - 1);
        } else if (strcmp(key, "catalog_path") == 0 && val[0] != '\0') {
            strncpy(cfg->catalog_path, val, sizeof(cfg->catalog_path) - 1);
        } else if (strcmp(key, "max_retries") == 0) {
            int r = atoi(val);
            cfg->max_retries = (r > 0 && r <= 10) ? r : 3;
        }
    }

    fclose(f);
    return 0;
}
