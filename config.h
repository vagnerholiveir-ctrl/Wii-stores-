#ifndef CONFIG_H
#define CONFIG_H

typedef struct {
    char target_device[16];     // "sd" ou "usb"
    char download_dir[128];     // ex: "usb:/apps/wii-stores/downloads"
    char catalog_path[128];     // ex: "usb:/apps/wii-stores/catalog.json"
    int max_retries;
} AppConfig;

void Config_SetDefaults(AppConfig *cfg);
int Config_Load(const char *filepath, AppConfig *cfg);

#endif
