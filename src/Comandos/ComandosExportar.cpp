/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosExportar.h"

#include <Configuracion/ProjectPaths.h>
#include <Exportador/GameExporter.h>
#include <Exportador/PrecondicionesExportacion.h>
#include <Toolchains/GestorToolchains.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <deque>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace funshi {

namespace {

constexpr std::size_t kLineasDeLog = 25;

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Nombre válido para carpeta y ejecutable: letras, dígitos, '-' y '_'.
bool nombreValido(const std::string& nombre) {
    return !nombre.empty() && nombre.size() <= 64 &&
           std::all_of(nombre.begin(), nombre.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}

}  // namespace

ResultadoComando proyectoExportar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
    std::string error;
    if (!validarArgumentos(argumentos, {{"platform", false, nlohmann::json::value_t::string},
                                        {"executable", false, nlohmann::json::value_t::string},
                                        {"name", false, nlohmann::json::value_t::string},
                                        {"packageName", false, nlohmann::json::value_t::string},
                                        {"versionCode", false, nlohmann::json::value_t::number_integer},
                                        {"versionName", false, nlohmann::json::value_t::string},
                                        {"orientation", false, nlohmann::json::value_t::string},
                                        {"abis", false, nlohmann::json::value_t::array},
                                        {"aab", false, nlohmann::json::value_t::boolean},
                                        {"gradleOnly", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    const std::string ejecutable = argumentos.value("executable", proyecto);
    const std::string nombre = argumentos.value("name", proyecto);
    if (!nombreValido(ejecutable) || !nombreValido(nombre)) {
        error = "executable y name solo pueden tener letras, números, '-' y '_'";
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const auto plataformas = GameExporter::plataformasDisponibles();
    if (plataformas.empty()) {
        error = "Este build del motor no puede exportar para ninguna plataforma";
        registrarErrorOperacional("export_unavailable", error);
        return ResultadoComando::fallo("export_unavailable", error, codigosSalida::kFalloGeneral);
    }
    GameExporter::Plataforma plataforma = plataformas.front();
    if (argumentos.contains("platform")) {
        const std::string pedida = minusculas(argumentos["platform"].get<std::string>());
        bool encontrada = false;
        std::string disponibles;
        for (auto p : plataformas) {
            const std::string etiqueta = minusculas(GameExporter::etiquetaPlataforma(p));
            disponibles += (disponibles.empty() ? "" : ", ") + etiqueta;
            if (!pedida.empty() && etiqueta.find(pedida) != std::string::npos) {
                plataforma = p;
                encontrada = true;
            }
        }
        if (!encontrada) {
            error = "Plataforma no disponible: " + pedida + " (disponibles: " + disponibles + ")";
            registrarErrorUso("invalid_request", error);
            return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
        }
    }

    const std::string rutaProyecto = ProjectPaths::directorioProyecto(proyecto);
    if (!PrecondicionesExportacion::comprobar(proyecto, rutaProyecto, error)) {
        registrarErrorOperacional("export_failed", error);
        return ResultadoComando::fallo("export_failed", error, codigosSalida::kFalloGeneral);
    }

    // Lo que informa el exportador desde su hilo.
    std::mutex mutex;
    std::deque<std::string> ultimas;
    bool exito = false;
    std::string mensaje;
    GameExporter::Config cfg;
    cfg.proyectoOrigen = rutaProyecto;
    cfg.nombreProyecto = proyecto;
    cfg.nombreEjecutable = ejecutable;
    cfg.nombreProyectoExportado = nombre;
    cfg.plataforma = plataforma;
    cfg.directorioSalida = ProjectPaths::directorioExportaciones() + "/" + nombre;
    if (plataforma == GameExporter::Plataforma::Android) {
        if (argumentos.contains("packageName"))
            cfg.android.packageName = argumentos["packageName"].get<std::string>();
        if (argumentos.contains("versionCode"))
            cfg.android.versionCode = std::max(1, argumentos["versionCode"].get<int>());
        if (argumentos.contains("versionName"))
            cfg.android.versionName = argumentos["versionName"].get<std::string>();
        if (argumentos.contains("orientation"))
            cfg.android.orientacion = argumentos["orientation"].get<std::string>();
        if (argumentos.contains("abis")) {
            cfg.android.abis.clear();
            for (const auto& abi : argumentos["abis"]) {
                if (abi.is_string() && !abi.get<std::string>().empty())
                    cfg.android.abis.push_back(abi.get<std::string>());
            }
            if (cfg.android.abis.empty()) cfg.android.abis.push_back("arm64-v8a");
        }
        if (argumentos.contains("aab"))
            cfg.android.generarAab = argumentos["aab"].get<bool>();
        if (argumentos.contains("gradleOnly"))
            cfg.android.soloGenerarProyectoGradle = argumentos["gradleOnly"].get<bool>();
    }
    cfg.onLog = [&](const std::string& linea) {
        std::lock_guard<std::mutex> lock(mutex);
        ultimas.push_back(linea);
        if (ultimas.size() > kLineasDeLog) ultimas.pop_front();
    };
    cfg.onFinalizado = [&](bool ok, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mutex);
        exito = ok;
        mensaje = msg;
    };
    registrarEvento("Exportación iniciada: " + nombre, proyecto);
    {
        // GameExporter escribe trazas "[Exporter] ..." en std::cout; redirigir
        // durante la exportacion para no contaminar la respuesta JSON de stdout.
        std::ostringstream sumidero;
        std::streambuf* previoCout = std::cout.rdbuf(sumidero.rdbuf());
        struct RestaurarCout {
            std::streambuf* buf;
            ~RestaurarCout() { if (buf) std::cout.rdbuf(buf); }
        } restaurar{previoCout};

        GameExporter exportador(cfg);
        exportador.iniciar();
        while (!exportador.haTerminado()) std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::lock_guard<std::mutex> lock(mutex);
        if (mensaje.empty()) mensaje = exportador.mensajeFinal();
    }  // el destructor espera al hilo del exportador y restaura std::cout

    nlohmann::json log = nlohmann::json::array();
    for (const auto& l : ultimas) log.push_back(l);
    nlohmann::json out = {{"project", proyecto},
                          {"platform", GameExporter::etiquetaPlataforma(plataforma)},
                          {"outputDir", cfg.directorioSalida},
                          {"executable", ejecutable},
                          {"message", mensaje},
                          {"logFile", GameExporter::rutaLogExportacion()},
                          {"lastLog", log}};
    if (!exito) {
        registrarErrorOperacional("export_failed", "Exportación fallida: " + mensaje);
        ResultadoComando fallo = ResultadoComando::fallo("export_failed", "La exportación falló: " + mensaje +
                                                                              " (detalle en lastLog y logFile)",
                                                         codigosSalida::kFalloGeneral);
        fallo.respuesta.resultado = out;
        return fallo;
    }
    registrarEvento("Exportación terminada: " + cfg.directorioSalida, proyecto);
    out["exported"] = true;
    return ResultadoComando::exito(out);
}

ResultadoComando toolchainEstado(const nlohmann::json& argumentos) {
    std::string error;
    if (!validarArgumentos(argumentos, {{"target", false, nlohmann::json::value_t::string}}, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    auto serializar = [](const EstadoSistemaToolchain& st) {
        nlohmann::json subs = nlohmann::json::array();
        for (const auto& s : st.subdependencias) {
            subs.push_back({
                {"name", s.nombre},
                {"installed", s.instalada},
                {"required", s.requerida},
                {"path", s.ruta},
                {"detail", s.detalle},
            });
        }
        return nlohmann::json{
            {"id", st.clave},
            {"title", st.titulo},
            {"license", st.licencia},
            {"status", textoEstadoToolchain(st.estado)},
            {"ready", st.estado == EstadoToolchain::Listo},
            {"summary", st.resumen},
            {"basePath", st.rutaBase},
            {"logFile", st.rutaLog},
            {"requiredDiskMB", st.espacioRequeridoMB},
            {"installable", st.instalableEnMotor},
            {"updatable", st.actualizableEnMotor},
            {"dependencies", std::move(subs)},
        };
    };

    nlohmann::json lista = nlohmann::json::array();
    if (argumentos.contains("target")) {
        IdToolchain id = IdToolchain::Total;
        const std::string pedida = minusculas(argumentos["target"].get<std::string>());
        if (!toolchainDesdeClave(pedida, id)) {
            error = "Toolchain desconocido: " + pedida +
                    " (usa android | desktop | java | kotlin | rust | emulator | scrcpy)";
            registrarErrorUso("invalid_request", error);
            return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
        }
        lista.push_back(serializar(gestor.escanear(id)));
    } else {
        for (const auto& st : gestor.escanearTodo()) {
            lista.push_back(serializar(st));
        }
    }

    nlohmann::json dispositivos = nlohmann::json::array();
    for (const auto& d : gestor.listarDispositivosAdb()) {
        dispositivos.push_back({
            {"serial", d.serial},
            {"model", d.modelo},
            {"state", d.estadoAdb},
            {"emulator", d.esEmulador},
        });
    }

    return ResultadoComando::exito({
        {"toolchainsDir", gestor.raizToolchains()},
        {"freeDiskMB", gestor.espacioLibreMB()},
        {"count", lista.size()},
        {"toolchains", std::move(lista)},
        {"devices", std::move(dispositivos)},
    });
}

ResultadoComando toolchainInstalar(const nlohmann::json& argumentos) {
    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"target", true, nlohmann::json::value_t::string},
                            {"update", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    IdToolchain id = IdToolchain::Total;
    const std::string pedida = minusculas(argumentos["target"].get<std::string>());
    if (!toolchainDesdeClave(pedida, id)) {
        error = "Toolchain desconocido: " + pedida +
                " (usa android | java | kotlin | rust | emulator | scrcpy)";
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    const bool actualizar = argumentos.value("update", false);

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    std::string msg;
    std::vector<std::string> logLineas;
    const bool ok = gestor.instalarSincronico(id, actualizar, msg, &logLineas);

    nlohmann::json logJson = nlohmann::json::array();
    for (const auto& l : logLineas) logJson.push_back(l);
    nlohmann::json out = {
        {"target", claveDeToolchain(id)},
        {"update", actualizar},
        {"toolchainsDir", gestor.raizToolchains()},
        {"logFile", gestor.rutaLogDe(id)},
        {"installed", ok},
        {"message", msg},
        {"log", std::move(logJson)},
    };
    if (!ok) {
        ResultadoComando fallo = ResultadoComando::fallo(
            "toolchain_install_failed", msg, codigosSalida::kFalloGeneral);
        fallo.respuesta.resultado = std::move(out);
        return fallo;
    }
    return ResultadoComando::exito(std::move(out));
}

}  // namespace funshi
