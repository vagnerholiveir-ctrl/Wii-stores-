# Wii stores

Aplicativo homebrew para Nintendo Wii com tela inicial de apresentação, leitura de catálogo JSON e download direto para armazenamento local (`usb:/` ou `sd:/`), compilado automaticamente para `boot.dol` via GitHub Actions.

## Estrutura do repositório

- `.github/workflows/build-dol.yml`: compila o `boot.dol` com `devkitPPC` / `libogc`.
- `Makefile`: regra de compilação apontando para `apps/wii-stores/boot.dol`.
- `source/`: código-fonte em C (`main.c`, `config.c`, `config.h`, `catalog_loader.c`, `catalog_loader.h`, `downloader.c`, `downloader.h`).
- `usb_template/apps/wii-stores/`: arquivos prontos (`icon.png`, `meta.xml`, `config.ini`, `catalog.json` apontando para `http://wii-stores.net`) para copiar para `usb:/apps/wii-stores/`.
- `channel_assets/banner.png`: banner widescreen (`592x332`) limpo para criação de canal Forwarder (`.wad`) no CustomizeMii.

## Como usar no GitHub e no Wii

1. Envie todos os arquivos deste pacote para o seu repositório no GitHub substituindo os anteriores.
2. Acompanhe o build na aba **Actions** e baixe o artefato `wii-stores-boot-dol` (`boot.dol`).
3. Copie `boot.dol` e todos os arquivos de `usb_template/apps/wii-stores/` (`icon.png`, `meta.xml`, `config.ini`, `catalog.json`) para `usb:/apps/wii-stores/` no seu HD USB.
