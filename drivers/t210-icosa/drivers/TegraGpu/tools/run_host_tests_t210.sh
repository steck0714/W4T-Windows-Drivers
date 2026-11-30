#!/bin/bash
# Host-only test runner for t210 TegraGpu (generic GM20B + Erista power/clock). gcc only.
cd "$(dirname "$0")/.." || exit 1   # MESA=<mesa-switch-woa checkout> ./tools/run_host_tests_t210.sh
M=${MESA:?set MESA to a mesa-switch-woa checkout}/src; INC="-I$M -I$M/nouveau/headers -I$M/nouveau/headers/nvidia/classes"
O=/tmp/o; mkdir -p $O; F="-std=c11 -D_CRT_SECURE_NO_WARNINGS -O2 -Wall -Wextra -Werror"
CS="core/command_stream.c core/copy_stream.c core/present_halfturn.c"; ENC=$M/nouveau/horizon/nouveau_horizon_gm20b.c
fail=0
run() { n=$1; shift; if gcc $F "$@" -o $O/$n 2>$O/$n.err && $O/$n >$O/$n.out 2>&1; then echo "PASS $n"; else echo "FAIL $n"; head -8 $O/$n.err; tail -3 $O/$n.out; fail=1; fi; }
run command-stream $INC $CS tests/test_command_stream.c
run present-blit $INC $CS core/present_blit.c tests/test_present_blit.c
run power platform/t210_power.c tests/test_power.c
run clock platform/t210_clock.c tests/test_clock.c
run frontend platform/t210_frontend.c tests/test_frontend.c
run interrupt platform/t210_interrupt.c tests/test_interrupt.c
run tlb platform/t210_mmu.c tests/test_tlb.c
run channel core/channel.c core/fault.c platform/t210_mmu.c platform/t210_frontend.c tests/test_channel.c
run gr-firmware core/gr_firmware.c tests/test_gr_firmware.c
run acr-firmware core/acr_firmware.c core/gr_firmware.c tests/test_acr_firmware.c
run acr-boot platform/t210_acr.c tests/test_acr_boot.c
run pmu-boot platform/t210_pmu.c tests/test_pmu_boot.c
run gr-boot platform/t210_gr.c core/gr_firmware.c platform/t210_frontend.c tests/test_gr_boot.c
run gr-image core/gr_image.c tests/test_gr_image.c
run gr-clear $INC core/gr_clear.c core/report.c $CS $ENC tests/test_gr_clear.c
run gr-draw $INC core/gr_draw.c core/report.c $CS $ENC tests/test_gr_draw.c
run gr-context -Wno-misleading-indentation platform/t210_gr_context.c core/gr_image.c platform/t210_gr.c core/gr_firmware.c platform/t210_frontend.c core/gm20b_mmu.c tests/test_gr_context.c
exit $fail
