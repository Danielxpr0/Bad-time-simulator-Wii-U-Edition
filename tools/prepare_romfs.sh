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
cp "$SRC/Animations/PlayerHeart/Split/000.png" romfs/img/heart_split.png
cp "$SRC/Animations/GasterBlaster/Default/000.png" romfs/img/blaster.png
for i in 0 1 2 3 4; do
  cp "$SRC/Animations/GasterBlaster/Fire/00$i.png" "romfs/img/blaster_fire$i.png"
done
cp "$SRC/Textures/BoneStabH.png" romfs/img/stabh.png
cp "$SRC/Textures/BoneStabV.png" romfs/img/stabv.png
cp "$SRC/Textures/BoneStabWarn.png" romfs/img/stabwarn.png
mkdir -p romfs/music
cp "$SRC/Files/mus_zz_megalovania.ogg" romfs/music/ 2>/dev/null || true
for f in BattleFont DefaultFont SansFont DamageFont; do cp "$SRC/Textures/$f.png" "romfs/img/$f.png"; done
cp "$SRC/Animations/Target/Default/000.png" romfs/img/target.png
cp "$SRC/Animations/HP/Default/000.png" romfs/img/hp.png
cp "$SRC/Animations/KR/Default/000.png" romfs/img/kr.png
for b in "fight UIFight" "act UIAct" "item UIItem" "mercy UIMercy"; do
  set -- $b
  cp "$SRC/Animations/$2/Default/000.png" "romfs/img/btn_$1.png"
  cp "$SRC/Animations/$2/Highlight/000.png" "romfs/img/btn_$1_hi.png"
done
for i in 0 1; do cp "$SRC/Animations/TargetChoice/Default/00$i.png" "romfs/img/targetchoice$i.png"; done
for i in 0 1 2 3 4 5; do cp "$SRC/Animations/Strike/Default/00$i.png" "romfs/img/strike$i.png"; done
for i in 0 1 2 3; do cp "$SRC/Animations/HeartShard/Default/00$i.png" "romfs/img/shard$i.png"; done
echo "romfs pronto:"; find romfs -type f | wc -l
