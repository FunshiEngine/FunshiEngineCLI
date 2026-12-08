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
#include "Comandos/ComandosInputActions.h"

#include <Configuracion/EditorConfig.h>
#include <Input/Acciones/MapaAccionesJuego.h>

#include <filesystem>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"

namespace funshi {

namespace {

std::string rutaInputActions(const std::string& nombreProyecto) {
    return EditorConfig::directorioMemory(nombreProyecto) + "/" +
           MapaAccionesJuego::kNombreArchivoPorDefecto;
}

bool leerBindingJson(const nlohmann::json& jb, BindingEntrada& out,
                     std::string& error) {
    if (!jb.is_object()) {
        error = "Cada binding debe ser un objeto JSON";
        return false;
    }
    const std::string codigo = jb.contains("code") && jb["code"].is_string()
                                   ? jb["code"].get<std::string>()
                                   : (jb.contains("codigo") && jb["codigo"].is_string()
                                          ? jb["codigo"].get<std::string>()
                                          : std::string());
    if (codigo.empty()) {
        error = "Cada binding necesita 'code' (o 'codigo')";
        return false;
    }
    out = BindingEntrada{};
    out.codigo = codigo;

    const std::string dispStr =
        jb.contains("device") && jb["device"].is_string()
            ? jb["device"].get<std::string>()
            : (jb.contains("dispositivo") && jb["dispositivo"].is_string()
                   ? jb["dispositivo"].get<std::string>()
                   : std::string("teclado"));
    if (!dispositivoEntradaDesdeNombre(dispStr, out.dispositivo)) {
        error = "Dispositivo de entrada invalido: " + dispStr;
        return false;
    }
    if (jb.contains("scale") && jb["scale"].is_number())
        out.escala = jb["scale"].get<float>();
    else if (jb.contains("escala") && jb["escala"].is_number())
        out.escala = jb["escala"].get<float>();

    if (jb.contains("component") && jb["component"].is_number_integer())
        out.componente = jb["component"].get<int>();
    else if (jb.contains("componente") && jb["componente"].is_number_integer())
        out.componente = jb["componente"].get<int>();

    if (jb.contains("deadzone") && jb["deadzone"].is_number())
        out.zonaMuerta = jb["deadzone"].get<float>();
    else if (jb.contains("zonaMuerta") && jb["zonaMuerta"].is_number())
        out.zonaMuerta = jb["zonaMuerta"].get<float>();

    return true;
}

}  // namespace

ResultadoComando inputAccionesListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    const bool existe = mapa.cargarDesdeArchivo(ruta, true);
    const nlohmann::json j = mapa.aJson();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"path", ruta},
        {"exists", existe},
        {"count", static_cast<long long>(mapa.acciones().size())},
        {"actions", j["acciones"]},
    });
}

ResultadoComando inputAccionSet(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    if (!argumentos.contains("name") || !argumentos["name"].is_string() ||
        argumentos["name"].get<std::string>().empty()) {
        registrarErrorUso("invalid_request", "Falta 'name' (nombre de la accion)");
        return ResultadoComando::fallo("invalid_request",
                                       "Falta 'name' (nombre de la accion)",
                                       codigosSalida::kErrorUso);
    }
    const std::string nombre = argumentos["name"].get<std::string>();
    TipoAccionJuego tipo = TipoAccionJuego::Digital;
    if (argumentos.contains("type")) {
        if (!argumentos["type"].is_string() ||
            !tipoAccionDesdeNombre(argumentos["type"].get<std::string>(), tipo)) {
            registrarErrorUso("invalid_request",
                              "type invalido (usa digital | axis1d | axis2d)");
            return ResultadoComando::fallo(
                "invalid_request",
                "type invalido (usa digital | axis1d | axis2d)",
                codigosSalida::kErrorUso);
        }
    }

    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    mapa.cargarDesdeArchivo(ruta, true);
    mapa.definirAccion(nombre, tipo);

    if (argumentos.contains("bindings")) {
        if (!argumentos["bindings"].is_array()) {
            registrarErrorUso("invalid_request", "'bindings' debe ser un arreglo");
            return ResultadoComando::fallo("invalid_request",
                                           "'bindings' debe ser un arreglo",
                                           codigosSalida::kErrorUso);
        }
        if (AccionJuego* acc = mapa.buscar(nombre)) {
            acc->bindings.clear();
        }
        for (const auto& jb : argumentos["bindings"]) {
            BindingEntrada b;
            std::string err;
            if (!leerBindingJson(jb, b, err)) {
                registrarErrorUso("invalid_request", err);
                return ResultadoComando::fallo("invalid_request", err,
                                               codigosSalida::kErrorUso);
            }
            mapa.agregarBinding(nombre, b);
        }
    }

    if (!mapa.guardarEnArchivo(ruta)) {
        registrarErrorOperacional("io_error",
                                  "No se pudo guardar InputActions.json");
        return ResultadoComando::fallo("io_error",
                                       "No se pudo guardar InputActions.json",
                                       codigosSalida::kFalloGeneral);
    }
    const nlohmann::json j = mapa.aJson();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"path", ruta},
        {"name", nombre},
        {"type", nombreTipoAccion(tipo)},
        {"count", static_cast<long long>(mapa.acciones().size())},
        {"actions", j["acciones"]},
    });
}

ResultadoComando inputAccionEliminar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    if (!argumentos.contains("name") || !argumentos["name"].is_string() ||
        argumentos["name"].get<std::string>().empty()) {
        registrarErrorUso("invalid_request", "Falta 'name'");
        return ResultadoComando::fallo("invalid_request", "Falta 'name'",
                                       codigosSalida::kErrorUso);
    }
    const std::string nombre = argumentos["name"].get<std::string>();
    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    mapa.cargarDesdeArchivo(ruta, true);
    if (!mapa.eliminarAccion(nombre)) {
        return ResultadoComando::fallo("not_found",
                                       "No existe la accion '" + nombre + "'",
                                       codigosSalida::kFalloGeneral);
    }
    if (!mapa.guardarEnArchivo(ruta)) {
        return ResultadoComando::fallo("io_error",
                                       "No se pudo guardar InputActions.json",
                                       codigosSalida::kFalloGeneral);
    }
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"removed", nombre},
        {"count", static_cast<long long>(mapa.acciones().size())},
    });
}

ResultadoComando inputBindingAgregar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    if (!argumentos.contains("name") || !argumentos["name"].is_string() ||
        argumentos["name"].get<std::string>().empty()) {
        registrarErrorUso("invalid_request", "Falta 'name'");
        return ResultadoComando::fallo("invalid_request", "Falta 'name'",
                                       codigosSalida::kErrorUso);
    }
    const std::string nombre = argumentos["name"].get<std::string>();
    BindingEntrada b;
    std::string err;
    if (!leerBindingJson(argumentos, b, err)) {
        registrarErrorUso("invalid_request", err);
        return ResultadoComando::fallo("invalid_request", err,
                                       codigosSalida::kErrorUso);
    }

    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    mapa.cargarDesdeArchivo(ruta, true);
    if (!mapa.agregarBinding(nombre, b)) {
        return ResultadoComando::fallo("invalid_request",
                                       "No se pudo agregar el binding",
                                       codigosSalida::kErrorUso);
    }
    if (!mapa.guardarEnArchivo(ruta)) {
        return ResultadoComando::fallo("io_error",
                                       "No se pudo guardar InputActions.json",
                                       codigosSalida::kFalloGeneral);
    }
    const nlohmann::json j = mapa.aJson();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"name", nombre},
        {"actions", j["acciones"]},
    });
}

ResultadoComando inputBindingEliminar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    if (!argumentos.contains("name") || !argumentos["name"].is_string() ||
        argumentos["name"].get<std::string>().empty()) {
        registrarErrorUso("invalid_request", "Falta 'name'");
        return ResultadoComando::fallo("invalid_request", "Falta 'name'",
                                       codigosSalida::kErrorUso);
    }
    const std::string nombre = argumentos["name"].get<std::string>();
    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    mapa.cargarDesdeArchivo(ruta, true);

    bool ok = false;
    if (argumentos.contains("index") && argumentos["index"].is_number_integer()) {
        const int idx = argumentos["index"].get<int>();
        if (idx >= 0) ok = mapa.eliminarBinding(nombre, static_cast<std::size_t>(idx));
    } else if (argumentos.contains("code") && argumentos["code"].is_string()) {
        DispositivoEntrada disp = DispositivoEntrada::Teclado;
        if (argumentos.contains("device") && argumentos["device"].is_string()) {
            if (!dispositivoEntradaDesdeNombre(
                    argumentos["device"].get<std::string>(), disp)) {
                return ResultadoComando::fallo("invalid_request",
                                               "device invalido",
                                               codigosSalida::kErrorUso);
            }
        }
        ok = mapa.eliminarBindingPorCodigo(nombre, disp,
                                           argumentos["code"].get<std::string>());
    } else {
        return ResultadoComando::fallo("invalid_request",
                                       "Indica 'index' o 'code' para eliminar el binding",
                                       codigosSalida::kErrorUso);
    }

    if (!ok) {
        return ResultadoComando::fallo("not_found",
                                       "No se encontro el binding a eliminar",
                                       codigosSalida::kFalloGeneral);
    }
    if (!mapa.guardarEnArchivo(ruta)) {
        return ResultadoComando::fallo("io_error",
                                       "No se pudo guardar InputActions.json",
                                       codigosSalida::kFalloGeneral);
    }
    const nlohmann::json j = mapa.aJson();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"name", nombre},
        {"actions", j["acciones"]},
    });
}

ResultadoComando inputPresetAplicar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado))
        return resultado;

    if (!argumentos.contains("preset") || !argumentos["preset"].is_string()) {
        return ResultadoComando::fallo(
            "invalid_request",
            "Falta 'preset' (fps | platformer2d | topdown)",
            codigosSalida::kErrorUso);
    }
    const std::string preset = argumentos["preset"].get<std::string>();
    const std::string ruta = rutaInputActions(nombreProyecto);
    MapaAccionesJuego mapa;
    if (!mapa.aplicarPreset(preset)) {
        return ResultadoComando::fallo(
            "invalid_request",
            "Preset desconocido: '" + preset +
                "' (usa fps | platformer2d | topdown)",
            codigosSalida::kErrorUso);
    }
    if (!mapa.guardarEnArchivo(ruta)) {
        return ResultadoComando::fallo("io_error",
                                       "No se pudo guardar InputActions.json",
                                       codigosSalida::kFalloGeneral);
    }
    const nlohmann::json j = mapa.aJson();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"preset", preset},
        {"path", ruta},
        {"count", static_cast<long long>(mapa.acciones().size())},
        {"actions", j["acciones"]},
    });
}

}  // namespace funshi
