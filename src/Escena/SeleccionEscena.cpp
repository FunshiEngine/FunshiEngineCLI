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

#include "Escena/SeleccionEscena.h"

#include <Configuracion/ProjectPaths.h>

#include <stdexcept>

namespace funshi {

namespace {

thread_local std::string g_escenaElegida;

}  // namespace

AmbitoEscena::AmbitoEscena(const std::string& escena) {
    if (escena.empty()) return;
    anterior_ = g_escenaElegida;
    g_escenaElegida = escena;
    cambio_ = true;
}

AmbitoEscena::~AmbitoEscena() {
    if (cambio_) g_escenaElegida = anterior_;
}

const std::string& escenaElegida() { return g_escenaElegida; }

bool leerIndiceEscenas(const std::string& proyecto, IndiceEscenas::Indice& indice,
                       std::string& error) {
    if (IndiceEscenas::leer(ProjectPaths::rutaIndiceEscenas(proyecto), indice, error)) return true;
    error = "no se pudo leer el índice de escenas de '" + proyecto + "': " + error;
    return false;
}

bool escribirIndiceEscenas(const std::string& proyecto, const IndiceEscenas::Indice& indice,
                           std::string& error) {
    return IndiceEscenas::escribir(ProjectPaths::rutaIndiceEscenas(proyecto), indice, error);
}

const IndiceEscenas::Entrada* buscarEscena(const IndiceEscenas::Indice& indice,
                                           const std::string& escena) {
    if (const auto* e = IndiceEscenas::buscarPorId(indice, escena)) return e;
    return IndiceEscenas::buscarPorNombre(indice, escena);
}

EscenaProyecto escenaDe(const std::string& proyecto, const IndiceEscenas::Indice& indice,
                        const IndiceEscenas::Entrada& entrada) {
    EscenaProyecto e;
    e.entrada = entrada;
    e.inicial = IndiceEscenas::inicial(indice).id == entrada.id;
    e.prefijo = ProjectPaths::rutaEscena(proyecto, entrada.prefijo);
    e.bbdd = e.prefijo + "BBDDObjetos.txt";
    e.carpeta = e.prefijo + "/";
    e.manifiesto = e.prefijo + "SceneAssets.json";
    return e;
}

bool resolverEscena(const std::string& proyecto, const std::string& escena, EscenaProyecto& out,
                    std::string& error) {
    IndiceEscenas::Indice indice;
    if (!leerIndiceEscenas(proyecto, indice, error)) return false;
    const IndiceEscenas::Entrada* entrada =
        escena.empty() ? &IndiceEscenas::inicial(indice) : buscarEscena(indice, escena);
    if (entrada == nullptr) {
        std::string nombres;
        for (const auto& e : indice.escenas) nombres += (nombres.empty() ? "'" : ", '") + e.nombre + "'";
        error = "El proyecto '" + proyecto + "' no tiene una escena '" + escena + "'. Escenas: " + nombres +
                " (scene.list)";
        return false;
    }
    out = escenaDe(proyecto, indice, *entrada);
    return true;
}

EscenaProyecto escenaActual(const std::string& proyecto) {
    EscenaProyecto e;
    std::string error;
    if (!resolverEscena(proyecto, g_escenaElegida, e, error)) throw std::runtime_error(error);
    return e;
}

}  // namespace funshi
