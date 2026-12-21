#!/usr/bin/env python3
"""SimpleFbDxe: hand the OS loader a 1280x720 linear framebuffer, rotated by the display
controller (window A column scan), and keep the boot splash across the switch.
Needs SWITCH_FB_ROTATE=2. NOT TESTED ON HARDWARE. usage: win_landscape.py NintendoSwitchPkg"""
import pathlib, sys

SCAN = r'''
/* ---- win_landscape: DC window A column scan (pitch linear, internal panel) ---- */
#if !defined(SWITCH_FB_ROTATE) || (SWITCH_FB_ROTATE != 2)
#error "win_landscape needs SWITCH_FB_ROTATE=2"
#endif
#define DCA(r)  (*(volatile UINT32 *)(UINTN)(0x54200000 + (r) * 4))

STATIC BOOLEAN  mColumnScan;

STATIC
VOID
SetColumnScan (
  IN BOOLEAN  Enable
  )
{
  UINT32  Stride;

  if (Enable == mColumnScan) {
    return;
  }
  Stride = (Enable ? mNativeHeight : mNativeWidth) * 4;

  MemoryFence ();
  DCA (0x042) = 1U << 4;                                  /* WINDOW_HEADER: window A      */
  DCA (0x70A) = Stride | ((Stride / 2) << 16);            /* LINE_STRIDE                  */
  DCA (0x806) = Enable ? (mNativeHeight - 1) * 4 : 0;     /* ADDR_H_OFFSET (last column)  */
  DCA (0x808) = 0;                                        /* ADDR_V_OFFSET                */
  /* WIN_ENABLE, plus SCAN_COLUMN | H_DIRECTION for landscape */
  DCA (0x700) = (1U << 30) | (Enable ? ((1U << 4) | (1U << 0)) : 0);
  DCA (0x041) = (1U << 8) | (1U << 9);                    /* GENERAL/WIN_A update         */
  DCA (0x041) = (1U << 0) | (1U << 1);                    /* GENERAL/WIN_A activate       */
  MemoryFence ();
  mColumnScan = Enable;
}
'''

KEEP = r'''/* Switch to the landscape linear mode without losing what is on screen (boot splash / BGRT). */
STATIC
VOID
SwitchToLandscapeKeepingScreen (
  VOID
  )
{
  CONST UINTN                    W = mNativeHeight;
  CONST UINTN                    H = mNativeWidth;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *Save;

  Save = AllocatePool (W * H * sizeof (*Save));
  if (Save != NULL) {
    DisplayBlt (&mDisplay, Save, EfiBltVideoToBltBuffer, 0, 0, 0, 0, W, H, 0);
  }
  DisplaySetMode (&mDisplay, MODE_NATIVE);
  if (Save != NULL) {
    DisplayBlt (&mDisplay, Save, EfiBltBufferToVideo, 0, 0, 0, 0, W, H, 0);
    FreePool (Save);
  }
}

'''

def once(t, anchor, new):
    if t.count(anchor) != 1:
        sys.exit('win_landscape: anchor found %d times: %r' % (t.count(anchor), anchor))
    return t.replace(anchor, new)

p = pathlib.Path(sys.argv[1]) / 'Drivers/SimpleFbDxe/SimpleFbDxe.c'
raw = p.read_bytes().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
if 'win_landscape' in t:
    sys.exit('win_landscape: already applied')

a = '#define MODE_NATIVE   1\n'
t = once(t, a, a + SCAN)
a = '  mRotatedActive = (BOOLEAN)(This->Mode->MaxMode > 1 && ModeNumber == MODE_ROTATED);\n'
t = once(t, a, a + '  SetColumnScan ((BOOLEAN)(This->Mode->MaxMode > 1 && ModeNumber == MODE_NATIVE));\n')
a = '    mModeInfo[NativeIndex].PixelsPerScanLine = MipiFrameBufferWidth;\n'
t = once(t, a, a + '''    /* win_landscape: the linear mode is 1280x720 */
    mModeInfo[NativeIndex].HorizontalResolution = MipiFrameBufferHeight;
    mModeInfo[NativeIndex].VerticalResolution = MipiFrameBufferWidth;
    mModeInfo[NativeIndex].PixelsPerScanLine = MipiFrameBufferHeight;
''')
a = 'STATIC\nEFI_STATUS\nEFIAPI\nHookedStartImage\n'
t = once(t, a, KEEP + a)
t = once(t, 'DisplaySetMode(&mDisplay, MODE_NATIVE);\n        Switched', 'SwitchToLandscapeKeepingScreen ();\n        Switched')
p.write_bytes((t.replace('\n', '\r\n') if crlf else t).encode('utf-8'))
print('win_landscape: applied')
