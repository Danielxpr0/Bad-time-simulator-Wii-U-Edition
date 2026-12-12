# Bad Time Simulator: Wii U Edition

Port para Wii U (homebrew, Aroma) do **Bad Time Simulator (Sans Fight)** original de [jcw87](https://github.com/jcw87/c2-sans-fight).

Este repositório contém apenas o código do port. Os arquivos do jogo original (sprites, sons, ataques em CSV) **não** estão aqui:
o build baixa tudo do repositório do jcw87 na hora de compilar.

## Como gerar o .wuhb
O GitHub compila sozinho (aba **Actions**). Baixe o `.wuhb` em *Artifacts* e copie para `SD:/wiiu/apps/`.
**Não publique o .wuhb**: ele contém os arquivos do jogo original.

## Estado atual
- `src/core`: núcleo da luta em C++ (interpretador dos CSVs de ataque, coração, ossos, Gaster Blasters, plataformas, HP/KR).
- `tests/headless.cpp`: teste sem tela que roda os 23 ataques do jogo original.
- `src/main.cpp`: tela, som e controles (SDL2). Versão de teste: escolhe um ataque e roda a luta.

## Testar o núcleo no computador
```
git clone https://github.com/jcw87/c2-sans-fight
mkdir -p romfs/attacks && cp c2-sans-fight/Files/sans_*.csv romfs/attacks/
g++ -std=c++17 -O1 -o headless src/core/*.cpp tests/headless.cpp
./headless romfs/attacks
```

Undertale é de Toby Fox. Este é um projeto de fã, sem fins lucrativos.
