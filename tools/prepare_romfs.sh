#!/bin/sh
# Monta a pasta romfs/ com os arquivos do jogo original (jcw87/c2-sans-fight) + a fonte deste projeto.
# Uso: tools/prepare_romfs.sh <pasta do c2-sans-fight clonado>
set -e
SRC="$1"
[ -d "$SRC/Files" ] || { echo "pasta do jogo original nao encontrada: $SRC"; exit 1; }
rm -rf romfs
mkdir -p romfs/attacks romfs/sounds romfs/img
cp "$SRC"/Files/sans_*.csv romfs/attacks/
cp "$SRC"/Files/*.ogg romfs/sounds/
cp "$SRC/Textures/BoneH.png" romfs/img/boneh.png
cp "$SRC/Textures/BoneV.png" romfs/img/bonev.png
cp "$SRC/Textures/Platform1.png" romfs/img/platform.png
cp "$SRC/Animations/PlayerHeart/Default/000.png" romfs/img/heart.png
cp "$SRC/Animations/GasterBlaster/Default/000.png" romfs/img/blaster.png
for i in 0 1 2 3 4; do
  cp "$SRC/Animations/GasterBlaster/Fire/00$i.png" "romfs/img/blaster_fire$i.png"
done
cp assets/font.png romfs/font.png
echo "romfs pronto:"; find romfs -type f | wc -l
