# Sc7Check — 省電力スリープ(SC7)に入れる起動かを UEFI Shell で確認する

**読むだけ**のツールです。何も書き換えず、スリープもしません。Erista(T210)専用。

## 使い方
`Sc7Check.efi`(Actions の `build-sc7check` の成果物)を SD の FAT 直下に置き、普段どおり hekate の `l4t=1` で bl33 を起動して UEFI Shell で:

    fs0:
    Sc7Check.efi

結果は画面と `\Sc7Check.txt` に出ます。

| RESULT | 意味 |
|---|---|
| `READY` | BL31 が `SYSTEM_SUSPEND` を公開し、復帰用アドレスも設定されている。**実際に眠って起きることは未確認** |
| `NOT_OFFERED` | BL31 が `sc7entry.bin` を受け取っていない |
| `NO_EXIT_ADDRESS` | 公開はされているが `PMC_SCRATCH1` が復帰ファームを指していない。スリープさせないこと |
| `WRONG_SOC` | Erista ではない(何も呼んでいない) |

## 根拠(ソース)
- CTCaer/switch-l4t-atf `ed2ef6b`: `sc7entry-fw` が無いと `SYSTEM_SUSPEND` を PSCI から外す。
- CTCaer/hekate `bootloader/l4t/l4t.c`: T210 では `sc7entry.bin` / `bpmpfw.bin` / `sc7exit.bin` のどれかが読めないと起動を中止し、
  `sc7entry` を BL31 に渡し、`sc7exit` のアドレスを `PMC_SCRATCH1` に書く。

## `READY` のあとに必要なこと
1. 同じ SD の L4T Linux(Switchroot / LineageOS)でスリープと復帰ができることを確認する(同じファームでの実機確認)。
2. Windows 側: Windows は自分では `SYSTEM_SUSPEND` を呼ばない。`drivers/t210-icosa/drivers/Tegra210Power`(test ブランチ、PEP の骨組み、既定オフ)が
   呼ぶ役になるが、起こす要因(PMC の wake 設定)と復帰後の各デバイスの再初期化は未実装。
