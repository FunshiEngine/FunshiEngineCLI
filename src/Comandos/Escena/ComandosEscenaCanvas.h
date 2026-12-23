/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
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
#ifndef FUNSHI_COMANDOS_ESCENA_CANVAS_H
#define FUNSHI_COMANDOS_ESCENA_CANVAS_H

#include <nlohmann/json.hpp>

#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Nucleo/Respuesta.h"

class GameObject;

namespace funshi {

// scene.canvas.tree: inspecciona los Canvas y sus jerarquias de elementos UI.
ResultadoComando escenaCanvasArbol(const nlohmann::json& argumentos);

// scene.canvas.element.add: crea un Canvas o un elemento hijo (RectTransformUI + widget).
ResultadoComando escenaCanvasElementoAgregar(const nlohmann::json& argumentos);

// scene.canvas.element.set: modifica propiedades de Canvas, RectTransformUI o widgets UI.
ResultadoComando escenaCanvasElementoConfigurar(const nlohmann::json& argumentos);

// Cambios de scene.ui.group.set sobre los elementos de un Canvas.
struct CambiosGrupoCanvas {
    bool conVisible = false;
    bool visible = true;
    bool conDelta = false;
    float delta[2] = {0.0f, 0.0f};
    bool conColor = false;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    bool conColorTexto = false;
    float colorTexto[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};

// Aplica los cambios a los objetos hijos del Canvas (recursivo) cuyo nombre
// empieza con prefijo o esta en nombres. Devuelve [{id, name}] de los
// modificados; no guarda la escena.
nlohmann::json aplicarGrupoCanvas(GameObject& canvas, const std::string& prefijo,
                                  const std::unordered_set<std::string>& nombres,
                                  const CambiosGrupoCanvas& cambios);

// Nombre -> id de los elementos (hijos con RectTransformUI) de un Canvas.
std::unordered_map<std::string, int> idsElementosCanvas(GameObject& canvas);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_CANVAS_H
