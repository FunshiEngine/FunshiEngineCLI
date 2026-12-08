/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Inspeccion y edicion del HUD nativo (UIComponent / LienzoUI / WidgetUI).
#include "Comandos/Escena/ComandosEscena.h"

#include <Assets/AssetPath.h>
#include <Configuracion/EditorConfig.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/Componentes/Interfaz/UIComponent.h>
#include <Objetos/GameObject.h>
#include <UI/TiposUI.h>
#include <UI/WidgetUI.h>

#include <algorithm>
#include <cctype>
#include <string>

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

nlohmann::json uiDeObjetoAJson(GameObject* obj, const UIComponent* ui) {
    nlohmann::json widgets = nlohmann::json::array();
    const auto& lista = ui->lienzo().widgets();
    for (std::size_t i = 0; i < lista.size(); ++i) {
        widgets.push_back(widgetAJson(lista[i], i));
    }
    return {
        {"id", obj->getId()},
        {"name", std::string(obj->inputName)},
        {"active", ui->estaActivo()},
        {"z", ui->getZ()},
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
        UIComponent* ui = obj->getComponent<UIComponent>();
        if (!ui) {
            return ResultadoComando::fallo("component_not_found",
                                           "El objeto " + std::to_string(id) + " no tiene UIComponent",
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
            if (auto* ui = obj->getComponent<UIComponent>()) {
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
    UIComponent* ui = obj->getComponent<UIComponent>();
    if (!ui) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene UIComponent",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    std::size_t idx = ui->lienzo().indiceDe(widgetId);
    const bool existia = (idx != LienzoUI::kNoEncontrado);
    if (!existia && !argumentos.value("createIfMissing", true)) {
        return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    WidgetUI w = existia ? ui->lienzo().widgets()[idx] : WidgetUI{};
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
        ui->lienzo().actualizar(idx, w);
    } else {
        idx = ui->lienzo().agregar(w);
    }

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"created", !existia},
        {"widget", widgetAJson(ui->lienzo().widgets()[idx], idx)},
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
    UIComponent* ui = obj->getComponent<UIComponent>();
    if (!ui) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene UIComponent",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    const std::size_t idx = ui->lienzo().indiceDe(widgetId);
    if (idx == LienzoUI::kNoEncontrado) {
        return ResultadoComando::fallo("not_found", "No existe el widget '" + widgetId + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    ui->lienzo().quitar(idx);
    obj->setDirty(true);
    guardarEscena(contexto, proyecto);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"widgetId", widgetId},
        {"removed", true},
        {"remainingWidgets", ui->lienzo().widgets().size()},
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

}  // namespace funshi
