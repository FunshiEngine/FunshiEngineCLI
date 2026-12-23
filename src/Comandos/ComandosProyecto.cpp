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
#include "Comandos/ComandosProyecto.h"
#include "Comandos/Escena/ComandosEscenaCamara.h"

#include <Configuracion/ConfigPersistence.h>
#include <Configuracion/DimensionProyecto.h>
#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>

#include "Nucleo/Registro.h"
#include "Proyectos/CarpetaDatos.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <system_error>

namespace funshi {

ResultadoComando proyectoCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    if (argumentos.contains("name") && !argumentos["name"].is_string()) {
        registrarErrorUso("invalid_request", "args.name debe ser un string");
        return ResultadoComando::fallo("invalid_request", "args.name debe ser un string",
                                       codigosSalida::kErrorUso);
    }
    const std::string nombre = argumentos.value("name", std::string{});
    std::string ubicacion;
    for (const char* clave : {"location", "path"}) {
        if (!argumentos.contains(clave)) continue;
        if (!argumentos[clave].is_string()) {
            const std::string mensaje = std::string("args.") + clave + " debe ser un string";
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
        ubicacion = argumentos[clave].get<std::string>();
        break;
    }
    DimensionProyecto dimension = DimensionProyecto::TresD;
    if (!dimensionDesdeArgs(argumentos, dimension)) {
        const std::string mensaje =
            "args.dimension invalido: use 2/3 o \"2d\"/\"3d\"/\"DosD\"/\"TresD\"";
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje,
                                       codigosSalida::kErrorUso);
    }

    std::error_code error;
#ifdef FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS
    const bool creado = ProjectManager::crearProyectoNuevo(nombre, error, ubicacion);
#else
    if (!ubicacion.empty()) {
        const std::string mensaje =
            "Esta compilacion del motor no soporta ubicaciones externas para proyectos";
        registrarErrorOperacional("unsupported_location", mensaje);
        return ResultadoComando::fallo("unsupported_location", mensaje,
                                       codigosSalida::kFalloGeneral);
    }
    const bool creado = ProjectManager::crearProyectoNuevo(nombre, error);
#endif
    if (!creado) {
        const std::string codigo = error == std::errc::file_exists
                                       ? "project_exists"
                                       : error == std::errc::invalid_argument
                                             ? "invalid_project_name"
                                             : "project_create_failed";
        const std::string mensaje =
            codigo == "project_exists"
                ? "Ya existe un proyecto con ese nombre"
                : codigo == "invalid_project_name"
                      ? "El nombre del proyecto no es valido"
                      : error.message();
        registrarErrorOperacional(codigo, mensaje);
        return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kFalloGeneral);
    }

    registrarEvento("Proyecto creado", nombre);

    // Persistir la dimensión elegida. crearProyectoNuevo solo crea la
    // estructura; la dimensión se fija por el único camino de escritura
    // (guardarProyecto), igual que la GUI, para que project.config.get y
    // project.list la lean y no caigan al default 3D.
    ConfigPersistence::Proyecto config = ConfigPersistence::cargarProyecto(nombre);
    config.dimension = dimension;
    ConfigPersistence::guardarProyecto(config, nombre);

    return ResultadoComando::exito(
        {{"name", nombre},
         {"path", ProjectPaths::directorioProyecto(nombre)},
         {"dimension", dimensionProyectoAEntero(dimension)},
         {"dataRoot", ProjectPaths::directorioBase()},
         {"dataRootOrigin", nombreOrigen(carpetaDatosActual().origen)}});
}

ResultadoComando proyectoListar(const nlohmann::json&) {
    const auto proyectos = ProjectManager::descubrirProyectos();
    nlohmann::json resultado = nlohmann::json::array();
    for (const auto& p : proyectos) {
        ConfigPersistence::Proyecto config = ConfigPersistence::cargarProyecto(p.nombre);
        resultado.push_back({
            {"name", p.nombre},
            {"path", p.ruta},
            {"srcPath", p.rutaSrc},
            {"valid", p.valido},
            {"dimension", dimensionProyectoAEntero(config.dimension)}
        });
    }
    nlohmann::json salida = {{"projects", std::move(resultado)},
                             {"count", proyectos.size()},
                             {"dataRoot", ProjectPaths::directorioBase()},
                             {"dataRootOrigin", nombreOrigen(carpetaDatosActual().origen)}};
    const std::string aviso = avisoCarpetaSinProyectos();
    if (!aviso.empty()) salida["warning"] = aviso;
    return ResultadoComando::exito(std::move(salida));
}

ResultadoComando proyectoConfigLeer(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    std::string error;
    if (!argumentoProyecto(argumentos, nombreProyecto, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    ProjectManager::Proyecto proyecto;
    if (!resolverProyectoPorNombreODirectorio(nombreProyecto, proyecto, error)) {
        registrarErrorOperacional("invalid_project", error);
        return ResultadoComando::fallo("invalid_project", error,
                                       codigosSalida::kProyectoInvalido);
    }
    ConfigPersistence::Proyecto config = ConfigPersistence::cargarProyecto(nombreProyecto);
    nlohmann::json resultado = {
        {"name", nombreProyecto},
        {"dimension", dimensionProyectoAEntero(config.dimension)},
        {"version", config.version},
        {"ventanaCamarasAbierta", config.ventanaCamarasAbierta},
        {"gizmoOperacion", config.gizmoOperacion},
        {"gizmoGlobal", config.gizmoGlobal},
        {"camaraActivaId", config.camaraActivaId},
        {"estadoVentanas", config.estadoVentanas}
    };
    return ResultadoComando::exito(std::move(resultado));
}

ResultadoComando proyectoConfigEscribir(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    std::string error;
    auto falloUso = [](const std::string& mensaje) {
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    };
    if (!argumentoProyecto(argumentos, nombreProyecto, error)) return falloUso(error);
    ProjectManager::Proyecto proyecto;
    if (!resolverProyectoPorNombreODirectorio(nombreProyecto, proyecto, error)) {
        registrarErrorOperacional("invalid_project", error);
        return ResultadoComando::fallo("invalid_project", error, codigosSalida::kProyectoInvalido);
    }
    ConfigPersistence::Proyecto config = ConfigPersistence::cargarProyecto(nombreProyecto);
    nlohmann::json cambiados = nlohmann::json::array();
    // Claves del editor que se pueden cambiar; tambien con el prefijo
    // "editor." como en el archivo. La dimension no: se decide al crear.
    for (auto it = argumentos.begin(); it != argumentos.end(); ++it) {
        std::string clave = it.key();
        const nlohmann::json& valor = it.value();
        if (clave == "project" || clave == "force") continue;
        if (clave.rfind("editor.", 0) == 0) clave = clave.substr(7);
        if (clave == "camaraActivaId" && valor.is_number_integer()) {
            std::string nombre, codigo;
            if (!validarCamaraActiva(nombreProyecto, valor.get<int>(), nombre, codigo, error)) {
                registrarErrorOperacional(codigo, error);
                return ResultadoComando::fallo(codigo, error, codigosSalida::kRecursoNoEncontrado);
            }
            config.camaraActivaId = valor.get<int>();
        } else if (clave == "ventanaCamarasAbierta" && valor.is_boolean()) {
            config.ventanaCamarasAbierta = valor.get<bool>();
        } else if (clave == "gizmoGlobal" && valor.is_boolean()) {
            config.gizmoGlobal = valor.get<bool>();
        } else if (clave == "gizmoOperacion" && valor.is_number_integer() && valor.get<int>() >= 0) {
            config.gizmoOperacion = valor.get<int>();
        } else if (clave == "estadoVentanas" && valor.is_object()) {
            for (auto v = valor.begin(); v != valor.end(); ++v) {
                if (!v.value().is_boolean()) return falloUso("estadoVentanas: cada ventana va con true o false");
                config.estadoVentanas[v.key()] = v.value().get<bool>();
            }
        } else if (clave == "dimension") {
            return falloUso("La dimension del proyecto se decide al crearlo y no cambia");
        } else {
            return falloUso("Clave o valor no admitido: " + it.key() +
                            ". Claves: camaraActivaId (entero), ventanaCamarasAbierta, gizmoGlobal "
                            "(bool), gizmoOperacion (entero >= 0), estadoVentanas (objeto de bool)");
        }
        cambiados.push_back(clave);
    }
    if (cambiados.empty()) return falloUso("No hay nada que cambiar (ver help project.config.set)");
    ConfigPersistence::guardarProyecto(config, nombreProyecto);
    registrarEvento("Configuracion del proyecto", nombreProyecto + ": " + cambiados.dump());
    return ResultadoComando::exito({{"name", nombreProyecto},
                                    {"changed", std::move(cambiados)},
                                    {"camaraActivaId", config.camaraActivaId},
                                    {"ventanaCamarasAbierta", config.ventanaCamarasAbierta},
                                    {"gizmoOperacion", config.gizmoOperacion},
                                    {"gizmoGlobal", config.gizmoGlobal},
                                    {"estadoVentanas", config.estadoVentanas}});
}

}  // namespace funshi

