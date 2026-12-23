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
// Edicion en lote de los elementos de un Canvas (scene.ui.group.set) y el mapa
// nombre -> id de sus elementos (scene.ui.layout).
//
// Con un Canvas, el LienzoUI que ven los comandos scene.ui.* se arma en cada
// llamada a partir de los objetos hijos (RecolectorCanvas): un cambio hecho a
// ese lienzo se pierde. Por eso aqui se modifican los objetos hijos y sus
// componentes, que son lo que se guarda en la escena.
#include "Comandos/Escena/ComandosEscenaCanvas.h"

#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/GameObject.h>

#include <algorithm>
#include <string>
#include <unordered_set>
#include <vector>

namespace funshi {

namespace {

void recolectarElementos(GameObject& padre, std::vector<GameObject*>& salida, int profundidad = 0) {
    if (profundidad > 64) return;
    for (Entity* e : padre.getChildEntities()) {
        auto* hijo = dynamic_cast<GameObject*>(e);
        if (!hijo) continue;
        if (hijo->getComponent<RectTransformUI>()) salida.push_back(hijo);
        recolectarElementos(*hijo, salida, profundidad + 1);
    }
}

void copiarColor(const float (&origen)[4], float (&destino)[4]) {
    std::copy(origen, origen + 4, destino);
}

}  // namespace

nlohmann::json aplicarGrupoCanvas(GameObject& canvas, const std::string& prefijo,
                                  const std::unordered_set<std::string>& nombres,
                                  const CambiosGrupoCanvas& cambios) {
    std::vector<GameObject*> elementos;
    recolectarElementos(canvas, elementos);

    nlohmann::json modificados = nlohmann::json::array();
    for (GameObject* e : elementos) {
        const std::string nombre = e->inputName;
        const bool porPrefijo = !prefijo.empty() && nombre.rfind(prefijo, 0) == 0;
        if (!porPrefijo && !nombres.count(nombre)) continue;

        if (cambios.conVisible) e->setState(cambios.visible);
        if (cambios.conDelta) {
            if (auto* rt = e->getComponent<RectTransformUI>()) {
                rt->datos().posicion[0] += cambios.delta[0];
                rt->datos().posicion[1] += cambios.delta[1];
            }
        }
        if (cambios.conColor) {
            if (auto* p = e->getComponent<PanelUI>()) copiarColor(cambios.color, p->datos().color);
            if (auto* i = e->getComponent<ImagenUI>()) copiarColor(cambios.color, i->datos().color);
            if (auto* b = e->getComponent<BotonUI>()) copiarColor(cambios.color, b->datos().colorNormal);
        }
        if (cambios.conColorTexto) {
            // El texto de un boton puede estar en el mismo objeto o en un hijo.
            if (auto* t = e->getComponent<TextoUI>()) copiarColor(cambios.colorTexto, t->datos().color);
            for (Entity* h : e->getChildEntities()) {
                auto* hijo = dynamic_cast<GameObject*>(h);
                if (!hijo) continue;
                if (auto* t = hijo->getComponent<TextoUI>())
                    copiarColor(cambios.colorTexto, t->datos().color);
            }
        }
        e->setDirty(true);
        modificados.push_back({{"id", e->getId()}, {"name", nombre}});
    }
    return modificados;
}

std::unordered_map<std::string, int> idsElementosCanvas(GameObject& canvas) {
    std::vector<GameObject*> elementos;
    recolectarElementos(canvas, elementos);
    std::unordered_map<std::string, int> ids;
    for (GameObject* e : elementos) ids.emplace(std::string(e->inputName), e->getId());
    return ids;
}

}  // namespace funshi
