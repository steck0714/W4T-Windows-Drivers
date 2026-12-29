This package contains NO NVIDIA firmware (it may not be redistributed) - and it needs none to be built or installed.
The driver reads these nine files when it runs, from %SystemRoot%\System32\drivers\TegraGpu\ :
  NETB_img.bin fecs.bin gpccs.bin nv_acr_ucode_prod.bin pmu_bl.bin gpmu_ucode_image.bin gpmu_ucode_desc.bin pmu_sig.bin fecs_sig.bin
fwfetch puts them there from your own Switchroot SD card, after the driver is installed (or before it; see the two drivers below for what a missing file does):
  fwfetch.exe --profile <erista|lite> --auto --deploy-gpu auto
or once: Install-FwFetchStartup.ps1 -Profile <erista|lite>   (re-checks and repairs them at every Windows start).
tegragpuprobe: installs and loads without them; the firmware is read only when a GPU diagnostic is requested, and then the request
stops early with the firmware status, before the GPU is powered.
tegragpurender: installs without them, but the adapter cannot start (Device Manager shows an error) until the files are in place;
after fwfetch has run, disable/enable the device or restart Windows.
