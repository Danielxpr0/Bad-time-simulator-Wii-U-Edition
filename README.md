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

## Pacote e Custom attack

O build gera o pacote `Bad-Time-Simulator-Wii-U-Edition.zip`. Ao extrair, aparece a pasta
`Bad Time Simulator Wii U Edition`, com:

- `Bad Time Simulator.wuhb` (o jogo)
- `custom attacks/` (seus ataques `.csv`)

Copie a pasta inteira para `SD:/wiiu/apps/`. No jogo: **Custom attack > Load attack** lista os `.csv`
da pasta (a lista é lida de novo toda vez que você abre), escolha um e use **Run attack**.

## Sprites do inimigo

Na pasta `enemy sprites` (ao lado do `.wuhb`) você pode colocar os seus próprios PNGs: `head.png`, `torso.png`
e `legs.png` (opcional: `head_tired.png` e `layout.txt` com `scale=2`, `torso_dy=0`, `head_dy=0`).
Sem arquivos lá, o jogo usa o esqueleto que vem junto.

O balão de fala também pode ser seu: coloque um `bubble.png` na mesma pasta. Ajustes opcionais no `layout.txt`:
`bubble_scale=1`, `bubble_dx=0`, `bubble_dy=0` (posição do balão) e `text_dx=0`, `text_dy=0` (posição do texto dentro dele).
