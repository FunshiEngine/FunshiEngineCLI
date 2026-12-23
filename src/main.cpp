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
// Front-end de línea de comandos. Su única responsabilidad es parsear argv,
// leer la solicitud JSON (stdin o archivo), delegar en el núcleo
// (ejecutarSolicitud) y escribir la respuesta a stdout con el código de
// salida correspondiente. Toda la lógica de comandos vive en src/Comandos y
// src/Nucleo, de modo que una UI de escritorio puede llamar al núcleo sin
// pasar por este archivo.
#include "Agente/LLM/Config/LlmConfig.h"
#include "VersionCLI.h"
#include "Agente/LLM/Cliente/HttpDescarga.h"
#include "Nucleo/CatalogoComandos.h"
#include "Nucleo/LineaComando.h"
#include "Nucleo/NucleoCLI.h"
#include "Nucleo/Registro.h"
#include "Nucleo/Respuesta.h"
#include "Nucleo/Solicitud.h"
#include "Proyectos/CarpetaDatos.h"
#include "Tui/InterfazTui.h"
#include "Util/LogCrash.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

// Escribe la respuesta a stdout en una sola línea.
void imprimirJson(const funshi::Respuesta& respuesta) {
    std::cout << respuesta.aTexto() << '\n';
}

// Construye una respuesta de error de uso (no se registra) y la imprime,
// devolviendo el código de salida indicado.
int errorUso(const std::string& codigo, const std::string& mensaje,
             int codigoSalida) {
    funshi::registrarErrorUso(codigo, mensaje);
    imprimirJson(funshi::Respuesta::fallo(codigo, mensaje));
    return codigoSalida;
}

}  // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // Evita que subprocesos lanzados con herencia de handles (como el daemon
    // persistente de adb) hereden las tuberías stdout/stderr del llamador
    // (CTest, editor o scripts) y bloqueen su cierre al terminar FunshiCLI.
    for (DWORD stdId : {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
        HANDLE h = GetStdHandle(stdId);
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
        }
    }
#endif
    funshi::util::instalarManejadorCrash();
    // --data-dir debe aplicarse antes que cualquier resolución de proyectos y
    // tiene prioridad sobre la configuración guardada y FUNSHI_DATA_DIR.
    std::string carpetaDatosFlag;
    for (int i = 1; i < argc; ++i) {
        const std::string argumento(argv[i]);
        if (argumento == "--data-dir") {
            if (i + 1 >= argc) {
                return errorUso("invalid_arguments", "--data-dir requiere una ruta", 2);
            }
            carpetaDatosFlag = argv[++i];
        }
    }
    // Aplicar rutas configuradas/persistidas antes de cualquier operación que
    // pueda resolver ubicaciones (proyectos, modelos, etc.).
    {
        auto cfg = funshi::agente::llm::LlmConfig::load();
        if (!carpetaDatosFlag.empty()) {
            std::error_code ec;
            auto absoluta = std::filesystem::absolute(carpetaDatosFlag, ec);
            funshi::fijarCarpetaDatosForzada(ec ? carpetaDatosFlag : absoluta.string());
        }
        cfg.aplicarRutasEntorno();
    }
    // Publica la ubicacion de FunshiCLI en <FUNSHI_HOME>/registry/cli.json
    // para autodescubrimiento desde FunshiEngineMCP y FunshiEngineAI.
    funshi::registrarCliEnEcosistema();
    // cURL debe inicializarse una vez antes de que existan hilos de red.
    funshi::agente::llm::http::inicializarCurl();

    // Ayuda y versión en prosa (sin JSON) para uso interactivo.
    if (argc == 2) {
        const std::string argumento(argv[1]);
        if (argumento == "help" || argumento == "--help" || argumento == "-h") {
            std::cout << funshi::textoAyuda();
            return 0;
        }
        if (argumento == "version" || argumento == "--version") {
            std::cout << FUNSHI_VERSION << '\n';
            return 0;
        }
    }

    // Parseo de argumentos de línea de comandos.
    std::string archivoSolicitud;
    std::string rutaProyecto;
    std::string escenaFlag;
    std::string comandoDirecto;
    std::vector<funshi::Token> tokensDirectos;
    bool stdinSolicitud = false;
    bool modoServeJsonl = false;
    bool modoTui = false;
    bool modoChat = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argumento(argv[i]);
        if (argumento == "--project" && i + 1 < argc) {
            rutaProyecto = argv[++i];
        } else if (argumento == "--scene" && i + 1 < argc) {
            escenaFlag = argv[++i];
        } else if (argumento == "--data-dir" && i + 1 < argc) {
            ++i;  // ya aplicado al arranque
        } else if (argumento == "--request") {
            stdinSolicitud = true;
        } else if (argumento == "--serve-jsonl") {
            modoServeJsonl = true;
        } else if (argumento == "--request-file" && i + 1 < argc) {
            archivoSolicitud = argv[++i];
        } else if (argumento == "--tui") {
            modoTui = true;
        } else if (argumento == "--chat") {
            modoChat = true;
        } else if (comandoDirecto.empty() && !argumento.empty() && argumento[0] != '-' &&
                   funshi::comandoDesdeTexto(argumento) != funshi::ComandoCLI::Desconocido) {
            comandoDirecto = argumento;
            tokensDirectos.push_back({argumento, false});
        } else if (!comandoDirecto.empty()) {
            // Si el valor viene envuelto explícitamente en comillas internas (ej. text='"123"'),
            // quitamos las comillas del valor y marcamos el token como texto literal.
            funshi::Token tok{argumento, false};
            const std::size_t eq = argumento.find('=');
            if (eq != std::string::npos && eq + 2 < argumento.size()) {
                const char primero = argumento[eq + 1];
                const char ultimo = argumento.back();
                if ((primero == '"' && ultimo == '"') || (primero == '\'' && ultimo == '\'')) {
                    tok.texto = argumento.substr(0, eq + 1) +
                                argumento.substr(eq + 2, argumento.size() - eq - 3);
                    tok.entrecomillado = true;
                }
            }
            tokensDirectos.push_back(std::move(tok));
        } else {
            return errorUso("invalid_arguments",
                            "Argumento no reconocido o incompleto: " + argumento, 2);
        }
    }
    if (modoServeJsonl) {
        if (modoTui || modoChat || stdinSolicitud || !archivoSolicitud.empty() || !comandoDirecto.empty()) {
            return errorUso("invalid_arguments",
                            "--serve-jsonl no puede combinarse con --tui, --chat, --request, --request-file ni comandos directos", 2);
        }
        std::string linea;
        while (std::getline(std::cin, linea)) {
            if (!linea.empty() && linea.back() == '\r') linea.pop_back();
            const std::size_t primero = linea.find_first_not_of(" \t");
            if (primero == std::string::npos) continue;
            nlohmann::json jsonLinea;
            try {
                jsonLinea = nlohmann::json::parse(linea);
            } catch (const nlohmann::json::exception& ex) {
                imprimirJson(funshi::Respuesta::fallo("invalid_json", ex.what()));
                std::cout.flush();
                continue;
            }
            if (!jsonLinea.is_object() || !jsonLinea.contains("command") ||
                !jsonLinea["command"].is_string()) {
                funshi::Respuesta resp = funshi::Respuesta::fallo(
                    "invalid_request", "La solicitud requiere un campo command de tipo string");
                if (jsonLinea.is_object() && jsonLinea.contains("id")) resp.id = jsonLinea["id"];
                imprimirJson(resp);
                std::cout.flush();
                continue;
            }
            funshi::Solicitud sol;
            sol.comando = jsonLinea["command"].get<std::string>();
            sol.argumentos = jsonLinea.value("args", nlohmann::json::object());
            if (!sol.argumentos.is_object()) {
                funshi::Respuesta resp = funshi::Respuesta::fallo(
                    "invalid_request", "args debe ser un objeto JSON");
                if (jsonLinea.contains("id")) resp.id = jsonLinea["id"];
                imprimirJson(resp);
                std::cout.flush();
                continue;
            }
            sol.rutaProyecto = rutaProyecto;
            sol.escena = escenaFlag;
            if (jsonLinea.contains("id")) sol.id = jsonLinea["id"];
            funshi::ResultadoComando res = funshi::ejecutarSolicitud(sol);
            if (res.respuesta.id == std::nullopt && sol.id.has_value()) {
                res.respuesta.id = sol.id;
            }
            imprimirJson(res.respuesta);
            std::cout.flush();
        }
        return 0;
    }
    // La TUI toma la terminal completa y no admite solicitud adjunta.
    if (modoTui) {
        if (stdinSolicitud || !archivoSolicitud.empty() || !comandoDirecto.empty()) {
            return errorUso("invalid_arguments",
                            "--tui no puede combinarse con --request, --request-file ni comandos directos", 2);
        }
        // Sin terminal interactiva la TUI no tendría ninguna entrada: se
        // informa en vez de abrir una pantalla que no se puede manejar.
        const std::string errorEntrada = funshi::errorDeEntradaTui();
        if (!errorEntrada.empty()) {
            return errorUso("tui_terminal_unavailable", errorEntrada, 2);
        }
        return funshi::ejecutarTui();
    }
    // El chat interactivo con Silvy toma la terminal completa y no admite
    // solicitud adjunta.
    if (modoChat) {
        if (stdinSolicitud || !archivoSolicitud.empty() || !comandoDirecto.empty()) {
            return errorUso("invalid_arguments",
                            "--chat no puede combinarse con --request, --request-file ni comandos directos", 2);
        }
        return funshi::ejecutarTui(4);  // Sección Chat Silvy en la TUI
    }
    if (!comandoDirecto.empty()) {
        if (stdinSolicitud || !archivoSolicitud.empty()) {
            return errorUso("invalid_arguments",
                            "No se puede combinar un comando directo con --request o --request-file", 2);
        }
        funshi::Solicitud solicitud;
        solicitud.comando = comandoDirecto;
        solicitud.argumentos = nlohmann::json::object();
        solicitud.rutaProyecto = rutaProyecto;
        solicitud.escena = escenaFlag;
        std::string errorArgs;
        if (!funshi::construirArgumentos(tokensDirectos, solicitud.argumentos, errorArgs)) {
            return errorUso("invalid_arguments", errorArgs, 2);
        }
        funshi::ResultadoComando resultado = funshi::ejecutarSolicitud(solicitud);
        imprimirJson(resultado.respuesta);
        return resultado.codigoSalida;
    }
    if (stdinSolicitud == !archivoSolicitud.empty()) {
        return errorUso("invalid_arguments",
                        "Indica exactamente una fuente: --request, --request-file o un <comando> [clave=valor ...]", 2);
    }

    // Lectura de la solicitud.
    std::string textoSolicitud;
    if (stdinSolicitud) {
        textoSolicitud.assign(std::istreambuf_iterator<char>(std::cin),
                              std::istreambuf_iterator<char>());
    } else {
        std::ifstream entrada(archivoSolicitud, std::ios::binary);
        if (!entrada) {
            return errorUso("request_file_unavailable",
                            "No se pudo leer el archivo de solicitud", 2);
        }
        textoSolicitud.assign(std::istreambuf_iterator<char>(entrada),
                              std::istreambuf_iterator<char>());
    }

    nlohmann::json jsonSolicitud;
    try {
        jsonSolicitud = nlohmann::json::parse(textoSolicitud);
    } catch (const nlohmann::json::exception& excepcion) {
        return errorUso("invalid_json", excepcion.what(), 2);
    }
    // Un archivo/stin con un array de pedidos o con {requests:[...]} es un lote:
    // se envuelve en el comando batch sin exigir al cliente construirlo.
    if (jsonSolicitud.is_array()) {
        jsonSolicitud = {{"command", "batch"}, {"args", {{"requests", jsonSolicitud}}}};
    } else if (jsonSolicitud.is_object() && !jsonSolicitud.contains("command") &&
               jsonSolicitud.contains("requests")) {
        nlohmann::json lote = jsonSolicitud;
        jsonSolicitud = {{"command", "batch"}, {"args", std::move(lote)}};
    }
    if (!jsonSolicitud.is_object() || !jsonSolicitud.contains("command") ||
        !jsonSolicitud["command"].is_string()) {
        return errorUso("invalid_request",
                        "La solicitud requiere un campo command de tipo string", 2);
    }

    funshi::Solicitud solicitud;
    solicitud.comando = jsonSolicitud["command"].get<std::string>();
    solicitud.argumentos = jsonSolicitud.value("args", nlohmann::json::object());
    if (!solicitud.argumentos.is_object()) {
        return errorUso("invalid_request", "args debe ser un objeto JSON", 2);
    }
    solicitud.rutaProyecto = rutaProyecto;
    solicitud.escena = escenaFlag;
    if (jsonSolicitud.contains("id")) {
        solicitud.id = jsonSolicitud["id"];
    }

    // Delegar en el núcleo y escribir la respuesta con su código de salida.
    funshi::ResultadoComando resultado = funshi::ejecutarSolicitud(solicitud);
    if (resultado.respuesta.id == std::nullopt && solicitud.id.has_value()) {
        resultado.respuesta.id = solicitud.id;
    }
    imprimirJson(resultado.respuesta);
    return resultado.codigoSalida;
}
