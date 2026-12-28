#include <ntifs.h>
#include <ntddk.h>
typedef struct _MOUSE_INPUT_DATA {
    USHORT UnitId;
    USHORT Flags;
    union {
        ULONG Buttons;
        struct {
            USHORT ButtonFlags;
            USHORT ButtonData;
        };
    };
    ULONG  RawButtons;
    LONG   LastX;
    LONG   LastY;
    ULONG  ExtraInformation;
} MOUSE_INPUT_DATA, *PMOUSE_INPUT_DATA;

#define MOUSE_MOVE_RELATIVE 0x0000
#include "EacBypassDrv.h"

#pragma warning(disable: 4201)

#define DEVICE_NAME   L"\\Device\\EacBypassDrv"
#define SYMBOLIC_LINK L"\\DosDevices\\EacBypassDrv"
#define CID_UNIQUE_PROCESS_OFFSET 0x4F0

#ifndef ProcessProtectionInformation
#define ProcessProtectionInformation 0x3D
#endif

typedef struct _PROCESS_PROTECTION_INFORMATION {
    BOOLEAN ProtectionEnable;
    UCHAR   ProtectionLevel;
} PROCESS_PROTECTION_INFORMATION, *PPROCESS_PROTECTION_INFORMATION;

static PVOID g_DriverBase = NULL;

static NTSTATUS DrvReadProcessMemory(ULONG pid, PVOID addr, PVOID buf, SIZE_T size, PSIZE_T read) {
    PEPROCESS Process = NULL;
    NTSTATUS status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &Process);
    if (!NT_SUCCESS(status)) return status;
    KAPC_STATE apc;
    KeStackAttachProcess(Process, &apc);
    __try {
        ProbeForRead(addr, size, 1);
        RtlCopyMemory(buf, addr, size);
        *read = size;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { status = GetExceptionCode(); }
    KeUnstackDetachProcess(&apc);
    ObDereferenceObject(Process);
    return status;
}

static NTSTATUS DrvWriteProcessMemory(ULONG pid, PVOID addr, PVOID buf, SIZE_T size, PSIZE_T written) {
    PEPROCESS Process = NULL;
    NTSTATUS status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &Process);
    if (!NT_SUCCESS(status)) return status;
    KAPC_STATE apc;
    KeStackAttachProcess(Process, &apc);
    __try {
        ProbeForWrite(addr, size, 1);
        RtlCopyMemory(addr, buf, size);
        *written = size;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { status = GetExceptionCode(); }
    KeUnstackDetachProcess(&apc);
    ObDereferenceObject(Process);
    return status;
}

static NTSTATUS DrvSetProcessProtection(ULONG pid, ULONG level) {
    PEPROCESS Process = NULL;
    NTSTATUS status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &Process);
    if (!NT_SUCCESS(status)) return status;
    HANDLE hProcess = NULL;
    status = ObOpenObjectByPointer(Process, OBJ_KERNEL_HANDLE, NULL,
                                   PROCESS_SET_INFORMATION, *PsProcessType, KernelMode, &hProcess);
    if (NT_SUCCESS(status)) {
        PROCESS_PROTECTION_INFORMATION info = { TRUE, (UCHAR)level };
        status = ZwSetInformationProcess(hProcess, ProcessProtectionInformation, &info, sizeof(info));
        ZwClose(hProcess);
    }
    ObDereferenceObject(Process);
    return status;
}

static NTSTATUS DrvHideThread(ULONG tid) {
    PETHREAD Thread = NULL;
    NTSTATUS status = PsLookupThreadByThreadId((HANDLE)(ULONG_PTR)tid, &Thread);
    if (!NT_SUCCESS(status)) return status;
    *(PHANDLE)((PUCHAR)Thread + CID_UNIQUE_PROCESS_OFFSET) = (HANDLE)0;
    ObDereferenceObject(Thread);
    return STATUS_SUCCESS;
}

static NTSTATUS DrvHideDriver(PVOID base) {
    PLIST_ENTRY entry = &PsLoadedModuleList;
    PLIST_ENTRY next = entry->Flink;
    while (next != entry) {
        PKLDR_DATA_TABLE_ENTRY ldr = CONTAINING_RECORD(next, KLDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (ldr->DllBase == base) {
            RemoveEntryList(&ldr->InLoadOrderLinks);
            RemoveEntryList(&ldr->InMemoryOrderLinks);
            RemoveEntryList(&ldr->InInitializationOrderLinks);
            return STATUS_SUCCESS;
        }
        next = next->Flink;
    }
    return STATUS_NOT_FOUND;
}

typedef VOID (NTAPI* MouseClassServiceCallback_t)(
    PDEVICE_OBJECT, PMOUSE_INPUT_DATA, PMOUSE_INPUT_DATA, PULONG);

static MouseClassServiceCallback_t g_MouseCallback = NULL;
static PDEVICE_OBJECT              g_MouseDevice   = NULL;
static PFILE_OBJECT                g_MouseFile     = NULL;

static const UCHAR g_MousePattern[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08,
    0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18,
    0x48, 0x89, 0x78, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x20
};

static PVOID ScanPattern(PVOID base, SIZE_T size, const UCHAR* pat, SIZE_T len) {
    PUCHAR bytes = (PUCHAR)base;
    for (SIZE_T i = 0; i + len < size; ++i) {
        BOOLEAN ok = TRUE;
        for (SIZE_T j = 0; j < len; ++j)
            if (bytes[i + j] != pat[j]) { ok = FALSE; break; }
        if (ok) return bytes + i;
    }
    return NULL;
}

static NTSTATUS ResolveMouseCallback(VOID) {
    UNICODE_STRING devName;
    RtlInitUnicodeString(&devName, L"\\Device\\PointerClass0");
    NTSTATUS status = IoGetDeviceObjectPointer(&devName, FILE_READ_DATA, &g_MouseFile, &g_MouseDevice);
    if (!NT_SUCCESS(status)) return status;
    PDRIVER_OBJECT mouDriver = g_MouseDevice->DriverObject;
    if (!mouDriver || !mouDriver->DriverStart || !mouDriver->DriverSize) {
        ObDereferenceObject(g_MouseFile); g_MouseFile = NULL;
        return STATUS_NOT_FOUND;
    }
    PVOID hit = ScanPattern(mouDriver->DriverStart, mouDriver->DriverSize,
                            g_MousePattern, sizeof(g_MousePattern));
    if (!hit) {
        ObDereferenceObject(g_MouseFile); g_MouseFile = NULL;
        return STATUS_NOT_FOUND;
    }
    g_MouseCallback = (MouseClassServiceCallback_t)hit;
    return STATUS_SUCCESS;
}

static NTSTATUS DrvMouseMove(LONG dx, LONG dy) {
    if (!g_MouseCallback) {
        NTSTATUS s = ResolveMouseCallback();
        if (!NT_SUCCESS(s)) return s;
    }
    MOUSE_INPUT_DATA input = {};
    input.LastX = dx;
    input.LastY = dy;
    input.Flags = MOUSE_MOVE_RELATIVE;
    ULONG consumed = 0;
    g_MouseCallback(g_MouseDevice, &input, &input + 1, &consumed);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT dev, PIRP irp) {
    UNREFERENCED_PARAMETER(dev);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchDeviceControl(PDEVICE_OBJECT dev, PIRP irp) {
    UNREFERENCED_PARAMETER(dev);
    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(irp);
    ULONG code = stack->Parameters.DeviceIoControl.IoControlCode;
    PVOID buf = irp->AssociatedIrp.SystemBuffer;
    ULONG inLen = stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = stack->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG ret = 0;

    switch (code) {
    case IOCTL_READ_MEMORY: {
        if (inLen < sizeof(RW_REQUEST) || outLen < sizeof(RW_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; break; }
        PRW_REQUEST req = (PRW_REQUEST)buf;
        SIZE_T read = 0;
        status = DrvReadProcessMemory(req->ProcessId, req->Address, req->Buffer, req->Size, &read);
        req->BytesTransferred = read;
        ret = sizeof(RW_REQUEST);
        break;
    }
    case IOCTL_WRITE_MEMORY: {
        if (inLen < sizeof(RW_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; break; }
        PRW_REQUEST req = (PRW_REQUEST)buf;
        SIZE_T written = 0;
        status = DrvWriteProcessMemory(req->ProcessId, req->Address, req->Buffer, req->Size, &written);
        req->BytesTransferred = written;
        ret = sizeof(RW_REQUEST);
        break;
    }
    case IOCTL_SET_PROCESS_PROTECTION: {
        if (inLen < sizeof(PROTECTION_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; break; }
        PPROTECTION_REQUEST req = (PPROTECTION_REQUEST)buf;
        status = DrvSetProcessProtection(req->ProcessId, req->ProtectionLevel);
        ret = sizeof(PROTECTION_REQUEST);
        break;
    }
    case IOCTL_HIDE_THREAD: {
        if (inLen < sizeof(HIDE_THREAD_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; break; }
        PHIDE_THREAD_REQUEST req = (PHIDE_THREAD_REQUEST)buf;
        status = DrvHideThread(req->ThreadId);
        ret = sizeof(HIDE_THREAD_REQUEST);
        break;
    }
    case IOCTL_HIDE_DRIVER:
        status = DrvHideDriver(g_DriverBase);
        break;
    case IOCTL_MOUSE_MOVE: {
        if (inLen < sizeof(MOUSE_MOVE_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; break; }
        PMOUSE_MOVE_REQUEST req = (PMOUSE_MOVE_REQUEST)buf;
        status = DrvMouseMove(req->dx, req->dy);
        ret = sizeof(MOUSE_MOVE_REQUEST);
        break;
    }
    default: break;
    }
    irp->IoStatus.Status = status;
    irp->IoStatus.Information = ret;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static VOID DriverUnload(PDRIVER_OBJECT drv) {
    UNICODE_STRING link;
    RtlInitUnicodeString(&link, SYMBOLIC_LINK);
    IoDeleteSymbolicLink(&link);
    IoDeleteDevice(drv->DeviceObject);
    if (g_MouseFile) { ObDereferenceObject(g_MouseFile); g_MouseFile = NULL; }
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg) {
    UNREFERENCED_PARAMETER(reg);
    g_DriverBase = drv->DriverStart;

    UNICODE_STRING devName;
    RtlInitUnicodeString(&devName, DEVICE_NAME);
    PDEVICE_OBJECT devObj = NULL;
    NTSTATUS status = IoCreateDevice(drv, 0, &devName, FILE_DEVICE_UNKNOWN,
                                     FILE_DEVICE_SECURE_OPEN, TRUE, &devObj);
    if (!NT_SUCCESS(status)) return status;

    UNICODE_STRING link;
    RtlInitUnicodeString(&link, SYMBOLIC_LINK);
    status = IoCreateSymbolicLink(&link, &devName);
    if (!NT_SUCCESS(status)) { IoDeleteDevice(devObj); return status; }

    drv->MajorFunction[IRP_MJ_CREATE]         = DispatchCreateClose;
    drv->MajorFunction[IRP_MJ_CLOSE]          = DispatchCreateClose;
    drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    drv->DriverUnload = DriverUnload;
    return STATUS_SUCCESS;
}
