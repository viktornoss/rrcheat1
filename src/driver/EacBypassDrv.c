#include <wdm.h>
#include <ntifs.h>
#include <ntddk.h>
#include "EacBypassDrv.h"

#define DEVICE_NAME   L"\\Device\\EacBypassDrv"
#define SYMBOLIC_LINK L"\\DosDevices\\EacBypassDrv"
#define CID_UNIQUE_PROCESS_OFFSET 0x4F0

typedef struct _PROCESS_PROTECTION_INFORMATION {
    BOOLEAN ProtectionEnable;
    UCHAR ProtectionLevel;
} PROCESS_PROTECTION_INFORMATION, *PPROCESS_PROTECTION_INFORMATION;

static NTSTATUS DrvCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS DrvReadMem(PREAD_REQ req) {
    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req->pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    SIZE_T copied = 0;
    st = MmCopyVirtualMemory(
        proc, (PVOID)req->addr,
        PsGetCurrentProcess(), (PVOID)req->out_ptr,
        req->size, KernelMode, &copied);

    ObDereferenceObject(proc);
    return st;
}

static NTSTATUS DrvWriteMem(PWRITE_REQ req) {
    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req->pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    SIZE_T copied = 0;
    st = MmCopyVirtualMemory(
        PsGetCurrentProcess(), (PVOID)req->in_ptr,
        proc, (PVOID)req->addr,
        req->size, KernelMode, &copied);

    ObDereferenceObject(proc);
    return st;
}

static NTSTATUS DrvSetProtection(PPROT_REQ req) {
    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req->pid, &proc);
    if (!NT_SUCCESS(st)) return st;
    HANDLE h = NULL;
    st = ObOpenObjectByPointer(proc, OBJ_KERNEL_HANDLE, NULL,
        PROCESS_SET_INFORMATION, *PsProcessType, KernelMode, &h);
    if (NT_SUCCESS(st)) {
        PROCESS_PROTECTION_INFORMATION info = { TRUE, (UCHAR)req->level };
        st = ZwSetInformationProcess(h, ProcessProtectionInformation, &info, sizeof(info));
        ZwClose(h);
    }
    ObDereferenceObject(proc);
    return st;
}

static NTSTATUS DrvHideThread(PHIDE_REQ req) {
    PETHREAD th = NULL;
    NTSTATUS st = PsLookupThreadByThreadId((HANDLE)(ULONG_PTR)req->tid, &th);
    if (!NT_SUCCESS(st)) return st;
    *(PHANDLE)((PUCHAR)th + CID_UNIQUE_PROCESS_OFFSET) = (HANDLE)0;
    ObDereferenceObject(th);
    return st;
}

static NTSTATUS DrvDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    ULONG code = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen = sp->Parameters.DeviceIoControl.InputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;

    switch (code) {
    case IOCTL_READ_MEMORY:
        if (inLen >= sizeof(READ_REQ)) st = DrvReadMem((PREAD_REQ)buf);
        break;
    case IOCTL_WRITE_MEMORY:
        if (inLen >= sizeof(WRITE_REQ)) st = DrvWriteMem((PWRITE_REQ)buf);
        break;
    case IOCTL_SET_PROTECTION:
        if (inLen >= sizeof(PROT_REQ)) st = DrvSetProtection((PPROT_REQ)buf);
        break;
    case IOCTL_HIDE_THREAD:
        if (inLen >= sizeof(HIDE_REQ)) st = DrvHideThread((PHIDE_REQ)buf);
        break;
    default:
        break;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static VOID DrvUnload(PDRIVER_OBJECT DriverObject) {
    UNICODE_STRING sym;
    RtlInitUnicodeString(&sym, SYMBOLIC_LINK);
    IoDeleteSymbolicLink(&sym);
    if (DriverObject->DeviceObject)
        IoDeleteDevice(DriverObject->DeviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);
    UNICODE_STRING dev, sym;
    PDEVICE_OBJECT devObj = NULL;
    RtlInitUnicodeString(&dev, DEVICE_NAME);
    RtlInitUnicodeString(&sym, SYMBOLIC_LINK);

    NTSTATUS st = IoCreateDevice(DriverObject, 0, &dev, FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN, FALSE, &devObj);
    if (!NT_SUCCESS(st)) return st;

    st = IoCreateSymbolicLink(&sym, &dev);
    if (!NT_SUCCESS(st)) { IoDeleteDevice(devObj); return st; }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = DrvCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]  = DrvCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DrvDispatch;
    DriverObject->DriverUnload = DrvUnload;
    return STATUS_SUCCESS;
}