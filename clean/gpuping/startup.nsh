@echo -off
# GpuPing: run every mode once, never-run / riskiest last. Put next to GpuPing.efi on the SD root.
# A mode whose log \GpuPing-<mode>.txt exists is skipped: after a freeze, power off and boot again,
# and the script carries on with the next mode. To run everything again: startup.nsh clean
for %a in fs0 fs1 fs2 fs3 fs4 fs5 fs6 fs7
  if exist %a:\GpuPing.efi then
    %a:
    goto found
  endif
endfor
echo GpuPing.efi not found
goto end
:found
cd \
if "%1" == "clean" then
  if exist GpuPing-*.txt then
    rm -q GpuPing-*.txt
  endif
endif
if exist GpuPing-dry.txt then
  echo [1/16] dry : skipped, log exists
else
  echo [1/16] dry
  GpuPing.efi
endif
if exist GpuPing-go.txt then
  echo [2/16] go : skipped, log exists
else
  echo [2/16] go
  GpuPing.efi go
endif
if exist GpuPing-info.txt then
  echo [3/16] info : skipped, log exists
else
  echo [3/16] info
  GpuPing.efi info
endif
if exist GpuPing-falcon.txt then
  echo [4/16] falcon : skipped, log exists
else
  echo [4/16] falcon
  GpuPing.efi falcon
endif
if exist GpuPing-ring.txt then
  echo [5/16] ring : skipped, log exists
else
  echo [5/16] ring
  GpuPing.efi ring
endif
if exist GpuPing-mmio.txt then
  echo [6/16] mmio : skipped, log exists
else
  echo [6/16] mmio
  GpuPing.efi mmio
endif
if exist GpuPing-survey.txt then
  echo [7/16] survey : skipped, log exists
else
  echo [7/16] survey
  GpuPing.efi survey
endif
if exist GpuPing-mc.txt then
  echo [8/16] mc : skipped, log exists
else
  echo [8/16] mc
  GpuPing.efi mc
endif
if exist GpuPing-soc.txt then
  echo [9/16] soc : skipped, log exists
else
  echo [9/16] soc
  GpuPing.efi soc
endif
if exist GpuPing-pramin.txt then
  echo [10/16] pramin : skipped, log exists
else
  echo [10/16] pramin
  GpuPing.efi pramin
endif
if exist GpuPing-pmu.txt then
  echo [11/16] pmu : skipped, log exists
else
  echo [11/16] pmu
  GpuPing.efi pmu
endif
if exist GpuPing-fecs.txt then
  echo [12/16] fecs : skipped, log exists
else
  echo [12/16] fecs
  GpuPing.efi fecs
endif
if exist GpuPing-dump.txt then
  echo [13/16] dump : skipped, log exists
else
  echo [13/16] dump
  GpuPing.efi dump
endif
if exist GpuPing-nv.txt then
  echo [14/16] nv : skipped, log exists
else
  echo [14/16] nv
  GpuPing.efi nv
endif
if exist GpuPing-repeat.txt then
  echo [15/16] repeat : skipped, log exists
else
  echo [15/16] repeat
  GpuPing.efi repeat
endif
if exist GpuPing-dma.txt then
  echo [16/16] dma : skipped, log exists
else
  echo [16/16] dma
  GpuPing.efi dma
endif
echo GpuPing: all modes done. Logs: GpuPing-*.txt
:end
