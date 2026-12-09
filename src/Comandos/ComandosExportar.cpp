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
#include <miniz/miniz.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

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
                                        {"outputDir", false, nlohmann::json::value_t::string},
                                        {"androidFormat", false, nlohmann::json::value_t::string},
                                        {"packageName", false, nlohmann::json::value_t::string},
                                        {"versionCode", false, nlohmann::json::value_t::number_integer},
                                        {"versionName", false, nlohmann::json::value_t::string},
                                        {"orientation", false, nlohmann::json::value_t::string},
                                        {"abis", false, nlohmann::json::value_t::array},
                                        {"aab", false, nlohmann::json::value_t::boolean},
                                        {"gradleOnly", false, nlohmann::json::value_t::boolean},
                                        {"deploy", false, nlohmann::json::value_t::boolean},
                                        {"serial", false, nlohmann::json::value_t::string}},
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
    cfg.directorioSalida =
        (argumentos.contains("outputDir") && !argumentos["outputDir"].get<std::string>().empty())
            ? argumentos["outputDir"].get<std::string>()
            : (ProjectPaths::directorioExportaciones() + "/" + nombre);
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
        if (argumentos.contains("androidFormat")) {
            const std::string fmt = minusculas(argumentos["androidFormat"].get<std::string>());
            if (fmt == "aab") cfg.android.generarAab = true;
            else if (fmt == "apk") cfg.android.generarAab = false;
        }
        if (argumentos.contains("aab"))
            cfg.android.generarAab = argumentos["aab"].get<bool>();
        if (argumentos.contains("gradleOnly"))
            cfg.android.soloGenerarProyectoGradle = argumentos["gradleOnly"].get<bool>();
        if (argumentos.contains("deploy"))
            cfg.android.desplegarEnDispositivo = argumentos["deploy"].get<bool>();
        if (argumentos.contains("serial"))
            cfg.android.serialDispositivo = argumentos["serial"].get<std::string>();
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
    const char* omitirAdbEnv = std::getenv("FUNSHI_NO_ADB_PROBE");
    const bool omitirAdb = (omitirAdbEnv != nullptr && std::string(omitirAdbEnv) == "1");
    if (!omitirAdb) {
        for (const auto& d : gestor.listarDispositivosAdb()) {
            dispositivos.push_back({
                {"serial", d.serial},
                {"model", d.modelo},
                {"state", d.estadoAdb},
                {"emulator", d.esEmulador},
            });
        }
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

ResultadoComando exportarInspeccionar(const nlohmann::json& argumentosIn) {
    namespace fs = std::filesystem;
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"project", false, nlohmann::json::value_t::string},
                            {"name", false, nlohmann::json::value_t::string},
                            {"path", false, nlohmann::json::value_t::string},
                            {"outputDir", false, nlohmann::json::value_t::string},
                            {"apk", false, nlohmann::json::value_t::string},
                            {"checkScripts", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::string proyecto;
    if (argumentos.contains("project")) {
        ResultadoComando resProy;
        if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;
    }

    const std::string nombre = argumentos.value("name", proyecto);
    const bool verificarScripts = argumentos.value("checkScripts", true);
    fs::path dirExport;
    fs::path rutaApk;
    std::error_code ec;
    if (argumentos.contains("path") && !argumentos["path"].get<std::string>().empty()) {
        const fs::path p = argumentos["path"].get<std::string>();
        if (fs::is_regular_file(p, ec)) {
            rutaApk = p;
        } else if (fs::is_directory(p, ec)) {
            dirExport = p;
        } else {
            error = "La ruta indicada en 'path' no existe: " + p.string();
            registrarErrorOperacional("export_not_found", error);
            return ResultadoComando::fallo("export_not_found", error, codigosSalida::kRecursoNoEncontrado);
        }
    }
    if (argumentos.contains("apk") && !argumentos["apk"].get<std::string>().empty()) {
        rutaApk = argumentos["apk"].get<std::string>();
    }
    if (argumentos.contains("outputDir") && !argumentos["outputDir"].get<std::string>().empty()) {
        dirExport = argumentos["outputDir"].get<std::string>();
    } else if (dirExport.empty() && rutaApk.empty() && !nombre.empty()) {
        dirExport = fs::path(ProjectPaths::directorioExportaciones()) / nombre;
    }
    if (rutaApk.empty() && !dirExport.empty()) {
        const fs::path dbg = dirExport / "app" / "build" / "outputs" / "apk" / "debug" / "app-debug.apk";
        const fs::path rel = dirExport / "app" / "build" / "outputs" / "apk" / "release" / "app-release.apk";
        if (fs::is_regular_file(dbg, ec)) rutaApk = dbg;
        else if (fs::is_regular_file(rel, ec)) rutaApk = rel;
    }

    const bool hayApk = !rutaApk.empty() && fs::is_regular_file(rutaApk, ec);
    const bool hayDir = !dirExport.empty() && fs::is_directory(dirExport, ec);
    if (!hayApk && !hayDir) {
        error = "No se encontro exportacion ni APK para inspeccionar (indica project, outputDir o apk)";
        registrarErrorOperacional("export_not_found", error);
        return ResultadoComando::fallo("export_not_found", error, codigosSalida::kRecursoNoEncontrado);
    }

    std::set<std::string> archivosEmpaquetados;
    std::set<std::string> entradasManifiesto;
    nlohmann::json warnings = nlohmann::json::array();
    nlohmann::json dotfiles = nlohmann::json::array();
    bool tieneJuegoExportado = false;
    bool tieneManifiesto = false;
    bool tieneBuildId = false;
    bool tieneInputActions = false;
    std::string fuente = "directory";
    unsigned long long apkBytes = 0;

    auto parsearManifiestoTexto = [&](const std::string& contenido) {
        std::istringstream iss(contenido);
        std::string linea;
        while (std::getline(iss, linea)) {
            while (!linea.empty() && (linea.back() == '\r' || linea.back() == '\n')) linea.pop_back();
            if (!linea.empty()) entradasManifiesto.insert(linea);
        }
    };

    if (hayApk) {
        fuente = "apk";
        apkBytes = static_cast<unsigned long long>(fs::file_size(rutaApk, ec));
        mz_zip_archive zip{};
        if (!mz_zip_reader_init_file(&zip, rutaApk.string().c_str(), 0)) {
            return ResultadoComando::fallo("export_inspect_failed",
                                           "No se pudo abrir el APK como archivo ZIP: " + rutaApk.string(),
                                           codigosSalida::kFalloGeneral);
        }
        const mz_uint total = mz_zip_reader_get_num_files(&zip);
        const std::string prefijo = "assets/Data/";
        for (mz_uint i = 0; i < total; ++i) {
            mz_zip_archive_file_stat st{};
            if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
            const std::string nom(st.m_filename);
            if (nom.rfind(prefijo, 0) != 0 || st.m_is_directory) continue;
            const std::string rel = nom.substr(prefijo.size());
            archivosEmpaquetados.insert(rel);
            if (rel == "JuegoExportado.json") tieneJuegoExportado = true;
            else if (rel == "funshi_manifest.txt") {
                tieneManifiesto = true;
                std::size_t tam = 0;
                if (void* ptr = mz_zip_reader_extract_to_heap(&zip, i, &tam, 0)) {
                    parsearManifiestoTexto(std::string(static_cast<const char*>(ptr), tam));
                    mz_free(ptr);
                }
            } else if (rel == "funshi_build_id.txt") {
                tieneBuildId = true;
            } else if (rel == "Data/InputActions.json") {
                tieneInputActions = true;
            }
        }
        mz_zip_reader_end(&zip);
    } else {
        fs::path dataDir = dirExport / "app" / "src" / "main" / "assets" / "Data";
        if (!fs::is_directory(dataDir, ec)) dataDir = dirExport / "Data";
        if (!fs::is_directory(dataDir, ec)) dataDir = dirExport;
        for (const auto& entry : fs::recursive_directory_iterator(dataDir, ec)) {
            if (ec || !entry.is_regular_file(ec)) continue;
            const fs::path relPath = fs::relative(entry.path(), dataDir, ec);
            if (ec || relPath.empty()) continue;
            const std::string rel = relPath.generic_string();
            archivosEmpaquetados.insert(rel);
            if (rel == "JuegoExportado.json") tieneJuegoExportado = true;
            else if (rel == "funshi_manifest.txt") {
                tieneManifiesto = true;
                std::ifstream mf(entry.path(), std::ios::binary);
                std::ostringstream ss;
                ss << mf.rdbuf();
                parsearManifiestoTexto(ss.str());
            } else if (rel == "funshi_build_id.txt") {
                tieneBuildId = true;
            } else if (rel == "Data/InputActions.json") {
                tieneInputActions = true;
            }
            if (!rel.empty() && rel.front() == '.') {
                dotfiles.push_back(rel);
                warnings.push_back("Archivo oculto en assets/Data (AAPT2 suele ignorarlo en APK): " + rel);
            }
        }
    }

    if (!tieneJuegoExportado) warnings.push_back("Falta JuegoExportado.json en assets/Data");
    if (fuente == "apk" && !tieneManifiesto) {
        warnings.push_back("Falta funshi_manifest.txt en el APK (los assets en subcarpetas no se extraeran en Android)");
    }
    if (fuente == "apk" && !tieneBuildId) {
        warnings.push_back("Falta funshi_build_id.txt en el APK (actualizaciones incrementales podrian omitir resincronizacion)");
    }

    // Validar que todas las entradas del manifiesto realmente existan en el paquete
    nlohmann::json missingAssets = nlohmann::json::array();
    for (const auto& m : entradasManifiesto) {
        if (archivosEmpaquetados.find(m) == archivosEmpaquetados.end()) {
            missingAssets.push_back(m);
            warnings.push_back("Entrada en funshi_manifest.txt ausente en el paquete: " + m);
        }
    }

    // Si se indico proyecto, cruzar rutas literales de assets en Scripts/*.cpp
    if (verificarScripts && !proyecto.empty()) {
        const fs::path scriptsDir = ProjectPaths::directorioScripts(proyecto);
        if (fs::is_directory(scriptsDir, ec)) {
            const std::regex reAsset(
                R"delim("([A-Za-z0-9_./-]+\.(?:wav|ogg|mp3|flac|png|jpg|jpeg|obj|glb|gltf|html))")delim",
                std::regex::icase);
            std::set<std::string> refsScripts;
            for (const auto& entry : fs::recursive_directory_iterator(scriptsDir, ec)) {
                if (ec || !entry.is_regular_file(ec)) continue;
                std::ifstream sf(entry.path(), std::ios::binary);
                std::ostringstream ss;
                ss << sf.rdbuf();
                const std::string contenido = ss.str();
                for (std::sregex_iterator it(contenido.begin(), contenido.end(), reAsset), end;
                     it != end; ++it) {
                    refsScripts.insert((*it)[1].str());
                }
            }
            for (const auto& ref : refsScripts) {
                if (archivosEmpaquetados.find(ref) == archivosEmpaquetados.end()) {
                    missingAssets.push_back(ref);
                    warnings.push_back("Asset referenciado en script no encontrado en exportacion: " + ref);
                }
            }
        }
    }

    nlohmann::json out = {
        {"source", fuente},
        {"valid", warnings.empty() && missingAssets.empty()},
        {"hasJuegoExportado", tieneJuegoExportado},
        {"hasAssetManifest", tieneManifiesto},
        {"hasBuildId", tieneBuildId},
        {"hasInputActions", tieneInputActions},
        {"packagedCount", archivosEmpaquetados.size()},
        {"manifestCount", entradasManifiesto.size()},
        {"dotfiles", std::move(dotfiles)},
        {"missingAssets", std::move(missingAssets)},
        {"warnings", std::move(warnings)},
    };
    if (!proyecto.empty()) out["project"] = proyecto;
    if (hayDir) out["outputDir"] = dirExport.string();
    if (hayApk) {
        out["apkPath"] = rutaApk.string();
        out["apkBytes"] = apkBytes;
    }
    return ResultadoComando::exito(std::move(out));
}

}  // namespace funshi
