#pragma once
#include <windows.h>
#include "../shared/ioctl.h"

class DriverClient {
public:
    HANDLE hDevice = INVALID_HANDLE_VALUE;

    bool open() {
        hDevice = CreateFileW(L"\\\\.\\EacBypassDrv",
            GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        return hDevice != INVALID_HANDLE_VALUE;
    }

    void close() {
        if (hDevice != INVALID_HANDLE_VALUE) {
            CloseHandle(hDevice);
            hDevice = INVALID_HANDLE_VALUE;
        }
    }

    bool read_mem(DWORD pid, uintptr_t addr, void* buf, size_t size) {
        READ_REQ req{};
        req.pid = pid;
        req.addr = addr;
        req.size = (ULONG)size;
        req.out_ptr = (ULONG64)buf;
        DWORD bytes = 0;
        return DeviceIoControl(hDevice, IOCTL_READ_MEMORY,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != FALSE;
    }

    bool write_mem(DWORD pid, uintptr_t addr, void* buf, size_t size) {
        WRITE_REQ req{};
        req.pid = pid;
        req.addr = addr;
        req.size = (ULONG)size;
        req.in_ptr = (ULONG64)buf;
        DWORD bytes = 0;
        return DeviceIoControl(hDevice, IOCTL_WRITE_MEMORY,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != FALSE;
    }

    bool set_protection(DWORD pid, ULONG level) {
        PROT_REQ req{};
        req.pid = pid;
        req.level = level;
        DWORD bytes = 0;
        return DeviceIoControl(hDevice, IOCTL_SET_PROTECTION,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != FALSE;
    }

    bool hide_thread(ULONG tid) {
        HIDE_REQ req{};
        req.tid = tid;
        DWORD bytes = 0;
        return DeviceIoControl(hDevice, IOCTL_HIDE_THREAD,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != FALSE;
    }
};