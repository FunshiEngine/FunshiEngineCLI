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
// Comandos dedicados al sistema Canvas UI (Canvas, RectTransformUI, PanelUI,
// BotonUI, TextoUI e ImagenUI).
#include "Comandos/Escena/ComandosEscenaCanvas.h"

#include <Configuracion/EditorConfig.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/GameObject.h>
#include <Scenes/Juego/RecolectorCanvas.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "Comandos/ComandosComun.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"

namespace funshi {

namespace {

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool leerVec2(const nlohmann::json& j, float out[2]) {
    if (!j.is_array() || j.size() < 2) return false;
    if (!j[0].is_number() || !j[1].is_number()) return false;
    out[0] = static_cast<float>(j[0].get<double>());
    out[1] = static_cast<float>(j[1].get<double>());
    return true;
}

bool leerColor4(const nlohmann::json& j, float out[4]) {
    if (!j.is_array() || (j.size() != 3 && j.size() != 4)) return false;
    for (std::size_t i = 0; i < j.size(); ++i) {
        if (!j[i].is_number()) return false;
        out[i] = static_cast<float>(j[i].get<double>());
    }
    if (j.size() == 3) out[3] = 1.0f;
    return true;
}

const char* nombreModoCanvas(std::uint8_t modo) {
    if (modo == 1) return "camera";
    if (modo == 2) return "world";
    return "screen";
}

bool parsearModoCanvas(const nlohmann::json& j, std::uint8_t& out) {
    if (j.is_number_integer()) {
        const int v = j.get<int>();
        if (v >= 0 && v <= 2) {
            out = static_cast<std::uint8_t>(v);
            return true;
        }
        return false;
    }
    if (!j.is_string()) return false;
    const std::string s = minusculas(j.get<std::string>());
    if (s == "screen" || s == "pantalla" || s == "0") { out = 0; return true; }
    if (s == "camera" || s == "camara" || s == "1") { out = 1; return true; }
    if (s == "world" || s == "mundo" || s == "2") { out = 2; return true; }
    return false;
}

const char* nombreModoEscalado(std::uint8_t modo) {
    return modo == 0 ? "constant_pixels" : "scale_with_screen";
}

bool parsearModoEscalado(const nlohmann::json& j, std::uint8_t& out) {
    if (j.is_number_integer()) {
        const int v = j.get<int>();
        if (v == 0 || v == 1) {
            out = static_cast<std::uint8_t>(v);
            return true;
        }
        return false;
    }
    if (!j.is_string()) return false;
    const std::string s = minusculas(j.get<std::string>());
    if (s == "constant_pixels" || s == "constant" || s == "fijo" || s == "0") { out = 0; return true; }
    if (s == "scale_with_screen" || s == "scale" || s == "pantalla" || s == "1") { out = 1; return true; }
    return false;
}

const char* nombreAlineacion(std::uint8_t a) {
    if (a == 0) return "left";
    if (a == 2) return "right";
    return "center";
}

bool parsearAlineacion(const nlohmann::json& j, std::uint8_t& out) {
    if (j.is_number_integer()) {
        const int v = j.get<int>();
        if (v >= 0 && v <= 2) {
            out = static_cast<std::uint8_t>(v);
            return true;
        }
        return false;
    }
    if (!j.is_string()) return false;
    const std::string s = minusculas(j.get<std::string>());
    if (s == "left" || s == "izquierda" || s == "0") { out = 0; return true; }
    if (s == "center" || s == "centro" || s == "1") { out = 1; return true; }
    if (s == "right" || s == "derecha" || s == "2") { out = 2; return true; }
    return false;
}

GameObject* buscarObjetoPorNombre(SceneRegistry* registro, const std::string& nombre) {
    if (!registro || nombre.empty()) return nullptr;
    auto* objs = registro->getGameObjects();
    if (!objs || objs->isEmpty()) return nullptr;
    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (obj && nombre == obj->inputName) return obj;
    }
    return nullptr;
}

nlohmann::json serializarNodoCanvas(
    GameObject* obj,
    const std::unordered_map<int, RectUI>& rectsResueltos) {
    nlohmann::json nodo = {
        {"id", obj->getId()},
        {"name", obj->inputName},
        {"active", obj->getState()},
    };

    if (auto* c = obj->getComponent<Canvas>()) {
        const auto& d = c->datos();
        nodo["canvas"] = {
            {"mode", nombreModoCanvas(d.modo)},
            {"order", d.orden},
            {"scaleMode", nombreModoEscalado(d.modoEscalado)},
            {"reference", {d.referencia[0], d.referencia[1]}},
            {"match", d.mezcla},
            {"scaleFactor", d.factorFijo},
            {"camera", d.camara},
            {"distance", d.distancia},
            {"pixelsPerUnit", d.pixelesPorUnidad},
        };
    }
    if (auto* rt = obj->getComponent<RectTransformUI>()) {
        const auto& d = rt->datos();
        nodo["rectTransform"] = {
            {"anchorMin", {d.anclaMin[0], d.anclaMin[1]}},
            {"anchorMax", {d.anclaMax[0], d.anclaMax[1]}},
            {"pivot", {d.pivote[0], d.pivote[1]}},
            {"position", {d.posicion[0], d.posicion[1]}},
            {"size", {d.tamano[0], d.tamano[1]}},
        };
    }
    if (auto* panel = obj->getComponent<PanelUI>()) {
        const auto& d = panel->datos();
        nodo["panel"] = {
            {"color", {d.color[0], d.color[1], d.color[2], d.color[3]}},
            {"blocksRaycasts", d.bloqueaRaton},
        };
    }
    if (auto* btn = obj->getComponent<BotonUI>()) {
        const auto& d = btn->datos();
        nodo["button"] = {
            {"interactable", d.interactivo},
            {"normalColor", {d.colorNormal[0], d.colorNormal[1], d.colorNormal[2], d.colorNormal[3]}},
            {"hoverColor", {d.colorSobre[0], d.colorSobre[1], d.colorSobre[2], d.colorSobre[3]}},
            {"pressedColor", {d.colorPulsado[0], d.colorPulsado[1], d.colorPulsado[2], d.colorPulsado[3]}},
        };
    }
    if (auto* txt = obj->getComponent<TextoUI>()) {
        const auto& d = txt->datos();
        nodo["text"] = {
            {"text", d.texto},
            {"fontSize", d.tamanoFuente},
            {"color", {d.color[0], d.color[1], d.color[2], d.color[3]}},
            {"alignment", nombreAlineacion(d.alineacion)},
            {"wordWrap", d.ajustarLinea},
        };
    }
    if (auto* img = obj->getComponent<ImagenUI>()) {
        const auto& d = img->datos();
        nodo["image"] = {
            {"color", {d.color[0], d.color[1], d.color[2], d.color[3]}},
            {"texture", EditorConfig::relativizarRuta(d.rutaTextura)},
            {"blocksRaycasts", d.bloqueaRaton},
        };
    }
    if (auto* grp = obj->getComponent<GrupoUI>()) {
        const auto& d = grp->datos();
        nodo["group"] = {
            {"alpha", d.alfa},
            {"interactable", d.interactivo},
        };
    }
    if (auto* sl = obj->getComponent<DeslizadorUI>()) {
        const auto& d = sl->datos();
        nodo["slider"] = {
            {"value", d.valor},
            {"min", d.valorMin},
            {"max", d.valorMax},
            {"step", d.paso},
            {"interactable", d.interactivo},
            {"backgroundColor", {d.colorFondo[0], d.colorFondo[1], d.colorFondo[2], d.colorFondo[3]}},
            {"fillColor", {d.colorRelleno[0], d.colorRelleno[1], d.colorRelleno[2], d.colorRelleno[3]}},
            {"handleColor", {d.colorPerilla[0], d.colorPerilla[1], d.colorPerilla[2], d.colorPerilla[3]}},
        };
    }
    if (auto* cb = obj->getComponent<CasillaUI>()) {
        const auto& d = cb->datos();
        nodo["checkbox"] = {
            {"checked", d.marcada},
            {"text", d.texto},
            {"fontSize", d.tamanoFuente},
            {"interactable", d.interactivo},
            {"backgroundColor", {d.colorFondo[0], d.colorFondo[1], d.colorFondo[2], d.colorFondo[3]}},
            {"checkColor", {d.colorMarca[0], d.colorMarca[1], d.colorMarca[2], d.colorMarca[3]}},
            {"textColor", {d.colorTexto[0], d.colorTexto[1], d.colorTexto[2], d.colorTexto[3]}},
        };
    }
    if (auto* dd = obj->getComponent<DesplegableUI>()) {
        const auto& d = dd->datos();
        nodo["dropdown"] = {
            {"options", d.opciones},
            {"selectedIndex", d.indiceSeleccionado},
            {"fontSize", d.tamanoFuente},
            {"interactable", d.interactivo},
            {"backgroundColor", {d.colorFondo[0], d.colorFondo[1], d.colorFondo[2], d.colorFondo[3]}},
            {"listColor", {d.colorLista[0], d.colorLista[1], d.colorLista[2], d.colorLista[3]}},
            {"textColor", {d.colorTexto[0], d.colorTexto[1], d.colorTexto[2], d.colorTexto[3]}},
        };
    }

    auto itRect = rectsResueltos.find(obj->getId());
    if (itRect != rectsResueltos.end()) {
        nodo["resolvedRect"] = {
            {"x", itRect->second.x},
            {"y", itRect->second.y},
            {"width", itRect->second.ancho},
            {"height", itRect->second.alto},
        };
    }

    nlohmann::json hijos = nlohmann::json::array();
    for (Entity* child : obj->getChildEntities()) {
        if (auto* go = dynamic_cast<GameObject*>(child)) {
            hijos.push_back(serializarNodoCanvas(go, rectsResueltos));
        }
    }
    nodo["children"] = std::move(hijos);
    return nodo;
}

bool aplicarPropiedadesCanvas(GameObject* obj, const nlohmann::json& args,
                              const std::string& nombreProyecto, std::string& error) {
    if (auto* canvas = obj->getComponent<Canvas>()) {
        auto& d = canvas->datos();
        if (args.contains("mode") && !parsearModoCanvas(args["mode"], d.modo)) {
            error = "mode debe ser screen, camera o world";
            return false;
        }
        if (args.contains("order") && args["order"].is_number_integer()) {
            d.orden = args["order"].get<int>();
        }
        if (args.contains("scaleMode") && !parsearModoEscalado(args["scaleMode"], d.modoEscalado)) {
            error = "scaleMode debe ser constant_pixels o scale_with_screen";
            return false;
        }
        if (args.contains("reference") && !leerVec2(args["reference"], d.referencia)) {
            error = "reference debe ser [w, h]";
            return false;
        }
        if (args.contains("match") && args["match"].is_number()) {
            d.mezcla = static_cast<float>(args["match"].get<double>());
        }
        if (args.contains("scaleFactor") && args["scaleFactor"].is_number()) {
            d.factorFijo = static_cast<float>(args["scaleFactor"].get<double>());
        }
        if (args.contains("camera") && args["camera"].is_string()) {
            d.camara = args["camera"].get<std::string>();
        }
        if (args.contains("distance") && args["distance"].is_number()) {
            d.distancia = static_cast<float>(args["distance"].get<double>());
        }
        if (args.contains("pixelsPerUnit") && args["pixelsPerUnit"].is_number()) {
            d.pixelesPorUnidad = static_cast<float>(args["pixelsPerUnit"].get<double>());
        }
    }

    if (auto* rt = obj->getComponent<RectTransformUI>()) {
        auto& d = rt->datos();
        if (args.contains("anchorMin") && !leerVec2(args["anchorMin"], d.anclaMin)) {
            error = "anchorMin debe ser [x, y]";
            return false;
        }
        if (args.contains("anchorMax") && !leerVec2(args["anchorMax"], d.anclaMax)) {
            error = "anchorMax debe ser [x, y]";
            return false;
        }
        if (args.contains("pivot") && !leerVec2(args["pivot"], d.pivote)) {
            error = "pivot debe ser [x, y]";
            return false;
        }
        if (args.contains("position") && !leerVec2(args["position"], d.posicion)) {
            error = "position debe ser [x, y]";
            return false;
        }
        if (args.contains("size") && !leerVec2(args["size"], d.tamano)) {
            error = "size debe ser [w, h]";
            return false;
        }
    }

    if (auto* panel = obj->getComponent<PanelUI>()) {
        auto& d = panel->datos();
        if (args.contains("color") && !leerColor4(args["color"], d.color)) {
            error = "color debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("blocksRaycasts") && args["blocksRaycasts"].is_boolean()) {
            d.bloqueaRaton = args["blocksRaycasts"].get<bool>();
        }
    }

    if (auto* btn = obj->getComponent<BotonUI>()) {
        auto& d = btn->datos();
        if (args.contains("interactable") && args["interactable"].is_boolean()) {
            d.interactivo = args["interactable"].get<bool>();
        }
        if (args.contains("color") && !leerColor4(args["color"], d.colorNormal)) {
            error = "color debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("normalColor") && !leerColor4(args["normalColor"], d.colorNormal)) {
            error = "normalColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("hoverColor") && !leerColor4(args["hoverColor"], d.colorSobre)) {
            error = "hoverColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("pressedColor") && !leerColor4(args["pressedColor"], d.colorPulsado)) {
            error = "pressedColor debe ser [r, g, b, a]";
            return false;
        }
    }

    if (auto* txt = obj->getComponent<TextoUI>()) {
        auto& d = txt->datos();
        if (args.contains("text") && args["text"].is_string()) {
            d.texto = args["text"].get<std::string>();
        }
        if (args.contains("fontSize") && args["fontSize"].is_number()) {
            d.tamanoFuente = static_cast<float>(args["fontSize"].get<double>());
        }
        if (args.contains("textColor") && !leerColor4(args["textColor"], d.color)) {
            error = "textColor debe ser [r, g, b, a]";
            return false;
        } else if (args.contains("color") && !obj->getComponent<PanelUI>() &&
                   !obj->getComponent<BotonUI>() && !obj->getComponent<ImagenUI>() &&
                   !leerColor4(args["color"], d.color)) {
            error = "color debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("alignment") && !parsearAlineacion(args["alignment"], d.alineacion)) {
            error = "alignment debe ser left, center o right";
            return false;
        }
        if (args.contains("wordWrap") && args["wordWrap"].is_boolean()) {
            d.ajustarLinea = args["wordWrap"].get<bool>();
        }
    }

    if (auto* img = obj->getComponent<ImagenUI>()) {
        auto& d = img->datos();
        if (args.contains("color") && !leerColor4(args["color"], d.color)) {
            error = "color debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("texture") && args["texture"].is_string()) {
            const std::string raw = args["texture"].get<std::string>();
            d.rutaTextura = raw.empty() ? "" : rutaAssetDeComponente(raw, nombreProyecto);
        }
        if (args.contains("blocksRaycasts") && args["blocksRaycasts"].is_boolean()) {
            d.bloqueaRaton = args["blocksRaycasts"].get<bool>();
        }
    }

    if (auto* grp = obj->getComponent<GrupoUI>()) {
        auto& d = grp->datos();
        if (args.contains("alpha") && args["alpha"].is_number()) {
            d.alfa = std::clamp(static_cast<float>(args["alpha"].get<double>()), 0.0f, 1.0f);
        }
        if (args.contains("interactable") && args["interactable"].is_boolean()) {
            d.interactivo = args["interactable"].get<bool>();
        }
    }

    if (auto* sl = obj->getComponent<DeslizadorUI>()) {
        auto& d = sl->datos();
        if (args.contains("min") && args["min"].is_number()) {
            d.valorMin = static_cast<float>(args["min"].get<double>());
        }
        if (args.contains("max") && args["max"].is_number()) {
            d.valorMax = static_cast<float>(args["max"].get<double>());
        }
        if (args.contains("step") && args["step"].is_number()) {
            d.paso = std::max(0.0f, static_cast<float>(args["step"].get<double>()));
        }
        if (args.contains("value") && args["value"].is_number()) {
            d.valor = static_cast<float>(args["value"].get<double>());
        }
        if (args.contains("interactable") && args["interactable"].is_boolean()) {
            d.interactivo = args["interactable"].get<bool>();
        }
        if (args.contains("backgroundColor") && !leerColor4(args["backgroundColor"], d.colorFondo)) {
            error = "backgroundColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("fillColor") && !leerColor4(args["fillColor"], d.colorRelleno)) {
            error = "fillColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("handleColor") && !leerColor4(args["handleColor"], d.colorPerilla)) {
            error = "handleColor debe ser [r, g, b, a]";
            return false;
        }
    }

    if (auto* cb = obj->getComponent<CasillaUI>()) {
        auto& d = cb->datos();
        if (args.contains("checked") && args["checked"].is_boolean()) {
            d.marcada = args["checked"].get<bool>();
        }
        if (args.contains("text") && args["text"].is_string()) {
            d.texto = args["text"].get<std::string>();
        }
        if (args.contains("fontSize") && args["fontSize"].is_number()) {
            d.tamanoFuente = static_cast<float>(args["fontSize"].get<double>());
        }
        if (args.contains("interactable") && args["interactable"].is_boolean()) {
            d.interactivo = args["interactable"].get<bool>();
        }
        if (args.contains("backgroundColor") && !leerColor4(args["backgroundColor"], d.colorFondo)) {
            error = "backgroundColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("checkColor") && !leerColor4(args["checkColor"], d.colorMarca)) {
            error = "checkColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("textColor") && !leerColor4(args["textColor"], d.colorTexto)) {
            error = "textColor debe ser [r, g, b, a]";
            return false;
        }
    }

    if (auto* dd = obj->getComponent<DesplegableUI>()) {
        auto& d = dd->datos();
        if (args.contains("options")) {
            if (args["options"].is_array()) {
                d.opciones.clear();
                for (const auto& item : args["options"]) {
                    if (item.is_string()) d.opciones.push_back(item.get<std::string>());
                }
            } else if (args["options"].is_string()) {
                d.opciones.clear();
                std::string raw = args["options"].get<std::string>();
                std::size_t ini = 0;
                while (ini <= raw.size()) {
                    const std::size_t fin = raw.find('\n', ini);
                    if (fin == std::string::npos) {
                        const std::string sub = raw.substr(ini);
                        if (!sub.empty()) d.opciones.push_back(sub);
                        break;
                    }
                    d.opciones.push_back(raw.substr(ini, fin - ini));
                    ini = fin + 1;
                }
            }
        }
        if (args.contains("selectedIndex") && args["selectedIndex"].is_number_integer()) {
            d.indiceSeleccionado = args["selectedIndex"].get<int>();
        }
        if (args.contains("fontSize") && args["fontSize"].is_number()) {
            d.tamanoFuente = static_cast<float>(args["fontSize"].get<double>());
        }
        if (args.contains("interactable") && args["interactable"].is_boolean()) {
            d.interactivo = args["interactable"].get<bool>();
        }
        if (args.contains("backgroundColor") && !leerColor4(args["backgroundColor"], d.colorFondo)) {
            error = "backgroundColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("listColor") && !leerColor4(args["listColor"], d.colorLista)) {
            error = "listColor debe ser [r, g, b, a]";
            return false;
        }
        if (args.contains("textColor") && !leerColor4(args["textColor"], d.colorTexto)) {
            error = "textColor debe ser [r, g, b, a]";
            return false;
        }
    }

    if (args.contains("active") && args["active"].is_boolean()) {
        obj->setState(args["active"].get<bool>());
    }
    return true;
}

}  // namespace

ResultadoComando escenaCanvasArbol(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry& reg = contexto.registro();

    const float ancho = static_cast<float>(argumentos.value("width", 1920.0));
    const float alto = static_cast<float>(argumentos.value("height", 1080.0));

    std::vector<GameObject*> canvases;
    if (argumentos.contains("canvasId") && argumentos["canvasId"].is_number_integer()) {
        GameObject* c = findObjectById(&reg, argumentos["canvasId"].get<int>());
        if (!c || !c->getComponent<Canvas>()) {
            const std::string msg = "No existe un Canvas con ese canvasId";
            registrarErrorOperacional("canvas_not_found", msg);
            return ResultadoComando::fallo("canvas_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
        canvases.push_back(c);
    } else if (argumentos.contains("canvasName") && argumentos["canvasName"].is_string()) {
        GameObject* c = buscarObjetoPorNombre(&reg, argumentos["canvasName"].get<std::string>());
        if (!c || !c->getComponent<Canvas>()) {
            const std::string msg = "No existe un Canvas con ese canvasName";
            registrarErrorOperacional("canvas_not_found", msg);
            return ResultadoComando::fallo("canvas_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
        canvases.push_back(c);
    } else {
        auto* objs = reg.getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr;
                 p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* obj = p->getElement();
                if (!obj || !obj->getComponent<Canvas>()) continue;
                GameObject* raiz = RecolectorCanvas::canvasRaiz(*obj);
                if (raiz == obj) canvases.push_back(obj);
            }
        }
        std::stable_sort(canvases.begin(), canvases.end(),
                         [](GameObject* a, GameObject* b) {
                             return a->getComponent<Canvas>()->datos().orden <
                                    b->getComponent<Canvas>()->datos().orden;
                         });
    }

    nlohmann::json arboles = nlohmann::json::array();
    for (GameObject* canvas : canvases) {
        std::unordered_map<int, RectUI> rects;
        for (const auto& elem : RecolectorCanvas::resolver(*canvas, ancho, alto)) {
            if (elem.objeto) rects[elem.objeto->getId()] = elem.rect;
        }
        arboles.push_back(serializarNodoCanvas(canvas, rects));
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"sceneId", contexto.idEscena()},
        {"sceneName", contexto.nombreEscena()},
        {"viewport", {{"width", ancho}, {"height", alto}}},
        {"count", static_cast<long long>(arboles.size())},
        {"canvases", std::move(arboles)},
    });
}

ResultadoComando escenaCanvasElementoAgregar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::string tipo = minusculas(argumentos.value("type", std::string("panel")));
    if (tipo != "canvas" && tipo != "panel" && tipo != "button" && tipo != "boton" &&
        tipo != "text" && tipo != "texto" && tipo != "image" && tipo != "imagen" &&
        tipo != "container" && tipo != "contenedor" && tipo != "group" && tipo != "grupo" &&
        tipo != "slider" && tipo != "deslizador" && tipo != "checkbox" && tipo != "casilla" &&
        tipo != "dropdown" && tipo != "desplegable") {
        const std::string msg =
            "type debe ser canvas, panel, button, text, image, container, group, slider, checkbox o dropdown";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }

    const std::string nombre = argumentos.value("name", std::string(tipo == "canvas" ? "Canvas" : "ElementoUI"));
    ContextoEscena contexto(nombreProyecto);
    SceneRegistry& reg = contexto.registro();

    GameObject* padre = reg.getRoot();
    if (argumentos.contains("parentId") && argumentos["parentId"].is_number_integer()) {
        padre = findObjectById(&reg, argumentos["parentId"].get<int>());
        if (!padre) {
            const std::string msg = "No existe el parentId indicado";
            registrarErrorOperacional("object_not_found", msg);
            return ResultadoComando::fallo("object_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else if (argumentos.contains("canvasId") && argumentos["canvasId"].is_number_integer()) {
        padre = findObjectById(&reg, argumentos["canvasId"].get<int>());
        if (!padre) {
            const std::string msg = "No existe el canvasId indicado";
            registrarErrorOperacional("canvas_not_found", msg);
            return ResultadoComando::fallo("canvas_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else if (argumentos.contains("canvasName") && argumentos["canvasName"].is_string()) {
        padre = buscarObjetoPorNombre(&reg, argumentos["canvasName"].get<std::string>());
        if (!padre) {
            const std::string msg = "No existe el canvasName indicado";
            registrarErrorOperacional("canvas_not_found", msg);
            return ResultadoComando::fallo("canvas_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else if (tipo != "canvas") {
        // Sin padre explicito, ubicar bajo el primer Canvas de la escena.
        GameObject* primerCanvas = nullptr;
        auto* objs = reg.getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr;
                 p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* o = p->getElement();
                if (o && o->getComponent<Canvas>()) {
                    primerCanvas = o;
                    break;
                }
            }
        }
        if (!primerCanvas) {
            const std::string msg =
                "No hay ningun Canvas en la escena; cree uno primero con type=canvas";
            registrarErrorOperacional("canvas_not_found", msg);
            return ResultadoComando::fallo("canvas_not_found", msg,
                                           codigosSalida::kRecursoNoEncontrado);
        }
        padre = primerCanvas;
    }

    auto nuevoPtr = std::make_unique<GameObject>(padre);
    std::strncpy(nuevoPtr->inputName, nombre.c_str(), sizeof(nuevoPtr->inputName) - 1);
    nuevoPtr->inputName[sizeof(nuevoPtr->inputName) - 1] = '\0';
    GameObject* nuevo = contexto.editor().createGameObject(std::move(nuevoPtr), padre);
    if (!nuevo) {
        registrarErrorOperacional("create_failed", "No se pudo crear el objeto de UI");
        return ResultadoComando::fallo("create_failed", "No se pudo crear el objeto de UI",
                                       codigosSalida::kFalloGeneral);
    }

    if (tipo == "canvas") {
        nuevo->addComponent(new Canvas());
    } else {
        nuevo->addComponent(new RectTransformUI());
        if (tipo == "panel") {
            nuevo->addComponent(new PanelUI());
        } else if (tipo == "button" || tipo == "boton") {
            nuevo->addComponent(new BotonUI());
            if (argumentos.contains("text")) {
                nuevo->addComponent(new TextoUI());
            }
        } else if (tipo == "text" || tipo == "texto") {
            nuevo->addComponent(new TextoUI());
        } else if (tipo == "image" || tipo == "imagen") {
            nuevo->addComponent(new ImagenUI());
        } else if (tipo == "group" || tipo == "grupo") {
            nuevo->addComponent(new GrupoUI());
        } else if (tipo == "slider" || tipo == "deslizador") {
            nuevo->addComponent(new DeslizadorUI());
        } else if (tipo == "checkbox" || tipo == "casilla") {
            nuevo->addComponent(new CasillaUI());
            if (argumentos.contains("text")) {
                nuevo->addComponent(new TextoUI());
            }
        } else if (tipo == "dropdown" || tipo == "desplegable") {
            nuevo->addComponent(new DesplegableUI());
        }
    }

    std::string errProp;
    if (!aplicarPropiedadesCanvas(nuevo, argumentos, nombreProyecto, errProp)) {
        registrarErrorUso("invalid_request", errProp);
        return ResultadoComando::fallo("invalid_request", errProp, codigosSalida::kErrorUso);
    }

    nuevo->setDirty(true);
    if (padre) padre->setDirty(true);
    guardarEscena(contexto, nombreProyecto);

    std::unordered_map<int, RectUI> vacio;
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"sceneId", contexto.idEscena()},
        {"created", true},
        {"element", serializarNodoCanvas(nuevo, vacio)},
    });
}

ResultadoComando escenaCanvasElementoConfigurar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry& reg = contexto.registro();

    GameObject* obj = nullptr;
    if (argumentos.contains("id") && argumentos["id"].is_number_integer()) {
        obj = findObjectById(&reg, argumentos["id"].get<int>());
    } else if (argumentos.contains("name") && argumentos["name"].is_string()) {
        obj = buscarObjetoPorNombre(&reg, argumentos["name"].get<std::string>());
    } else {
        const std::string msg = "Se requiere id o name del elemento de Canvas";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }
    if (!obj) {
        registrarErrorOperacional("object_not_found", "Objeto no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    if (argumentos.contains("newName") && argumentos["newName"].is_string()) {
        const std::string nn = argumentos["newName"].get<std::string>();
        if (!nn.empty()) {
            std::strncpy(obj->inputName, nn.c_str(), sizeof(obj->inputName) - 1);
            obj->inputName[sizeof(obj->inputName) - 1] = '\0';
        }
    }

    std::string errProp;
    if (!aplicarPropiedadesCanvas(obj, argumentos, nombreProyecto, errProp)) {
        registrarErrorUso("invalid_request", errProp);
        return ResultadoComando::fallo("invalid_request", errProp, codigosSalida::kErrorUso);
    }

    obj->setDirty(true);
    guardarEscena(contexto, nombreProyecto);

    std::unordered_map<int, RectUI> vacio;
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"sceneId", contexto.idEscena()},
        {"updated", true},
        {"element", serializarNodoCanvas(obj, vacio)},
    });
}

}  // namespace funshi
