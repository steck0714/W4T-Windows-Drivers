#!/usr/bin/env python3
"""Exercise the production bridge policy and shared bus lock with a fake I2C transport."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
source = (root / 'swbatt.c').read_text()
bridge = source[source.index('#define BRIDGE_IOCTL'):source.index('// IRP_MJ_CREATE/CLOSE and IRP_MJ_DEVICE_CONTROL on the bridge device.')]
# Substitute only the bus transaction and diagnostic sink. The request dispatcher,
# register accessors, retries, locking and voltage policy come from swbatt.c.
a, b = bridge.index('static BOOLEAN P5Xfer'), bridge.index('static BOOLEAN PmicRead')
bridge = bridge[:a] + 'static BOOLEAN P5Xfer(UCHAR, BOOLEAN, ULONG *, ULONG);\n' + bridge[b:]
a, b = bridge.index('static VOID LogGpu'), bridge.index('static NTSTATUS BridgeRequestLocked')
bridge = bridge[:a] + 'static VOID LogGpu(const CHAR *a, ULONG b, ULONG c) { (void)a; (void)b; (void)c; }\n' + bridge[b:]
shim = r'''
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
typedef uint8_t UCHAR;
typedef uint32_t ULONG;
typedef int32_t LONG, NTSTATUS;
typedef bool BOOLEAN;
typedef char CHAR;
typedef void VOID;
typedef void *PDEVICE_OBJECT, *PKEVENT, *HANDLE, *PVOID;
typedef struct { int64_t QuadPart; } LARGE_INTEGER, PHYSICAL_ADDRESS;
#define TRUE true
#define FALSE false
#define STATUS_SUCCESS 0
#define STATUS_TIMEOUT 0x102
#define STATUS_ACCESS_DENIED ((NTSTATUS)0xc0000022)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xc000000d)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xc000009a)
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xc00000a3)
#define STATUS_IO_DEVICE_ERROR ((NTSTATUS)0xc0000185)
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xc00000b5)
#define Executive 0
#define KernelMode 0
#define IO_NO_INCREMENT 0
#define MmNonCached 0
static ULONG regs[0x100], accesses, writes, unlocks;
static ULONG pointer, pllp[64] = {[40] = 0x48000000};
static int read_failure = -1;
static BOOLEAN held, timeout_wait;
static NTSTATUS KeWaitForSingleObject(void *event, int reason, int mode, bool alert, LARGE_INTEGER *due) {
    (void)event; (void)reason; (void)mode; (void)alert;
    assert(!held && due->QuadPart == -2000000);
    if(timeout_wait) return STATUS_TIMEOUT;
    held = true; return STATUS_SUCCESS;
}
static LONG KeSetEvent(void *event, int increment, bool wait) {
    (void)event; (void)increment; (void)wait;
    assert(held); held=false; ++unlocks; return 0;
}
static LONG InterlockedIncrement(volatile LONG *p) { return ++*p; }
static LONG InterlockedExchange(volatile LONG *p,LONG value) { LONG old=*p;*p=value;return old; }
static void KeDelayExecutionThread(int mode,bool alert,LARGE_INTEGER *due) {
    (void)mode;(void)alert;(void)due;assert(held);
}
static volatile ULONG *MmMapIoSpace(PHYSICAL_ADDRESS pa,ULONG size,int cache) {
    (void)size;(void)cache;assert(pa.QuadPart==0x60006000);return pllp;
}
static void MmUnmapIoSpace(void *p,ULONG size) {(void)p;(void)size;}
'''
tests = r'''
static BOOLEAN P5Xfer(UCHAR addr, BOOLEAN read, ULONG *data, ULONG size) {
    assert(held || g_i2c5Lock==NULL); ++accesses;
    if(addr!=0x33) return false;
    if(read) {
        assert(size==1); if((int)pointer==read_failure)return false;
        *data=regs[pointer];
    } else if(size==1) pointer=*data;
    else {
        assert(size==2); pointer=*data&255;regs[pointer]=(*data>>8)&255; ++writes;
    }
    return true;
}
static NTSTATUS request(ULONG reg,ULONG write,ULONG value) {
    BRIDGE_REQUEST r={0x33,reg,write,value};
    return BridgeRequest(&r);
}
int main(void) {
    g_i2c5=regs;g_i2c5Lock=regs;
    BRIDGE_REQUEST q={0,BRIDGE_QUERY_ADDRESS,0,0};
    regs[GPU_PMIC_M1_VOUT]=0x10;regs[GPU_PMIC_EN_CTRL]=0x54;
    assert(BridgeRequest(&q)==STATUS_SUCCESS && q.value==0x33 && !held);
    assert(request(GPU_PMIC_M1_VOUT,1,110)==STATUS_SUCCESS);
    assert(request(GPU_PMIC_EN_CTRL,1,0x55)==STATUS_SUCCESS);
    ULONG n=writes;
    assert(request(GPU_PMIC_M1_VOUT,1,0x10)==STATUS_ACCESS_DENIED && writes==n);
    assert(request(GPU_PMIC_EN_CTRL,1,0x51)==STATUS_ACCESS_DENIED && writes==n);
    assert(request(GPU_PMIC_EN_CTRL,1,0x54)==STATUS_SUCCESS);
    assert(request(GPU_PMIC_M1_VOUT,1,0x10)==STATUS_SUCCESS && regs[GPU_PMIC_M1_VOUT]==0x10);
    n=writes;
    assert(request(GPU_PMIC_EN_CTRL,1,0x55)==STATUS_ACCESS_DENIED && writes==n);
    assert(request(GPU_PMIC_M1_VOUT,1,161)==STATUS_ACCESS_DENIED && writes==n);
    read_failure=GPU_PMIC_EN_CTRL;
    assert(request(GPU_PMIC_M1_VOUT,1,0x10)==STATUS_IO_DEVICE_ERROR && writes==n);
    read_failure=-1;
    ULONG calls=accesses, releases=unlocks;
    timeout_wait=true;
    assert(request(GPU_PMIC_M1_VOUT,1,110)==STATUS_IO_TIMEOUT);
    assert(accesses==calls && writes==n && unlocks==releases && !held);
    timeout_wait=false;
    assert(request(GPU_PMIC_M1_VOUT,1,110)==STATUS_SUCCESS);
    assert(request(GPU_PMIC_EN_CTRL,1,0x55)==STATUS_SUCCESS && regs[GPU_PMIC_EN_CTRL]==0x55);
    g_i2c5Lock=NULL;calls=accesses;
    // No lock event (it could not be created): the bridge still serves, unlocked.
    assert(request(GPU_PMIC_M1_VOUT,1,110)==STATUS_SUCCESS && accesses>calls && !held);
    puts("PASS: production SwBatt restore, M1 enable admission, shared I2C lock, unlocked fallback and read-failure paths (host model)");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    output = Path(directory)
    cfile = output / 'bridge.c'
    cfile.write_text(shim + bridge + tests)
    subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable',
                    str(cfile), '-o', str(output/'bridge')], check=True)
    subprocess.run([str(output/'bridge')], check=True)

# Check the peer holding the same named bus lock. A timeout may not enter the
# transport or signal an event owned by SwBatt.
hid = (root.parent / 'swhid/swhid.c').read_text()
a = hid.index('static BOOLEAN P5Xfer(UCHAR')
b = hid.index('static BOOLEAN P5XferRaw(UCHAR', a)
hid_test = r'''
static PKEVENT g_i2c5Lock;
static BOOLEAN P5XferRaw(UCHAR addr, BOOLEAN read, ULONG *data, ULONG size) {
    (void)addr;(void)read;(void)data;(void)size;assert(held || g_i2c5Lock==NULL);++accesses;return true;
}
'''
hid_main = r'''
int main(void) {
    ULONG data=0;
    g_i2c5Lock=regs;timeout_wait=true;
    assert(!P5Xfer(0x3c,false,&data,1) && !accesses && !unlocks);
    timeout_wait=false;
    assert(P5Xfer(0x3c,false,&data,1) && accesses==1 && unlocks==1 && !held);
    g_i2c5Lock=NULL;
    // No event: the transfer runs unlocked (as before the lock existed), touching no event.
    assert(P5Xfer(0x3c,false,&data,1) && accesses==2 && unlocks==1);
    puts("PASS: Swhid bus ownership after timeout, unlocked fallback without the event (host model)");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    output = Path(directory)
    cfile = output / 'hid.c'
    cfile.write_text(shim + hid_test + hid[a:b] + hid_main)
    subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-Wno-unused-variable', '-Wno-unused-function',
                    str(cfile), '-o', str(output/'hid')], check=True)
    subprocess.run([str(output/'hid')], check=True)
