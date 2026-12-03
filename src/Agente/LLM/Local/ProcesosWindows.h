/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#pragma once

// Equivalentes en Windows de lo que en POSIX se hace con kill(), nohup y
// "echo $!": saber si un proceso vive, terminarlo y lanzar llama-server en
// segundo plano con la salida en un log. Solo se incluye en Windows.
#ifdef _WIN32

#include <winsock2.h>
#include <windows.h>

#include <filesystem>
#include <string>

namespace funshi::agente::llm::win {

inline std::wstring aAncho(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

inline bool procesoVivo(int pid) {
    if (pid <= 0) return false;
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                           static_cast<DWORD>(pid));
    if (!h) return false;
    const bool vivo = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return vivo;
}

// Windows no tiene SIGTERM para procesos de consola sin ventana: se termina
// directamente y se espera hasta 3 s a que el sistema lo libere.
inline void terminarProceso(int pid) {
    if (pid <= 0) return;
    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!h) return;
    TerminateProcess(h, 1);
    WaitForSingleObject(h, 3000);
    CloseHandle(h);
}

// Lanza la linea de comandos en segundo plano, sin ventana, con stdout y
// stderr agregados al final de 'log'. Devuelve el PID o -1.
inline int lanzarEnSegundoPlano(const std::string& lineaComando,
                                const std::filesystem::path& cwd,
                                const std::filesystem::path& log) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE salida = CreateFileW(log.wstring().c_str(), FILE_APPEND_DATA,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (salida == INVALID_HANDLE_VALUE) return -1;
    HANDLE entrada = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = entrada;
    si.hStdOutput = salida;
    si.hStdError = salida;
    PROCESS_INFORMATION pi{};
    std::wstring linea = aAncho(lineaComando);
    const std::wstring dir = cwd.wstring();
    const BOOL ok = CreateProcessW(nullptr, linea.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr,
                                   dir.empty() ? nullptr : dir.c_str(), &si, &pi);
    CloseHandle(salida);
    if (entrada != INVALID_HANDLE_VALUE) CloseHandle(entrada);
    if (!ok) return -1;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(pi.dwProcessId);
}

}  // namespace funshi::agente::llm::win

#endif  // _WIN32
