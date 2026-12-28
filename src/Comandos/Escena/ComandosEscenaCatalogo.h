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
// Componentes por el catalogo de propiedades del motor: el camino general de
// scene.object.setcomponent y component.schema.
#ifndef FUNSHI_COMANDOS_ESCENA_CATALOGO_H
#define FUNSHI_COMANDOS_ESCENA_CATALOGO_H

#include <nlohmann/json.hpp>

#include <string>

#include "Nucleo/Respuesta.h"

class GameObject;

namespace funshi {

class ContextoEscena;

// Nombre del tipo en el catalogo del motor ("camera" -> "CameraComponent"),
// sin distinguir mayusculas y aceptando el nombre sin "Component". Vacio si el
// catalogo no lo conoce.
std::string tipoEnCatalogo(const std::string& tipo);

// Asigna args.value al campo `campo` del componente `tipo` de `objeto` con el
// tipo y el rango que declara el motor (pasa por su historial: scene.undo lo
// deshace), guarda la escena y responde con el valor leido de vuelta.
ResultadoComando asignarComponenteDesdeCatalogo(ContextoEscena& contexto,
                                                const std::string& proyecto,
                                                GameObject* objeto,
                                                const std::string& tipo,
                                                const std::string& campo,
                                                const nlohmann::json& argumentos,
                                                bool guardar = true);

// component.schema type=<opcional>: campos editables de cada componente
// (nombre, etiqueta, tipo, valores admitidos, minimo, maximo y defecto).
ResultadoComando componenteEsquema(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_CATALOGO_H
