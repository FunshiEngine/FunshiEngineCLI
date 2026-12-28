/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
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
#include "Comandos/ComandosControlEditor.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/UbicacionMotor.h>
#include <Red/SocketUdp.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <cerrno>
#include <signal.h>
#endif

#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"

namespace funshi {

namespace fs = std::filesystem;

namespace {

constexpr int kProtocoloSoportado = 1;
constexpr int kTimeoutPorDefectoMs = 5000;
constexpr int kTimeoutMaximoMs = 600000;
constexpr int kTamanoMaximoRespuesta = 64 * 1024;

// El proceso que publico el registro sigue vivo. En Windows no se comprueba:
// si el editor ya no esta, el pedido termina por timeout.
bool procesoVivo(long pid) {
    if (pid <= 0) return true;
#ifdef _WIN32
    return true;
#else
    return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
}

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

// Lista de nombres: arreglo de textos, un texto o "W,A,LEFT_SHIFT".
bool leerLista(const nlohmann::json& args, const char* campo, nlohmann::json& salida,
               std::string& error) {
    salida = nlohmann::json::array();
    const auto it = args.find(campo);
    if (it == args.end() || it->is_null()) return true;
    if (it->is_string()) {
        std::stringstream ss(it->get<std::string>());
        std::string parte;
        while (std::getline(ss, parte, ',')) {
            parte.erase(0, parte.find_first_not_of(" \t"));
            parte.erase(parte.find_last_not_of(" \t") + 1);
            if (!parte.empty()) salida.push_back(parte);
        }
        return true;
    }
    if (it->is_array()) {
        for (const auto& v : *it) {
            if (!v.is_string()) {
                error = std::string(campo) + " tiene que ser una lista de nombres de tecla";
                return false;
            }
            salida.push_back(v);
        }
        return true;
    }
    error = std::string(campo) + " tiene que ser una lista de nombres de tecla";
    return false;
}

bool leerEntero(const nlohmann::json& args, const char* campo, int minimo, int maximo, int& valor,
                std::string& error) {
    const auto it = args.find(campo);
    if (it == args.end() || it->is_null()) return true;
    long long v = 0;
    if (it->is_number_integer()) {
        v = it->get<long long>();
    } else if (it->is_string()) {
        try {
            std::size_t usados = 0;
            v = std::stoll(it->get<std::string>(), &usados);
            if (usados != it->get<std::string>().size()) throw std::invalid_argument(campo);
        } catch (const std::exception&) {
            error = std::string(campo) + " tiene que ser un entero";
            return false;
        }
    } else {
        error = std::string(campo) + " tiene que ser un entero";
        return false;
    }
    if (v < minimo || v > maximo) {
        error = std::string(campo) + " tiene que estar entre " + std::to_string(minimo) + " y " +
                std::to_string(maximo);
        return false;
    }
    valor = static_cast<int>(v);
    return true;
}

bool leerNumero(const nlohmann::json& args, const char* campo, nlohmann::json& destino,
                std::string& error) {
    const auto it = args.find(campo);
    if (it == args.end() || it->is_null()) return true;
    if (it->is_number()) {
        destino[campo] = it->get<double>();
        return true;
    }
    if (it->is_string()) {
        try {
            std::size_t usados = 0;
            const double v = std::stod(it->get<std::string>(), &usados);
            if (usados == it->get<std::string>().size()) {
                destino[campo] = v;
                return true;
            }
        } catch (const std::exception&) {
        }
    }
    error = std::string(campo) + " tiene que ser un numero";
    return false;
}

std::string idPedido() {
    std::random_device azar;
    return std::to_string(azar()) + "-" + std::to_string(azar());
}

// Ruta de la captura: absoluta tal cual; relativa, contra la carpeta del
// proyecto si se indico project, o contra el directorio actual.
bool resolverSalida(const nlohmann::json& args, std::string& ruta, std::string& error) {
    const auto it = args.find("output");
    if (it == args.end() || !it->is_string() || it->get<std::string>().empty()) {
        error = "falta output (ruta del .png)";
        return false;
    }
    fs::path salida(it->get<std::string>());
    if (salida.extension() != ".png") salida += ".png";
    if (!salida.is_absolute()) {
        std::string proyecto = args.value("project", std::string());
        if (!proyecto.empty()) {
            ProjectManager::Proyecto p;
            if (!resolverProyectoPorNombreODirectorio(proyecto, p, error)) return false;
            salida = fs::path(p.ruta) / salida;
        } else {
            std::error_code ec;
            salida = fs::absolute(salida, ec);
        }
    }
    ruta = salida.lexically_normal().string();
    return true;
}

}  // namespace

bool leerConexionEditor(const std::string& archivo, ConexionEditor& conexion, std::string& error) {
    error.clear();
    std::ifstream entrada(archivo);
    if (!entrada) {
        error = "no hay un editor con canal de control abierto (falta " + archivo + ")";
        return false;
    }
    const nlohmann::json j = nlohmann::json::parse(entrada, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("port") || !j["port"].is_number_integer() ||
        !j.contains("token") || !j["token"].is_string()) {
        error = "el registro del canal de control no se entiende: " + archivo;
        return false;
    }
    const long long puerto = j["port"].get<long long>();
    if (puerto <= 0 || puerto > 65535) {
        error = "puerto invalido en " + archivo;
        return false;
    }
    conexion.puerto = static_cast<std::uint16_t>(puerto);
    conexion.token = j["token"].get<std::string>();
    conexion.host = j.value("host", std::string("127.0.0.1"));
    conexion.pid = j.value("pid", 0L);
    conexion.protocolo = j.value("protocol", 1);
    return true;
}

ResultadoComando controlEditor(const std::string& comandoCli, const nlohmann::json& argumentosIn) {
    const nlohmann::json argumentos = argumentosIn.is_object() ? argumentosIn : nlohmann::json::object();
    const std::string cmd = comandoCli.rfind("editor.", 0) == 0 ? comandoCli.substr(7) : comandoCli;
    std::string error;

    // Argumentos de cada comando -> pedido del protocolo.
    nlohmann::json args = nlohmann::json::object();
    int timeoutMs = kTimeoutPorDefectoMs;
    if (cmd == "step") {
        int cuadros = 1;
        if (!leerEntero(argumentos, "frames", 1, 10000, cuadros, error)) return falloUso(error);
        args["frames"] = cuadros;
        // A 60 cuadros por segundo, con margen.
        timeoutMs = std::max(kTimeoutPorDefectoMs, 2000 + cuadros * 50);
    } else if (cmd == "keys") {
        nlohmann::json mantener, soltar, pulsar;
        if (!leerLista(argumentos, "hold", mantener, error) ||
            !leerLista(argumentos, "release", soltar, error) ||
            !leerLista(argumentos, "tap", pulsar, error))
            return falloUso(error);
        const bool soltarTodo = argumentos.value("releaseAll", false);
        if (mantener.empty() && soltar.empty() && pulsar.empty() && !soltarTodo)
            return falloUso("falta hold, tap, release o releaseAll");
        if (!mantener.empty()) args["hold"] = mantener;
        if (!soltar.empty()) args["release"] = soltar;
        if (!pulsar.empty()) args["tap"] = pulsar;
        if (soltarTodo) args["releaseAll"] = true;
    } else if (cmd == "mouse") {
        if (!leerNumero(argumentos, "dx", args, error) || !leerNumero(argumentos, "dy", args, error) ||
            !leerNumero(argumentos, "x", args, error) || !leerNumero(argumentos, "y", args, error))
            return falloUso(error);
        if (args.contains("x") != args.contains("y")) {
            return falloUso("x e y deben indicarse juntos");
        }
        if (argumentos.contains("widget") && !argumentos["widget"].is_null()) {
            if (!argumentos["widget"].is_string() || argumentos["widget"].get<std::string>().empty()) {
                return falloUso("widget debe ser un texto no vacio");
            }
            args["widget"] = argumentos["widget"].get<std::string>();
        }
        if (argumentos.contains("button")) args["button"] = argumentos["button"];
        if (argumentos.contains("action")) args["action"] = argumentos["action"];
        if (args.empty()) return falloUso("falta dx/dy, x/y, widget o button");
    } else if (cmd == "screenshot") {
        std::string ruta;
        if (!resolverSalida(argumentos, ruta, error)) return falloUso(error);
        args["path"] = ruta;
    } else if (cmd == "console") {
        int limite = 50;
        if (!leerEntero(argumentos, "limit", 1, 500, limite, error)) return falloUso(error);
        args["limit"] = limite;
        if (argumentos.contains("module")) args["module"] = argumentos["module"];
        if (argumentos.contains("contains")) args["contains"] = argumentos["contains"];
        if (argumentos.contains("since")) args["since"] = argumentos["since"];
    } else if (cmd != "status" && cmd != "stats" && cmd != "play" && cmd != "debug" && cmd != "pause" &&
               cmd != "resume" && cmd != "stop" && cmd != "reset") {
        return falloUso("comando de editor desconocido: " + comandoCli);
    }
    if (!leerEntero(argumentos, "timeoutMs", 100, kTimeoutMaximoMs, timeoutMs, error))
        return falloUso(error);

    // Conexion con el editor.
    ConexionEditor conexion;
    const std::string registro = UbicacionMotor::archivoRegistroHerramienta("engine-control");
    if (!leerConexionEditor(registro, conexion, error) || !procesoVivo(conexion.pid)) {
        if (error.empty())
            error = "el editor que publico el canal de control ya no esta corriendo (pid " +
                    std::to_string(conexion.pid) + ")";
        error += ". Abrir el editor (engine.launch) con una version que tenga canal de control.";
        registrarErrorOperacional("editor_not_running", error);
        return ResultadoComando::fallo("editor_not_running", error, codigosSalida::kRecursoNoEncontrado);
    }
    if (conexion.protocolo != kProtocoloSoportado) {
        error = "el editor usa la version " + std::to_string(conexion.protocolo) +
                " del canal de control y esta CLI la " + std::to_string(kProtocoloSoportado);
        registrarErrorOperacional("editor_protocol_mismatch", error);
        return ResultadoComando::fallo("editor_protocol_mismatch", error, codigosSalida::kFalloGeneral);
    }
    FunshiRed::DireccionUdp destino;
    FunshiRed::SocketUdp socket;
    if (!FunshiRed::DireccionUdp::desdeTexto(conexion.host, conexion.puerto, destino) ||
        !socket.abrirCliente()) {
        error = "no se pudo abrir el socket hacia " + conexion.host + ":" + std::to_string(conexion.puerto);
        registrarErrorOperacional("editor_unreachable", error);
        return ResultadoComando::fallo("editor_unreachable", error, codigosSalida::kFalloGeneral);
    }

    const std::string id = idPedido();
    const nlohmann::json pedido = {{"version", kProtocoloSoportado},
                                   {"token", conexion.token},
                                   {"id", id},
                                   {"cmd", cmd},
                                   {"args", args}};
    const std::string texto = pedido.dump();
    if (!socket.enviar(destino, texto.data(), static_cast<int>(texto.size()))) {
        error = "no se pudo mandar el pedido al editor";
        registrarErrorOperacional("editor_unreachable", error);
        return ResultadoComando::fallo("editor_unreachable", error, codigosSalida::kFalloGeneral);
    }

    // Espera la respuesta con el mismo id (el socket no bloquea).
    std::vector<char> buffer(kTamanoMaximoRespuesta);
    const auto limite = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < limite) {
        FunshiRed::DireccionUdp origen;
        const int leidos = socket.recibir(origen, buffer.data(), static_cast<int>(buffer.size()));
        if (leidos > 0) {
            const nlohmann::json respuesta = nlohmann::json::parse(
                std::string(buffer.data(), static_cast<std::size_t>(leidos)), nullptr, false);
            if (respuesta.is_discarded() || !respuesta.is_object() || respuesta.value("id", "") != id)
                continue;
            if (respuesta.value("ok", false)) {
                nlohmann::json resultado = respuesta.value("result", nlohmann::json::object());
                resultado["command"] = comandoCli;
                return ResultadoComando::exito(resultado);
            }
            const nlohmann::json e = respuesta.value("error", nlohmann::json::object());
            const std::string codigo = e.value("code", std::string("editor_error"));
            const std::string mensaje = e.value("message", std::string("el editor rechazo el pedido"));
            registrarErrorOperacional(codigo, mensaje);
            return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kFalloGeneral);
        }
        if (leidos < 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    error = "el editor no contesto en " + std::to_string(timeoutMs) +
            " ms (puede estar ocupado o colgado; probar con timeoutMs mas alto)";
    registrarErrorOperacional("editor_timeout", error);
    return ResultadoComando::fallo("editor_timeout", error, codigosSalida::kFalloGeneral);
}

}  // namespace funshi
