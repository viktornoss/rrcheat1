#pragma once
// callers must have included <windows.h> (user) or <wdm.h> (kernel) first

#define IOCTL_READ_MEMORY       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_READ_DATA | FILE_WRITE_DATA)
#define IOCTL_WRITE_MEMORY      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_READ_DATA | FILE_WRITE_DATA)
#define IOCTL_SET_PROTECTION    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x802, METHOD_BUFFERED, FILE_READ_DATA | FILE_WRITE_DATA)
#define IOCTL_HIDE_THREAD       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x803, METHOD_BUFFERED, FILE_READ_DATA | FILE_WRITE_DATA)

typedef struct _READ_REQ {
    ULONG pid;
    ULONG pad;
    ULONG64 addr;
    ULONG size;
    ULONG pad2;
    ULONG64 out_ptr;
} READ_REQ, *PREAD_REQ;

typedef struct _WRITE_REQ {
    ULONG pid;
    ULONG pad;
    ULONG64 addr;
    ULONG size;
    ULONG pad2;
    ULONG64 in_ptr;
} WRITE_REQ, *PWRITE_REQ;

typedef struct _PROT_REQ {
    ULONG pid;
    ULONG level;
} PROT_REQ, *PPROT_REQ;

typedef struct _HIDE_REQ {
    ULONG tid;
    ULONG pad;
} HIDE_REQ, *PHIDE_REQ;