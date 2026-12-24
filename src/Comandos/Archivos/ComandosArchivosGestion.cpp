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
// Importación, listado, borrado y renombrado dentro de src/.
#include "Comandos/Archivos/ComandosArchivos.h"
#include "Comandos/ComandosBorrado.h"
#include "Comandos/ComandosPapelera.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
#include <Assets/AssetPath.h>

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <FileManager/Procesos/Proceso.h>
#include <Toolchains/GestorToolchains.h>

#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Comandos/ComandosComun.h"
namespace funshi {

namespace fs = std::filesystem;

ResultadoComando proyectoDirImportar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"project", true, nlohmann::json::value_t::string},
        {"source", true, nlohmann::json::value_t::string},
        {"path", true, nlohmann::json::value_t::string},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    nombreProyecto = argumentos["project"].get<std::string>();
    const std::string sourcePath = argumentos["source"].get<std::string>();
    const std::string rutaRelativa = argumentos["path"].get<std::string>();
    const bool overwrite = argumentos.value("overwrite", false);

    ProjectManager::Proyecto proyecto;
    if (!resolverProyectoPorNombreODirectorio(nombreProyecto, proyecto, error)) {
        registrarErrorOperacional("invalid_project", error);
        return ResultadoComando::fallo("invalid_project", error,
                                       codigosSalida::kProyectoInvalido);
    }

    std::error_code ec;
    if (!fs::exists(sourcePath, ec) || ec) {
        registrarErrorOperacional("source_not_found", "La carpeta origen no existe: " + sourcePath);
        return ResultadoComando::fallo("source_not_found",
                                       "La carpeta origen no existe: " + sourcePath,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!fs::is_directory(sourcePath, ec) || ec) {
        registrarErrorOperacional("source_not_directory", "El origen no es un directorio: " + sourcePath);
        return ResultadoComando::fallo("source_not_directory",
                                       "El origen no es un directorio: " + sourcePath,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    const std::string srcDir = ProjectPaths::directorioSrc(nombreProyecto);
    const fs::path destPath = fs::path(srcDir) / rutaRelativa;

    // Validar que la ruta no escape del directorio src.
    ResultadoComando errorRuta;
    if (!rutaSegura(srcDir, destPath,
                    "La ruta destino intenta escapar del directorio src del proyecto",
                    errorRuta)) {
        return errorRuta;
    }

    // Si el destino existe y no se permite overwrite, error.
    if (fs::exists(destPath, ec) && !overwrite) {
        const std::string mensaje =
            "El destino ya existe: " + rutaRelativa + " (usa overwrite: true para reemplazar)";
        registrarErrorOperacional("destination_exists", mensaje);
        return ResultadoComando::fallo("destination_exists", mensaje,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    // Si existe y overwrite=true, borrar primero.
    if (fs::exists(destPath, ec) && overwrite) {
        fs::remove_all(destPath, ec);
        if (ec) {
            const std::string mensaje =
                "No se pudo eliminar el destino existente: " + ec.message();
            registrarErrorOperacional("remove_failed", mensaje);
            return ResultadoComando::fallo("remove_failed", mensaje,
                                           codigosSalida::kFalloEscritura);
        }
    }

    // Copiar recursivamente.
    const fs::copy_options opciones = fs::copy_options::recursive |
                                      fs::copy_options::overwrite_existing;
    fs::copy(sourcePath, destPath, opciones, ec);
    if (ec) {
        const std::string mensaje = "Error al copiar la carpeta: " + ec.message();
        registrarErrorOperacional("copy_failed", mensaje);
        return ResultadoComando::fallo("copy_failed", mensaje,
                                       codigosSalida::kFalloEscritura);
    }

    // Contar archivos copiados.
    size_t fileCount = 0;
    for (const auto& entry : fs::recursive_directory_iterator(destPath, ec)) {
        if (entry.is_regular_file(ec)) fileCount++;
    }

    registrarErrorOperacional("dir_imported",
                              "Carpeta importada: " + rutaRelativa + " (" +
                                  std::to_string(fileCount) + " archivos)");
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"source", sourcePath},
        {"destination", rutaRelativa},
        {"filesCopied", static_cast<long long>(fileCount)},
        {"overwrite", overwrite}
    });
}

ResultadoComando proyectoSrcListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"path", false, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    const std::string subruta = argumentos.value("path", std::string{});
    const std::string srcDir = ProjectPaths::directorioSrc(nombreProyecto);
    std::error_code ec;
    nlohmann::json entries = nlohmann::json::array();

    std::filesystem::path dirPath = std::filesystem::path(srcDir);
    if (!subruta.empty()) {
        dirPath /= subruta;
    }

    // Validar que la ruta no escape del directorio src.
    ResultadoComando errorRuta;
    if (!rutaSegura(srcDir, dirPath,
                    "La ruta intenta escapar del directorio src del proyecto",
                    errorRuta)) {
        return errorRuta;
    }

    if (std::filesystem::exists(dirPath, ec) && !ec) {
        if (!std::filesystem::is_directory(dirPath, ec)) {
            const std::string mensaje = "La ruta no es un directorio: " + subruta;
            registrarErrorOperacional("not_a_directory", mensaje);
            return ResultadoComando::fallo("not_a_directory", mensaje,
                                           codigosSalida::kRecursoNoEncontrado);
        }
        for (const auto& entry : std::filesystem::directory_iterator(dirPath, ec)) {
            if (!entry.is_regular_file(ec) && !entry.is_directory(ec)) continue;
            nlohmann::json item;
            item["name"] = entry.path().filename().string();
            std::error_code rec;
            auto rel = std::filesystem::relative(entry.path(), fs::path(srcDir), rec);
            item["path"] = rec ? entry.path().filename().string() : rel.generic_string();
            item["type"] = entry.is_directory(ec) ? "directory" : "file";
            if (entry.is_regular_file(ec)) {
                item["size"] = static_cast<long long>(entry.file_size(ec));
            }
            entries.push_back(std::move(item));
        }
    } else if (!subruta.empty()) {
        const std::string mensaje = "El directorio no existe: " + subruta;
        registrarErrorOperacional("not_found", mensaje);
        return ResultadoComando::fallo("not_found", mensaje,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"entries", entries},
        {"count", static_cast<long long>(entries.size())}
    });
}

ResultadoComando proyectoSrcLeer(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"path", true, nlohmann::json::value_t::string},
        {"maxBytes", false, nlohmann::json::value_t::number_unsigned},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    const std::string rutaRelativa = argumentos["path"].get<std::string>();
    const std::size_t maxBytes = static_cast<std::size_t>(
        argumentos.value("maxBytes", static_cast<unsigned long long>(256 * 1024)));
    const std::string srcDir = ProjectPaths::directorioSrc(nombreProyecto);
    const fs::path rutaCompleta = fs::path(srcDir) / rutaRelativa;

    ResultadoComando errorRuta;
    if (!rutaSegura(srcDir, rutaCompleta,
                    "La ruta intenta escapar del directorio src del proyecto",
                    errorRuta)) {
        return errorRuta;
    }

    std::error_code ec;
    if (!fs::exists(rutaCompleta, ec) || ec) {
        const std::string mensaje = "El archivo no existe: " + rutaRelativa;
        registrarErrorOperacional("not_found", mensaje);
        return ResultadoComando::fallo("not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
    }
    if (fs::is_directory(rutaCompleta, ec)) {
        const std::string mensaje = "La ruta es un directorio, no un archivo: " + rutaRelativa;
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    }

    const auto tam = fs::file_size(rutaCompleta, ec);
    if (ec) {
        const std::string mensaje = "No se pudo leer el tamaño del archivo: " + ec.message();
        registrarErrorOperacional("read_failed", mensaje);
        return ResultadoComando::fallo("read_failed", mensaje, codigosSalida::kFalloEscritura);
    }

    std::ifstream file(rutaCompleta, std::ios::binary);
    if (!file) {
        const std::string mensaje = "No se pudo abrir el archivo: " + rutaRelativa;
        registrarErrorOperacional("read_failed", mensaje);
        return ResultadoComando::fallo("read_failed", mensaje, codigosSalida::kFalloEscritura);
    }

    const std::size_t leer = static_cast<std::size_t>(std::min<std::uintmax_t>(tam, maxBytes));
    std::string contenido(leer, '\0');
    file.read(contenido.data(), static_cast<std::streamsize>(leer));
    const bool truncado = tam > maxBytes;

    // Heurística simple de binario: bytes nulos en la muestra.
    const bool binario = contenido.find('\0') != std::string::npos;
    nlohmann::json respuesta = {
        {"project", nombreProyecto},
        {"path", rutaRelativa},
        {"size", static_cast<long long>(tam)},
        {"truncated", truncado},
        {"binary", binario},
    };
    if (binario) {
        respuesta["content"] = nullptr;
        respuesta["message"] = "El archivo parece binario; usa asset.import/asset.list o herramientas externas.";
    } else {
        respuesta["content"] = contenido;
    }
    return ResultadoComando::exito(respuesta);
}

ResultadoComando proyectoSrcBorrar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"path", true, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion, codigosSalida::kErrorUso);
    }

    const std::string rutaRelativa = argumentos["path"].get<std::string>();
    const std::string srcDir = ProjectPaths::directorioSrc(nombreProyecto);
    std::error_code ec;
    const fs::path rutaCompleta = fs::path(srcDir) / rutaRelativa;

    // Validar que la ruta no escape del directorio src.
    ResultadoComando errorRuta;
    if (!rutaSegura(srcDir, rutaCompleta,
                    "La ruta intenta escapar del directorio src del proyecto",
                    errorRuta)) {
        return errorRuta;
    }

    if (!std::filesystem::exists(rutaCompleta, ec) || ec) {
        const std::string mensaje = "El archivo o directorio no existe: " + rutaRelativa;
        registrarErrorOperacional("not_found", mensaje);
        return ResultadoComando::fallo("not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
    }

    // A la papelera; un archivo que algún objeto usa se quita de esos objetos.
    bool esDirectorio = std::filesystem::is_directory(rutaCompleta, ec);
    nlohmann::json quitadas = nlohmann::json::array();
    if (!esDirectorio) {
        ContextoEscena contexto(nombreProyecto);
        quitadas = quitarReferenciasA(&contexto.registro(), AssetPath::normalize(rutaRelativa), rutaCompleta.string());
        if (!quitadas.empty()) guardarEscena(contexto, nombreProyecto);
    }
    std::string error;
    const int enPapelera = moverAPapelera(nombreProyecto, AssetPath::normalize(rutaRelativa), rutaCompleta,
                                          esDirectorio ? "directory" : "file", quitadas, error);
    if (enPapelera < 0) {
        registrarErrorOperacional("remove_failed", error);
        return ResultadoComando::fallo("remove_failed", error, codigosSalida::kFalloEscritura);
    }

    registrarErrorOperacional("src_deleted", "Eliminado de src (a la papelera): " + rutaRelativa);
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"path", rutaRelativa},
        {"type", esDirectorio ? "directory" : "file"},
        {"deleted", true},
        {"trashId", enPapelera},
        {"referencesRemoved", quitadas}
    });
}

ResultadoComando proyectoSrcRenombrar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"path", true, nlohmann::json::value_t::string},
        {"newPath", true, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion, codigosSalida::kErrorUso);
    }

    const std::string rutaRelativa = argumentos["path"].get<std::string>();
    const std::string nuevaRutaRelativa = argumentos["newPath"].get<std::string>();
    const std::string srcDir = ProjectPaths::directorioSrc(nombreProyecto);
    std::error_code ec;
    const fs::path rutaOrigen = fs::path(srcDir) / rutaRelativa;
    const fs::path rutaDestino = fs::path(srcDir) / nuevaRutaRelativa;

    // Validar que ambas rutas no escapen del directorio src.
    ResultadoComando errorRuta;
    if (!rutaSegura(srcDir, rutaOrigen,
                    "La ruta intenta escapar del directorio src del proyecto",
                    errorRuta) ||
        !rutaSegura(srcDir, rutaDestino.parent_path(),
                    "La ruta intenta escapar del directorio src del proyecto",
                    errorRuta)) {
        return errorRuta;
    }

    if (!std::filesystem::exists(rutaOrigen, ec) || ec) {
        const std::string mensaje = "El archivo o directorio origen no existe: " + rutaRelativa;
        registrarErrorOperacional("not_found", mensaje);
        return ResultadoComando::fallo("not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
    }

    if (std::filesystem::exists(rutaDestino, ec) && !ec) {
        const std::string mensaje = "El destino ya existe: " + nuevaRutaRelativa;
        registrarErrorOperacional("destination_exists", mensaje);
        return ResultadoComando::fallo("destination_exists", mensaje, codigosSalida::kRecursoNoEncontrado);
    }

    // Crear directorios padre del destino si no existen.
    std::error_code ec2;
    fs::create_directories(rutaDestino.parent_path(), ec2);
    if (ec2) {
        const std::string mensaje = "No se pudieron crear directorios padre: " + ec2.message();
        registrarErrorOperacional("create_failed", mensaje);
        return ResultadoComando::fallo("create_failed", mensaje, codigosSalida::kFalloEscritura);
    }

    // Intentar renombrar y capturar error
    std::error_code renameEc;
    fs::rename(rutaOrigen, rutaDestino, renameEc);
    if (renameEc) {
        registrarErrorOperacional("rename_failed", "No se pudo renombrar");
        return ResultadoComando::fallo("rename_failed", "No se pudo renombrar", codigosSalida::kFalloEscritura);
    }

    bool esDirectorio = std::filesystem::is_directory(rutaDestino, ec);
    registrarErrorOperacional("src_renamed", "Renombrado en src: " + rutaRelativa + " -> " + nuevaRutaRelativa);
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"path", rutaRelativa},
        {"newPath", nuevaRutaRelativa},
        {"type", esDirectorio ? "directory" : "file"},
        {"renamed", true}
    });
}

namespace {

bool validarScopeSave(const std::string& scope, std::string& errorOut) {
    if (scope.empty() || scope == "user" || scope == "memory") return true;
    errorOut = "'scope' debe ser 'user' o 'memory' (recibido: '" + scope + "')";
    return false;
}

fs::path resolverDirectorioSaveLocal(const std::string& nombreProyecto,
                                     const std::string& saveDirExplicito,
                                     const std::string& scope,
                                     std::string& scopeEfectivoOut) {
    if (!saveDirExplicito.empty()) {
        scopeEfectivoOut = "custom";
        return fs::u8path(saveDirExplicito);
    }
    if (scope == "memory") {
        scopeEfectivoOut = "memory";
        return fs::u8path(ProjectPaths::directorioMemory(nombreProyecto)) / "Saves";
    }
    scopeEfectivoOut = "user";
    return fs::u8path(ProjectPaths::directorioGuardadoJuego(nombreProyecto));
}

bool validarNombreArchivoSave(const std::string& nombre, std::string& errorOut) {
    if (nombre.empty()) {
        errorOut = "'file' no puede estar vacio";
        return false;
    }
    if (nombre.front() == '/' || nombre.front() == '\\' ||
        nombre.find("..") != std::string::npos ||
        nombre.find('\0') != std::string::npos) {
        errorOut = "Nombre de archivo de guardado invalido: " + nombre;
        return false;
    }
    return true;
}

bool resolverAdbParaSave(const std::string& serialPedido, std::string& adbOut,
                         std::string& serialOut, ResultadoComando& errOut) {
    GestorToolchains gestor(ProjectPaths::directorioToolchains());
    adbOut = gestor.rutaAdb();
    if (adbOut.empty()) {
        errOut = ResultadoComando::fallo("adb_unavailable",
                                         "No se encontro adb para acceder a datos en Android",
                                         codigosSalida::kFalloGeneral);
        return false;
    }
    if (!serialPedido.empty()) {
        serialOut = serialPedido;
        return true;
    }
    for (const auto& d : gestor.listarDispositivosAdb()) {
        if (d.estadoAdb == "device") {
            serialOut = d.serial;
            return true;
        }
    }
    errOut = ResultadoComando::fallo("android_no_device",
                                     "No hay dispositivo Android conectado",
                                     codigosSalida::kRecursoNoEncontrado);
    return false;
}

fs::path logTempSave(const std::string& tag) {
    std::error_code ec;
    const auto ts = std::chrono::steady_clock::now().time_since_epoch().count();
    return fs::temp_directory_path(ec) / (tag + "_" + std::to_string(ts) + ".tmp");
}

}  // namespace

ResultadoComando proyectoSaveLeer(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"file", false, nlohmann::json::value_t::string},
                            {"saveDir", false, nlohmann::json::value_t::string},
                            {"scope", false, nlohmann::json::value_t::string},
                            {"target", false, nlohmann::json::value_t::string},
                            {"android", false, nlohmann::json::value_t::boolean},
                            {"packageName", false, nlohmann::json::value_t::string},
                            {"serial", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string scopePedido = argumentos.value("scope", std::string("user"));
    if (!validarScopeSave(scopePedido, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const bool enAndroid = argumentos.value("android", false) ||
                           argumentos.value("target", std::string()) == "android";
    const std::string archivo = argumentos.value("file", std::string());
    if (!archivo.empty() && !validarNombreArchivoSave(archivo, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::error_code ec;
    if (enAndroid) {
        const std::string pkg = argumentos.value("packageName", std::string());
        if (pkg.empty()) {
            return ResultadoComando::fallo("invalid_request",
                                           "packageName es requerido cuando android=true",
                                           codigosSalida::kErrorUso);
        }
        std::string adb, serial;
        ResultadoComando errAdb;
        if (!resolverAdbParaSave(argumentos.value("serial", std::string()), adb, serial, errAdb)) {
            return errAdb;
        }
        const fs::path tmp = logTempSave("funshi_save_get");
        if (archivo.empty()) {
            const int rc = Proceso::ejecutar(
                {adb, "-s", serial, "shell", "run-as", pkg, "ls", "-1", "files"}, tmp.string());
            std::ifstream in(tmp);
            std::vector<std::string> lista;
            std::string l;
            while (std::getline(in, l)) {
                while (!l.empty() && (l.back() == '\r' || l.back() == '\n')) l.pop_back();
                if (!l.empty() && l != "Data") lista.push_back(l);
            }
            fs::remove(tmp, ec);
            if (rc != 0) {
                return ResultadoComando::fallo("save_read_failed",
                                               "No se pudo listar files/ en Android para " + pkg,
                                               codigosSalida::kFalloGeneral);
            }
            return ResultadoComando::exito({
                {"project", nombreProyecto},
                {"android", true},
                {"packageName", pkg},
                {"serial", serial},
                {"count", lista.size()},
                {"files", lista},
            });
        }
        const int rc = Proceso::ejecutar(
            {adb, "-s", serial, "shell", "run-as", pkg, "cat", "files/" + archivo}, tmp.string());
        std::ifstream in(tmp, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string contenido = ss.str();
        fs::remove(tmp, ec);
        if (rc != 0) {
            return ResultadoComando::fallo("not_found",
                                           "No se pudo leer files/" + archivo + " en Android (" + pkg + ")",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        return ResultadoComando::exito({
            {"project", nombreProyecto},
            {"android", true},
            {"packageName", pkg},
            {"serial", serial},
            {"file", archivo},
            {"exists", true},
            {"content", contenido},
        });
    }

    std::string scopeEfectivo;
    const fs::path dirSave = resolverDirectorioSaveLocal(
        nombreProyecto, argumentos.value("saveDir", std::string()),
        scopePedido, scopeEfectivo);
    if (archivo.empty()) {
        nlohmann::json lista = nlohmann::json::array();
        if (fs::is_directory(dirSave, ec)) {
            for (const auto& entry : fs::recursive_directory_iterator(dirSave, ec)) {
                if (ec || !entry.is_regular_file(ec)) continue;
                const auto rel = fs::relative(entry.path(), dirSave, ec);
                if (!ec) lista.push_back(rel.generic_string());
            }
        }
        return ResultadoComando::exito({
            {"project", nombreProyecto},
            {"android", false},
            {"scope", scopeEfectivo},
            {"saveDir", dirSave.u8string()},
            {"count", lista.size()},
            {"files", std::move(lista)},
        });
    }

    const fs::path ruta = dirSave / archivo;
    ResultadoComando errRuta;
    if (!rutaSegura(dirSave, ruta, "La ruta intenta escapar de saveDir", errRuta)) return errRuta;
    if (!fs::is_regular_file(ruta, ec)) {
        return ResultadoComando::exito({
            {"project", nombreProyecto},
            {"android", false},
            {"scope", scopeEfectivo},
            {"saveDir", dirSave.u8string()},
            {"file", archivo},
            {"exists", false},
            {"content", ""},
        });
    }
    std::ifstream in(ruta, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"android", false},
        {"scope", scopeEfectivo},
        {"saveDir", dirSave.u8string()},
        {"file", archivo},
        {"exists", true},
        {"content", ss.str()},
    });
}

ResultadoComando proyectoSaveEscribir(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"file", true, nlohmann::json::value_t::string},
                            {"content", true, nlohmann::json::value_t::string},
                            {"saveDir", false, nlohmann::json::value_t::string},
                            {"scope", false, nlohmann::json::value_t::string},
                            {"target", false, nlohmann::json::value_t::string},
                            {"android", false, nlohmann::json::value_t::boolean},
                            {"packageName", false, nlohmann::json::value_t::string},
                            {"serial", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string scopePedido = argumentos.value("scope", std::string("user"));
    if (!validarScopeSave(scopePedido, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string archivo = argumentos["file"].get<std::string>();
    const std::string contenido = argumentos["content"].get<std::string>();
    if (!validarNombreArchivoSave(archivo, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::error_code ec;
    const bool enAndroid = argumentos.value("android", false) ||
                           argumentos.value("target", std::string()) == "android";
    if (enAndroid) {
        const std::string pkg = argumentos.value("packageName", std::string());
        if (pkg.empty()) {
            return ResultadoComando::fallo("invalid_request",
                                           "packageName es requerido cuando android=true",
                                           codigosSalida::kErrorUso);
        }
        std::string adb, serial;
        ResultadoComando errAdb;
        if (!resolverAdbParaSave(argumentos.value("serial", std::string()), adb, serial, errAdb)) {
            return errAdb;
        }
        const fs::path tmpLocal = logTempSave("funshi_save_push");
        const fs::path tmpLog = logTempSave("funshi_save_push_log");
        {
            std::ofstream out(tmpLocal, std::ios::binary | std::ios::trunc);
            out.write(contenido.data(), static_cast<std::streamsize>(contenido.size()));
        }
        const std::string remotoTmp = "/data/local/tmp/funshi_save_tmp";
        const int rcPush = Proceso::ejecutar({adb, "-s", serial, "push", tmpLocal.string(), remotoTmp},
                                             tmpLog.string());
        int rcCp = -1;
        if (rcPush == 0) {
            rcCp = Proceso::ejecutar(
                {adb, "-s", serial, "shell", "run-as", pkg, "cp", remotoTmp, "files/" + archivo},
                tmpLog.string());
            Proceso::ejecutar({adb, "-s", serial, "shell", "rm", "-f", remotoTmp}, tmpLog.string());
        }
        fs::remove(tmpLocal, ec);
        fs::remove(tmpLog, ec);
        if (rcPush != 0 || rcCp != 0) {
            return ResultadoComando::fallo("save_write_failed",
                                           "No se pudo escribir files/" + archivo + " en Android (" + pkg + ")",
                                           codigosSalida::kFalloEscritura);
        }
        return ResultadoComando::exito({
            {"project", nombreProyecto},
            {"android", true},
            {"packageName", pkg},
            {"serial", serial},
            {"file", archivo},
            {"written", true},
            {"bytesWritten", static_cast<long long>(contenido.size())},
        });
    }

    std::string scopeEfectivo;
    const fs::path dirSave = resolverDirectorioSaveLocal(
        nombreProyecto, argumentos.value("saveDir", std::string()),
        scopePedido, scopeEfectivo);
    const fs::path ruta = dirSave / archivo;
    ResultadoComando errRuta;
    if (!rutaSegura(dirSave, ruta, "La ruta intenta escapar de saveDir", errRuta)) return errRuta;
    fs::create_directories(ruta.parent_path(), ec);
    std::ofstream out(ruta, std::ios::binary | std::ios::trunc);
    if (!out) {
        return ResultadoComando::fallo("save_write_failed",
                                       "No se pudo escribir " + ruta.u8string(),
                                       codigosSalida::kFalloEscritura);
    }
    out.write(contenido.data(), static_cast<std::streamsize>(contenido.size()));
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"android", false},
        {"scope", scopeEfectivo},
        {"saveDir", dirSave.u8string()},
        {"file", archivo},
        {"path", ruta.u8string()},
        {"written", true},
        {"bytesWritten", static_cast<long long>(contenido.size())},
    });
}

ResultadoComando proyectoSaveLimpiar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"file", false, nlohmann::json::value_t::string},
                            {"saveDir", false, nlohmann::json::value_t::string},
                            {"scope", false, nlohmann::json::value_t::string},
                            {"target", false, nlohmann::json::value_t::string},
                            {"android", false, nlohmann::json::value_t::boolean},
                            {"packageName", false, nlohmann::json::value_t::string},
                            {"serial", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string scopePedido = argumentos.value("scope", std::string("user"));
    if (!validarScopeSave(scopePedido, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string archivo = argumentos.value("file", std::string());
    if (!archivo.empty() && !validarNombreArchivoSave(archivo, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::error_code ec;
    const bool enAndroid = argumentos.value("android", false) ||
                           argumentos.value("target", std::string()) == "android";
    if (enAndroid) {
        const std::string pkg = argumentos.value("packageName", std::string());
        if (pkg.empty() || archivo.empty()) {
            return ResultadoComando::fallo("invalid_request",
                                           "packageName y file son requeridos cuando android=true",
                                           codigosSalida::kErrorUso);
        }
        std::string adb, serial;
        ResultadoComando errAdb;
        if (!resolverAdbParaSave(argumentos.value("serial", std::string()), adb, serial, errAdb)) {
            return errAdb;
        }
        const fs::path tmpLog = logTempSave("funshi_save_rm");
        const int rc = Proceso::ejecutar(
            {adb, "-s", serial, "shell", "run-as", pkg, "rm", "-f", "files/" + archivo},
            tmpLog.string());
        fs::remove(tmpLog, ec);
        if (rc != 0) {
            return ResultadoComando::fallo("save_clear_failed",
                                           "No se pudo borrar files/" + archivo + " en Android (" + pkg + ")",
                                           codigosSalida::kFalloGeneral);
        }
        return ResultadoComando::exito({
            {"project", nombreProyecto},
            {"android", true},
            {"packageName", pkg},
            {"serial", serial},
            {"file", archivo},
            {"cleared", true},
        });
    }

    std::string scopeEfectivo;
    const fs::path dirSave = resolverDirectorioSaveLocal(
        nombreProyecto, argumentos.value("saveDir", std::string()),
        scopePedido, scopeEfectivo);
    int borrados = 0;
    if (!archivo.empty()) {
        const fs::path ruta = dirSave / archivo;
        ResultadoComando errRuta;
        if (!rutaSegura(dirSave, ruta, "La ruta intenta escapar de saveDir", errRuta)) return errRuta;
        if (fs::remove(ruta, ec)) borrados = 1;
    } else if (fs::is_directory(dirSave, ec)) {
        for (const auto& entry : fs::directory_iterator(dirSave, ec)) {
            if (ec) continue;
            borrados += static_cast<int>(fs::remove_all(entry.path(), ec));
        }
    }
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"android", false},
        {"scope", scopeEfectivo},
        {"saveDir", dirSave.u8string()},
        {"file", archivo},
        {"removed", borrados},
        {"cleared", true},
    });
}

}  // namespace funshi
