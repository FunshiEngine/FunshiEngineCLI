/*
    FunshiEngineCLI - CLI de automación del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.

    SPDX-License-Identifier: Apache-2.0
*/
#include "Proyectos/LanzarMotor.h"

#include <cstring>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace funshi {

namespace fs = std::filesystem;

#ifdef _WIN32

namespace {

std::wstring ancho(const std::string& texto) {
    if (texto.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0);
    std::wstring salida(static_cast<std::size_t>(n > 0 ? n - 1 : 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, salida.data(), n);
    return salida;
}

// Comillas de CommandLineToArgvW: las barras antes de una comilla se duplican.
std::wstring citar(const std::wstring& arg) {
    std::wstring salida = L"\"";
    std::size_t barras = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++barras;
            continue;
        }
        salida.append(c == L'"' ? barras * 2 + 1 : barras, L'\\');
        barras = 0;
        salida.push_back(c);
    }
    salida.append(barras * 2, L'\\');
    salida.push_back(L'"');
    return salida;
}

}  // namespace

bool lanzarDesacoplado(const PedidoLanzamiento& pedido, long long& pid, std::string& error) {
    const std::wstring exe = ancho(pedido.ejecutable);
    std::wstring linea = citar(exe);
    for (const std::string& arg : pedido.argumentos) linea += L" " + citar(ancho(arg));
    const std::wstring carpeta = fs::path(exe).parent_path().wstring();

    // El hijo hereda el entorno: FUNSHI_DATA_DIR se fija un momento en este
    // proceso y se restaura despues.
    wchar_t previo[32768];
    const DWORD largoPrevio = GetEnvironmentVariableW(L"FUNSHI_DATA_DIR", previo, 32768);
    SetEnvironmentVariableW(L"FUNSHI_DATA_DIR", ancho(pedido.raizDatos).c_str());

    STARTUPINFOW inicio{};
    inicio.cb = sizeof(inicio);
    PROCESS_INFORMATION info{};
    const BOOL ok = CreateProcessW(exe.c_str(), linea.data(), nullptr, nullptr, FALSE,
                                   DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr,
                                   carpeta.empty() ? nullptr : carpeta.c_str(), &inicio, &info);
    const DWORD codigo = GetLastError();
    SetEnvironmentVariableW(L"FUNSHI_DATA_DIR", largoPrevio > 0 ? previo : nullptr);
    if (!ok) {
        error = "CreateProcess fallo (codigo " + std::to_string(codigo) + ")";
        return false;
    }
    pid = static_cast<long long>(info.dwProcessId);
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return true;
}

#else

bool lanzarDesacoplado(const PedidoLanzamiento& pedido, long long& pid, std::string& error) {
    // Todo lo que necesita el hijo se arma antes del fork: despues solo se
    // usan llamadas seguras (la TUI tiene hilos).
    std::vector<std::string> textos;
    textos.push_back(pedido.ejecutable);
    textos.insert(textos.end(), pedido.argumentos.begin(), pedido.argumentos.end());
    std::vector<char*> argv;
    for (std::string& t : textos) argv.push_back(t.data());
    argv.push_back(nullptr);

    std::vector<std::string> entorno;
    for (char** e = environ; e && *e; ++e)
        if (std::strncmp(*e, "FUNSHI_DATA_DIR=", 16) != 0) entorno.emplace_back(*e);
    if (!pedido.raizDatos.empty()) entorno.push_back("FUNSHI_DATA_DIR=" + pedido.raizDatos);
    std::vector<char*> envp;
    for (std::string& e : entorno) envp.push_back(e.data());
    envp.push_back(nullptr);
    const std::string carpeta = fs::path(pedido.ejecutable).parent_path().string();

    // El canal trae el pid del nieto y, si execve falla, su errno (negativo).
    // Se cierra solo al ejecutar (O_CLOEXEC): fin de archivo = arranco.
    int canal[2];
    if (pipe2(canal, O_CLOEXEC) != 0) {
        error = std::string("pipe: ") + std::strerror(errno);
        return false;
    }
    const pid_t hijo = fork();
    if (hijo < 0) {
        error = std::string("fork: ") + std::strerror(errno);
        close(canal[0]);
        close(canal[1]);
        return false;
    }
    if (hijo == 0) {
        close(canal[0]);
        setsid();
        const pid_t nieto = fork();
        if (nieto != 0) {
            long long valor = nieto;
            if (nieto < 0) valor = -static_cast<long long>(errno);
            (void)!write(canal[1], &valor, sizeof(valor));
            _exit(0);
        }
        if (!carpeta.empty()) (void)!chdir(carpeta.c_str());
        const int nulo = open("/dev/null", O_RDWR);
        if (nulo >= 0) {
            dup2(nulo, 0);
            dup2(nulo, 1);
            dup2(nulo, 2);
        }
        execve(argv[0], argv.data(), envp.data());
        long long valor = -static_cast<long long>(errno);
        (void)!write(canal[1], &valor, sizeof(valor));
        _exit(127);
    }
    close(canal[1]);
    int estado = 0;
    waitpid(hijo, &estado, 0);
    long long nieto = 0, fallo = 0;
    const bool hayPid = read(canal[0], &nieto, sizeof(nieto)) == static_cast<ssize_t>(sizeof(nieto));
    const bool hayFallo = read(canal[0], &fallo, sizeof(fallo)) == static_cast<ssize_t>(sizeof(fallo));
    close(canal[0]);
    if (!hayPid || nieto <= 0) {
        error = std::string("fork: ") + std::strerror(hayPid ? static_cast<int>(-nieto) : EIO);
        return false;
    }
    if (hayFallo) {
        error = std::string("No se pudo ejecutar ") + pedido.ejecutable + ": " +
                std::strerror(static_cast<int>(-fallo));
        return false;
    }
    pid = nieto;
    return true;
}

#endif

}  // namespace funshi
