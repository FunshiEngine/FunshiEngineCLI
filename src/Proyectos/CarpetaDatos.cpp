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
#include "Proyectos/CarpetaDatos.h"
#include "VersionCLI.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Configuracion/UbicacionMotor.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace funshi {

namespace fs = std::filesystem;

namespace {

CarpetaDatos& actual() {
    static CarpetaDatos carpeta;
    return carpeta;
}

// Raiz pedida con --data-dir (vacia si no se uso).
std::string& forzada() {
    static std::string ruta;
    return ruta;
}

// FUNSHI_DATA_DIR tal como estaba al arrancar: aplicarCarpetaDatos lo
// reescribe, asi que hay que leerlo una sola vez, antes de tocarlo.
const std::string& entornoOriginal() {
    static const std::string valor = [] {
        const char* v = std::getenv("FUNSHI_DATA_DIR");
        return std::string(v ? v : "");
    }();
    return valor;
}

void fijarEntorno(const std::string& valor) {
#ifdef _WIN32
    _putenv_s("FUNSHI_DATA_DIR", valor.c_str());
#else
    if (valor.empty())
        unsetenv("FUNSHI_DATA_DIR");
    else
        setenv("FUNSHI_DATA_DIR", valor.c_str(), 1);
#endif
}

bool modoPortableCli() {
    const std::string dir = ProjectPaths::directorioEjecutable();
    if (dir.empty()) return false;
    std::error_code ec;
    return fs::exists(fs::path(dir) / ".funshi-portable", ec);
}

bool leerRegistroEngineJson(const fs::path& archivo, std::string& raizDatos, std::string& ejecutable) {
    std::ifstream entrada(archivo, std::ios::binary);
    if (!entrada) return false;
    const nlohmann::json j = nlohmann::json::parse(entrada, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    std::string raiz;
    if (j.contains("dataDir") && j["dataDir"].is_string())
        raiz = j["dataDir"].get<std::string>();
    else if (j.contains("raizDatos") && j["raizDatos"].is_string())
        raiz = j["raizDatos"].get<std::string>();
    else
        return false;
    std::error_code ec;
    if (raiz.empty() || !fs::is_directory(fs::path(raiz), ec)) return false;
    raizDatos = raiz;
    ejecutable.clear();
    if (j.contains("executable") && j["executable"].is_string())
        ejecutable = j["executable"].get<std::string>();
    else if (j.contains("ejecutable") && j["ejecutable"].is_string())
        ejecutable = j["ejecutable"].get<std::string>();
    return true;
}

}  // namespace

std::string directorioFunshiHome() {
    if (const char* envHome = std::getenv("FUNSHI_HOME"); envHome && *envHome) {
        std::error_code ec;
        fs::path p(envHome);
        if (!p.is_absolute()) p = fs::absolute(p, ec);
        return ec ? std::string(envHome) : p.lexically_normal().string();
    }
#ifdef _WIN32
    if (const char* localAppData = std::getenv("LOCALAPPDATA"); localAppData && *localAppData) {
        return (fs::path(localAppData) / "FunshiEngine").lexically_normal().string();
    }
    if (const char* appData = std::getenv("APPDATA"); appData && *appData) {
        return (fs::path(appData) / "FunshiEngine").lexically_normal().string();
    }
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "FunshiEngine").lexically_normal().string();
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".local" / "share" / "FunshiEngine").lexically_normal().string();
    }
#endif
    return std::string();
}

void registrarCliEnEcosistema() {
    const std::string home = directorioFunshiHome();
    if (home.empty()) return;
    std::error_code ec;
    const fs::path dirReg = fs::path(home) / "registry";
    fs::create_directories(dirReg, ec);
    if (ec) return;
    nlohmann::json j;
    j["schemaVersion"] = 1;
    j["tool"] = "cli";
#ifdef FUNSHI_VERSION
    j["version"] = FUNSHI_VERSION;
#endif
    const std::string exe = ProjectPaths::rutaEjecutable();
    if (!exe.empty()) j["executable"] = fs::path(exe).lexically_normal().string();
    j["dataDir"] = fs::path(ProjectPaths::directorioBase()).lexically_normal().string();

    const fs::path destino = dirReg / "cli.json";
    const fs::path temporal = dirReg / "cli.json.tmp";
    {
        std::ofstream out(temporal, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out << j.dump(2) << '\n';
        if (!out) return;
    }
    fs::rename(temporal, destino, ec);
    if (ec) {
        ec.clear();
        fs::remove(destino, ec);
        ec.clear();
        fs::rename(temporal, destino, ec);
        if (ec) fs::remove(temporal, ec);
    }
}

bool leerRegistroMotor(std::string& raizDatos, std::string& ejecutable, std::string& archivoRegistro) {
    raizDatos.clear();
    ejecutable.clear();
    archivoRegistro.clear();
    const std::string home = directorioFunshiHome();
    if (!home.empty()) {
        const fs::path regEngine = fs::path(home) / "registry" / "engine.json";
        if (leerRegistroEngineJson(regEngine, raizDatos, ejecutable)) {
            archivoRegistro = regEngine.string();
            return true;
        }
    }
    // Si FUNSHI_HOME fue fijada explicitamente (aislamiento/tests/entorno dedicado),
    // no heredar un ubicacion-motor.json legacy del perfil global del usuario.
    const char* envFunshiHome = std::getenv("FUNSHI_HOME");
    if (envFunshiHome && *envFunshiHome) {
        archivoRegistro = (fs::path(home) / "registry" / "engine.json").string();
        return false;
    }
    UbicacionMotor::Datos legacy;
    const std::string archLegacy = UbicacionMotor::archivoPorDefecto();
    if (UbicacionMotor::leer(archLegacy, legacy)) {
        raizDatos = legacy.raizDatos;
        ejecutable = legacy.ejecutable;
        archivoRegistro = archLegacy;
        return true;
    }
    archivoRegistro = !home.empty() ? (fs::path(home) / "registry" / "engine.json").string() : archLegacy;
    return false;
}

bool esRutaDeOtroSistema(const std::string& ruta) {
    const bool unidadWindows = ruta.size() >= 3 &&
                               std::isalpha(static_cast<unsigned char>(ruta[0])) &&
                               ruta[1] == ':' && (ruta[2] == '\\' || ruta[2] == '/');
    const bool redWindows = ruta.rfind("\\\\", 0) == 0;
#ifdef _WIN32
    // "/home/..." en Windows es relativa a la unidad actual: nunca es lo que
    // se quiso decir en una configuracion copiada de Linux.
    return !unidadWindows && !redWindows && !ruta.empty() && (ruta[0] == '/');
#else
    return unidadWindows || redWindows;
#endif
}

CarpetaDatos elegirCarpetaDatos(const std::string& config, const std::string& entorno,
                                const std::string& motor, const std::string& ecosistema) {
    CarpetaDatos eleccion;
    if (!config.empty()) {
        if (!esRutaDeOtroSistema(config)) {
            eleccion.raiz = config;
            eleccion.origen = OrigenCarpetaDatos::Config;
            return eleccion;
        }
        eleccion.aviso = "projectsDataDir es una ruta de otro sistema operativo y se ignora: " +
                         config;
    }
    if (!entorno.empty()) {
        eleccion.raiz = entorno;
        eleccion.origen = OrigenCarpetaDatos::Entorno;
    } else if (!motor.empty()) {
        eleccion.raiz = motor;
        eleccion.origen = OrigenCarpetaDatos::Motor;
    } else if (!ecosistema.empty()) {
        eleccion.raiz = ecosistema;
        eleccion.origen = OrigenCarpetaDatos::Ecosistema;
    } else {
        eleccion.raiz.clear();
        eleccion.origen = OrigenCarpetaDatos::Ejecutable;
    }
    return eleccion;
}

const char* nombreOrigen(OrigenCarpetaDatos origen) {
    switch (origen) {
        case OrigenCarpetaDatos::Bandera: return "flag";
        case OrigenCarpetaDatos::Config: return "config";
        case OrigenCarpetaDatos::Entorno: return "env";
        case OrigenCarpetaDatos::Motor: return "engine";
        case OrigenCarpetaDatos::Ecosistema: return "ecosystem";
        case OrigenCarpetaDatos::Ejecutable: break;
    }
    return "executable";
}

std::string carpetaDatosDelMotor() {
    std::string raiz, exe, reg;
    if (!leerRegistroMotor(raiz, exe, reg)) return std::string();
    return raiz;
}

void fijarCarpetaDatosForzada(const std::string& ruta) { forzada() = ruta; }

CarpetaDatos aplicarCarpetaDatos(const std::string& config) {
    // --data-dir manda sobre todo lo demas.
    if (!forzada().empty()) {
        CarpetaDatos eleccion;
        eleccion.raiz = forzada();
        eleccion.origen = OrigenCarpetaDatos::Bandera;
        fijarEntorno(eleccion.raiz);
        actual() = eleccion;
        return eleccion;
    }
    const std::string& entorno = entornoOriginal();
    // La del editor solo se busca si hace falta (lee un archivo).
    const bool hayExplicita = (!config.empty() && !esRutaDeOtroSistema(config)) || !entorno.empty();
    std::string ecosistema;
    if (!hayExplicita && !modoPortableCli()) {
        const std::string home = directorioFunshiHome();
        if (!home.empty()) {
            ecosistema = (fs::path(home) / "FunshiEngine-DATA").lexically_normal().string();
        }
    }
    const CarpetaDatos eleccion =
        elegirCarpetaDatos(config, entorno, hayExplicita ? std::string() : carpetaDatosDelMotor(),
                           ecosistema);
    fijarEntorno(eleccion.raiz);
    actual() = eleccion;
    return eleccion;
}

const CarpetaDatos& carpetaDatosActual() { return actual(); }

std::size_t contarProyectosEnRaiz(const std::string& raiz) {
    if (raiz.empty()) return 0;
    std::error_code ec;
    const fs::path proyects = fs::path(raiz) / "Proyects";
    std::size_t total = 0;
    for (const auto& entrada : fs::directory_iterator(proyects, ec)) {
        if (ec) break;
        std::error_code ec2;
        if (entrada.is_directory(ec2) && fs::is_directory(entrada.path() / "Memory", ec2)) ++total;
    }
    return total;
}

namespace {

bool mismaRaiz(const std::string& a, const std::string& b) {
    std::error_code ec;
    if (fs::equivalent(fs::path(a), fs::path(b), ec)) return true;
    return fs::path(a).lexically_normal() == fs::path(b).lexically_normal();
}

}  // namespace

std::string avisoCarpetaSinProyectos() {
    const CarpetaDatos& eleccion = actual();
    // Solo las elecciones explicitas que pueden quedar viejas: --data-dir se
    // pide en cada llamada y las otras son las carpetas por defecto.
    if (eleccion.origen != OrigenCarpetaDatos::Config && eleccion.origen != OrigenCarpetaDatos::Entorno)
        return std::string();
    if (!ProjectManager::descubrirProyectos().empty()) return std::string();
    const std::string elegida = ProjectPaths::directorioBase();

    std::string ecosistema;
    const std::string home = directorioFunshiHome();
    if (!home.empty()) ecosistema = (fs::path(home) / "FunshiEngine-DATA").lexically_normal().string();
    const std::pair<std::string, const char*> otras[] = {
        {carpetaDatosDelMotor(), "la que anoto el editor"},
        {ecosistema, "la del ecosistema, FUNSHI_HOME"},
    };
    for (const auto& [raiz, deDonde] : otras) {
        if (raiz.empty() || mismaRaiz(raiz, elegida)) continue;
        const std::size_t n = contarProyectosEnRaiz(raiz);
        if (n == 0) continue;
        const bool porConfig = eleccion.origen == OrigenCarpetaDatos::Config;
        return "La carpeta de datos elegida (" + elegida + ", por " +
               (porConfig ? "projectsDataDir de la configuracion de la CLI" : "FUNSHI_DATA_DIR") +
               ") no tiene proyectos, pero " + raiz + " (" + deDonde + ") tiene " + std::to_string(n) +
               ". " +
               (porConfig ? "Cambia projectsDataDir con cli.config.set" : "Cambia FUNSHI_DATA_DIR") +
               " o usa --data-dir.";
    }
    return std::string();
}

std::string conCarpetaDatos(const std::string& mensaje) {
    std::string out = mensaje + " (carpeta de datos: " + ProjectPaths::directorioBase() +
                      ", origen: " + nombreOrigen(actual().origen) + ")";
    const std::string aviso = avisoCarpetaSinProyectos();
    if (!aviso.empty()) out += ". " + aviso;
    return out;
}

}  // namespace funshi
