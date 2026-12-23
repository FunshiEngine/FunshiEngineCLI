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
#include "Comandos/ComandosDatos.h"

#include <Configuracion/ProjectPaths.h>
#include <Configuracion/UbicacionMotor.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <system_error>

#include "Nucleo/Registro.h"
#include "Proyectos/CarpetaDatos.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace fs = std::filesystem;

namespace {

bool mismaCarpeta(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    const bool iguales = fs::equivalent(fs::path(a), fs::path(b), ec);
    return !ec && iguales;
}

constexpr int kProfundidadMaxima = 5;
constexpr std::size_t kEntradasMaximas = 2000;

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

ResultadoComando falloOperacion(const std::string& codigo, const std::string& mensaje, int salida) {
    registrarErrorOperacional(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, salida);
}

// Raiz de datos por nombre: "cli" (la de este proceso) o "engine" (la que
// anoto el editor). false con el motivo si no se reconoce o no hay editor.
bool raizDe(const std::string& nombre, fs::path& raiz, std::string& codigo, std::string& error) {
    if (nombre == "cli") {
        raiz = fs::path(ProjectPaths::directorioBase());
        return true;
    }
    if (nombre == "engine") {
        const std::string motor = carpetaDatosDelMotor();
        if (motor.empty()) {
            codigo = "engine_data_not_found";
            error = "El editor todavia no anoto su carpeta de datos (abrilo una vez) o ya no existe";
            return false;
        }
        raiz = fs::path(motor);
        return true;
    }
    codigo = "invalid_request";
    error = "root debe ser \"cli\" o \"engine\"";
    return false;
}

// true si `ruta` (ya canonica) esta dentro de `raiz` (canonica) o es ella.
bool estaDentro(const fs::path& raiz, const fs::path& ruta) {
    auto r = raiz.begin();
    auto p = ruta.begin();
    for (; r != raiz.end(); ++r, ++p) {
        if (r->empty() && std::next(r) == raiz.end()) break;  // separador final
        if (p == ruta.end() || *r != *p) return false;
    }
    return true;
}

// Resuelve `relativa` dentro de `raiz`. Rechaza absolutas, `..` y enlaces que
// salen de la raiz. `salida` es la ruta canonica (puede no existir todavia).
bool resolverDentro(const fs::path& raiz, const std::string& relativa, fs::path& salida,
                    std::string& error) {
    const fs::path rel(relativa);
    if (rel.has_root_name() || rel.has_root_directory()) {
        error = "La ruta tiene que ser relativa a la carpeta de datos: " + relativa;
        return false;
    }
    const fs::path normal = rel.lexically_normal();
    if (!normal.empty() && *normal.begin() == "..") {
        error = "La ruta no puede salir de la carpeta de datos: " + relativa;
        return false;
    }
    std::error_code ec;
    const fs::path base = fs::weakly_canonical(raiz, ec);
    if (ec) {
        error = "No se pudo resolver la carpeta de datos: " + raiz.string();
        return false;
    }
    const fs::path destino = fs::weakly_canonical(base / normal, ec);
    if (ec || !estaDentro(base, destino)) {
        error = "La ruta no puede salir de la carpeta de datos: " + relativa;
        return false;
    }
    salida = destino;
    return true;
}

std::string relativaA(const fs::path& base, const fs::path& ruta) {
    return ruta.lexically_relative(base).generic_string();
}

std::string fechaIso(const fs::file_time_type& t) {
    // file_time_type no tiene reloj comun en C++17: se pasa por la diferencia
    // con "ahora" en los dos relojes.
    const auto ahora = std::chrono::system_clock::now() +
                       std::chrono::duration_cast<std::chrono::system_clock::duration>(
                           t - fs::file_time_type::clock::now());
    const std::time_t segundos = std::chrono::system_clock::to_time_t(ahora);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &segundos);
#else
    gmtime_r(&segundos, &utc);
#endif
    char texto[32];
    std::strftime(texto, sizeof(texto), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return texto;
}

nlohmann::json entradaDe(const fs::path& base, const fs::directory_entry& entrada) {
    std::error_code ec;
    nlohmann::json j;
    j["path"] = relativaA(base, entrada.path());
    const auto estado = entrada.symlink_status(ec);
    if (fs::is_symlink(estado))
        j["type"] = "link";
    else if (fs::is_directory(estado))
        j["type"] = "dir";
    else if (fs::is_regular_file(estado))
        j["type"] = "file";
    else
        j["type"] = "other";
    if (j["type"] == "file") j["size"] = static_cast<std::uint64_t>(entrada.file_size(ec));
    const auto fecha = entrada.last_write_time(ec);
    if (!ec) j["modified"] = fechaIso(fecha);
    return j;
}

// Resultado de una copia.
struct Copiados {
    std::uint64_t archivos = 0;
    std::uint64_t bytes = 0;
    std::uint64_t enlacesOmitidos = 0;
};

bool copiarArchivo(const fs::path& desde, const fs::path& hacia, bool pisar, Copiados& c,
                   std::string& error) {
    std::error_code ec;
    if (hacia.has_parent_path()) fs::create_directories(hacia.parent_path(), ec);
    const auto opciones = pisar ? fs::copy_options::overwrite_existing : fs::copy_options::none;
    if (ec || !fs::copy_file(desde, hacia, opciones, ec) || ec) {
        error = "No se pudo copiar " + desde.string() + " a " + hacia.string() +
                (ec ? ": " + ec.message() : std::string());
        return false;
    }
    ++c.archivos;
    c.bytes += static_cast<std::uint64_t>(fs::file_size(hacia, ec));
    return true;
}

// Copia archivo por archivo: fs::copy con recursive + overwrite_existing falla
// en libstdc++ ("Invalid argument"). Los enlaces no se siguen ni se copian
// (podrian apuntar fuera de la carpeta de datos).
bool copiarArbol(const fs::path& desde, const fs::path& hacia, bool pisar, Copiados& c,
                 std::string& error) {
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(desde, ec))) {
        ++c.enlacesOmitidos;
        return true;
    }
    if (!fs::is_directory(desde, ec)) return copiarArchivo(desde, hacia, pisar, c, error);
    fs::create_directories(hacia, ec);
    if (ec) {
        error = "No se pudo crear " + hacia.string() + ": " + ec.message();
        return false;
    }
    fs::recursive_directory_iterator it(desde, ec);
    for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path destino = hacia / it->path().lexically_relative(desde);
        const auto estado = it->symlink_status(ec);
        if (fs::is_symlink(estado)) {
            ++c.enlacesOmitidos;
            it.disable_recursion_pending();
        } else if (fs::is_directory(estado)) {
            fs::create_directories(destino, ec);
        } else if (fs::is_regular_file(estado)) {
            if (!copiarArchivo(it->path(), destino, pisar, c, error)) return false;
        }
        if (ec) break;
    }
    if (ec) {
        error = "No se pudo recorrer " + desde.string() + ": " + ec.message();
        return false;
    }
    return true;
}

}  // namespace

ResultadoComando datosRutas(const nlohmann::json&) {
    const std::string cli = ProjectPaths::directorioBase();
    std::string motorRaiz, motorExe, archivoRegistro;
    const bool hayMotor = leerRegistroMotor(motorRaiz, motorExe, archivoRegistro);
    nlohmann::json resultado = {
        {"cli", {{"root", cli}, {"origin", nombreOrigen(carpetaDatosActual().origen)}}},
        {"engine",
         {{"found", hayMotor},
          {"root", hayMotor ? motorRaiz : std::string()},
          {"executable", hayMotor ? motorExe : std::string()},
          {"recordFile", archivoRegistro}}},
        {"same", hayMotor && mismaCarpeta(cli, motorRaiz)},
        {"funshiHome", directorioFunshiHome()},
    };
    std::string aviso = carpetaDatosActual().aviso;
    const std::string sinProyectos = avisoCarpetaSinProyectos();
    if (!sinProyectos.empty()) aviso += (aviso.empty() ? "" : " ") + sinProyectos;
    if (!aviso.empty()) resultado["warning"] = aviso;
    return ResultadoComando::exito(std::move(resultado));
}

ResultadoComando datosListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"root", false, nlohmann::json::value_t::string},
        {"path", false, nlohmann::json::value_t::string},
        {"depth", false, nlohmann::json::value_t::number_integer},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso(error);
    const int profundidad = argumentos.value("depth", 1);
    if (profundidad < 1 || profundidad > kProfundidadMaxima)
        return falloUso("depth tiene que estar entre 1 y " + std::to_string(kProfundidadMaxima));

    fs::path raiz;
    std::string codigo;
    if (!raizDe(argumentos.value("root", std::string("cli")), raiz, codigo, error))
        return codigo == "invalid_request"
                   ? falloUso(error)
                   : falloOperacion(codigo, error, codigosSalida::kFalloGeneral);
    fs::path carpeta;
    if (!resolverDentro(raiz, argumentos.value("path", std::string()), carpeta, error))
        return falloUso(error);
    std::error_code ec;
    const fs::path base = fs::weakly_canonical(raiz, ec);
    if (!fs::is_directory(carpeta, ec))
        return falloOperacion("path_not_found", "No existe la carpeta: " + relativaA(base, carpeta),
                              codigosSalida::kFalloGeneral);

    nlohmann::json entradas = nlohmann::json::array();
    bool recortado = false;
    fs::recursive_directory_iterator it(carpeta, fs::directory_options::skip_permission_denied, ec);
    for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (entradas.size() >= kEntradasMaximas) {
            recortado = true;
            break;
        }
        entradas.push_back(entradaDe(base, *it));
        // No se entra en enlaces (pueden salir de la raiz) ni mas alla de depth.
        if (it.depth() + 1 >= profundidad || it->is_symlink(ec)) it.disable_recursion_pending();
    }
    return ResultadoComando::exito({{"root", base.string()},
                                    {"path", relativaA(base, carpeta)},
                                    {"entries", std::move(entradas)},
                                    {"truncated", recortado}});
}

ResultadoComando datosCopiar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"from", true, nlohmann::json::value_t::string},
        {"to", true, nlohmann::json::value_t::string},
        {"path", true, nlohmann::json::value_t::string},
        {"dest", false, nlohmann::json::value_t::string},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso(error);
    const std::string ruta = argumentos["path"].get<std::string>();
    const std::string dest = argumentos.value("dest", ruta);
    const bool pisar = argumentos.value("overwrite", false);

    fs::path raizOrigen, raizDestino;
    std::string codigo;
    for (const auto& [nombre, raiz] : {std::pair<const char*, fs::path*>{"from", &raizOrigen},
                                       std::pair<const char*, fs::path*>{"to", &raizDestino}}) {
        if (!raizDe(argumentos[nombre].get<std::string>(), *raiz, codigo, error))
            return codigo == "invalid_request"
                       ? falloUso(std::string(nombre) + ": " + error)
                       : falloOperacion(codigo, error, codigosSalida::kFalloGeneral);
    }
    fs::path origen, destino;
    if (!resolverDentro(raizOrigen, ruta, origen, error) ||
        !resolverDentro(raizDestino, dest, destino, error))
        return falloUso(error);
    std::error_code ec;
    const fs::path baseOrigen = fs::weakly_canonical(raizOrigen, ec);
    const fs::path baseDestino = fs::weakly_canonical(raizDestino, ec);
    if (origen == baseOrigen || destino == baseDestino)
        return falloUso("No se copia la carpeta de datos entera: indica path y dest dentro de ella");
    if (!fs::exists(fs::symlink_status(origen, ec)))
        return falloOperacion("path_not_found", "No existe: " + ruta, codigosSalida::kFalloGeneral);
    if (origen == destino || (fs::is_directory(origen, ec) && estaDentro(origen, destino)))
        return falloUso("No se puede copiar una carpeta sobre si misma ni dentro de si misma");
    // Una carpeta copiada directamente a Proyects/ es un proyecto: su nombre
    // tiene que ser valido para el editor.
    if (fs::is_directory(origen, ec) && destino.parent_path() == baseDestino / "Proyects" &&
        !ProjectPaths::esNombreValido(destino.filename().string()))
        return falloUso("El nombre de proyecto no es valido: " + destino.filename().string());
    if (fs::exists(fs::symlink_status(destino, ec)) && !pisar)
        return falloOperacion("destination_exists",
                              "Ya existe " + relativaA(baseDestino, destino) +
                                  " en el destino (usa overwrite=true para reemplazar)",
                              codigosSalida::kFalloGeneral);

    Copiados copiados;
    if (!copiarArbol(origen, destino, pisar, copiados, error))
        return falloOperacion("copy_failed", error, codigosSalida::kFalloEscritura);
    registrarEvento("Datos copiados", relativaA(baseOrigen, origen) + " -> " +
                                          relativaA(baseDestino, destino));
    return ResultadoComando::exito({{"from", argumentos["from"]},
                                    {"to", argumentos["to"]},
                                    {"source", relativaA(baseOrigen, origen)},
                                    {"destination", relativaA(baseDestino, destino)},
                                    {"files", copiados.archivos},
                                    {"bytes", copiados.bytes},
                                    {"skippedLinks", copiados.enlacesOmitidos}});
}

}  // namespace funshi

