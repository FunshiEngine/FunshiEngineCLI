/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosAndroid.h"

#include <Configuracion/ProjectPaths.h>
#include <FileManager/Procesos/Proceso.h>
#include <Toolchains/GestorToolchains.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

std::string sanitizarSegmentoPaquete(const std::string& nombre) {
    std::string out;
    for (unsigned char c : nombre) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    if (out.empty() || std::isdigit(static_cast<unsigned char>(out.front()))) {
        out = "app" + out;
    }
    return out;
}

std::string inferirPackageNameDesdeGradle(const fs::path& dirExport) {
    const fs::path gradle = dirExport / "app" / "build.gradle.kts";
    std::ifstream in(gradle);
    if (!in.is_open()) return {};
    std::string linea;
    while (std::getline(in, linea)) {
        const auto pos = linea.find("applicationId");
        if (pos == std::string::npos) continue;
        const auto q1 = linea.find('"', pos);
        if (q1 == std::string::npos) continue;
        const auto q2 = linea.find('"', q1 + 1);
        if (q2 != std::string::npos && q2 > q1 + 1) {
            return linea.substr(q1 + 1, q2 - q1 - 1);
        }
    }
    return {};
}

fs::path rutaLogTemporalAdb(const std::string& prefijo) {
    std::error_code ec;
    const fs::path base = fs::temp_directory_path(ec);
    const auto ts = std::chrono::steady_clock::now().time_since_epoch().count();
    return base / (prefijo + "_" + std::to_string(ts) + ".log");
}

std::string leerArchivoTexto(const fs::path& ruta) {
    std::ifstream in(ruta, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool asegurarAdbYSerial(const GestorToolchains& gestor,
                        const std::string& serialSolicitado,
                        std::string& adbOut,
                        std::string& serialResuelto,
                        ResultadoComando& errorOut) {
    adbOut = gestor.rutaAdb();
    if (adbOut.empty()) {
        const std::string msg =
            "No se encontro adb. Instala el toolchain Android con toolchain.install target=android.";
        registrarErrorOperacional("adb_unavailable", msg);
        errorOut = ResultadoComando::fallo("adb_unavailable", msg, codigosSalida::kFalloGeneral);
        return false;
    }
    if (!serialSolicitado.empty()) {
        serialResuelto = serialSolicitado;
        return true;
    }
    const auto dispositivos = gestor.listarDispositivosAdb();
    for (const auto& d : dispositivos) {
        if (d.estadoAdb == "device") {
            serialResuelto = d.serial;
            return true;
        }
    }
    const std::string msg =
        "No hay ningun dispositivo Android conectado en estado 'device'. "
        "Conecta un telefono con depuracion USB o inicia un emulador.";
    registrarErrorOperacional("android_no_device", msg);
    errorOut = ResultadoComando::fallo("android_no_device", msg, codigosSalida::kRecursoNoEncontrado);
    return false;
}

}  // namespace

ResultadoComando androidDispositivos(const nlohmann::json& argumentos) {
    std::string error;
    if (!validarArgumentos(argumentos, {}, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    const std::string adb = gestor.rutaAdb();
    nlohmann::json lista = nlohmann::json::array();
    const char* omitirAdbEnv = std::getenv("FUNSHI_NO_ADB_PROBE");
    const bool omitirAdb = (omitirAdbEnv != nullptr && std::string(omitirAdbEnv) == "1");
    if (!adb.empty() && !omitirAdb) {
        for (const auto& d : gestor.listarDispositivosAdb()) {
            lista.push_back({
                {"serial", d.serial},
                {"model", d.modelo},
                {"state", d.estadoAdb},
                {"emulator", d.esEmulador},
                {"ready", d.estadoAdb == "device"},
            });
        }
    }
    return ResultadoComando::exito({
        {"adbAvailable", !adb.empty()},
        {"adbPath", adb},
        {"count", lista.size()},
        {"devices", std::move(lista)},
    });
}

ResultadoComando androidDesplegar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"project", false, nlohmann::json::value_t::string},
                            {"apk", false, nlohmann::json::value_t::string},
                            {"packageName", false, nlohmann::json::value_t::string},
                            {"serial", false, nlohmann::json::value_t::string},
                            {"launch", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::string proyecto;
    if (argumentos.contains("project")) {
        ResultadoComando resProy;
        if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;
    }

    fs::path rutaApk;
    fs::path dirExport;
    if (argumentos.contains("apk") && !argumentos["apk"].get<std::string>().empty()) {
        rutaApk = argumentos["apk"].get<std::string>();
        dirExport = rutaApk.parent_path();
    } else if (!proyecto.empty()) {
        dirExport = fs::path(ProjectPaths::directorioExportaciones()) / proyecto;
        const fs::path dbg = dirExport / "app" / "build" / "outputs" / "apk" / "debug" / "app-debug.apk";
        const fs::path rel = dirExport / "app" / "build" / "outputs" / "apk" / "release" / "app-release.apk";
        std::error_code ec;
        if (fs::exists(dbg, ec)) {
            rutaApk = dbg;
        } else if (fs::exists(rel, ec)) {
            rutaApk = rel;
        } else {
            rutaApk = dbg;
        }
    } else {
        error = "Indica 'apk' o 'project' para ubicar el APK a desplegar";
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::error_code ec;
    if (!fs::is_regular_file(rutaApk, ec)) {
        error = "APK no encontrado: " + rutaApk.string();
        registrarErrorOperacional("apk_not_found", error);
        return ResultadoComando::fallo("apk_not_found", error, codigosSalida::kRecursoNoEncontrado);
    }

    std::string packageName = argumentos.value("packageName", std::string());
    if (packageName.empty() && !dirExport.empty()) {
        packageName = inferirPackageNameDesdeGradle(dirExport);
    }
    if (packageName.empty() && !proyecto.empty()) {
        packageName = "com.funshi." + sanitizarSegmentoPaquete(proyecto);
    }

    const std::string serialPedido = argumentos.value("serial", std::string());
    const bool lanzar = argumentos.value("launch", true);

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    std::string adb;
    std::string serial;
    ResultadoComando errAdb;
    if (!asegurarAdbYSerial(gestor, serialPedido, adb, serial, errAdb)) return errAdb;

    std::string msg;
    bool ok = false;
    if (lanzar) {
        ok = gestor.desplegarApkEnDispositivo(rutaApk.string(), packageName, serial, msg);
    } else {
        const fs::path tmpLog = rutaLogTemporalAdb("funshi_adb_install");
        const int rc = Proceso::ejecutar({adb, "-s", serial, "install", "-r", rutaApk.string()},
                                         tmpLog.string());
        msg = leerArchivoTexto(tmpLog);
        fs::remove(tmpLog, ec);
        ok = (rc == 0);
        if (ok && msg.empty()) msg = "APK instalado correctamente en " + serial;
    }

    nlohmann::json out = {
        {"deployed", ok},
        {"launched", ok && lanzar},
        {"apk", rutaApk.string()},
        {"packageName", packageName},
        {"serial", serial},
        {"message", msg},
    };
    if (!proyecto.empty()) out["project"] = proyecto;
    if (!ok) {
        ResultadoComando fallo = ResultadoComando::fallo(
            "android_deploy_failed", msg.empty() ? "Fallo el despliegue via adb" : msg,
            codigosSalida::kFalloGeneral);
        fallo.respuesta.resultado = std::move(out);
        return fallo;
    }
    registrarEvento("APK desplegado en Android (" + serial + "): " + rutaApk.string(), proyecto);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando androidLogcat(const nlohmann::json& argumentos) {
    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"serial", false, nlohmann::json::value_t::string},
                            {"tags", false, nlohmann::json::value_t::array},
                            {"lines", false, nlohmann::json::value_t::number_integer},
                            {"filter", false, nlohmann::json::value_t::string},
                            {"clear", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    std::string adb;
    std::string serial;
    ResultadoComando errAdb;
    if (!asegurarAdbYSerial(gestor, argumentos.value("serial", std::string()),
                            adb, serial, errAdb)) {
        return errAdb;
    }

    std::error_code ec;
    const bool limpiar = argumentos.value("clear", false);
    if (limpiar) {
        const fs::path tmpClr = rutaLogTemporalAdb("funshi_logcat_clear");
        const int rcClr = Proceso::ejecutar({adb, "-s", serial, "logcat", "-c"}, tmpClr.string());
        fs::remove(tmpClr, ec);
        if (rcClr != 0) {
            return ResultadoComando::fallo("android_logcat_failed",
                                           "No se pudo limpiar logcat en " + serial,
                                           codigosSalida::kFalloGeneral);
        }
        return ResultadoComando::exito({
            {"serial", serial},
            {"cleared", true},
            {"count", 0},
            {"lines", nlohmann::json::array()},
        });
    }

    const int maxLineas = std::clamp(argumentos.value("lines", 60), 1, 1000);
    std::vector<std::string> argv = {adb, "-s", serial, "logcat", "-d"};
    if (argumentos.contains("tags") && !argumentos["tags"].empty()) {
        argv.push_back("-s");
        for (const auto& t : argumentos["tags"]) {
            if (t.is_string() && !t.get<std::string>().empty()) {
                argv.push_back(t.get<std::string>());
            }
        }
    }

    const fs::path tmpLog = rutaLogTemporalAdb("funshi_logcat");
    const int rc = Proceso::ejecutar(argv, tmpLog.string());
    const std::string crudo = leerArchivoTexto(tmpLog);
    fs::remove(tmpLog, ec);
    if (rc != 0) {
        return ResultadoComando::fallo("android_logcat_failed",
                                       "No se pudo leer logcat: " + crudo,
                                       codigosSalida::kFalloGeneral);
    }

    const std::string filtro = argumentos.value("filter", std::string());
    std::vector<std::string> todas;
    std::istringstream iss(crudo);
    std::string linea;
    while (std::getline(iss, linea)) {
        while (!linea.empty() && (linea.back() == '\r' || linea.back() == '\n')) {
            linea.pop_back();
        }
        if (linea.empty()) continue;
        if (!filtro.empty() && linea.find(filtro) == std::string::npos) continue;
        todas.push_back(std::move(linea));
    }

    const std::size_t inicio =
        (todas.size() > static_cast<std::size_t>(maxLineas))
            ? (todas.size() - static_cast<std::size_t>(maxLineas))
            : 0;
    nlohmann::json lineasJson = nlohmann::json::array();
    for (std::size_t i = inicio; i < todas.size(); ++i) {
        lineasJson.push_back(todas[i]);
    }
    return ResultadoComando::exito({
        {"serial", serial},
        {"cleared", false},
        {"totalMatched", todas.size()},
        {"count", lineasJson.size()},
        {"lines", std::move(lineasJson)},
    });
}

ResultadoComando androidCaptura(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"project", false, nlohmann::json::value_t::string},
                            {"serial", false, nlohmann::json::value_t::string},
                            {"output", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::string proyecto;
    if (argumentos.contains("project")) {
        ResultadoComando resProy;
        if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;
    }

    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    std::string adb;
    std::string serial;
    ResultadoComando errAdb;
    if (!asegurarAdbYSerial(gestor, argumentos.value("serial", std::string()),
                            adb, serial, errAdb)) {
        return errAdb;
    }

    std::error_code ec;
    fs::path destino;
    if (argumentos.contains("output") && !argumentos["output"].get<std::string>().empty()) {
        destino = argumentos["output"].get<std::string>();
    } else if (!proyecto.empty()) {
        destino = fs::path(ProjectPaths::directorioMemory(proyecto)) / "captura_android.png";
    } else {
        destino = fs::temp_directory_path(ec) / "funshi_android_screenshot.png";
    }
    if (!destino.parent_path().empty()) {
        fs::create_directories(destino.parent_path(), ec);
    }

    const std::string remoto = "/data/local/tmp/funshi_cli_screencap.png";
    const fs::path tmpLog = rutaLogTemporalAdb("funshi_screencap");
    const int rcCap = Proceso::ejecutar({adb, "-s", serial, "shell", "screencap", "-p", remoto},
                                        tmpLog.string());
    if (rcCap != 0) {
        const std::string det = leerArchivoTexto(tmpLog);
        fs::remove(tmpLog, ec);
        return ResultadoComando::fallo("android_screenshot_failed",
                                       "screencap fallo en " + serial + ": " + det,
                                       codigosSalida::kFalloGeneral);
    }
    const int rcPull = Proceso::ejecutar({adb, "-s", serial, "pull", remoto, destino.string()},
                                         tmpLog.string());
    Proceso::ejecutar({adb, "-s", serial, "shell", "rm", "-f", remoto}, tmpLog.string());
    const std::string detPull = leerArchivoTexto(tmpLog);
    fs::remove(tmpLog, ec);

    if (rcPull != 0 || !fs::is_regular_file(destino, ec)) {
        return ResultadoComando::fallo("android_screenshot_failed",
                                       "No se pudo descargar la captura desde " + serial + ": " + detPull,
                                       codigosSalida::kFalloGeneral);
    }

    const auto bytes = fs::file_size(destino, ec);
    nlohmann::json out = {
        {"captured", true},
        {"serial", serial},
        {"path", fs::absolute(destino, ec).string()},
        {"bytes", ec ? 0ULL : static_cast<unsigned long long>(bytes)},
    };
    if (!proyecto.empty()) out["project"] = proyecto;
    return ResultadoComando::exito(std::move(out));
}

}  // namespace funshi
