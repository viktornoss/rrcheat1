#pragma once
#include <windows.h>
#include <cstdint>
#include "../driver/EacBypassDrv.h"

namespace mem {
    inline HANDLE g_device = INVALID_HANDLE_VALUE;

    inline bool attach() {
        g_device = CreateFileW(L"\\\\.\\EacBypassDrv",
            GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        return g_device != INVALID_HANDLE_VALUE;
    }

    inline bool raw(ULONG pid, PVOID addr, PVOID buf, SIZE_T size, bool write) {
        RW_REQUEST req{ pid, addr, buf, size, 0 };
        DWORD bytes = 0;
        return DeviceIoControl(g_device,
            write ? IOCTL_WRITE_MEMORY : IOCTL_READ_MEMORY,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != 0
            && req.BytesTransferred == size;
    }

    inline bool read_bytes(ULONG pid, uintptr_t addr, void* buf, SIZE_T size) {
        return raw(pid, reinterpret_cast<PVOID>(addr), buf, size, false);
    }

    template <typename T>
    inline T read(ULONG pid, uintptr_t addr) {
        T out{};
        raw(pid, reinterpret_cast<PVOID>(addr), &out, sizeof(T), false);
        return out;
    }

    template <typename T>
    inline bool write(ULONG pid, uintptr_t addr, const T& value) {
        return raw(pid, reinterpret_cast<PVOID>(addr),
                   const_cast<T*>(&value), sizeof(T), true);
    }

    inline bool mouse_move(LONG dx, LONG dy) {
        MOUSE_MOVE_REQUEST req{ dx, dy };
        DWORD bytes = 0;
        return DeviceIoControl(g_device, IOCTL_MOUSE_MOVE,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != 0;
    }

    inline bool set_protection(ULONG pid, ULONG level) {
        PROTECTION_REQUEST req{ pid, level };
        DWORD bytes = 0;
        return DeviceIoControl(g_device, IOCTL_SET_PROCESS_PROTECTION,
            &req, sizeof(req), &req, sizeof(req), &bytes, nullptr) != 0;
    }

    inline void hide_driver() {
        DWORD bytes = 0;
        DeviceIoControl(g_device, IOCTL_HIDE_DRIVER, nullptr, 0, nullptr, 0, &bytes, nullptr);
    }
}

struct Vec3 { float x, y, z; };
