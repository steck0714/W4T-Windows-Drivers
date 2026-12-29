# Erista 内蔵画面版 TegraGpu(実機未確認)

`drivers/TegraGpu/tegragpurender`(描画専用)と同じハードウェアID `ACPI\\SWOA0F02` です。**入れるのはどちらか一方**。
名前は `display-and-probe` ですが、入っているのは画面版の `tegragpurender` だけです(試験用プローブは含めません)。

- ビルドは版指定なし(ページング専用、3D描画なし)。`AllowNativeBoot` の起動許可は不要。
- bl33 は `winx-test` を `--erista-gpu-display` 付きでビルドしたもの(表示の3資源が ACPI に必要)。`--win-landscape` は併用不可。
- GPU ファーム9ファイルが必要: `fwfetch.exe --profile erista --auto --deploy-gpu auto`
- 画面が暗くなった場合に備え、別の PC から消せるようにしておく:
  `dism /Image:<Windowsのドライブ>\\ /Get-Drivers` で `oemNN.inf` を調べ、`/Remove-Driver /Driver:oemNN.inf`
