/* Windows brightness slider (Quick Settings, next to volume): the panel brightness interface of the
 * internal child (GUID_DEVINTERFACE_BRIGHTNESS). switchfan.sys stays the only owner of the backlight
 * PWM (it also handles display off / dimmed and restores the level), so this forwards to
 * \Device\SwitchBacklight. Parameters\Brightness = 0 turns the slider off. */
#define SWD_IOCTL_SWBL_GET 0x00226040u   /* switchfan.c: {Version, Brightness, Duty, DisplayState} */
#define SWD_IOCTL_SWBL_SET 0x0022A044u   /* ULONG level 8..255 */
#define SWD_BL_MIN 8u
#define SWD_BL_MAX 255u

static const GUID SwdBrightnessGuid =
    { 0xfde5bba4, 0xb3f9, 0x46fb, { 0xbd, 0xaa, 0x07, 0x28, 0xce, 0x31, 0x00, 0xb4 } };

static NTSTATUS SwdBacklightIoctl(ULONG code, PVOID in, ULONG inLen, PVOID out, ULONG outLen)
{
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE file;
    NTSTATUS st;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    RtlInitUnicodeString(&name, L"\\Device\\SwitchBacklight");
    InitializeObjectAttributes(&oa, &name, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    st = ZwCreateFile(&file, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL, 0,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN,
                      FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (!NT_SUCCESS(st)) return st;
    st = ZwDeviceIoControlFile(file, NULL, NULL, NULL, &iosb, code, in, inLen, out, outLen);
    if (st == STATUS_PENDING) {
        (VOID)ZwWaitForSingleObject(file, FALSE, NULL);
        st = iosb.Status;
    }
    ZwClose(file);
    return st;
}

static NTSTATUS SwdBrightGetPossible(PVOID Context, ULONG BufferSize, PUCHAR LevelCount, PUCHAR Levels)
{
    ULONG i;
    UNREFERENCED_PARAMETER(Context);
    if (!LevelCount || !Levels) return STATUS_INVALID_PARAMETER;
    if (BufferSize < 101) return STATUS_BUFFER_TOO_SMALL;
    for (i = 0; i <= 100; ++i) Levels[i] = (UCHAR)i;
    *LevelCount = 101;
    return STATUS_SUCCESS;
}

static NTSTATUS SwdBrightSet(PVOID Context, UCHAR Percent)
{
    ULONG level;
    UNREFERENCED_PARAMETER(Context);
    if (Percent > 100) return STATUS_INVALID_PARAMETER;
    level = (ULONG)Percent * SWD_BL_MAX / 100;      /* same mapping as SwitchCenter */
    if (level < SWD_BL_MIN) level = SWD_BL_MIN;
    return SwdBacklightIoctl(SWD_IOCTL_SWBL_SET, &level, sizeof(level), NULL, 0);
}

static NTSTATUS SwdBrightGet(PVOID Context, PUCHAR Percent)
{
    ULONG s[4] = { 0 };
    NTSTATUS st;
    UNREFERENCED_PARAMETER(Context);
    if (!Percent) return STATUS_INVALID_PARAMETER;
    st = SwdBacklightIoctl(SWD_IOCTL_SWBL_GET, NULL, 0, s, sizeof(s));
    if (NT_SUCCESS(st)) *Percent = (UCHAR)((s[1] * 100 + SWD_BL_MAX / 2) / SWD_BL_MAX);
    return st;
}

static VOID SwdBrightReference(PVOID Context)
{
    UNREFERENCED_PARAMETER(Context);
}

static NTSTATUS SwdQueryBrightnessInterface(PVOID Context, PQUERY_INTERFACE q)
{
    DXGK_BRIGHTNESS_INTERFACE *b;

    if (!q || !q->InterfaceType || !q->Interface ||
        !RtlEqualMemory(q->InterfaceType, &SwdBrightnessGuid, sizeof(GUID)) ||
        q->Version != DXGK_BRIGHTNESS_INTERFACE_VERSION_1 || q->Size < sizeof(*b) ||
        RegGetDword(L"Brightness", 1) == 0) {
        return STATUS_NOT_SUPPORTED;
    }
    b = (DXGK_BRIGHTNESS_INTERFACE *)q->Interface;
    RtlZeroMemory(b, sizeof(*b));
    b->Size = sizeof(*b);
    b->Version = DXGK_BRIGHTNESS_INTERFACE_VERSION_1;
    b->Context = Context;
    b->InterfaceReference = SwdBrightReference;
    b->InterfaceDereference = SwdBrightReference;
    b->GetPossibleBrightness = SwdBrightGetPossible;
    b->SetBrightness = SwdBrightSet;
    b->GetBrightness = SwdBrightGet;
    RegPutDword(L"BrightnessInterface", 1);
    return STATUS_SUCCESS;
}
