#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <mssip.h>
#include <string>
#include <vector>
#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "mssip32.lib")

namespace signer {

inline bool testsigning_enabled() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\SystemStartOptions",
        0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    wchar_t buf[4096] = {};
    DWORD size = sizeof(buf), type = 0;
    bool on = false;
    if (RegQueryValueExW(hKey, nullptr, nullptr, &type,
        (LPBYTE)buf, &size) == ERROR_SUCCESS) {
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

inline PCCERT_CONTEXT generate_cert() {
    wchar_t subject[] = L"CN=RobRunCheat Self Sign";
    DWORD nameLen = 0;
    if (!CertStrToNameW(X509_ASN_ENCODING, subject, CERT_X500_NAME_STR,
        nullptr, nullptr, &nameLen, nullptr))
        return nullptr;
    std::vector<BYTE> nameBuf(nameLen);
    if (!CertStrToNameW(X509_ASN_ENCODING, subject, CERT_X500_NAME_STR,
        nullptr, nameBuf.data(), &nameLen, nullptr))
        return nullptr;
    CERT_NAME_BLOB nameBlob{ nameLen, nameBuf.data() };
    CRYPT_KEY_PROV_INFO keyInfo{};
    keyInfo.pwszContainerName = (LPWSTR)L"RobRunCheatKey";
    keyInfo.pwszProvName = (LPWSTR)MS_ENHANCED_PROV_W;
    keyInfo.dwProvType = PROV_RSA_FULL;
    keyInfo.dwKeySpec = AT_SIGNATURE;
    return CertCreateSelfSignCertificate(0, &nameBlob, 0, &keyInfo,
        nullptr, nullptr, nullptr, nullptr);
}

inline bool install_cert(PCCERT_CONTEXT cert) {
    const wchar_t* stores[] = { L"Root", L"TrustedPublisher" };
    for (auto s : stores) {
        HCERTSTORE h = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
            CERT_SYSTEM_STORE_LOCAL_MACHINE, s);
        if (!h) return false;
        bool ok = CertAddCertificateContextToStore(h, cert,
            CERT_STORE_ADD_REPLACE_EXISTING, nullptr) != FALSE;
        CertCloseStore(h, 0);
        if (!ok) return false;
    }
    return true;
}

inline bool sign_driver(const std::wstring& sysPath) {
    PCCERT_CONTEXT cert = generate_cert();
    if (!cert) return false;
    bool ok = install_cert(cert);
    CertFreeCertificateContext(cert);
    if (!ok) return false;

    SIGNER_SIGN_EX2_PARAMS params{};
    params.dwFlags = 0;
    params.pwszObjPath = sysPath.c_str();
    params.pwszFileName = sysPath.c_str();
    params.pSignerInfo = nullptr;
    params.pszHashAlgorithm = L"2.16.840.1.101.3.4.2.1";
    params.dwCertEncodingType = X509_ASN_ENCODING | PKCS_7_ASN_ENCODING;
    params.pwszSigningCertSubjectName = L"RobRunCheat Self Sign";

    HRESULT hr = SignerSignEx2(&params, nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr);
    return SUCCEEDED(hr);
}

} // namespace signer