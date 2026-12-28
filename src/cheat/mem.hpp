#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <string>
#include <vector>

class Mem {
public:
    HANDLE hProcess = nullptr;
    DWORD pid = 0;
    uintptr_t base = 0;

    bool attach(const wchar_t* name) {
        pid = find_pid(name);
        if (!pid) return false;
        hProcess = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE |
                               PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
                               FALSE, pid);
        if (!hProcess) return false;
        base = module_base(pid, name);
        return base != 0;
    }

    void detach() {
        if (hProcess) { CloseHandle(hProcess); hProcess = nullptr; }
        pid = 0; base = 0;
    }

    template<typename T>
    T read(uintptr_t addr) const {
        T v{};
        ReadProcessMemory(hProcess, (LPCVOID)addr, &v, sizeof(T), nullptr);
        return v;
    }

    template<typename T>
    bool write(uintptr_t addr, T v) const {
        return WriteProcessMemory(hProcess, (LPVOID)addr, &v, sizeof(T), nullptr) != FALSE;
    }

    std::vector<uint8_t> read_bytes(uintptr_t addr, size_t n) const {
        std::vector<uint8_t> buf(n);
        ReadProcessMemory(hProcess, (LPCVOID)addr, buf.data(), n, nullptr);
        return buf;
    }

    static DWORD find_pid(const wchar_t* name) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return 0;
        PROCESSENTRY32W pe{ sizeof(pe) };
        DWORD found = 0;
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, name) == 0) { found = pe.th32ProcessID; break; }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        return found;
    }

    static uintptr_t module_base(DWORD pid, const wchar_t* name) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) return 0;
        MODULEENTRY32W me{ sizeof(me) };
        uintptr_t base = 0;
        if (Module32FirstW(snap, &me)) {
            do {
                if (_wcsicmp(me.szModule, name) == 0) {
                    base = (uintptr_t)me.modBaseAddr;
                    break;
                }
            } while (Module32NextW(snap, &me));
        }
        CloseHandle(snap);
        return base;
    }
};