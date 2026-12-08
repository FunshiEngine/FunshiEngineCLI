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

#include <Configuracion/UbicacionMotor.h>

#include <cctype>
#include <cstdlib>

namespace funshi {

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

}  // namespace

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
                                const std::string& motor) {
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
        case OrigenCarpetaDatos::Ejecutable: break;
    }
    return "executable";
}

std::string carpetaDatosDelMotor() {
    UbicacionMotor::Datos datos;
    if (!UbicacionMotor::leer(UbicacionMotor::archivoPorDefecto(), datos)) return std::string();
    return datos.raizDatos;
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
    const CarpetaDatos eleccion =
        elegirCarpetaDatos(config, entorno, hayExplicita ? std::string() : carpetaDatosDelMotor());
    fijarEntorno(eleccion.raiz);
    actual() = eleccion;
    return eleccion;
}

const CarpetaDatos& carpetaDatosActual() { return actual(); }

}  // namespace funshi
