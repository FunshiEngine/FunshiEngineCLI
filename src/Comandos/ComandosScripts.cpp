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
#include "Comandos/ComandosScripts.h"

#include <Assets/AssetPath.h>
#include <Behaviour/Backends/BackendScript.h>
#include <Behaviour/ScriptRuntime.h>
#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>

#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Comandos/ComandosComun.h"

namespace funshi {

namespace {

namespace fs = std::filesystem;

bool esExtensionScript(const std::string& ext) {
    return ext == ".cpp" || ext == ".java" || ext == ".rs" || ext == ".kt";
}

const char* lenguajeDesdeExt(const std::string& ext) {
    if (ext == ".cpp") return "cpp";
    if (ext == ".java") return "java";
    if (ext == ".rs") return "rust";
    return "kotlin";
}

bool carpetaOmitible(const std::string& nombre) {
    return nombre.empty() || nombre[0] == '.' || nombre == "build" || nombre == "target" ||
           nombre == "node_modules";
}

std::vector<fs::path> recolectarScriptsProyecto(const std::string& nombreProyecto,
                                                const std::string& filtroRuta = "") {
    std::vector<fs::path> encontrados;
    const fs::path raizSrc(ProjectPaths::directorioSrc(nombreProyecto));
    std::error_code ec;
    if (!fs::exists(raizSrc, ec) || ec) return encontrados;

    fs::path raizBusqueda = raizSrc;
    if (!filtroRuta.empty()) {
        fs::path p(filtroRuta);
        if (p.is_relative()) {
            const fs::path enSrc = raizSrc / p;
            const fs::path enProy = fs::path(ProjectPaths::directorioProyecto(nombreProyecto)) / p;
            if (fs::exists(enSrc, ec) && !ec) p = enSrc;
            else if (fs::exists(enProy, ec) && !ec) p = enProy;
        }
        if (fs::is_regular_file(p, ec) && !ec) {
            if (esExtensionScript(p.extension().string())) encontrados.push_back(p);
            return encontrados;
        }
        if (fs::is_directory(p, ec) && !ec) raizBusqueda = p;
    }

    auto it = fs::recursive_directory_iterator(
        raizBusqueda, fs::directory_options::skip_permission_denied, ec);
    for (fs::recursive_directory_iterator fin; !ec && it != fin; it.increment(ec)) {
        const fs::path p = it->path();
        if (it->is_directory(ec)) {
            if (carpetaOmitible(p.filename().string())) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        if (esExtensionScript(p.extension().string())) {
            encontrados.push_back(p);
        }
    }
    std::sort(encontrados.begin(), encontrados.end());
    return encontrados;
}

}  // namespace

ResultadoComando scriptListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::string filtro = argumentos.value("path", std::string());
    const fs::path raizProyecto(ProjectPaths::directorioProyecto(nombreProyecto));
    std::error_code ec;
    nlohmann::json scripts = nlohmann::json::array();
    for (const fs::path& p : recolectarScriptsProyecto(nombreProyecto, filtro)) {
        const std::string ext = p.extension().string();
        scripts.push_back({
            {"name", p.filename().string()},
            {"path", AssetPath::normalize(fs::relative(p, raizProyecto, ec).string())},
            {"language", lenguajeDesdeExt(ext)},
            {"size", static_cast<long long>(fs::file_size(p, ec))}
        });
    }
    const long long cantidadScripts = static_cast<long long>(scripts.size());
    return ResultadoComando::exito({{"scripts", std::move(scripts)}, {"count", cantidadScripts}});
}

ResultadoComando scriptCompilar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    std::string errorArgs;
    if (!validarArgumentos(argumentos,
                           {{"path", false, nlohmann::json::value_t::string},
                            {"strict", false, nlohmann::json::value_t::boolean},
                            {"warningsAsErrors", false, nlohmann::json::value_t::boolean},
                            {"captureWarnings", false, nlohmann::json::value_t::boolean},
                            {"force", false, nlohmann::json::value_t::boolean},
                            {"jobs", false, nlohmann::json::value_t::number_integer}},
                           errorArgs)) {
        registrarErrorUso("invalid_request", errorArgs);
        return ResultadoComando::fallo("invalid_request", errorArgs, codigosSalida::kErrorUso);
    }

    const std::string filtro = argumentos.value("path", std::string());
    const bool estricto = argumentos.value("strict", false) ||
                          argumentos.value("warningsAsErrors", false);
    const bool capturarWarnings =
        argumentos.value("captureWarnings", false) || estricto;
    const bool forzar = argumentos.value("force", false);
    const int jobsPedidos = std::clamp(argumentos.value("jobs", 2), 1, 4);

    const fs::path raizProyecto(ProjectPaths::directorioProyecto(nombreProyecto));
    const std::vector<fs::path> scripts = recolectarScriptsProyecto(nombreProyecto, filtro);

    struct ResultadoItem {
        std::string file;
        std::string relPath;
        std::string language;
        bool ok = false;
        bool cached = false;
        std::string message;
        std::string warnings;
    };
    std::vector<ResultadoItem> salidaItems(scripts.size());

    std::atomic<std::size_t> siguiente{0};
    std::mutex mtxNoCpp;
    const int numHilos =
        static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(jobsPedidos),
                                               std::max<std::size_t>(1, scripts.size())));

    auto trabajador = [&]() {
        while (true) {
            const std::size_t idx = siguiente.fetch_add(1);
            if (idx >= scripts.size()) break;
            const fs::path& p = scripts[idx];
            std::error_code ecLocal;
            const std::string ext = p.extension().string();
            const std::string sourcePath = p.string();
            const std::string relPath =
                AssetPath::normalize(fs::relative(p, raizProyecto, ecLocal).string());
            const std::string className = AssetPath::basename(sourcePath);

            bool reusadoCache = false;
            OpcionesCompilacionScript opciones;
            opciones.estricto = estricto;
            opciones.capturarWarnings = capturarWarnings;
            opciones.forzar = forzar;
            opciones.reusadoCacheOut = &reusadoCache;

            ComportamientoCargado comportamiento;
            std::string compileError;
            std::string compileWarnings;
            bool ok = false;
            if (ext == ".cpp") {
                ok = ScriptRuntime::compilarYCargar(sourcePath, className, comportamiento,
                                                    compileError, opciones,
                                                    capturarWarnings ? &compileWarnings : nullptr);
                if (ok) ScriptRuntime::descargar(comportamiento);
            } else {
                std::lock_guard<std::mutex> lock(mtxNoCpp);
                ok = ScriptRuntime::compilarYCargar(sourcePath, className, comportamiento,
                                                    compileError, opciones,
                                                    capturarWarnings ? &compileWarnings : nullptr);
                if (ok) ScriptRuntime::descargar(comportamiento);
            }

            ResultadoItem item;
            item.file = p.filename().string();
            item.relPath = relPath;
            item.language = lenguajeDesdeExt(ext);
            item.ok = ok;
            item.cached = ok && reusadoCache;
            item.message = ok ? (item.cached ? "Reutilizado desde cache (sin recompilar)"
                                             : "Compilado y cargado correctamente")
                              : compileError;
            item.warnings = std::move(compileWarnings);
            salidaItems[idx] = std::move(item);
        }
    };

    if (numHilos <= 1 || scripts.size() <= 1) {
        trabajador();
    } else {
        std::vector<std::thread> hilos;
        hilos.reserve(static_cast<std::size_t>(numHilos));
        for (int t = 0; t < numHilos; ++t) hilos.emplace_back(trabajador);
        for (auto& h : hilos) h.join();
    }

    nlohmann::json results = nlohmann::json::array();
    nlohmann::json warningsList = nlohmann::json::array();
    nlohmann::json errorsList = nlohmann::json::array();
    int compiled = 0, failed = 0, skipped = 0, cachedCount = 0;

    for (const auto& it : salidaItems) {
        if (it.ok) {
            nlohmann::json item = {
                {"file", it.file},
                {"path", it.relPath},
                {"language", it.language},
                {"status", "ok"},
                {"cached", it.cached},
                {"message", it.message},
                {"warnings", it.warnings},
            };
            if (!it.warnings.empty()) {
                warningsList.push_back({{"path", it.relPath}, {"warnings", it.warnings}});
            }
            results.push_back(std::move(item));
            compiled++;
            if (it.cached) {
                cachedCount++;
                skipped++;
            }
        } else {
            results.push_back({{"file", it.file},
                               {"path", it.relPath},
                               {"language", it.language},
                               {"status", "error"},
                               {"cached", false},
                               {"message", it.message},
                               {"warnings", it.warnings}});
            errorsList.push_back({{"path", it.relPath}, {"error", it.message}});
            failed++;
        }
    }

    if (estricto && failed > 0) {
        std::string resumen = "Compilacion estricta fallida (" + std::to_string(failed) +
                              " error(es), " + std::to_string(compiled) + " compilado(s)):";
        for (const auto& e : errorsList) {
            resumen += "\n- " + e.value("path", std::string()) + ": " +
                       e.value("error", std::string());
        }
        return ResultadoComando::fallo("compile_failed", resumen, codigosSalida::kFalloGeneral);
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"strict", estricto},
        {"force", forzar},
        {"jobs", numHilos},
        {"compiled", compiled},
        {"cachedCount", cachedCount},
        {"failed", failed},
        {"skipped", skipped},
        {"warningCount", static_cast<int>(warningsList.size())},
        {"warnings", std::move(warningsList)},
        {"errors", std::move(errorsList)},
        {"results", std::move(results)}
    });
}

ResultadoComando scriptCacheLimpiar(const nlohmann::json& argumentos) {
    std::error_code ec;
    fs::path cacheDir(ScriptRuntime::estadoHerramientas().cache);
    if (cacheDir.empty()) {
        cacheDir = fs::temp_directory_path(ec) / "funshi_scripts";
    }
    const std::string filtro = argumentos.value("contains", std::string());
    std::size_t eliminados = 0;
    std::uintmax_t bytesLiberados = 0;

    if (fs::exists(cacheDir, ec) && !ec) {
        std::vector<fs::path> entradas;
        for (const auto& entry : fs::directory_iterator(cacheDir, ec)) {
            entradas.push_back(entry.path());
        }
        for (const fs::path& p : entradas) {
            if (!filtro.empty() && p.filename().string().find(filtro) == std::string::npos) {
                continue;
            }
            if (fs::is_regular_file(p, ec)) {
                bytesLiberados += fs::file_size(p, ec);
            }
            const std::uintmax_t n = fs::remove_all(p, ec);
            if (!ec && n > 0) eliminados += static_cast<std::size_t>(n);
        }
    }

    return ResultadoComando::exito({
        {"cacheDir", AssetPath::normalize(cacheDir.string())},
        {"removed", static_cast<long long>(eliminados)},
        {"bytesFreed", static_cast<long long>(bytesLiberados)},
    });
}

}  // namespace funshi
