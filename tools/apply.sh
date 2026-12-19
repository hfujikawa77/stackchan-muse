#!/usr/bin/env bash
# このリポジトリの内容を muse-gadget-sdk のクローンへ反映する（何度実行しても同じ結果）。
#
# SDK は $SDK_REF（既定 stackchan/base）のブランチで使う。これは上流の PR #513（3D アバター）に
# 上流 main をマージしたもので、SDK クローンの origin から取る（README の「SDK のブランチ」）。
# 毎回このブランチの先頭へ戻してから、components・sdkconfig・patches/ を入れ直すので、
# パッチが書き換わっても、前回の適用の名残で失敗しない。
# **SDK クローンのうち、ブランチの内容と違う変更（tracked の編集、esp32/ 以下の未追跡ファイル）は消える。**
# このためのビルド専用のクローンで使うこと。
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SDK_DIR="${SDK_DIR:-$HERE/../muse-gadget-sdk}"
SDK_REF="${SDK_REF:-stackchan/base}"
ESP="$SDK_DIR/esp32"
[ -d "$ESP" ] || { echo "SDK not found: $ESP (set SDK_DIR)" >&2; exit 2; }

# SDK をブランチの先頭へ。origin にあればそれを取り込み、なければ手元の同名ブランチを使う。
git -C "$SDK_DIR" fetch -q origin "+refs/heads/$SDK_REF:refs/remotes/origin/$SDK_REF" 2>/dev/null || true
if git -C "$SDK_DIR" rev-parse -q --verify "refs/remotes/origin/$SDK_REF" >/dev/null; then
  target="origin/$SDK_REF"
elif git -C "$SDK_DIR" rev-parse -q --verify "refs/heads/$SDK_REF" >/dev/null; then
  target="$SDK_REF"
else
  echo "SDK branch not found: $SDK_REF (origin に無く、手元にも無い。README の「SDK のブランチ」を参照)" >&2
  exit 3
fi
git -C "$SDK_DIR" checkout -q -f -B "$SDK_REF" "$target"
git -C "$SDK_DIR" clean -fdq -- esp32
echo "sdk: $SDK_REF at $(git -C "$SDK_DIR" rev-parse --short HEAD)"

# アバター（上流では gitignore 対象）
if [ -f "$HERE/avatar/muse_pixel.c" ]; then
  cp "$HERE/avatar/muse_pixel.c" "$ESP/components/muse/avatar/muse_pixel.c"
  echo "avatar: copied"
fi

# 独自コンポーネント
for c in "$HERE"/components/*/; do
  n="$(basename "$c")"
  rm -rf "$ESP/components/$n"
  cp -r "$c" "$ESP/components/$n"
  echo "components: $n copied"
done

# 追加 sdkconfig（patches/0001 で board.sh が読み込む）
cp "$HERE/sdkconfig.stackchan" "$ESP/devices/sdkconfig.stackchan"
echo "sdkconfig: copied"

# パッチ（番号順。ブランチの先頭に対して当てるので、毎回すべて当たる）
shopt -s nullglob
for p in "$HERE"/patches/*.patch; do
  git -C "$SDK_DIR" apply "$p"
  echo "patch: applied $(basename "$p")"
done
