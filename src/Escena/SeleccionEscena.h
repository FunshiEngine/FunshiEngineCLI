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
#ifndef FUNSHI_ESCENA_SELECCION_H
#define FUNSHI_ESCENA_SELECCION_H

#include <Scenes/Indice/IndiceEscenas.h>

#include <string>

namespace funshi {

// Un proyecto puede tener varias escenas, listadas en <Memory>/Escenas.json.
// Los comandos de escena trabajan sobre la escena que pide args.scene (id o
// nombre) o, sin ella, sobre la inicial. La elección dura lo que dura la
// solicitud: el núcleo la fija con AmbitoEscena antes de despachar el
// comando, y ContextoEscena y las rutas de guardado la leen de ahí.
class AmbitoEscena {
public:
    // Vacío no cambia la elección vigente (un lote hereda la del lote).
    explicit AmbitoEscena(const std::string& escena);
    ~AmbitoEscena();
    AmbitoEscena(const AmbitoEscena&) = delete;
    AmbitoEscena& operator=(const AmbitoEscena&) = delete;

private:
    std::string anterior_;
    bool cambio_ = false;
};

// Escena elegida para la solicitud en curso (vacío: la inicial).
const std::string& escenaElegida();

// Escena del proyecto con sus rutas absolutas, como las arma el editor.
struct EscenaProyecto {
    IndiceEscenas::Entrada entrada;
    bool inicial = false;
    std::string prefijo;   // <Memory>/<prefijo>: base de los archivos de la escena
    std::string bbdd;      // <prefijo>BBDDObjetos.txt (índice de objetos)
    std::string carpeta;   // <prefijo>/ (un .db por objeto)
    std::string manifiesto;  // <prefijo>SceneAssets.json
};

// Lee el índice de escenas del proyecto (sin índice: solo la principal).
bool leerIndiceEscenas(const std::string& proyecto, IndiceEscenas::Indice& indice,
                       std::string& error);
bool escribirIndiceEscenas(const std::string& proyecto, const IndiceEscenas::Indice& indice,
                           std::string& error);

// Busca una escena por id y, si no, por nombre (sin distinguir mayúsculas).
const IndiceEscenas::Entrada* buscarEscena(const IndiceEscenas::Indice& indice,
                                           const std::string& escena);

// Rutas de una entrada del índice.
EscenaProyecto escenaDe(const std::string& proyecto, const IndiceEscenas::Indice& indice,
                        const IndiceEscenas::Entrada& entrada);

// Resuelve `escena` (vacío: la inicial). Devuelve false con `error` si el
// índice no se puede leer o la escena no existe.
bool resolverEscena(const std::string& proyecto, const std::string& escena, EscenaProyecto& out,
                    std::string& error);

// La escena elegida para la solicitud en curso. Lanza std::runtime_error si
// no existe (el núcleo la valida antes de despachar).
EscenaProyecto escenaActual(const std::string& proyecto);

}  // namespace funshi

#endif  // FUNSHI_ESCENA_SELECCION_H
