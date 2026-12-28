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

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>
#include <vector>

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
    registrarEvento("Configuracion del proyecto: " + cambiados.dump(), nombreProyecto);
    return ResultadoComando::exito({{"name", nombreProyecto},
                                    {"changed", std::move(cambiados)},
                                    {"camaraActivaId", config.camaraActivaId},
                                    {"ventanaCamarasAbierta", config.ventanaCamarasAbierta},
                                    {"gizmoOperacion", config.gizmoOperacion},
                                    {"gizmoGlobal", config.gizmoGlobal},
                                    {"estadoVentanas", config.estadoVentanas}});
}

ResultadoComando proyectoSincronizar(const nlohmann::json& argumentosIn) {
    namespace fs = std::filesystem;
    nlohmann::json argumentos = argumentosIn;
    auto falloUso = [](const std::string& mensaje) {
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    };

    std::string errorValid;
    if (!validarArgumentos(argumentos,
                           {{"source", true, nlohmann::json::value_t::string},
                            {"target", true, nlohmann::json::value_t::string},
                            {"preserveEditorState", false, nlohmann::json::value_t::boolean},
                            {"preserveHistory", false, nlohmann::json::value_t::boolean},
                            {"createTarget", false, nlohmann::json::value_t::boolean},
                            {"overwrite", false, nlohmann::json::value_t::boolean},
                            {"cleanTargetSrc", false, nlohmann::json::value_t::boolean}},
                           errorValid)) {
        return falloUso(errorValid);
    }

    std::string sourceArg = argumentos["source"].get<std::string>();
    std::string targetArg = argumentos["target"].get<std::string>();
    const bool preservarEditor = argumentos.value("preserveEditorState", true);
    const bool preservarHistorial = argumentos.value("preserveHistory", true);
    const bool crearDestino = argumentos.value("createTarget", false);
    const bool sobrescribir = argumentos.value("overwrite", true);
    const bool limpiarSrcDestino = argumentos.value("cleanTargetSrc", sobrescribir);

    ProjectManager::Proyecto srcProy;
    std::string error;
    if (!resolverProyectoPorNombreODirectorio(sourceArg, srcProy, error)) {
        registrarErrorOperacional("invalid_source_project", error);
        return ResultadoComando::fallo("invalid_source_project", error,
                                       codigosSalida::kProyectoInvalido);
    }

    const ConfigPersistence::Proyecto srcCfg = ConfigPersistence::cargarProyecto(srcProy.nombre);

    ProjectManager::Proyecto dstProy;
    bool destinoExistia = resolverProyectoPorNombreODirectorio(targetArg, dstProy, error);
    if (!destinoExistia) {
        if (!crearDestino) {
            registrarErrorOperacional("invalid_target_project", error);
            return ResultadoComando::fallo("invalid_target_project",
                                           error + " (usa createTarget=true para crearlo)",
                                           codigosSalida::kProyectoInvalido);
        }
        std::error_code ecCrear;
#ifdef FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS
        const bool okCrear = ProjectManager::crearProyectoNuevo(targetArg, ecCrear, "");
#else
        const bool okCrear = ProjectManager::crearProyectoNuevo(targetArg, ecCrear);
#endif
        if (!okCrear || !resolverProyectoPorNombreODirectorio(targetArg, dstProy, error)) {
            const std::string msg = "No se pudo crear el proyecto destino '" + targetArg +
                                    "': " + (ecCrear ? ecCrear.message() : error);
            registrarErrorOperacional("project_create_failed", msg);
            return ResultadoComando::fallo("project_create_failed", msg,
                                           codigosSalida::kFalloGeneral);
        }
        ConfigPersistence::Proyecto nuevaCfg = ConfigPersistence::cargarProyecto(dstProy.nombre);
        nuevaCfg.dimension = srcCfg.dimension;
        ConfigPersistence::guardarProyecto(nuevaCfg, dstProy.nombre);
    }

    std::error_code ec;
    const fs::path srcRoot = fs::weakly_canonical(fs::u8path(srcProy.ruta), ec);
    const fs::path dstRoot = fs::weakly_canonical(fs::u8path(dstProy.ruta), ec);
    if (srcRoot == dstRoot) {
        return falloUso("source y target apuntan al mismo proyecto");
    }

    const ConfigPersistence::Proyecto dstCfgPrev =
        destinoExistia ? ConfigPersistence::cargarProyecto(dstProy.nombre)
                       : ConfigPersistence::Proyecto{};

    const fs::path srcMem(ProjectPaths::directorioMemory(srcProy.nombre));
    const fs::path dstMem(ProjectPaths::directorioMemory(dstProy.nombre));
    const fs::path srcSrc(ProjectPaths::directorioSrc(srcProy.nombre));
    const fs::path dstSrc(ProjectPaths::directorioSrc(dstProy.nombre));

    // Respaldar archivos locales del editor en memoria si deben preservarse.
    auto leerArchivo = [](const fs::path& ruta, std::string& out) -> bool {
        std::ifstream f(ruta, std::ios::binary);
        if (!f) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        return true;
    };
    auto escribirArchivo = [](const fs::path& ruta, const std::string& data) -> bool {
        std::error_code ecW;
        if (ruta.has_parent_path()) fs::create_directories(ruta.parent_path(), ecW);
        std::ofstream f(ruta, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(data.data(), static_cast<std::streamsize>(data.size()));
        return static_cast<bool>(f);
    };

    std::string imguiBackup;
    const bool teniaImGuiIni =
        destinoExistia && preservarEditor && leerArchivo(dstMem / "imgui.ini", imguiBackup);
    std::string undoBackup;
    const bool teniaUndo =
        destinoExistia && preservarHistorial && leerArchivo(dstMem / "undo_history.json", undoBackup);

    long long archivosCopiados = 0;
    nlohmann::json itemsSincronizados = nlohmann::json::array();

    auto copiarArbol = [&](const fs::path& from, const fs::path& to, bool limpiarPrimero,
                           std::string& errOut) -> bool {
        std::error_code ecC;
        if (!fs::exists(from, ecC) || ecC) return true;
        if (limpiarPrimero && fs::exists(to, ecC)) {
            fs::remove_all(to, ecC);
            if (ecC) {
                errOut = "No se pudo limpiar " + to.u8string() + ": " + ecC.message();
                return false;
            }
        }
        fs::create_directories(to.parent_path(), ecC);
        const fs::copy_options opts =
            fs::copy_options::recursive |
            (sobrescribir ? fs::copy_options::overwrite_existing
                          : fs::copy_options::skip_existing);
        fs::copy(from, to, opts, ecC);
        if (ecC) {
            errOut = "Error copiando " + from.u8string() + " -> " + to.u8string() + ": " + ecC.message();
            return false;
        }
        if (fs::is_regular_file(to, ecC)) {
            ++archivosCopiados;
        } else if (fs::is_directory(to, ecC)) {
            for (const auto& entry : fs::recursive_directory_iterator(to, ecC)) {
                if (!ecC && entry.is_regular_file(ecC)) ++archivosCopiados;
            }
        }
        return true;
    };

    // 1. Sincronizar src<Source> -> src<Target>.
    if (fs::exists(srcSrc, ec)) {
        if (!copiarArbol(srcSrc, dstSrc, limpiarSrcDestino, error)) {
            registrarErrorOperacional("sync_failed", error);
            return ResultadoComando::fallo("sync_failed", error, codigosSalida::kFalloEscritura);
        }
        itemsSincronizados.push_back("src");
    }

    // 2. Sincronizar Memory/ excepto archivos locales del editor/historial.
    static const std::set<std::string> kOmitirEnMemory = {
        "imgui.ini", "ConfiguracionProyecto.json", "undo_history.json",
        "papelera", "Trash", "Diagnosticos", ".editor_dirty"
    };
    fs::create_directories(dstMem, ec);
    if (fs::is_directory(srcMem, ec)) {
        for (const auto& entry : fs::directory_iterator(srcMem, ec)) {
            if (ec) break;
            const std::string nombreEntrada = entry.path().filename().string();
            if (kOmitirEnMemory.count(nombreEntrada) > 0) continue;
            const fs::path dstEntrada = dstMem / nombreEntrada;
            const bool limpiarDir = sobrescribir && entry.is_directory(ec);
            if (!copiarArbol(entry.path(), dstEntrada, limpiarDir, error)) {
                registrarErrorOperacional("sync_failed", error);
                return ResultadoComando::fallo("sync_failed", error, codigosSalida::kFalloEscritura);
            }
            itemsSincronizados.push_back("Memory/" + nombreEntrada);
        }
    }

    // 3. Carpetas opcionales de raiz de proyecto (Mods, fs) si existen en origen.
    for (const char* carpetaOpcional : {"Mods", "fs"}) {
        const fs::path srcOpt = srcRoot / carpetaOpcional;
        if (fs::exists(srcOpt, ec)) {
            if (!copiarArbol(srcOpt, dstRoot / carpetaOpcional, sobrescribir, error)) {
                registrarErrorOperacional("sync_failed", error);
                return ResultadoComando::fallo("sync_failed", error, codigosSalida::kFalloEscritura);
            }
            itemsSincronizados.push_back(carpetaOpcional);
        }
    }

    // 4. Fusionar ConfiguracionProyecto.json: datos del juego de origen + estado del editor del destino.
    ConfigPersistence::Proyecto dstCfgFinal = srcCfg;
    if (destinoExistia && preservarEditor) {
        dstCfgFinal.camaraEdicion = dstCfgPrev.camaraEdicion;
        dstCfgFinal.ventanaCamarasAbierta = dstCfgPrev.ventanaCamarasAbierta;
        dstCfgFinal.gizmoOperacion = dstCfgPrev.gizmoOperacion;
        dstCfgFinal.gizmoGlobal = dstCfgPrev.gizmoGlobal;
        dstCfgFinal.estadoVentanas = dstCfgPrev.estadoVentanas;
        if (!dstCfgPrev.escenaAbierta.empty() &&
            (dstCfgPrev.escenaAbierta == "principal" ||
             dstCfgFinal.escenas.count(dstCfgPrev.escenaAbierta) > 0)) {
            dstCfgFinal.escenaAbierta = dstCfgPrev.escenaAbierta;
        }
        for (auto& [escId, estado] : dstCfgFinal.escenas) {
            auto itPrev = dstCfgPrev.escenas.find(escId);
            if (itPrev != dstCfgPrev.escenas.end()) {
                estado.camaraEdicion = itPrev->second.camaraEdicion;
            }
        }
    }
    ConfigPersistence::guardarProyecto(dstCfgFinal, dstProy.nombre);
    itemsSincronizados.push_back("Memory/ConfiguracionProyecto.json");

    // 5. Restaurar imgui.ini e historial de deshacer si estaban respaldados.
    bool imguiPreservado = false;
    if (teniaImGuiIni) {
        imguiPreservado = escribirArchivo(dstMem / "imgui.ini", imguiBackup);
    }
    bool undoPreservado = false;
    if (teniaUndo) {
        undoPreservado = escribirArchivo(dstMem / "undo_history.json", undoBackup);
    }

    registrarEvento("Proyecto sincronizado: " + srcProy.nombre + " -> " + dstProy.nombre,
                    dstProy.nombre);
    return ResultadoComando::exito({
        {"source", srcProy.nombre},
        {"target", dstProy.nombre},
        {"targetCreated", !destinoExistia},
        {"filesCopied", archivosCopiados},
        {"preservedEditorState", destinoExistia && preservarEditor},
        {"preservedImGuiIni", imguiPreservado},
        {"preservedHistory", destinoExistia && preservarHistorial &&
                                 (undoPreservado || fs::exists(dstMem / "papelera", ec))},
        {"syncedItems", std::move(itemsSincronizados)},
    });
}

}  // namespace funshi

