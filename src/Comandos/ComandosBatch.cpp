/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosBatch.h"

#include "Escena/ContextoEscena.h"
#include "Nucleo/NucleoCLI.h"
#include "Nucleo/Registro.h"
#include "Nucleo/Solicitud.h"

#include <string>

namespace funshi {

namespace {

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

// Evita que un batch dentro de otro batch se anide sin límite.
thread_local int nivelBatch = 0;

}  // namespace

ResultadoComando ejecutarBatch(const nlohmann::json& argumentos) {
    if (!argumentos.contains("requests") || !argumentos["requests"].is_array()) {
        return falloUso("invalid_request", "args.requests (array) es requerido");
    }
    const nlohmann::json& solicitudes = argumentos["requests"];
    if (solicitudes.empty()) {
        return falloUso("invalid_request", "args.requests no puede estar vacío");
    }
    if (argumentos.contains("stopOnError") && !argumentos["stopOnError"].is_boolean()) {
        return falloUso("invalid_request", "stopOnError debe ser booleano");
    }
    const bool detenerAlFallar = argumentos.value("stopOnError", false);
    const std::string proyectoCompartido =
        argumentos.contains("project") && argumentos["project"].is_string()
            ? argumentos["project"].get<std::string>()
            : std::string();
    const std::string escenaCompartida =
        argumentos.contains("scene") && argumentos["scene"].is_string()
            ? argumentos["scene"].get<std::string>()
            : AmbitoEscenaCLI::actual();

    if (nivelBatch >= 8) {
        return falloUso("invalid_request",
                        "batch está anidado más de 8 veces: simplifica la solicitud");
    }

    nlohmann::json resultados = nlohmann::json::array();
    std::size_t exitos = 0;
    std::size_t fallos = 0;
    bool detenido = false;

    AmbitoBatchEscena ambitoBatch;
    ++nivelBatch;
    for (std::size_t i = 0; i < solicitudes.size(); ++i) {
        const nlohmann::json& item = solicitudes[i];
        Solicitud solicitud;
        if (!item.is_object() || !item.contains("command") || !item["command"].is_string()) {
            ++fallos;
            resultados.push_back({
                {"index", i},
                {"ok", false},
                {"command", nullptr},
                {"error", {{"code", "invalid_request"},
                           {"message", "Cada pedido debe ser un objeto con command de tipo string"}}},
            });
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
            continue;
        }
        solicitud.comando = item["command"].get<std::string>();
        solicitud.argumentos = item.value("args", nlohmann::json::object());
        if (!solicitud.argumentos.is_object()) {
            ++fallos;
            resultados.push_back({
                {"index", i},
                {"ok", false},
                {"command", solicitud.comando},
                {"error", {{"code", "invalid_request"},
                           {"message", "args debe ser un objeto JSON"}}},
            });
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
            continue;
        }
        if (!proyectoCompartido.empty() && !solicitud.argumentos.contains("project")) {
            solicitud.argumentos["project"] = proyectoCompartido;
        }
        if (solicitud.argumentos.contains("project") &&
            solicitud.argumentos["project"].is_string()) {
            solicitud.rutaProyecto = solicitud.argumentos["project"].get<std::string>();
        } else {
            solicitud.rutaProyecto = proyectoCompartido;
        }
        if (!escenaCompartida.empty() && !solicitud.argumentos.contains("scene")) {
            solicitud.argumentos["scene"] = escenaCompartida;
        }
        if (solicitud.argumentos.contains("scene") &&
            solicitud.argumentos["scene"].is_string()) {
            solicitud.escena = solicitud.argumentos["scene"].get<std::string>();
        } else {
            solicitud.escena = escenaCompartida;
        }
        if (item.contains("id")) solicitud.id = item["id"];

        ResultadoComando resultado = ejecutarSolicitud(solicitud);
        if (resultado.respuesta.id == std::nullopt && solicitud.id.has_value()) {
            resultado.respuesta.id = solicitud.id;
        }
        nlohmann::json salida = resultado.respuesta.aJson();
        salida["index"] = i;
        salida["command"] = solicitud.comando;
        salida["exitCode"] = resultado.codigoSalida;
        resultados.push_back(std::move(salida));
        if (resultado.respuesta.correcta) {
            ++exitos;
        } else {
            ++fallos;
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
        }
    }
    --nivelBatch;

    ResultadoComando resultado = ResultadoComando::exito({
        {"count", resultados.size()},
        {"succeeded", exitos},
        {"failed", fallos},
        {"stopped", detenido},
        {"results", std::move(resultados)},
    });
    if (proyectoCompartido.empty() == false) {
        resultado.respuesta.resultado["project"] = proyectoCompartido;
    }
    // El lote se ejecutó completo; el código de salida sí refleja si algo falló.
    if (fallos > 0) resultado.codigoSalida = codigosSalida::kFalloGeneral;
    return resultado;
}

}  // namespace funshi
