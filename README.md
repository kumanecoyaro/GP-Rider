# SUPER HANG-OFF

メガドライブ用の後方視点バイクレースゲームです。SGDK 製、BGM は XGM2。コースは鈴鹿サーキット、4 周、ライバル 11 台。
バンクに合わせて画面全体（地平線・路面・景色）が傾きます。

ROM はリポジトリに含めていません。下の手順でビルドしてください（最大 4 MB）。

## 操作

| ボタン | 動作 |
|---|---|
| ← → | バンク |
| B / C | アクセル |
| A | ブレーキ |
| ↑ / ↓ | シフトアップ / ダウン（MANUAL のとき） |
| START | 決定・ポーズ |

タイトルを約 24 秒放置するとデモ走行が始まります。

## 画面の作り

| 要素 | 方法 |
|---|---|
| 空と地面 | プレーン B。左半分が空、右半分が地面の 1 枚絵をライン単位で横スクロールし、境目を斜めにして地平線を傾ける（アフターバーナー II と同じ考え方） |
| 道路のベース | プレーン A。段ごとに幅の違う道路の絵を持ち、H-INT で 2 ラインごとに縦スクロールを書き換えて段を選び、横スクロールで位置を決める。最大約 24 度まで傾き、内側の縁が反り上がる角度でも破綻しない（`src/road.c` の `inner_edge()`）。奥が暗く手前が明るいグラデーション付き |
| 路面のスピード感 | スプライト。アフターバーナー II の地上物を路面に見立て、その距離の路面 BG に合わせた色の粒だけを透明地に散らした、道路と見分けのつかない絵を 4 m おきに並べて手前へ流す。粒は路面より一段だけ明るい。輪郭や塗りは持たせない（障害物に見えるため）（`draw_patches()`） |
| 道路周辺 | オンボード映像を見て並べたガードレール、広告看板、タイヤバリア、スタンド、ピット、森、ゲート、立体交差の橋、観覧車。16 m おき（低い物は近くで 8 m おき）に立つ 1 枚絵で、大きさ 8 段 × 傾き 5 段だけを ROM に持ち、位置の動きで見せる。スタンドは客席が奥へせり上がる台形。必要な絵だけ VRAM へ DMA 転送し、間に合わないコマは似た絵で代用して点滅を防ぐ（絵は `tools/trackside.py`、配置は `tools/gen_track.py` の `PLAN`）。スポンサー名は架空 |
| 木・小屋・標識 | 大きさを何段も ROM に持ち、滑らかに拡大 |
| 縁石 | 横に寝かせた棒を赤白 1 組（遠くは 2 組）で 1 枚の絵にし、全周の両側に置く。路面の端の上に載る（`KERB_X`、道路の半分は `HALF_W`）。転送と枠の順番は自機の次に優先し、絵が間に合わないときは似た絵で代用して途切れさせない（`pick_kerbs()`） |
| バイク | 後方視点の 3D モデルから起こした絵（`tools/racer.c`）。倒れるほど上体が内側へ落ちる。縮尺は全段階で同じ。自機は青、ライバルは赤・黄・緑。手持ちの録画から絵を取り込んで使うこともできる（下記） |
| 坂 | 鈴鹿の実際の標高から作った高低差約 41 m。カメラはその場の勾配に合わせて上下を向く。上りの頂上では先の道が隠れて空だけになり、下りでは遠くまで見渡せる。頂上の向こうの敵や木は、路面と地面のプライオリティで隠す。加速にも影響する。見た目の勾配は 2.2 倍に強調（`tools/gen_track.py` の `LOOK`） |
| タイトル画 | 実際のレース写真を 3 パレット 45 色に変換（`tools/title_pic.py`） |

30 fps 固定、スプライトは上限の 80 枚までほぼ使い切ります。余った枠は遠くの路面から削ります。

調整する場所:

- 路面スプライトの密度: `src/game.c` の `draw_patches()`（列の間隔、1 列の枚数、列数）
- 路面スプライトの絵: `tools/gen_gfx.py` の `patch()`
- バイクの倒し角とテールスライドの角度: `tools/gen_gfx.py` の `pl`（自機）と `rv_l`（ライバル）、配色は `tools/bike3d.py` の `LIV` と `PAL_*`
- 画面の傾きの最大値: `inc/game.h` の `ROLL_TAN`（112 で約 24 度）
- 制限時間: `src/game.c` の `timer += 90`

## ビルド

SGDK 2.x（XGM2 対応版）が必要です。

Windows:

    %GDK%\bin\make -f %GDK%\makefile.gen

→ `out\rom.bin`（通し番号は `inc/build_no.h`。ROM ヘッダにも入る）

Linux（m68k-elf-gcc）:

    make GDK=/path/to/sgdk

Debian / Ubuntu の `gcc-m68k-linux-gnu` を使う場合は `PREFIX=m68k-linux-gnu-` を付けます。
このとき SGDK の libmd も `Makefile` と同じ追加フラグで作り直してください。

絵・コース・曲の再生成（Python 3 + numpy + Pillow、gcc）: `make assets`

## 手持ちの XGM から曲を差し替える

SGDK の XGM ROM Builder で作った ROM を持っている場合、その中の 2 曲をタイトルとレースに使えます（JDK が必要）。

    GDK=/path/to/sgdk python3 tools/import_xgm.py XGM_ROM.bin Opening Sprinter
    make GDK=/path/to/sgdk        # -> super_hang_off_local.bin

曲は `local_music/` に入り、git の対象外です。フォルダを消すとオリジナル曲に戻ります。

バイクの絵も、お手持ちの録画（1440x1080）から手元のビルドだけに取り込めます。

```
python3 tools/import_bike.py 録画.mp4
python3 tools/gen_gfx.py --local
make
```

絵は `local_art/` に入り、これも git の対象外です。リポジトリにあるのは同じ絵が写っているコマの番号と塗り替えの手順だけです。フォルダを消すと元の絵に戻ります。
Windows で直接 makefile.gen を使うときは、先に `music/songs.res`（または `local_music/songs.res`）を `res/` にコピーしてください。

## 素材

タイトル画を除く絵・曲・効果音はすべて `tools/` のスクリプトで生成したもので、市販ゲームのデータは含みません。
タイトル画の元は Ronnie Macdonald 氏の写真 ["BSB 68e"](https://www.flickr.com/photos/ronmacphotos/464261653)（[CC BY 2.0](https://creativecommons.org/licenses/by/2.0/)）です。切り抜き・減色し、名前・ロゴ・ゼッケンを消して配色を変えています（`art/title_photo.jpg` は加工前の写真）。写っている方や撮影者がこのゲームを支持しているわけではありません。
コースの中心線は [bacinger/f1-circuits](https://github.com/bacinger/f1-circuits)（MIT License）の鈴鹿のデータです。
標高は [Terrain Tiles](https://registry.opendata.aws/terrain-tiles/)（Mapzen / Tilezen）の中心線沿いの値を平滑化したもの（`tools/get_elevation.py`）で、測量図ではありません。勾配は実際の最大とされる 7.8 % で頭打ちにしています。

個人制作のファンメイド作品で、セガおよび鈴鹿サーキットとは関係ありません。
