/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Inspeccion y edicion del HUD nativo (UIComponent / LienzoUI / WidgetUI).
#include "Comandos/Escena/ComandosEscena.h"

#include <Assets/AssetPath.h>
#include <Configuracion/EditorConfig.h>
#include <Configuracion/ProjectPaths.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/GameObject.h>
#include <Scenes/Juego/RecolectorCanvas.h>
#include <UI/TiposUI.h>
#include <UI/WidgetUI.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Comandos/Escena/ComandosEscenaCanvas.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace {

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

const char* tipoWidgetATexto(TipoWidgetUI t) {
    switch (t) {
        case TipoWidgetUI::Panel: return "panel";
        case TipoWidgetUI::Etiqueta: return "label";
        case TipoWidgetUI::Imagen: return "image";
        case TipoWidgetUI::Boton: return "button";
    }
    return "label";
}

bool tipoWidgetDesdeTexto(const std::string& raw, TipoWidgetUI& out) {
    const std::string s = minusculas(raw);
    if (s == "panel") { out = TipoWidgetUI::Panel; return true; }
    if (s == "label" || s == "etiqueta" || s == "text") { out = TipoWidgetUI::Etiqueta; return true; }
    if (s == "image" || s == "imagen") { out = TipoWidgetUI::Imagen; return true; }
    if (s == "button" || s == "boton") { out = TipoWidgetUI::Boton; return true; }
    return false;
}

const char* anclaATexto(AnclaUI a) {
    switch (a) {
        case AnclaUI::ArribaIzquierda: return "top_left";
        case AnclaUI::ArribaCentro: return "top_center";
        case AnclaUI::ArribaDerecha: return "top_right";
        case AnclaUI::MedioIzquierda: return "center_left";
        case AnclaUI::Centro: return "center";
        case AnclaUI::MedioDerecha: return "center_right";
        case AnclaUI::AbajoIzquierda: return "bottom_left";
        case AnclaUI::AbajoCentro: return "bottom_center";
        case AnclaUI::AbajoDerecha: return "bottom_right";
    }
    return "top_left";
}

bool anclaDesdeTexto(const std::string& raw, AnclaUI& out) {
    const std::string s = minusculas(raw);
    if (s == "top_left" || s == "arriba_izquierda" || s == "arribaizquierda") { out = AnclaUI::ArribaIzquierda; return true; }
    if (s == "top_center" || s == "arriba_centro" || s == "arribacentro") { out = AnclaUI::ArribaCentro; return true; }
    if (s == "top_right" || s == "arriba_derecha" || s == "arribaderecha") { out = AnclaUI::ArribaDerecha; return true; }
    if (s == "center_left" || s == "centro_izquierda" || s == "centroizquierda" || s == "medio_izquierda") { out = AnclaUI::MedioIzquierda; return true; }
    if (s == "center" || s == "centro") { out = AnclaUI::Centro; return true; }
    if (s == "center_right" || s == "centro_derecha" || s == "centroderecha" || s == "medio_derecha") { out = AnclaUI::MedioDerecha; return true; }
    if (s == "bottom_left" || s == "abajo_izquierda" || s == "abajoizquierda") { out = AnclaUI::AbajoIzquierda; return true; }
    if (s == "bottom_center" || s == "abajo_centro" || s == "abajocentro") { out = AnclaUI::AbajoCentro; return true; }
    if (s == "bottom_right" || s == "abajo_derecha" || s == "abajoderecha") { out = AnclaUI::AbajoDerecha; return true; }
    return false;
}

const char* alineacionATexto(AlineacionTextoUI a) {
    switch (a) {
        case AlineacionTextoUI::Izquierda: return "left";
        case AlineacionTextoUI::Centro: return "center";
        case AlineacionTextoUI::Derecha: return "right";
    }
    return "left";
}

bool alineacionDesdeTexto(const std::string& raw, AlineacionTextoUI& out) {
    const std::string s = minusculas(raw);
    if (s == "left" || s == "izquierda") { out = AlineacionTextoUI::Izquierda; return true; }
    if (s == "center" || s == "centro") { out = AlineacionTextoUI::Centro; return true; }
    if (s == "right" || s == "derecha") { out = AlineacionTextoUI::Derecha; return true; }
    return false;
}

nlohmann::json widgetAJson(const WidgetUI& w, std::size_t indice) {
    return {
        {"index", indice},
        {"widgetId", w.id},
        {"type", tipoWidgetATexto(w.tipo)},
        {"anchor", anclaATexto(w.ancla)},
        {"position", {w.desplazamiento.x, w.desplazamiento.y}},
        {"size", {w.tamano.x, w.tamano.y}},
        {"color", {w.color.r, w.color.g, w.color.b, w.color.a}},
        {"textColor", {w.colorTexto.r, w.colorTexto.g, w.colorTexto.b, w.colorTexto.a}},
        {"text", w.texto},
        {"textSize", w.tamanoTexto},
        {"textAlign", alineacionATexto(w.alineacionTexto)},
        {"wordWrap", w.ajustarLinea},
        {"texture", w.rutaTextura.empty() ? std::string() : EditorConfig::relativizarRuta(w.rutaTextura)},
        {"visible", w.visible},
    };
}

constexpr const char* kCapaNativaAuto = "__auto_nativa";

struct VistaUiNativa {
    LienzoUI* lienzo = nullptr;
    bool tieneComponente = false;
    bool activo = true;
    float z = 0.0f;
};

VistaUiNativa obtenerUiNativa(GameObject* obj, bool crearCapaSiFalta = false,
                              float ancho = 1920.0f, float alto = 1080.0f) {
    VistaUiNativa out;
    if (!obj) return out;
    if (auto* ig = obj->getComponent<InterfazGrafica>()) {
        out.tieneComponente = true;
        out.activo = ig->estaActiva();
        out.z = ig->getZ();
        for (CapaInterfaz& c : ig->capas()) {
            if (c.tipo == TipoCapaInterfaz::Nativa) {
                out.lienzo = &c.lienzoNativo;
                return out;
            }
        }
        if (crearCapaSiFalta) {
            CapaInterfaz& c = ig->agregarCapaNativa(kCapaNativaAuto, 0.0f);
            out.lienzo = &c.lienzoNativo;
            return out;
        }
        return out;
    }
    if (auto* canvas = obj->getComponent<Canvas>()) {
        RecolectorCanvas::construir(*obj, ancho, alto, canvas->lienzo());
        out.tieneComponente = true;
        out.lienzo = &canvas->lienzo();
        out.activo = obj->estaActivoEnJerarquia();
        out.z = static_cast<float>(canvas->datos().orden);
        return out;
    }
    return out;
}

nlohmann::json uiDeObjetoAJson(GameObject* obj, const VistaUiNativa& ui) {
    nlohmann::json widgets = nlohmann::json::array();
    if (ui.lienzo) {
        const auto& lista = ui.lienzo->widgets();
        for (std::size_t i = 0; i < lista.size(); ++i) {
            widgets.push_back(widgetAJson(lista[i], i));
        }
    }
    return {
        {"id", obj->getId()},
        {"name", std::string(obj->inputName)},
        {"active", ui.activo},
        {"z", ui.z},
        {"widgetCount", widgets.size()},
        {"widgets", std::move(widgets)},
    };
}

bool leerVec2(const nlohmann::json& arr, Vec2UI& out) {
    if (!arr.is_array() || arr.size() < 2 || !arr[0].is_number() || !arr[1].is_number()) return false;
    out.x = arr[0].get<float>();
    out.y = arr[1].get<float>();
    return true;
}

bool leerColor4(const nlohmann::json& arr, ColorUI& out) {
    if (!arr.is_array() || arr.size() < 3 || arr.size() > 4) return false;
    float v[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    for (std::size_t i = 0; i < arr.size(); ++i) {
        if (!arr[i].is_number()) return false;
        v[i] = arr[i].get<float>();
    }
    out = {v[0], v[1], v[2], v[3]};
    return true;
}

}  // namespace

ResultadoComando escenaUiListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos, {{"id", false, nlohmann::json::value_t::number_unsigned}}, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    ContextoEscena contexto(proyecto);
    if (argumentos.contains("id")) {
        const int id = static_cast<int>(argumentos["id"].get<unsigned>());
        GameObject* obj = findObjectById(&contexto.registro(), id);
        if (!obj) {
            return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                           codigosSalida::kRecursoNoEncontrado);
        }
        const VistaUiNativa ui = obtenerUiNativa(obj);
        if (!ui.tieneComponente) {
            return ResultadoComando::fallo("component_not_found",
                                           "El objeto " + std::to_string(id) + " no tiene Canvas ni InterfazGrafica nativa",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        nlohmann::json out = uiDeObjetoAJson(obj, ui);
        out["project"] = proyecto;
        return ResultadoComando::exito(std::move(out));
    }

    nlohmann::json interfaces = nlohmann::json::array();
    auto* objs = contexto.registro().getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            const VistaUiNativa ui = obtenerUiNativa(obj);
            if (ui.tieneComponente) {
                interfaces.push_back(uiDeObjetoAJson(obj, ui));
            }
        }
    }
    return ResultadoComando::exito({
        {"project", proyecto},
        {"count", interfaces.size()},
        {"interfaces", std::move(interfaces)},
    });
}

ResultadoComando escenaUiWidgetSet(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"widgetId", true, nlohmann::json::value_t::string},
                            {"type", false, nlohmann::json::value_t::string},
                            {"anchor", false, nlohmann::json::value_t::string},
                            {"position", false, nlohmann::json::value_t::array},
                            {"size", false, nlohmann::json::value_t::array},
                            {"color", false, nlohmann::json::value_t::array},
                            {"textColor", false, nlohmann::json::value_t::array},
                            {"text", false, nlohmann::json::value_t::string},
                            {"textSize", false, nlohmann::json::value_t::number_float},
                            {"textAlign", false, nlohmann::json::value_t::string},
                            {"wordWrap", false, nlohmann::json::value_t::boolean},
                            {"texture", false, nlohmann::json::value_t::string},
                            {"visible", false, nlohmann::json::value_t::boolean},
                            {"createIfMissing", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const std::string widgetId = argumentos["widgetId"].get<std::string>();
    if (widgetId.empty()) {
        return ResultadoComando::fallo("invalid_request", "widgetId no puede estar vacio",
                                       codigosSalida::kErrorUso);
    }

    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }

    // BUG-1 fix: en objetos con Canvas nativo (sin InterfazGrafica legada),
    // los widgets se construyen dinamicamente desde los GameObject hijos con
    // RectTransformUI + PanelUI/TextoUI/ImagenUI/BotonUI. Persistimos el cambio
    // directamente en el hijo real del Canvas en lugar de editar el snapshot efimero.
    if (!obj->getComponent<InterfazGrafica>() && obj->getComponent<Canvas>()) {
        auto buscarHijoCanvas = [&](auto&& self, GameObject* nodo) -> GameObject* {
            if (!nodo) return nullptr;
            for (Entity* e : nodo->getChildEntities()) {
                auto* h = dynamic_cast<GameObject*>(e);
                if (!h) continue;
                if (widgetId == h->inputName) return h;
                if (GameObject* rec = self(self, h)) return rec;
            }
            return nullptr;
        };
        GameObject* elem = buscarHijoCanvas(buscarHijoCanvas, obj);
        const bool existiaCanvas = (elem != nullptr);
        if (!existiaCanvas && !argumentos.value("createIfMissing", true)) {
            return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                           codigosSalida::kRecursoNoEncontrado);
        }

        TipoWidgetUI tipo = TipoWidgetUI::Etiqueta;
        if (argumentos.contains("type")) {
            if (!tipoWidgetDesdeTexto(argumentos["type"].get<std::string>(), tipo)) {
                return ResultadoComando::fallo("invalid_request",
                                               "type invalido (usa panel, label, image o button)",
                                               codigosSalida::kErrorUso);
            }
        } else if (existiaCanvas) {
            if (elem->getComponent<BotonUI>()) tipo = TipoWidgetUI::Boton;
            else if (elem->getComponent<ImagenUI>()) tipo = TipoWidgetUI::Imagen;
            else if (elem->getComponent<PanelUI>()) tipo = TipoWidgetUI::Panel;
            else tipo = TipoWidgetUI::Etiqueta;
        }

        AnclaUI ancla = AnclaUI::ArribaIzquierda;
        const bool tieneAncla = argumentos.contains("anchor");
        if (tieneAncla && !anclaDesdeTexto(argumentos["anchor"].get<std::string>(), ancla)) {
            return ResultadoComando::fallo("invalid_request",
                                           "anchor invalido (ej. top_left, center, bottom_right)",
                                           codigosSalida::kErrorUso);
        }
        Vec2UI posVal{0.0f, 0.0f}, tamVal{100.0f, 40.0f};
        const bool tienePos = argumentos.contains("position");
        if (tienePos && !leerVec2(argumentos["position"], posVal)) {
            return ResultadoComando::fallo("invalid_request", "position debe ser [x, y]",
                                           codigosSalida::kErrorUso);
        }
        const bool tieneSize = argumentos.contains("size");
        if (tieneSize && !leerVec2(argumentos["size"], tamVal)) {
            return ResultadoComando::fallo("invalid_request", "size debe ser [w, h]",
                                           codigosSalida::kErrorUso);
        }
        ColorUI colVal{1.0f, 1.0f, 1.0f, 1.0f}, colTxtVal{1.0f, 1.0f, 1.0f, 1.0f};
        const bool tieneCol = argumentos.contains("color");
        if (tieneCol && !leerColor4(argumentos["color"], colVal)) {
            return ResultadoComando::fallo("invalid_request", "color debe ser [r, g, b, a]",
                                           codigosSalida::kErrorUso);
        }
        const bool tieneTxtCol = argumentos.contains("textColor");
        if (tieneTxtCol && !leerColor4(argumentos["textColor"], colTxtVal)) {
            return ResultadoComando::fallo("invalid_request", "textColor debe ser [r, g, b, a]",
                                           codigosSalida::kErrorUso);
        }
        AlineacionTextoUI alignVal = AlineacionTextoUI::Izquierda;
        const bool tieneAlign = argumentos.contains("textAlign");
        if (tieneAlign && !alineacionDesdeTexto(argumentos["textAlign"].get<std::string>(), alignVal)) {
            return ResultadoComando::fallo("invalid_request",
                                           "textAlign invalido (usa left, center o right)",
                                           codigosSalida::kErrorUso);
        }

        if (!existiaCanvas) {
            auto nuevoPtr = std::make_unique<GameObject>(obj);
            std::strncpy(nuevoPtr->inputName, widgetId.c_str(), sizeof(nuevoPtr->inputName) - 1);
            nuevoPtr->inputName[sizeof(nuevoPtr->inputName) - 1] = '\0';
            elem = contexto.editor().createGameObject(std::move(nuevoPtr), obj);
            if (!elem) {
                return ResultadoComando::fallo("create_failed",
                                               "No se pudo crear el elemento hijo en Canvas",
                                               codigosSalida::kFalloGeneral);
            }
            elem->addComponent(new RectTransformUI());
            if (tipo == TipoWidgetUI::Panel) elem->addComponent(new PanelUI());
            else if (tipo == TipoWidgetUI::Imagen) elem->addComponent(new ImagenUI());
            else if (tipo == TipoWidgetUI::Boton) {
                elem->addComponent(new BotonUI());
                if (argumentos.contains("text")) elem->addComponent(new TextoUI());
            } else {
                elem->addComponent(new TextoUI());
            }
        }

        auto* rt = elem->getComponent<RectTransformUI>();
        if (!rt) {
            rt = new RectTransformUI();
            elem->addComponent(rt);
        }
        if (tieneAncla || !existiaCanvas) {
            float ax = 0.0f, ay = 0.0f;
            switch (ancla) {
                case AnclaUI::ArribaIzquierda: ax = 0.0f; ay = 0.0f; break;
                case AnclaUI::ArribaCentro:    ax = 0.5f; ay = 0.0f; break;
                case AnclaUI::ArribaDerecha:   ax = 1.0f; ay = 0.0f; break;
                case AnclaUI::MedioIzquierda:  ax = 0.0f; ay = 0.5f; break;
                case AnclaUI::Centro:          ax = 0.5f; ay = 0.5f; break;
                case AnclaUI::MedioDerecha:    ax = 1.0f; ay = 0.5f; break;
                case AnclaUI::AbajoIzquierda:  ax = 0.0f; ay = 1.0f; break;
                case AnclaUI::AbajoCentro:     ax = 0.5f; ay = 1.0f; break;
                case AnclaUI::AbajoDerecha:    ax = 1.0f; ay = 1.0f; break;
            }
            rt->datos().anclaMin[0] = rt->datos().anclaMax[0] = rt->datos().pivote[0] = ax;
            rt->datos().anclaMin[1] = rt->datos().anclaMax[1] = rt->datos().pivote[1] = ay;
        }
        if (tienePos) {
            rt->datos().posicion[0] = posVal.x;
            rt->datos().posicion[1] = posVal.y;
        }
        if (tieneSize) {
            rt->datos().tamano[0] = tamVal.x;
            rt->datos().tamano[1] = tamVal.y;
        }

        if (auto* panel = elem->getComponent<PanelUI>()) {
            if (tieneCol) {
                panel->datos().color[0] = colVal.r;
                panel->datos().color[1] = colVal.g;
                panel->datos().color[2] = colVal.b;
                panel->datos().color[3] = colVal.a;
            }
        }
        if (auto* btn = elem->getComponent<BotonUI>()) {
            if (tieneCol) {
                btn->datos().colorNormal[0] = colVal.r;
                btn->datos().colorNormal[1] = colVal.g;
                btn->datos().colorNormal[2] = colVal.b;
                btn->datos().colorNormal[3] = colVal.a;
            }
            if (argumentos.contains("text") && !elem->getComponent<TextoUI>()) {
                elem->addComponent(new TextoUI());
            }
        }
        if (auto* img = elem->getComponent<ImagenUI>()) {
            if (tieneCol) {
                img->datos().color[0] = colVal.r;
                img->datos().color[1] = colVal.g;
                img->datos().color[2] = colVal.b;
                img->datos().color[3] = colVal.a;
            }
            if (argumentos.contains("texture")) {
                const std::string raw = argumentos["texture"].get<std::string>();
                img->datos().rutaTextura = raw.empty() ? std::string() : EditorConfig::absolutizarRuta(raw);
            }
        }
        if (auto* txt = elem->getComponent<TextoUI>()) {
            if (argumentos.contains("text")) txt->datos().texto = argumentos["text"].get<std::string>();
            if (argumentos.contains("textSize")) {
                txt->datos().tamanoFuente = std::max(1.0f, argumentos["textSize"].get<float>());
            }
            if (tieneTxtCol) {
                txt->datos().color[0] = colTxtVal.r;
                txt->datos().color[1] = colTxtVal.g;
                txt->datos().color[2] = colTxtVal.b;
                txt->datos().color[3] = colTxtVal.a;
            } else if (tieneCol && !elem->getComponent<PanelUI>() && !elem->getComponent<BotonUI>()) {
                txt->datos().color[0] = colVal.r;
                txt->datos().color[1] = colVal.g;
                txt->datos().color[2] = colVal.b;
                txt->datos().color[3] = colVal.a;
            }
            if (tieneAlign) {
                txt->datos().alineacion = (alignVal == AlineacionTextoUI::Izquierda)
                                              ? 0u
                                              : (alignVal == AlineacionTextoUI::Derecha ? 2u : 1u);
            }
            if (argumentos.contains("wordWrap")) {
                txt->datos().ajustarLinea = argumentos["wordWrap"].get<bool>();
            }
        }
        if (argumentos.contains("visible")) {
            elem->setState(argumentos["visible"].get<bool>());
        }

        elem->setDirty(true);
        obj->setDirty(true);
        guardarEscena(contexto, proyecto);

        const VistaUiNativa vistaPost = obtenerUiNativa(obj, false);
        nlohmann::json widgetJson;
        if (vistaPost.lienzo) {
            const std::size_t idxPost = vistaPost.lienzo->indiceDe(widgetId);
            if (idxPost != LienzoUI::kNoEncontrado) {
                widgetJson = widgetAJson(vistaPost.lienzo->widgets()[idxPost], idxPost);
            }
        }
        if (widgetJson.is_null()) {
            widgetJson = {{"widgetId", widgetId}, {"visible", elem->getState()}};
        }
        return ResultadoComando::exito({
            {"project", proyecto},
            {"id", obj->getId()},
            {"canvasElementId", elem->getId()},
            {"created", !existiaCanvas},
            {"widget", std::move(widgetJson)},
        });
    }

    const VistaUiNativa ui = obtenerUiNativa(obj, true);
    if (!ui.lienzo) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene Canvas ni InterfazGrafica",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    std::size_t idx = ui.lienzo->indiceDe(widgetId);
    const bool existia = (idx != LienzoUI::kNoEncontrado);
    if (!existia && !argumentos.value("createIfMissing", true)) {
        return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    WidgetUI w = existia ? ui.lienzo->widgets()[idx] : WidgetUI{};
    w.id = widgetId;

    if (argumentos.contains("type")) {
        if (!tipoWidgetDesdeTexto(argumentos["type"].get<std::string>(), w.tipo)) {
            return ResultadoComando::fallo("invalid_request",
                                           "type invalido (usa panel, label, image o button)",
                                           codigosSalida::kErrorUso);
        }
    }
    if (argumentos.contains("anchor")) {
        if (!anclaDesdeTexto(argumentos["anchor"].get<std::string>(), w.ancla)) {
            return ResultadoComando::fallo("invalid_request",
                                           "anchor invalido (ej. top_left, center, bottom_right)",
                                           codigosSalida::kErrorUso);
        }
    }
    if (argumentos.contains("position") && !leerVec2(argumentos["position"], w.desplazamiento)) {
        return ResultadoComando::fallo("invalid_request", "position debe ser [x, y]", codigosSalida::kErrorUso);
    }
    if (argumentos.contains("size") && !leerVec2(argumentos["size"], w.tamano)) {
        return ResultadoComando::fallo("invalid_request", "size debe ser [w, h]", codigosSalida::kErrorUso);
    }
    if (argumentos.contains("color") && !leerColor4(argumentos["color"], w.color)) {
        return ResultadoComando::fallo("invalid_request", "color debe ser [r, g, b, a]", codigosSalida::kErrorUso);
    }
    if (argumentos.contains("textColor") && !leerColor4(argumentos["textColor"], w.colorTexto)) {
        return ResultadoComando::fallo("invalid_request", "textColor debe ser [r, g, b, a]", codigosSalida::kErrorUso);
    }
    if (argumentos.contains("text")) w.texto = argumentos["text"].get<std::string>();
    if (argumentos.contains("textSize")) w.tamanoTexto = std::max(1.0f, argumentos["textSize"].get<float>());
    if (argumentos.contains("textAlign")) {
        if (!alineacionDesdeTexto(argumentos["textAlign"].get<std::string>(), w.alineacionTexto)) {
            return ResultadoComando::fallo("invalid_request",
                                           "textAlign invalido (usa left, center o right)",
                                           codigosSalida::kErrorUso);
        }
    }
    if (argumentos.contains("wordWrap")) w.ajustarLinea = argumentos["wordWrap"].get<bool>();
    if (argumentos.contains("texture")) {
        const std::string raw = argumentos["texture"].get<std::string>();
        w.rutaTextura = raw.empty() ? std::string() : EditorConfig::absolutizarRuta(raw);
    }
    if (argumentos.contains("visible")) w.visible = argumentos["visible"].get<bool>();

    if (existia) {
        ui.lienzo->actualizar(idx, w);
    } else {
        idx = ui.lienzo->agregar(w);
    }

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"created", !existia},
        {"widget", widgetAJson(ui.lienzo->widgets()[idx], idx)},
    });
}

ResultadoComando escenaUiWidgetQuitar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"widgetId", true, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const std::string widgetId = argumentos["widgetId"].get<std::string>();

    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }

    if (!obj->getComponent<InterfazGrafica>() && obj->getComponent<Canvas>()) {
        auto buscarHijoCanvas = [&](auto&& self, GameObject* nodo) -> GameObject* {
            if (!nodo) return nullptr;
            for (Entity* e : nodo->getChildEntities()) {
                auto* h = dynamic_cast<GameObject*>(e);
                if (!h) continue;
                if (widgetId == h->inputName) return h;
                if (GameObject* rec = self(self, h)) return rec;
            }
            return nullptr;
        };
        GameObject* elem = buscarHijoCanvas(buscarHijoCanvas, obj);
        if (!elem) {
            return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        const int elemId = elem->getId();
        contexto.editor().deleteGameObject(elem);
        obj->setDirty(true);
        guardarEscena(contexto, proyecto);
        const VistaUiNativa vistaPost = obtenerUiNativa(obj, false);
        return ResultadoComando::exito({
            {"project", proyecto},
            {"id", obj->getId()},
            {"removed", widgetId},
            {"removedElementId", elemId},
            {"remaining", vistaPost.lienzo ? vistaPost.lienzo->widgets().size() : 0},
        });
    }

    const VistaUiNativa ui = obtenerUiNativa(obj);
    if (!ui.lienzo) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene Canvas ni InterfazGrafica",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    const std::size_t idx = ui.lienzo->indiceDe(widgetId);
    if (idx == LienzoUI::kNoEncontrado) {
        return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    ui.lienzo->quitar(idx);
    const std::size_t restantes = ui.lienzo->widgets().size();
    if (restantes == 0) {
        if (auto* ig = obj->getComponent<InterfazGrafica>()) {
            if (const CapaInterfaz* autoCapa = ig->buscarCapa(kCapaNativaAuto);
                autoCapa && autoCapa->tipo == TipoCapaInterfaz::Nativa &&
                autoCapa->lienzoNativo.widgets().empty()) {
                ig->quitarCapa(kCapaNativaAuto);
            }
        }
    }
    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"widgetId", widgetId},
        {"removed", true},
        {"remainingWidgets", restantes},
    });
}

namespace {

nlohmann::json capaInterfazAJson(const CapaInterfaz& c, std::size_t idx) {
    nlohmann::json j = {
        {"index", idx},
        {"layerId", c.id},
        {"layerType", nombreTipoCapaInterfaz(c.tipo)},
        {"active", c.activa},
        {"z", c.zLocal},
    };
    if (c.tipo == TipoCapaInterfaz::Nativa) {
        nlohmann::json ws = nlohmann::json::array();
        const auto& lista = c.lienzoNativo.widgets();
        for (std::size_t i = 0; i < lista.size(); ++i) ws.push_back(widgetAJson(lista[i], i));
        j["widgetCount"] = ws.size();
        j["widgets"] = std::move(ws);
    } else if (c.tipo == TipoCapaInterfaz::Web) {
        j["html"] = c.web.rutaHtml.empty() ? std::string() : EditorConfig::relativizarRuta(c.web.rutaHtml);
        j["autoSize"] = c.web.tamanoAuto;
        j["size"] = {c.web.tamano.x, c.web.tamano.y};
    } else if (c.tipo == TipoCapaInterfaz::Kotlin) {
        j["script"] = c.kotlin.rutaScriptKt.empty() ? std::string() : EditorConfig::relativizarRuta(c.kotlin.rutaScriptKt);
        j["className"] = c.kotlin.nombreClase;
    }
    return j;
}

nlohmann::json capasDeInterfazGraficaAJson(const InterfazGrafica& ig) {
    nlohmann::json arr = nlohmann::json::array();
    for (std::size_t i = 0; i < ig.capas().size(); ++i) {
        arr.push_back(capaInterfazAJson(ig.capas()[i], i));
    }
    return arr;
}

}  // namespace

ResultadoComando escenaUiCapaAgregar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"layerId", true, nlohmann::json::value_t::string},
                            {"layerType", true, nlohmann::json::value_t::string},
                            {"z", false, nlohmann::json::value_t::number_float},
                            {"html", false, nlohmann::json::value_t::string},
                            {"script", false, nlohmann::json::value_t::string},
                            {"className", false, nlohmann::json::value_t::string},
                            {"active", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    TipoCapaInterfaz tipo = TipoCapaInterfaz::Nativa;
    if (!tipoCapaInterfazDesdeNombre(argumentos["layerType"].get<std::string>(), tipo)) {
        return ResultadoComando::fallo("invalid_request",
                                       "layerType invalido (usa nativa | web | kotlin)",
                                       codigosSalida::kErrorUso);
    }

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const std::string layerId = argumentos["layerId"].get<std::string>();
    const float z = argumentos.value("z", 0.0f);

    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }
    InterfazGrafica* ig = obj->getComponent<InterfazGrafica>();
    if (!ig) {
        auto nuevo = std::make_unique<InterfazGrafica>();
        ig = nuevo.get();
        obj->addComponent(std::move(nuevo));
    }
    if (ig->buscarCapa(layerId) != nullptr) {
        return ResultadoComando::fallo("already_exists",
                                       "Ya existe una capa con layerId '" + layerId + "'",
                                       codigosSalida::kErrorUso);
    }
    if (const CapaInterfaz* autoCapa = ig->buscarCapa(kCapaNativaAuto);
        autoCapa && autoCapa->tipo == TipoCapaInterfaz::Nativa &&
        autoCapa->lienzoNativo.widgets().empty()) {
        ig->quitarCapa(kCapaNativaAuto);
    }

    CapaInterfaz* capa = nullptr;
    if (tipo == TipoCapaInterfaz::Nativa) {
        capa = &ig->agregarCapaNativa(layerId, z);
    } else if (tipo == TipoCapaInterfaz::Web) {
        const std::string html = argumentos.value("html", std::string());
        capa = &ig->agregarCapaWeb(layerId, html.empty() ? html : EditorConfig::absolutizarRuta(html), z);
    } else {
        const std::string script = argumentos.value("script", std::string());
        const std::string cls = argumentos.value("className", std::string());
        capa = &ig->agregarCapaKotlin(layerId, script.empty() ? script : EditorConfig::absolutizarRuta(script), cls, z);
    }
    if (argumentos.contains("active") && argumentos["active"].is_boolean()) {
        capa->activa = argumentos["active"].get<bool>();
    }

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"layerId", layerId},
        {"layerType", nombreTipoCapaInterfaz(tipo)},
        {"layerCount", ig->capas().size()},
        {"layers", capasDeInterfazGraficaAJson(*ig)},
    });
}

ResultadoComando escenaUiCapaEditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"layerId", true, nlohmann::json::value_t::string},
                            {"active", false, nlohmann::json::value_t::boolean},
                            {"z", false, nlohmann::json::value_t::number_float},
                            {"html", false, nlohmann::json::value_t::string},
                            {"script", false, nlohmann::json::value_t::string},
                            {"className", false, nlohmann::json::value_t::string},
                            {"state", false, nlohmann::json::value_t::object}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const std::string layerId = argumentos["layerId"].get<std::string>();

    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }
    InterfazGrafica* ig = obj->getComponent<InterfazGrafica>();
    if (!ig) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto no tiene componente InterfazGrafica",
                                       codigosSalida::kRecursoNoEncontrado);
    }
    CapaInterfaz* capa = ig->buscarCapa(layerId);
    if (!capa) {
        return ResultadoComando::fallo("not_found", "No existe la capa '" + layerId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    if (argumentos.contains("active") && argumentos["active"].is_boolean())
        capa->activa = argumentos["active"].get<bool>();
    if (argumentos.contains("z") && argumentos["z"].is_number())
        capa->zLocal = argumentos["z"].get<float>();
    if (capa->tipo == TipoCapaInterfaz::Web && argumentos.contains("html") && argumentos["html"].is_string()) {
        const std::string h = argumentos["html"].get<std::string>();
        capa->web.rutaHtml = h.empty() ? h : EditorConfig::absolutizarRuta(h);
    }
    if (capa->tipo == TipoCapaInterfaz::Kotlin) {
        if (argumentos.contains("script") && argumentos["script"].is_string()) {
            const std::string s = argumentos["script"].get<std::string>();
            capa->kotlin.rutaScriptKt = s.empty() ? s : EditorConfig::absolutizarRuta(s);
        }
        if (argumentos.contains("className") && argumentos["className"].is_string()) {
            capa->kotlin.nombreClase = argumentos["className"].get<std::string>();
        }
    }
    if (argumentos.contains("state") && argumentos["state"].is_object()) {
        ig->estado().deserializarJson(argumentos["state"].dump());
    }

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"layerId", layerId},
        {"layers", capasDeInterfazGraficaAJson(*ig)},
    });
}

ResultadoComando escenaUiCapaQuitar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"layerId", true, nlohmann::json::value_t::string},
                            {"active", false, nlohmann::json::value_t::boolean},
                            {"z", false, nlohmann::json::value_t::number_float},
                            {"html", false, nlohmann::json::value_t::string},
                            {"script", false, nlohmann::json::value_t::string},
                            {"className", false, nlohmann::json::value_t::string},
                            {"state", false, nlohmann::json::value_t::object}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const std::string layerId = argumentos["layerId"].get<std::string>();

    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }
    InterfazGrafica* ig = obj->getComponent<InterfazGrafica>();
    if (!ig || !ig->quitarCapa(layerId)) {
        return ResultadoComando::fallo("not_found", "No existe la capa '" + layerId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"layerId", layerId},
        {"removed", true},
        {"remainingLayers", ig->capas().size()},
    });
}

ResultadoComando escenaUiGrupoSet(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"prefix", false, nlohmann::json::value_t::string},
                            {"widgetIds", false, nlohmann::json::value_t::array},
                            {"visible", false, nlohmann::json::value_t::boolean},
                            {"deltaPosition", false, nlohmann::json::value_t::array},
                            {"color", false, nlohmann::json::value_t::array},
                            {"textColor", false, nlohmann::json::value_t::array}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const std::string prefijo = argumentos.value("prefix", std::string());
    std::unordered_set<std::string> conjuntoIds;
    if (argumentos.contains("widgetIds")) {
        for (const auto& item : argumentos["widgetIds"]) {
            if (!item.is_string() || item.get<std::string>().empty()) {
                return ResultadoComando::fallo("invalid_request",
                                               "widgetIds debe ser un array de textos no vacios",
                                               codigosSalida::kErrorUso);
            }
            conjuntoIds.insert(item.get<std::string>());
        }
    }
    if (prefijo.empty() && conjuntoIds.empty()) {
        return ResultadoComando::fallo("invalid_request",
                                       "Indica prefix y/o widgetIds para seleccionar widgets",
                                       codigosSalida::kErrorUso);
    }

    const bool tieneVisible = argumentos.contains("visible");
    const bool tieneDelta = argumentos.contains("deltaPosition");
    const bool tieneColor = argumentos.contains("color");
    const bool tieneTextColor = argumentos.contains("textColor");
    if (!tieneVisible && !tieneDelta && !tieneColor && !tieneTextColor) {
        return ResultadoComando::fallo(
            "invalid_request",
            "Indica al menos una propiedad a modificar (visible, deltaPosition, color o textColor)",
            codigosSalida::kErrorUso);
    }

    Vec2UI deltaPos{};
    if (tieneDelta && !leerVec2(argumentos["deltaPosition"], deltaPos)) {
        return ResultadoComando::fallo("invalid_request", "deltaPosition debe ser [dx, dy]",
                                       codigosSalida::kErrorUso);
    }
    ColorUI nuevoColor{};
    if (tieneColor && !leerColor4(argumentos["color"], nuevoColor)) {
        return ResultadoComando::fallo("invalid_request", "color debe ser [r, g, b, a]",
                                       codigosSalida::kErrorUso);
    }
    ColorUI nuevoColorTexto{};
    if (tieneTextColor && !leerColor4(argumentos["textColor"], nuevoColorTexto)) {
        return ResultadoComando::fallo("invalid_request", "textColor debe ser [r, g, b, a]",
                                       codigosSalida::kErrorUso);
    }
    const bool nuevaVisible = tieneVisible ? argumentos["visible"].get<bool>() : true;

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                       codigosSalida::kRecursoNoEncontrado);
    }
    // Con un Canvas (sin InterfazGrafica) el lienzo se arma desde los objetos
    // hijos en cada llamada: los cambios van a esos objetos, que son los que se
    // guardan. widgetIds es el nombre de cada elemento (como en scene.ui.list).
    if (!obj->getComponent<InterfazGrafica>() && obj->getComponent<Canvas>()) {
        CambiosGrupoCanvas cambios;
        cambios.conVisible = tieneVisible;
        cambios.visible = nuevaVisible;
        cambios.conDelta = tieneDelta;
        cambios.delta[0] = deltaPos.x;
        cambios.delta[1] = deltaPos.y;
        cambios.conColor = tieneColor;
        const float color[4] = {nuevoColor.r, nuevoColor.g, nuevoColor.b, nuevoColor.a};
        std::copy(color, color + 4, cambios.color);
        cambios.conColorTexto = tieneTextColor;
        const float colorTexto[4] = {nuevoColorTexto.r, nuevoColorTexto.g, nuevoColorTexto.b,
                                     nuevoColorTexto.a};
        std::copy(colorTexto, colorTexto + 4, cambios.colorTexto);

        nlohmann::json elementos = aplicarGrupoCanvas(*obj, prefijo, conjuntoIds, cambios);
        nlohmann::json nombres = nlohmann::json::array();
        for (const auto& e : elementos) nombres.push_back(e["name"]);
        if (!elementos.empty()) guardarEscena(contexto, proyecto);
        return ResultadoComando::exito({
            {"project", proyecto},
            {"id", obj->getId()},
            {"count", elementos.size()},
            {"modified", std::move(nombres)},
            {"elements", std::move(elementos)},
        });
    }

    const VistaUiNativa ui = obtenerUiNativa(obj);
    if (!ui.lienzo) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene Canvas ni InterfazGrafica",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    nlohmann::json modificados = nlohmann::json::array();
    const std::size_t total = ui.lienzo->widgets().size();
    for (std::size_t i = 0; i < total; ++i) {
        WidgetUI w = ui.lienzo->widgets()[i];
        const bool coincidePrefijo = !prefijo.empty() && w.id.rfind(prefijo, 0) == 0;
        const bool coincideLista = !conjuntoIds.empty() && conjuntoIds.count(w.id) > 0;
        if (!coincidePrefijo && !coincideLista) continue;

        if (tieneVisible) w.visible = nuevaVisible;
        if (tieneDelta) {
            w.desplazamiento.x += deltaPos.x;
            w.desplazamiento.y += deltaPos.y;
        }
        if (tieneColor) w.color = nuevoColor;
        if (tieneTextColor) w.colorTexto = nuevoColorTexto;
        ui.lienzo->actualizar(i, w);
        modificados.push_back(w.id);
    }

    if (!modificados.empty()) {
        obj->setDirty(true);
        guardarEscena(contexto, proyecto);
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"count", modificados.size()},
        {"modified", std::move(modificados)},
    });
}

ResultadoComando escenaUiLayout(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", false, nlohmann::json::value_t::number_unsigned},
                            {"name", false, nlohmann::json::value_t::string},
                            {"width", false, nlohmann::json::value_t::number_unsigned},
                            {"height", false, nlohmann::json::value_t::number_unsigned},
                            {"onlyVisible", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const unsigned ancho = (std::max)(1u, argumentos.value("width", 1920u));
    const unsigned alto = (std::max)(1u, argumentos.value("height", 1080u));
    const bool soloVisibles = argumentos.value("onlyVisible", true);
    const float fW = static_cast<float>(ancho);
    const float fH = static_cast<float>(alto);

    ContextoEscena contexto(proyecto);
    std::vector<std::pair<GameObject*, LienzoUI*>> objetivos;
    if (argumentos.contains("id")) {
        const int id = static_cast<int>(argumentos["id"].get<unsigned>());
        GameObject* obj = findObjectById(&contexto.registro(), id);
        if (!obj) {
            return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                           codigosSalida::kRecursoNoEncontrado);
        }
        const VistaUiNativa ui = obtenerUiNativa(obj, false, fW, fH);
        if (!ui.lienzo) {
            return ResultadoComando::fallo("component_not_found",
                                           "El objeto " + std::to_string(id) + " no tiene Canvas ni InterfazGrafica",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        objetivos.push_back({obj, ui.lienzo});
    } else if (argumentos.contains("name")) {
        const std::string nombreBuscado = argumentos["name"].get<std::string>();
        auto* objs = contexto.registro().getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* obj = p->getElement();
                if (!obj) continue;
                if (std::string(obj->inputName) != nombreBuscado) continue;
                const VistaUiNativa ui = obtenerUiNativa(obj, false, fW, fH);
                if (ui.lienzo) {
                    objetivos.push_back({obj, ui.lienzo});
                }
            }
        }
        if (objetivos.empty()) {
            return ResultadoComando::fallo(
                "not_found",
                "No se encontro ningun objeto con interfaz nativa llamado '" + nombreBuscado + "'",
                codigosSalida::kRecursoNoEncontrado);
        }
    } else {
        auto* objs = contexto.registro().getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* obj = p->getElement();
                if (!obj || !obj->estaActivoEnJerarquia()) continue;
                const VistaUiNativa ui = obtenerUiNativa(obj, false, fW, fH);
                if (ui.lienzo && ui.activo) objetivos.push_back({obj, ui.lienzo});
            }
        }
    }

    nlohmann::json widgetsJson = nlohmann::json::array();
    nlohmann::json warnings = nlohmann::json::array();

    struct BotonLayout {
        int objectId = 0;
        std::string widgetId;
        RectUI rect;
        int elementId = 0;
    };
    std::vector<BotonLayout> botones;

    for (const auto& [obj, lienzo] : objetivos) {
        // En un Canvas cada widget sale de un objeto hijo: su id va como elementId.
        std::unordered_map<std::string, int> idsElementos;
        if (!obj->getComponent<InterfazGrafica>() && obj->getComponent<Canvas>())
            idsElementos = idsElementosCanvas(*obj);
        const auto& lista = lienzo->widgets();
        const auto& rects = lienzo->layout(fW, fH);
        const std::size_t n = std::min(lista.size(), rects.size());
        for (std::size_t i = 0; i < n; ++i) {
            const WidgetUI& w = lista[i];
            if (soloVisibles && !w.visible) continue;
            const RectUI& r = rects[i];
            const float right = r.x + r.ancho;
            const float bottom = r.y + r.alto;
            const auto itElemento = idsElementos.find(w.id);
            const int elementId = itElemento != idsElementos.end() ? itElemento->second : 0;

            widgetsJson.push_back({
                {"objectId", obj->getId()},
                {"objectName", std::string(obj->inputName)},
                {"widgetId", w.id},
                {"type", tipoWidgetATexto(w.tipo)},
                {"anchor", anclaATexto(w.ancla)},
                {"visible", w.visible},
                {"x", r.x},
                {"y", r.y},
                {"width", r.ancho},
                {"height", r.alto},
                {"right", right},
                {"bottom", bottom},
            });
            if (elementId > 0) widgetsJson.back()["elementId"] = elementId;

            if (r.x < -0.5f || r.y < -0.5f || right > fW + 0.5f || bottom > fH + 0.5f) {
                warnings.push_back({
                    {"type", "out_of_bounds"},
                    {"objectId", obj->getId()},
                    {"widgetId", w.id},
                    {"rect", {r.x, r.y, r.ancho, r.alto}},
                });
                if (elementId > 0) warnings.back()["elementId"] = elementId;
            }

            if (w.visible && w.tipo == TipoWidgetUI::Boton) {
                botones.push_back({obj->getId(), w.id, r, elementId});
            }
        }
    }

    for (std::size_t i = 0; i < botones.size(); ++i) {
        for (std::size_t j = i + 1; j < botones.size(); ++j) {
            const RectUI& a = botones[i].rect;
            const RectUI& b = botones[j].rect;
            const float ox = std::min(a.x + a.ancho, b.x + b.ancho) - std::max(a.x, b.x);
            const float oy = std::min(a.y + a.alto, b.y + b.alto) - std::max(a.y, b.y);
            if (ox > 0.5f && oy > 0.5f) {
                warnings.push_back({
                    {"type", "button_overlap"},
                    {"objectIdA", botones[i].objectId},
                    {"a", botones[i].widgetId},
                    {"objectIdB", botones[j].objectId},
                    {"b", botones[j].widgetId},
                    {"overlapWidth", ox},
                    {"overlapHeight", oy},
                });
                if (botones[i].elementId > 0) warnings.back()["elementIdA"] = botones[i].elementId;
                if (botones[j].elementId > 0) warnings.back()["elementIdB"] = botones[j].elementId;
            }
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"width", ancho},
        {"height", alto},
        {"onlyVisible", soloVisibles},
        {"count", widgetsJson.size()},
        {"widgets", std::move(widgetsJson)},
        {"warningCount", warnings.size()},
        {"warnings", std::move(warnings)},
    });
}

namespace {

bool esAncestroDe(const GameObject* posibleAncestro, const GameObject* nodo) {
    if (!posibleAncestro || !nodo) return false;
    const Entity* cur = nodo->getParentEntity();
    while (cur != nullptr) {
        if (cur == static_cast<const Entity*>(posibleAncestro)) return true;
        cur = cur->getParentEntity();
    }
    return false;
}

bool existeTexturaUiEnDisco(const std::string& proyecto, const std::string& ruta) {
    if (ruta.empty()) return true;
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p(ruta);
    if (p.is_absolute()) return fs::exists(p, ec) && !ec;
    const fs::path enSrc = fs::path(ProjectPaths::directorioSrc(proyecto)) / p;
    if (fs::exists(enSrc, ec) && !ec) return true;
    const fs::path enProyecto = fs::path(ProjectPaths::directorioProyecto(proyecto)) / p;
    return fs::exists(enProyecto, ec) && !ec;
}

}  // namespace

ResultadoComando escenaUiAuditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"resolutions", false, nlohmann::json::value_t::array},
                            {"onlyVisible", false, nlohmann::json::value_t::boolean},
                            {"canvasId", false, nlohmann::json::value_t::number_integer},
                            {"canvasName", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::vector<std::pair<int, int>> resoluciones;
    if (argumentos.contains("resolutions")) {
        for (const auto& par : argumentos["resolutions"]) {
            if (!par.is_array() || par.size() != 2 ||
                !par[0].is_number_integer() || !par[1].is_number_integer()) {
                const std::string msg = "resolutions debe ser una lista de pares [ancho, alto]";
                registrarErrorUso("invalid_request", msg);
                return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
            }
            const int rw = par[0].get<int>();
            const int rh = par[1].get<int>();
            if (rw <= 0 || rh <= 0) {
                const std::string msg = "Cada resolucion debe tener ancho y alto mayores que 0";
                registrarErrorUso("invalid_request", msg);
                return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
            }
            resoluciones.emplace_back(rw, rh);
        }
    }
    if (resoluciones.empty()) {
        resoluciones = {{1920, 1080}, {1280, 720}};
    }

    const bool soloVisibles = argumentos.value("onlyVisible", true);
    const bool filtrarId = argumentos.contains("canvasId");
    const int canvasIdPedido = filtrarId ? argumentos["canvasId"].get<int>() : -1;
    const bool filtrarNombre = argumentos.contains("canvasName") &&
                               !argumentos["canvasName"].get<std::string>().empty();
    const std::string canvasNombrePedido =
        filtrarNombre ? argumentos["canvasName"].get<std::string>() : std::string();

    ContextoEscena contexto(proyecto);
    std::vector<GameObject*> canvases;
    if (filtrarId) {
        GameObject* obj = findObjectById(&contexto.registro(), canvasIdPedido);
        if (!obj || !obj->getComponent<Canvas>()) {
            return ResultadoComando::fallo(
                "not_found", "No existe un Canvas con id " + std::to_string(canvasIdPedido),
                codigosSalida::kRecursoNoEncontrado);
        }
        canvases.push_back(obj);
    } else if (filtrarNombre) {
        auto* objs = contexto.registro().getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr;
                 p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* obj = p->getElement();
                if (obj && obj->getComponent<Canvas>() && canvasNombrePedido == obj->inputName) {
                    canvases.push_back(obj);
                }
            }
        }
        if (canvases.empty()) {
            return ResultadoComando::fallo(
                "not_found", "No existe un Canvas llamado '" + canvasNombrePedido + "'",
                codigosSalida::kRecursoNoEncontrado);
        }
    } else if (soloVisibles) {
        canvases = RecolectorCanvas::recolectar(contexto.registro().getGameObjects());
    } else {
        auto* objs = contexto.registro().getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr;
                 p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* obj = p->getElement();
                if (obj && obj->getComponent<Canvas>()) canvases.push_back(obj);
            }
        }
    }

    nlohmann::json issues = nlohmann::json::array();
    nlohmann::json resumenResoluciones = nlohmann::json::array();
    std::unordered_set<int> texturasReportadas;
    int errores = 0;
    int avisos = 0;

    auto registrarIssue = [&](nlohmann::json item) {
        const std::string sev = item.value("severity", std::string("warning"));
        if (sev == "error") ++errores;
        else ++avisos;
        issues.push_back(std::move(item));
    };

    for (const auto& [rw, rh] : resoluciones) {
        const float fW = static_cast<float>(rw);
        const float fH = static_cast<float>(rh);

        struct ElemInteractivo {
            int canvasId = 0;
            GameObject* objeto = nullptr;
            std::string tipo;
            RectUI rect;
        };
        std::vector<ElemInteractivo> elementosColision;
        int elementosEvaluados = 0;
        int alertasResolucion = 0;

        for (GameObject* canvasObj : canvases) {
            if (!canvasObj) continue;
            if (soloVisibles && !canvasObj->estaActivoEnJerarquia()) continue;
            const std::vector<RecolectorCanvas::ElementoCanvas> elems =
                RecolectorCanvas::resolver(*canvasObj, fW, fH);
            for (const auto& el : elems) {
                GameObject* obj = el.objeto;
                if (!obj) continue;
                const bool esBoton = obj->getComponent<BotonUI>() != nullptr;
                const bool esTexto = obj->getComponent<TextoUI>() != nullptr;
                const auto* img = obj->getComponent<ImagenUI>();
                const bool esImagen = img != nullptr;
                const bool esPanel = obj->getComponent<PanelUI>() != nullptr;
                if (!esBoton && !esTexto && !esImagen && !esPanel) continue;

                ++elementosEvaluados;
                const RectUI& r = el.rect;
                const float right = r.x + r.ancho;
                const float bottom = r.y + r.alto;

                if (r.x < -0.5f || r.y < -0.5f || right > fW + 0.5f || bottom > fH + 0.5f) {
                    ++alertasResolucion;
                    registrarIssue({
                        {"type", "out_of_bounds"},
                        {"severity", "warning"},
                        {"resolution", {rw, rh}},
                        {"canvasId", canvasObj->getId()},
                        {"canvasName", std::string(canvasObj->inputName)},
                        {"objectId", obj->getId()},
                        {"objectName", std::string(obj->inputName)},
                        {"rect", {r.x, r.y, r.ancho, r.alto}},
                    });
                }

                if (esImagen && !img->datos().rutaTextura.empty() &&
                    texturasReportadas.count(obj->getId()) == 0) {
                    if (!existeTexturaUiEnDisco(proyecto, img->datos().rutaTextura)) {
                        texturasReportadas.insert(obj->getId());
                        ++alertasResolucion;
                        registrarIssue({
                            {"type", "missing_texture"},
                            {"severity", "error"},
                            {"canvasId", canvasObj->getId()},
                            {"canvasName", std::string(canvasObj->inputName)},
                            {"objectId", obj->getId()},
                            {"objectName", std::string(obj->inputName)},
                            {"texture", EditorConfig::relativizarRuta(img->datos().rutaTextura)},
                        });
                    }
                }

                if ((esBoton || esTexto) && r.ancho > 0.5f && r.alto > 0.5f) {
                    elementosColision.push_back({
                        canvasObj->getId(),
                        obj,
                        esBoton ? "button" : "text",
                        r,
                    });
                }
            }
        }

        for (std::size_t i = 0; i < elementosColision.size(); ++i) {
            for (std::size_t j = i + 1; j < elementosColision.size(); ++j) {
                const auto& a = elementosColision[i];
                const auto& b = elementosColision[j];
                if (a.objeto == b.objeto) continue;
                if (esAncestroDe(a.objeto, b.objeto) || esAncestroDe(b.objeto, a.objeto)) continue;
                const float ox =
                    (std::min)(a.rect.x + a.rect.ancho, b.rect.x + b.rect.ancho) -
                    (std::max)(a.rect.x, b.rect.x);
                const float oy =
                    (std::min)(a.rect.y + a.rect.alto, b.rect.y + b.rect.alto) -
                    (std::max)(a.rect.y, b.rect.y);
                if (ox > 0.5f && oy > 0.5f) {
                    ++alertasResolucion;
                    registrarIssue({
                        {"type", "overlap"},
                        {"severity", "warning"},
                        {"resolution", {rw, rh}},
                        {"canvasIdA", a.canvasId},
                        {"objectIdA", a.objeto->getId()},
                        {"nameA", std::string(a.objeto->inputName)},
                        {"kindA", a.tipo},
                        {"canvasIdB", b.canvasId},
                        {"objectIdB", b.objeto->getId()},
                        {"nameB", std::string(b.objeto->inputName)},
                        {"kindB", b.tipo},
                        {"overlapWidth", ox},
                        {"overlapHeight", oy},
                    });
                }
            }
        }

        resumenResoluciones.push_back({
            {"width", rw},
            {"height", rh},
            {"elementsChecked", elementosEvaluados},
            {"issueCount", alertasResolucion},
        });
    }

    nlohmann::json resJson = nlohmann::json::array();
    for (const auto& [rw, rh] : resoluciones) {
        resJson.push_back({rw, rh});
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"valid", issues.empty()},
        {"canvasCount", canvases.size()},
        {"onlyVisible", soloVisibles},
        {"resolutions", std::move(resJson)},
        {"errorCount", errores},
        {"warningCount", avisos},
        {"issueCount", issues.size()},
        {"byResolution", std::move(resumenResoluciones)},
        {"issues", std::move(issues)},
    });
}

}  // namespace funshi
