#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <mssip.h>
#include <softpub.h>
#include <mssip.h>
#include <mscat.h>
#include <tlhelp32.h>
#include <cstdio>
#include <string>

#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "mssip32.lib")

#define IDR_DRIVER 103

namespace signer {

// --- testsigning check ---
inline bool testsigning_enabled() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\SystemStartOptions", 0,
        KEY_READ, &hKey) != ERROR_SUCCESS) return false;
    wchar_t buf[4096] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    bool on = false;
    if (RegQueryValueExW(hKey, nullptr, nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (wcsstr(buf, L"TESTSIGNING")) on = true;
    }
    RegCloseKey(hKey);
    return on;
}

inline bool enable_testsigning() {
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    wchar_t cmd[] = L"bcdedit /set testsigning on";
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exit_code == 0;
}

// --- generate self-signed code signing cert ---
inline PCCERT_CONTEXT generate_cert() {
    wchar_t subject[] = L"CN=RobRunCheat Self Sign";
    DWORD nameLen = 0;
    if (!CertStrToNameW(X509_ASN_ENCODING, subject, CERT_X500_NAME_STR, nullptr,
                        nullptr, &nameLen, nullptr)) return nullptr;
    BYTE* nameBuf = (BYTE*)malloc(nameLen);
    if (!nameBuf) return nullptr;
    if (!CertStrToNameW(X509_ASN_ENCODING, subject, CERT_X500_NAME_STR, nullptr,
                        nameBuf, &nameLen, nullptr)) { free(nameBuf); return nullptr; }
    CERT_NAME_BLOB nameBlob{ nameLen, nameBuf };

    CRYPT_KEY_PROV_INFO keyInfo{};
    keyInfo.pwszContainerName = (LPWSTR)L"RobRunCheatKey";
    keyInfo.pwszProvName       = (LPWSTR)MS_ENHANCED_PROV_W;
    keyInfo.dwProvType         = PROV_RSA_FULL;
    keyInfo.dwKeySpec          = AT_SIGNATURE;

    PCCERT_CONTEXT cert = CertCreateSelfSignCertificate(
        0, &nameBlob, 0, &keyInfo, nullptr, nullptr, nullptr, nullptr);
    free(nameBuf);
    return cert;
}

// --- install cert into LocalMachine\Root + TrustedPublisher ---
inline bool install_cert(PCCERT_CONTEXT cert) {
    const wchar_t* stores[] = { L"Root", L"TrustedPublisher" };
    for (auto s : stores) {
        HCERTSTORE h = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
            CERT_SYSTEM_STORE_LOCAL_MACHINE, s);
        if (!h) return false;
        bool ok = CertAddCertificateContextToStore(h, cert, CERT_STORE_ADD_REPLACE_EXISTING, nullptr) != FALSE;
        CertCloseStore(h, 0);
        if (!ok) return false;
    }
    return true;
}

// --- sign a .sys file with the cert ---
inline bool sign_driver(const wchar_t* sys_path, PCCERT_CONTEXT cert) {
    HCERTSTORE memStore = CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, 0, nullptr);
    if (!memStore) return false;
    CertAddCertificateContextToStore(memStore, cert, CERT_STORE_ADD_ALWAYS, nullptr);

    SIGNER_CERT signerCert{};
    signerCert.cbSize = sizeof(SIGNER_CERT);
    signerCert.dwCertChoice = SIGNER_CERT_STORE;
    signerCert.hCertStore = memStore;

    HRESULT hr = SignerSign(
        SIGNER_SUBJECT_FILE,
        sys_path,
        SIGNER_CERT_STORE,
        &signerCert,
        SIGNER_NO_UI,
        nullptr,
        nullptr,
        nullptr);

    CertCloseStore(memStore, 0);
    return SUCCEEDED(hr);
}

// --- write driver from resource to temp ---
inline bool extract_driver(const std::wstring& out_path) {
    HMODULE self = GetModuleHandleW(nullptr);
    HRSRC res = FindResourceW(self, MAKEINTRESOURCEW(IDR_DRIVER), RT_RCDATA);
    if (!res) return false;
    HGLOBAL h = LoadResource(self, res);
    if (!h) return false;
    DWORD size = SizeofResource(self, res);
    void* data = LockResource(h);
    if (!data || !size) return false;

    FILE* f = _wfopen(out_path.c_str(), L"wb");
    if (!f) return false;
    fwrite(data, 1, size, f);
    fclose(f);
    return true;
}

// --- write service registry entries ---
inline bool install_service(const std::wstring& sys_path) {
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Services\\EacBypassDrv",
        0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        return false;

    DWORD type = 1; // SERVICE_KERNEL_DRIVER
    RegSetValueExW(hKey, L"Type", 0, REG_DWORD, (LPBYTE)&type, sizeof(type));

    std::wstring imagePath = L"\\??\\" + sys_path;
    RegSetValueExW(hKey, L"ImagePath", 0, REG_SZ,
        (LPBYTE)imagePath.c_str(), (DWORD)((imagePath.size() + 1) * sizeof(wchar_t)));

    DWORD start = 3; // SERVICE_DEMAND_START
    RegSetValueExW(hKey, L"Start", 0, REG_DWORD, (LPBYTE)&start, sizeof(start));

    DWORD errCtrl = 1;
    RegSetValueExW(hKey, L"ErrorControl", 0, REG_DWORD, (LPBYTE)&errCtrl, sizeof(errCtrl));

    RegCloseKey(hKey);
    return true;
}

// --- load driver via NtLoadDriver ---
inline bool load_driver_service() {
    typedef LONG NTSTATUS;
typedef struct _UNICODE_STRING { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } UNICODE_STRING, *PUNICODE_STRING;
inline void RtlInitUnicodeString(PUNICODE_STRING dst, PCWSTR src) {
    if (!src) { dst->Length = dst->MaximumLength = 0; dst->Buffer = nullptr; return; }
    size_t n = wcslen(src);
    dst->Length = (USHORT)(n * sizeof(wchar_t));
    dst->MaximumLength = (USHORT)((n + 1) * sizeof(wchar_t));
    dst->Buffer = (PWSTR)src;
}
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
typedef NTSTATUS (NTAPI* NtLoadDriver_t)(PUNICODE_STRING);
    NtLoadDriver_t pLoad = (NtLoadDriver_t)GetProcAddress(
        GetModuleHandleW(L"ntdll.dll"), "NtLoadDriver");
    if (!pLoad) return false;

    UNICODE_STRING svcName;
    RtlInitUnicodeString(&svcName,
        L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\EacBypassDrv");
    NTSTATUS st = pLoad(&svcName);
    return NT_SUCCESS(st) || st == 0xC000010E; // STATUS_IMAGE_ALREADY_LOADED
}

// --- one-shot: sign + install + load ---
inline bool bootstrap_driver(std::wstring& out_sys_path) {
    // 1. check testsigning
    if (!testsigning_enabled()) {
        enable_testsigning();
        MessageBoxW(nullptr,
            L"A testsigning engedelyezve lett.\n\n"
            L"Ujrainditas szukseges. Inditsd ujra a gepet, majd futtasd ujra az exe-t.",
            L"RobRunCheat", MB_ICONINFORMATION);
        return false;
    }

    // 2. extract driver
    wchar_t temp_root[MAX_PATH];
    GetTempPathW(MAX_PATH, temp_root);
    wchar_t folder[MAX_PATH];
    swprintf(folder, MAX_PATH, L"%sRobRun_%lu", temp_root, GetCurrentProcessId());
    CreateDirectoryW(folder, nullptr);
    out_sys_path = std::wstring(folder) + L"\\EacBypassDrv.sys";
    if (!extract_driver(out_sys_path)) return false;

    // 3. generate + install cert
    PCCERT_CONTEXT cert = generate_cert();
    if (!cert) return false;
    if (!install_cert(cert)) { CertFreeCertificateContext(cert); return false; }

    // 4. sign driver
    sign_driver(out_sys_path.c_str(), cert);
    CertFreeCertificateContext(cert);

    // 5. install service
    if (!install_service(out_sys_path)) return false;

    // 6. load
    if (!load_driver_service()) return false;

    return true;
}

} // namespace signer

