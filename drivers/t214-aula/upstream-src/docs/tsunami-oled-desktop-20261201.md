# OLED desktop follow-up from Tsunami714a

OLED adaptation, the smooth-desktop report and the measurements below are by
[Tsunami714a](https://github.com/Tsunami714a). This integration is based on the
provided `gpu-working-20261201-0145.zip` and `突破_GPU桌面流畅_20261201.md`,
labelled December 1, 2026 at 01:45 by their author. These are contributor
observations, not a new hardware qualification by this pull request.

## File tracing on the graphics path

The OLED Mesa branch's `tegra-x1-wddm/windows/trace_compat.c` appended each
trace entry to `C:\swagent\step.log` with open/write/close and
`FILE_WRITE_THROUGH`. A PASSIVE-level call could drain up to 64 entries.
Tsunami714a identified this synchronous microSD I/O as a major source of
stalling and made the file trace opt-in with `Parameters\StepLog=1`.

| Same-console A/B operation | Before (ms) | After (ms) |
| --- | ---: | ---: |
| D3D11CreateDevice | 13374 | 227 |
| Create render target | 412 | 3 |
| Clear + flush | 439 | 10 |
| Create staging resource | 479 | 2 |
| Copy resource | 445 | 49 |
| Map readback | 172 | 5 |
| Release | 1319 | 20 |

The report describes a smooth GPU desktop, hardware D3D11 creation at FL11_0
and correct Clear readback. These timings are not FPS or long-duration
stability measurements. The report separately records taskbar/AppX problems,
historical DWM crashes and the need for ARM64EC user-mode drivers for x64
processes on Windows ARM64. Plain x64 DLLs are not a replacement for that ABI.

## Applying the narrow tracing repair

`drivers/nvk/oled-step-log-opt-in.patch` contains only the tracing hunk from
Tsunami714a's `38f37071079e13d47d8633e04088eaf31961634a` patch. The archive's
other changes remove boot permissions, alter submit recovery and reduce
scanout allocation sizes; those are not included here. Existing boot-permit,
GPU clock and allocation policies remain in effect.

For a compatible OLED Mesa checkout, enable the preparation step explicitly:

```sh
OLED_STEP_LOG_FIX=1 drivers/nvk/build_desktop.sh TOOLCHAIN_DIR MESA_TGD3D OUT_DIR N
```

The preparation modifies only that checkout's tracing file. It leaves a tree
without `trace_compat.c` alone, recognizes an already-applied patch and refuses
conflicting source. It can also be called directly:

```sh
bash drivers/nvk/prepare_oled_trace.sh MESA_TGD3D
```

File tracing defaults off after this patch. Setting the `REG_DWORD` value
`HKLM\SYSTEM\CurrentControlSet\Services\tegragpurender\Parameters\StepLog`
to 1 enables this diagnostic on the next driver load; the value is cached.
Remove it or set it to 0 before the following load to return to the quiet path.
The integration does not deploy components or modify a running device.

## Related power-bridge fixes

This pull request also carries the retained SwBatt/Swhid bridge repairs:

- A timed-out shared I2C5 wait must not enter the bus or release another owner's
  event. Both drivers require successful acquisition before a transaction.
- Restore a saved low M1 voltage code only while M1 is disabled. Re-enabling M1
  still requires the existing 0.6–1.05 V range, and changes to other rail enable
  bits remain rejected. A failed PMIC read does not authorize a write.
- Include the WDK declarations used for file-flush operations.

These bridge changes are separate from Tsunami714a's graphics-trace diagnosis;
no desktop-performance gain is attributed to SwBatt itself.

## Source and validation scope

Reference archive SHA-256: `02a61d29df6630aeeec53ae35878d2adcc5f5254d8abbe64f3037d5161b5e076`.
Reference report SHA-256: `de318ab1147089089ed9a7883d04fb5c9e7f6b3f0d5c26ad288f686c0a28d876`.

The existing bridge host regression is retained at
`drivers/swbatt/tests/test_bridge.py`. At the requester's direction, no new
build, test or hardware run was performed for this submission. The new tracing
preparation is submitted for review without claiming that its build wrapper or
this exact combined package has passed on an OLED. No supplied binary, signing
key or NVIDIA firmware is included.
