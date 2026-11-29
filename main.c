#include <gccore.h>
#include <wiiuse/wpad.h>
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "catalog_loader.h"
#include "downloader.h"

static void *xfb = NULL;
static GXRModeObj *rmode = NULL;

typedef struct {
    const char *title;
    int cancelled;
} ProgressCtx;

static void init_video_and_input(void) {
    VIDEO_Init();
    WPAD_Init();
    PAD_Init();

    rmode = VIDEO_GetPreferredMode(NULL);
    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    console_init(xfb, 20, 20, rmode->fbWidth, rmode->xfbHeight, rmode->fbWidth * VI_DISPLAY_PIX_SZ);

    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
}

static void check_exit_button(void) {
    WPAD_ScanPads();
    PAD_ScanPads();
    u32 w_down = WPAD_ButtonsDown(0);
    u16 g_down = PAD_ButtonsDown(0);
    if ((w_down & WPAD_BUTTON_HOME) || (g_down & PAD_BUTTON_START)) {
        exit(0);
    }
}

static int show_intro_screen(void) {
    int blink = 0;

    while (1) {
        WPAD_ScanPads();
        PAD_ScanPads();
        u32 w_down = WPAD_ButtonsDown(0);
        u16 g_down = PAD_ButtonsDown(0);

        if ((w_down & WPAD_BUTTON_HOME) || (w_down & WPAD_BUTTON_B) || (g_down & PAD_BUTTON_B)) {
            return 0;
        }
        if ((w_down & WPAD_BUTTON_A) || (w_down & WPAD_BUTTON_PLUS) ||
            (g_down & PAD_BUTTON_A) || (g_down & PAD_BUTTON_START)) {
            return 1;
        }

        printf("\x1b[2J");
        printf("\x1b[4;6H+------------------------------------------------+");
        printf("\x1b[5;6H|                                                |");
        printf("\x1b[6;6H|       [v]   W i i   s t o r e s   (TM)         |");
        printf("\x1b[7;6H|               DIRECT CHANNEL                   |");
        printf("\x1b[8;6H|                                                |");
        printf("\x1b[9;6H|     Gerenciador e Download Direto (HTTP)       |");
        printf("\x1b[10;6H|         vagnerholiveir-ctrl  |  v1.0.0         |");
        printf("\x1b[11;6H|                                                |");
        printf("\x1b[12;6H+------------------------------------------------+");

        if ((blink / 20) % 2 == 0) {
            printf("\x1b[15;11H>>>  [A] Iniciar       [B] Voltar  <<<");
        } else {
            printf("\x1b[15;11H    [A] Iniciar       [B] Voltar       ");
        }

        printf("\x1b[18;8HAlvo: http://wii-stores.net  |  USB / SD FAT32");
        VIDEO_WaitVSync();
        blink++;
    }
}

static int on_download_progress(uint64_t downloaded, uint64_t total, void *userdata) {
    ProgressCtx *ctx = (ProgressCtx *)userdata;

    WPAD_ScanPads();
    PAD_ScanPads();
    u32 w_down = WPAD_ButtonsDown(0);
    u16 g_down = PAD_ButtonsDown(0);

    if ((w_down & WPAD_BUTTON_B) || (g_down & PAD_BUTTON_B)) {
        ctx->cancelled = 1;
        return 1;
    }

    printf("\x1b[12;2HBaixando: %s", ctx->title);
    if (total > 0) {
        int pct = (int)((downloaded * 100ULL) / total);
        printf("\x1b[14;2HProgresso: %3d%% (%llu / %llu KB)    ",
               pct,
               (unsigned long long)(downloaded / 1024ULL),
               (unsigned long long)(total / 1024ULL));
    } else {
        printf("\x1b[14;2HBaixado: %llu KB    ", (unsigned long long)(downloaded / 1024ULL));
    }
    printf("\x1b[16;2HPressione [B] para cancelar");
    VIDEO_WaitVSync();
    return 0;
}

static void render_ui(const AppConfig *cfg, const Catalog *cat, int selected, int net_ok, const char *ip_str, const char *status_msg) {
    printf("\x1b[2J");
    printf("\x1b[2;2H============================================================");
    printf("\x1b[3;2H  WII STORES - CANAL DE DOWNLOAD DIRETO");
    printf("\x1b[4;2H  Rede: %s (%s) | Destino: %s", net_ok ? "ONLINE" : "OFFLINE", ip_str, cfg->download_dir);
    printf("\x1b[5;2H============================================================");

    if (cat->count == 0) {
        printf("\x1b[8;2HNenhum item encontrado em: %s", cfg->catalog_path);
    } else {
        int start = (selected / 10) * 10;
        int end = start + 10;
        if (end > cat->count) end = cat->count;

        for (int i = start; i < end; i++) {
            const CatalogItem *it = &cat->items[i];
            int row = 7 + (i - start);
            printf("\x1b[%d;2H%s [%s] %s (%.1f MB)",
                   row,
                   (i == selected) ? "->" : "  ",
                   it->category[0] ? it->category : "APP",
                   it->title,
                   (double)it->size_bytes / (1024.0 * 1024.0));
        }
    }

    printf("\x1b[19;2H------------------------------------------------------------");
    printf("\x1b[20;2HStatus: %s", status_msg);
    printf("\x1b[22;2H[Cima/Baixo] Navegar  [A] Baixar  [1] Reconectar  [HOME] Sair");
    VIDEO_WaitVSync();
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    init_video_and_input();

    if (!show_intro_screen()) {
        return 0;
    }

    printf("\x1b[4;2HInicializando armazenamento (SD/USB)...");
    VIDEO_WaitVSync();
    if (!fatInitDefault()) {
        printf("\x1b[6;2HErro ao montar SD/USB! Pressione HOME para sair.");
        while (1) {
            check_exit_button();
            VIDEO_WaitVSync();
        }
    }

    AppConfig cfg;
    if (Config_Load("usb:/apps/wii-stores/config.ini", &cfg) != 0) {
        if (Config_Load("sd:/apps/wii-stores/config.ini", &cfg) != 0) {
            Config_Load("usb:/apps/wii-stores/config.ini", &cfg);
        }
    }

    char ip_str[32] = "Conectando...";
    printf("\x1b[6;2HConectando a rede do Wii...");
    VIDEO_WaitVSync();
    int net_ok = (Net_InitWii(ip_str, (int)sizeof(ip_str)) == 0) ? 1 : 0;

    Catalog cat;
    int cat_ok = Catalog_LoadFromFile(cfg.catalog_path, &cat);
    char status_msg[128];
    if (cat_ok == 0) {
        snprintf(status_msg, sizeof(status_msg), "Catalogo carregado (%d itens).", cat.count);
    } else {
        snprintf(status_msg, sizeof(status_msg), "Falha ao ler catalog.json (erro %d).", cat_ok);
    }

    int selected = 0;
    render_ui(&cfg, &cat, selected, net_ok, ip_str, status_msg);

    while (1) {
        WPAD_ScanPads();
        PAD_ScanPads();
        u32 w_down = WPAD_ButtonsDown(0);
        u16 g_down = PAD_ButtonsDown(0);

        if ((w_down & WPAD_BUTTON_HOME) || (g_down & PAD_BUTTON_START)) {
            break;
        }

        int need_redraw = 0;

        if (((w_down & WPAD_BUTTON_DOWN) || (g_down & PAD_BUTTON_DOWN)) && cat.count > 0) {
            selected = (selected + 1) % cat.count;
            need_redraw = 1;
        }
        if (((w_down & WPAD_BUTTON_UP) || (g_down & PAD_BUTTON_UP)) && cat.count > 0) {
            selected = (selected - 1 + cat.count) % cat.count;
            need_redraw = 1;
        }

        if ((w_down & WPAD_BUTTON_1) || (g_down & PAD_BUTTON_X)) {
            snprintf(status_msg, sizeof(status_msg), "Reconectando rede...");
            render_ui(&cfg, &cat, selected, net_ok, ip_str, status_msg);
            net_ok = (Net_InitWii(ip_str, (int)sizeof(ip_str)) == 0) ? 1 : 0;
            snprintf(status_msg, sizeof(status_msg), net_ok ? "Rede conectada!" : "Falha na conexao.");
            need_redraw = 1;
        }

        if (((w_down & WPAD_BUTTON_A) || (g_down & PAD_BUTTON_A)) && cat.count > 0) {
            const CatalogItem *item = &cat.items[selected];
            if (!net_ok) {
                snprintf(status_msg, sizeof(status_msg), "Offline! Pressione [1] para conectar.");
                need_redraw = 1;
            } else {
                int is_fat32 = 1;
                int sp = Storage_CheckFreeSpace(cfg.download_dir, item->size_bytes, is_fat32);
                if (sp == -2) {
                    snprintf(status_msg, sizeof(status_msg), "Erro: arquivo >= 4GB nao cabe em FAT32.");
                    need_redraw = 1;
                } else if (sp == -3) {
                    snprintf(status_msg, sizeof(status_msg), "Erro: espaco livre insuficiente no destino.");
                    need_redraw = 1;
                } else {
                    int attempt = 0;
                    int dl_res = -1;
                    char err_msg[96] = {0};

                    while (attempt < cfg.max_retries) {
                        attempt++;
                        printf("\x1b[2J");
                        printf("\x1b[10;2HConectando ao servidor (tentativa %d/%d)...", attempt, cfg.max_retries);
                        VIDEO_WaitVSync();

                        ProgressCtx pctx = { item->title, 0 };
                        dl_res = Http_DownloadToFile(
                            item->download_url,
                            cfg.download_dir,
                            item->filename,
                            item->size_bytes,
                            on_download_progress,
                            &pctx,
                            err_msg,
                            sizeof(err_msg)
                        );

                        if (dl_res == 0 || dl_res == 1 || dl_res == -1 || dl_res == -8) {
                            break;
                        }
                    }

                    if (dl_res == 0) {
                        snprintf(status_msg, sizeof(status_msg), "Concluido: %s", item->filename);
                    } else {
                        snprintf(status_msg, sizeof(status_msg), "%s", err_msg);
                    }
                    need_redraw = 1;
                }
            }
        }

        if (need_redraw) {
            render_ui(&cfg, &cat, selected, net_ok, ip_str, status_msg);
        }

        VIDEO_WaitVSync();
    }

    return 0;
}
