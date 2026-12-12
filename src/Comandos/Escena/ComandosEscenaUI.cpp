/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Capas de la interfaz grafica unificada (InterfazGrafica: Nativa/Web/Kotlin).
#include "Comandos/Escena/ComandosEscena.h"

#include <Assets/AssetPath.h>
#include <Configuracion/EditorConfig.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/GameObject.h>
#include <UI/TiposUI.h>
#include <UI/WidgetUI.h>

#include <string>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace {

const char* tipoWidgetATexto(TipoWidgetUI t) {
    switch (t) {
        case TipoWidgetUI::Panel: return "panel";
        case TipoWidgetUI::Etiqueta: return "label";
        case TipoWidgetUI::Imagen: return "image";
        case TipoWidgetUI::Boton: return "button";
    }
    return "label";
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

const char* alineacionATexto(AlineacionTextoUI a) {
    switch (a) {
        case AlineacionTextoUI::Izquierda: return "left";
        case AlineacionTextoUI::Centro: return "center";
        case AlineacionTextoUI::Derecha: return "right";
    }
    return "left";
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
