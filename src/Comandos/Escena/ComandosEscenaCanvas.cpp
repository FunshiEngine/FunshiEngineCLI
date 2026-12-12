/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Interfaz nativa del juego: el Canvas y sus elementos.
//
// Un Canvas es un objeto con el componente Canvas; sus elementos son objetos
// hijos (a cualquier profundidad) con RectTransformUI y un componente visual
// (PanelUI, ImagenUI, TextoUI o BotonUI). Los campos de cada componente se
// leen y escriben con las claves JSON de FunshiEngineSceneSerialization, las
// mismas que usa el MCP.
#include "Comandos/Escena/ComandosEscena.h"

#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/GameObject.h>
#include <Scenes/Juego/RecolectorCanvas.h>
#include <UI/TiposUI.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"
#include "funshi/escena/Json.h"

namespace funshi {

namespace {

namespace esc = funshi::escena;

// Seccion de la peticion y de la respuesta para cada componente del Canvas.
constexpr const char* kSeccionCanvas = "canvas";
constexpr const char* kSeccionRect = "rect";
constexpr const char* kSeccionPanel = "panel";
constexpr const char* kSeccionImagen = "image";
constexpr const char* kSeccionTexto = "text";
constexpr const char* kSeccionBoton = "button";

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

ResultadoComando noEncontrado(int id) {
    return ResultadoComando::fallo("not_found", "Objeto no encontrado: " + std::to_string(id),
                                   codigosSalida::kRecursoNoEncontrado);
}

template <class C>
nlohmann::json datosAJson(const C& componente) {
    auto datos = componente.datos();
    rutasParaGuardar(datos);
    const esc::DatosComponente variante = datos;
    nlohmann::json j = esc::componenteAJson(esc::Componente{esc::nombreTipoDe(variante), variante});
    j.erase("type");
    return j;
}

// Aplica `cambios` (claves de la biblioteca) a los datos del componente. Si
// alguna clave o valor no sirve, no cambia nada y deja el motivo en `error`.
template <class C>
bool aplicarCambios(C& componente, const nlohmann::json& cambios, std::string& error) {
    if (!cambios.is_object()) {
        error = "debe ser un objeto con los campos a cambiar";
        return false;
    }
    auto datos = componente.datos();
    rutasParaGuardar(datos);
    esc::DatosComponente variante = datos;
    const esc::Estado estado = esc::aplicarJson(cambios, variante);
    if (!estado) {
        error = estado.error();
        return false;
    }
    datos = std::get<std::decay_t<decltype(datos)>>(variante);
    rutasAlCargar(datos);
    componente.fijarDatos(datos);
    return true;
}

const char* tipoDeElemento(GameObject& o) {
    if (o.getComponent<Canvas>()) return "canvas";
    if (o.getComponent<BotonUI>()) return "button";
    if (o.getComponent<PanelUI>()) return "panel";
    if (o.getComponent<ImagenUI>()) return "image";
    if (o.getComponent<TextoUI>()) return "text";
    return "element";
}

int idDelPadre(GameObject& o) {
    auto* padre = dynamic_cast<GameObject*>(o.getParentEntity());
    return padre ? padre->getId() : 0;
}

nlohmann::json elementoAJson(GameObject& o) {
    nlohmann::json j = {
        {"id", o.getId()},
        {"name", std::string(o.inputName)},
        {"type", tipoDeElemento(o)},
        {"parentId", idDelPadre(o)},
        {"active", o.getState()},
    };
    if (const auto* c = o.getComponent<Canvas>()) j[kSeccionCanvas] = datosAJson(*c);
    if (const auto* c = o.getComponent<RectTransformUI>()) j[kSeccionRect] = datosAJson(*c);
    if (const auto* c = o.getComponent<PanelUI>()) j[kSeccionPanel] = datosAJson(*c);
    if (const auto* c = o.getComponent<ImagenUI>()) j[kSeccionImagen] = datosAJson(*c);
    if (const auto* c = o.getComponent<TextoUI>()) j[kSeccionTexto] = datosAJson(*c);
    if (const auto* c = o.getComponent<BotonUI>()) j[kSeccionBoton] = datosAJson(*c);
    return j;
}

// Elementos del Canvas en el orden de la jerarquia, incluidos los inactivos.
void recolectarElementos(GameObject& padre, std::vector<GameObject*>& salida, int profundidad = 0) {
    if (profundidad > 64) return;
    for (Entity* e : padre.getChildEntities()) {
        auto* hijo = dynamic_cast<GameObject*>(e);
        if (!hijo) continue;
        if (hijo->getComponent<RectTransformUI>() || hijo->getComponent<Canvas>()) salida.push_back(hijo);
        recolectarElementos(*hijo, salida, profundidad + 1);
    }
}

nlohmann::json canvasAJson(GameObject& canvas) {
    std::vector<GameObject*> elementos;
    recolectarElementos(canvas, elementos);
    nlohmann::json lista = nlohmann::json::array();
    for (GameObject* e : elementos) lista.push_back(elementoAJson(*e));
    nlohmann::json j = elementoAJson(canvas);
    j["elementCount"] = lista.size();
    j["elements"] = std::move(lista);
    return j;
}

// Canvas de mas afuera de la escena (uno anidado sale entre los elementos del
// que lo contiene), activos o no.
std::vector<GameObject*> canvasesDeEscena(SceneRegistry& registro) {
    std::vector<GameObject*> salida;
    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) return salida;
    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (obj && obj->getComponent<Canvas>() && RecolectorCanvas::canvasRaiz(*obj) == obj)
            salida.push_back(obj);
    }
    return salida;
}

GameObject* crearObjeto(SceneRegistry& registro, const std::string& nombre, GameObject* padre,
                        const std::string& nombreProyecto) {
    auto objeto = std::make_unique<GameObject>();
    objeto->setTag("Untagged");
    std::strncpy(objeto->inputName, nombre.c_str(), sizeof(objeto->inputName) - 1);
    objeto->inputName[sizeof(objeto->inputName) - 1] = '\0';
    GameObject* creado = registro.createObject(std::move(objeto), padre);
    if (!creado) return nullptr;
    creado->setDirty(true);
    if (padre) padre->setDirty(true);
    registrarOperacionUndo(nombreProyecto, "create", creado->getId(), nlohmann::json{},
                           nlohmann::json{{"name", nombre}, {"parentId", padre ? padre->getId() : 0}});
    return creado;
}

template <class C>
C& agregar(GameObject& o) {
    auto componente = std::make_unique<C>();
    C& ref = *componente;
    o.addComponent(std::move(componente));
    return ref;
}

void rectConTamano(GameObject& o, float ancho, float alto) {
    auto& d = agregar<RectTransformUI>(o).datos();
    d.tamano[0] = ancho;
    d.tamano[1] = alto;
}

// Rectangulo que ocupa todo el padre.
void rectEstirado(GameObject& o) {
    auto& d = agregar<RectTransformUI>(o).datos();
    d.anclaMin[0] = d.anclaMin[1] = 0.0f;
    d.anclaMax[0] = d.anclaMax[1] = 1.0f;
    d.tamano[0] = d.tamano[1] = 0.0f;
}

// Cambios de una seccion a un componente del objeto. Devuelve falso con el
// motivo en `error`; `faltaComponente` distingue un objeto sin ese componente.
template <class C>
bool aplicarSeccion(GameObject& o, const nlohmann::json& argumentos, const char* seccion,
                    std::string& error, bool& faltaComponente) {
    if (!argumentos.contains(seccion)) return true;
    C* componente = o.getComponent<C>();
    if (!componente) {
        faltaComponente = true;
        error = "El objeto " + std::to_string(o.getId()) + " no tiene la seccion '" + seccion + "'";
        return false;
    }
    std::string motivo;
    if (!aplicarCambios(*componente, argumentos[seccion], motivo)) {
        error = std::string(seccion) + ": " + motivo;
        return false;
    }
    return true;
}

bool aplicarSecciones(GameObject& o, const nlohmann::json& argumentos, std::string& error,
                      bool& faltaComponente) {
    return aplicarSeccion<Canvas>(o, argumentos, kSeccionCanvas, error, faltaComponente) &&
           aplicarSeccion<RectTransformUI>(o, argumentos, kSeccionRect, error, faltaComponente) &&
           aplicarSeccion<PanelUI>(o, argumentos, kSeccionPanel, error, faltaComponente) &&
           aplicarSeccion<ImagenUI>(o, argumentos, kSeccionImagen, error, faltaComponente) &&
           aplicarSeccion<TextoUI>(o, argumentos, kSeccionTexto, error, faltaComponente) &&
           aplicarSeccion<BotonUI>(o, argumentos, kSeccionBoton, error, faltaComponente);
}

const std::vector<RequisitoArg> kRequisitosSecciones = {
    {kSeccionCanvas, false, nlohmann::json::value_t::object},
    {kSeccionRect, false, nlohmann::json::value_t::object},
    {kSeccionPanel, false, nlohmann::json::value_t::object},
    {kSeccionImagen, false, nlohmann::json::value_t::object},
    {kSeccionTexto, false, nlohmann::json::value_t::object},
    {kSeccionBoton, false, nlohmann::json::value_t::object},
};

std::vector<RequisitoArg> conSecciones(std::vector<RequisitoArg> requisitos) {
    requisitos.insert(requisitos.end(), kRequisitosSecciones.begin(), kRequisitosSecciones.end());
    return requisitos;
}

bool leerColor(const nlohmann::json& arr, float (&out)[4]) {
    if (!arr.is_array() || arr.size() < 3 || arr.size() > 4) return false;
    float v[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    for (std::size_t i = 0; i < arr.size(); ++i) {
        if (!arr[i].is_number()) return false;
        v[i] = arr[i].get<float>();
    }
    std::copy(v, v + 4, out);
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// scene.ui.list
// ---------------------------------------------------------------------------
ResultadoComando escenaUiListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos, {{"id", false, nlohmann::json::value_t::number_unsigned}}, error))
        return falloUso(error);

    ContextoEscena contexto(proyecto);
    if (argumentos.contains("id")) {
        const int id = static_cast<int>(argumentos["id"].get<unsigned>());
        GameObject* obj = findObjectById(&contexto.registro(), id);
        if (!obj) return noEncontrado(id);
        GameObject* canvas = RecolectorCanvas::canvasRaiz(*obj);
        if (!canvas) {
            return ResultadoComando::fallo("component_not_found",
                                           "El objeto " + std::to_string(id) + " no esta en un Canvas",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        nlohmann::json out = canvasAJson(*canvas);
        out["project"] = proyecto;
        return ResultadoComando::exito(std::move(out));
    }

    nlohmann::json lista = nlohmann::json::array();
    for (GameObject* canvas : canvasesDeEscena(contexto.registro())) lista.push_back(canvasAJson(*canvas));
    return ResultadoComando::exito({
        {"project", proyecto},
        {"count", lista.size()},
        {"canvases", std::move(lista)},
    });
}

// ---------------------------------------------------------------------------
// scene.ui.create
// ---------------------------------------------------------------------------
// Crea un Canvas o un elemento ya armado, como el menu Interfaz del editor:
// el elemento va dentro de parentId si este esta en un Canvas; si no se pasa
// parentId, o el padre no esta en un Canvas, se crea tambien un Canvas nuevo
// que lo contiene. El boton lleva un hijo con su texto.
ResultadoComando escenaUiCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           conSecciones({{"type", true, nlohmann::json::value_t::string},
                                         {"parentId", false, nlohmann::json::value_t::number_unsigned},
                                         {"name", false, nlohmann::json::value_t::string}}),
                           error))
        return falloUso(error);

    const std::string tipo = argumentos["type"].get<std::string>();
    static const std::unordered_set<std::string> kTipos = {"canvas", "panel", "image", "text", "button"};
    if (!kTipos.count(tipo)) return falloUso("type invalido (usa canvas, panel, image, text o button)");

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();
    GameObject* raiz = registro.getRoot();
    GameObject* padre = raiz;
    if (argumentos.contains("parentId")) {
        const int parentId = static_cast<int>(argumentos["parentId"].get<unsigned>());
        padre = findObjectById(&registro, parentId);
        if (!padre) return noEncontrado(parentId);
    }

    nlohmann::json creados = nlohmann::json::array();
    if (tipo != "canvas" && (padre == raiz || !canvasQueContiene(*padre))) {
        GameObject* canvas = crearObjeto(registro, "Canvas", padre, proyecto);
        if (!canvas) return ResultadoComando::fallo("create_failed", "No se pudo crear el Canvas",
                                                    codigosSalida::kFalloGeneral);
        agregar<Canvas>(*canvas);
        creados.push_back(canvas->getId());
        padre = canvas;
    }

    std::string nombre = argumentos.value("name", std::string());
    if (nombre.empty()) {
        if (tipo == "canvas") nombre = "Canvas";
        else if (tipo == "panel") nombre = "Panel";
        else if (tipo == "image") nombre = "Imagen";
        else if (tipo == "text") nombre = "Texto";
        else nombre = "Boton";
    }
    GameObject* creado = crearObjeto(registro, nombre, padre, proyecto);
    if (!creado) return ResultadoComando::fallo("create_failed", "No se pudo crear el elemento",
                                                codigosSalida::kFalloGeneral);
    creados.push_back(creado->getId());

    if (tipo == "canvas") {
        agregar<Canvas>(*creado);
    } else if (tipo == "panel") {
        rectConTamano(*creado, 400.0f, 300.0f);
        agregar<PanelUI>(*creado);
    } else if (tipo == "image") {
        rectConTamano(*creado, 100.0f, 100.0f);
        agregar<ImagenUI>(*creado);
    } else if (tipo == "text") {
        rectConTamano(*creado, 200.0f, 50.0f);
        agregar<TextoUI>(*creado);
    } else {
        rectConTamano(*creado, 160.0f, 40.0f);
        agregar<BotonUI>(*creado);
        GameObject* etiqueta = crearObjeto(registro, "Texto", creado, proyecto);
        if (etiqueta) {
            rectEstirado(*etiqueta);
            auto& texto = agregar<TextoUI>(*etiqueta).datos();
            texto.texto = "Botón";
            texto.tamanoFuente = 20.0f;
            creados.push_back(etiqueta->getId());
        }
    }

    bool faltaComponente = false;
    if (!aplicarSecciones(*creado, argumentos, error, faltaComponente)) {
        // El objeto ya existe en memoria pero la escena no se guarda.
        return faltaComponente
                   ? ResultadoComando::fallo("invalid_request",
                                             error + " (un " + tipo + " no lleva ese componente)",
                                             codigosSalida::kErrorUso)
                   : falloUso(error);
    }

    guardarEscena(contexto, proyecto);
    nlohmann::json out = elementoAJson(*creado);
    out["project"] = proyecto;
    out["created"] = std::move(creados);
    if (GameObject* canvas = RecolectorCanvas::canvasRaiz(*creado)) out["canvasId"] = canvas->getId();
    return ResultadoComando::exito(std::move(out));
}

// ---------------------------------------------------------------------------
// scene.ui.set
// ---------------------------------------------------------------------------
ResultadoComando escenaUiEditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           conSecciones({{"id", true, nlohmann::json::value_t::number_unsigned},
                                         {"name", false, nlohmann::json::value_t::string},
                                         {"active", false, nlohmann::json::value_t::boolean}}),
                           error))
        return falloUso(error);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) return noEncontrado(id);
    if (!RecolectorCanvas::canvasRaiz(*obj)) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no esta en un Canvas",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    bool faltaComponente = false;
    if (!aplicarSecciones(*obj, argumentos, error, faltaComponente)) {
        return faltaComponente ? ResultadoComando::fallo("component_not_found", error,
                                                         codigosSalida::kRecursoNoEncontrado)
                               : falloUso(error);
    }
    if (argumentos.contains("name")) {
        const std::string nombre = argumentos["name"].get<std::string>();
        std::strncpy(obj->inputName, nombre.c_str(), sizeof(obj->inputName) - 1);
        obj->inputName[sizeof(obj->inputName) - 1] = '\0';
    }
    if (argumentos.contains("active")) obj->setState(argumentos["active"].get<bool>());

    obj->setDirty(true);
    guardarEscena(contexto, proyecto);
    nlohmann::json out = elementoAJson(*obj);
    out["project"] = proyecto;
    return ResultadoComando::exito(std::move(out));
}

// ---------------------------------------------------------------------------
// scene.ui.group.set
// ---------------------------------------------------------------------------
// Cambia de una vez los elementos de un Canvas cuyo nombre empieza con
// `prefix` o esta en `names`.
ResultadoComando escenaUiGrupoSet(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", true, nlohmann::json::value_t::number_unsigned},
                            {"prefix", false, nlohmann::json::value_t::string},
                            {"names", false, nlohmann::json::value_t::array},
                            {"active", false, nlohmann::json::value_t::boolean},
                            {"deltaPosition", false, nlohmann::json::value_t::array},
                            {"color", false, nlohmann::json::value_t::array},
                            {"textColor", false, nlohmann::json::value_t::array}},
                           error))
        return falloUso(error);

    const std::string prefijo = argumentos.value("prefix", std::string());
    std::unordered_set<std::string> nombres;
    if (argumentos.contains("names")) {
        for (const auto& item : argumentos["names"]) {
            if (!item.is_string() || item.get<std::string>().empty())
                return falloUso("names debe ser un array de textos no vacios");
            nombres.insert(item.get<std::string>());
        }
    }
    if (prefijo.empty() && nombres.empty())
        return falloUso("Indica prefix y/o names para elegir los elementos");

    const bool conActivo = argumentos.contains("active");
    const bool conDelta = argumentos.contains("deltaPosition");
    const bool conColor = argumentos.contains("color");
    const bool conColorTexto = argumentos.contains("textColor");
    if (!conActivo && !conDelta && !conColor && !conColorTexto)
        return falloUso("Indica al menos un cambio (active, deltaPosition, color o textColor)");

    float delta[2] = {0.0f, 0.0f};
    if (conDelta) {
        const auto& d = argumentos["deltaPosition"];
        if (d.size() != 2 || !d[0].is_number() || !d[1].is_number())
            return falloUso("deltaPosition debe ser [dx, dy]");
        delta[0] = d[0].get<float>();
        delta[1] = d[1].get<float>();
    }
    float color[4];
    if (conColor && !leerColor(argumentos["color"], color)) return falloUso("color debe ser [r, g, b, a]");
    float colorTexto[4];
    if (conColorTexto && !leerColor(argumentos["textColor"], colorTexto))
        return falloUso("textColor debe ser [r, g, b, a]");

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    ContextoEscena contexto(proyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) return noEncontrado(id);
    if (!obj->getComponent<Canvas>()) {
        return ResultadoComando::fallo("component_not_found",
                                       "El objeto " + std::to_string(id) + " no tiene Canvas",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    std::vector<GameObject*> elementos;
    recolectarElementos(*obj, elementos);
    nlohmann::json cambiados = nlohmann::json::array();
    for (GameObject* e : elementos) {
        const std::string nombre = e->inputName;
        const bool porPrefijo = !prefijo.empty() && nombre.rfind(prefijo, 0) == 0;
        if (!porPrefijo && !nombres.count(nombre)) continue;

        if (conActivo) e->setState(argumentos["active"].get<bool>());
        if (conDelta) {
            if (auto* rt = e->getComponent<RectTransformUI>()) {
                rt->datos().posicion[0] += delta[0];
                rt->datos().posicion[1] += delta[1];
            }
        }
        if (conColor) {
            if (auto* p = e->getComponent<PanelUI>()) std::copy(color, color + 4, p->datos().color);
            if (auto* i = e->getComponent<ImagenUI>()) std::copy(color, color + 4, i->datos().color);
            if (auto* b = e->getComponent<BotonUI>()) std::copy(color, color + 4, b->datos().colorNormal);
        }
        if (conColorTexto) {
            // El texto de un boton esta en sus hijos.
            if (auto* t = e->getComponent<TextoUI>()) std::copy(colorTexto, colorTexto + 4, t->datos().color);
            for (Entity* h : e->getChildEntities()) {
                auto* hijo = dynamic_cast<GameObject*>(h);
                if (!hijo) continue;
                if (auto* t = hijo->getComponent<TextoUI>())
                    std::copy(colorTexto, colorTexto + 4, t->datos().color);
            }
        }
        e->setDirty(true);
        cambiados.push_back({{"id", e->getId()}, {"name", nombre}});
    }

    if (!cambiados.empty()) guardarEscena(contexto, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", obj->getId()},
        {"count", cambiados.size()},
        {"modified", std::move(cambiados)},
    });
}

// ---------------------------------------------------------------------------
// scene.ui.layout
// ---------------------------------------------------------------------------
// Rectangulos en pixeles de los elementos activos para una pantalla de
// width x height, con avisos de elementos fuera de la pantalla y de botones
// que se pisan.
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
                            {"height", false, nlohmann::json::value_t::number_unsigned}},
                           error))
        return falloUso(error);

    const unsigned ancho = std::max(1u, argumentos.value("width", 1920u));
    const unsigned alto = std::max(1u, argumentos.value("height", 1080u));

    ContextoEscena contexto(proyecto);
    std::vector<GameObject*> canvases;
    if (argumentos.contains("id")) {
        const int id = static_cast<int>(argumentos["id"].get<unsigned>());
        GameObject* obj = findObjectById(&contexto.registro(), id);
        if (!obj) return noEncontrado(id);
        GameObject* canvas = RecolectorCanvas::canvasRaiz(*obj);
        if (!canvas) {
            return ResultadoComando::fallo("component_not_found",
                                           "El objeto " + std::to_string(id) + " no esta en un Canvas",
                                           codigosSalida::kRecursoNoEncontrado);
        }
        canvases.push_back(canvas);
    } else if (argumentos.contains("name")) {
        const std::string buscado = argumentos["name"].get<std::string>();
        for (GameObject* c : canvasesDeEscena(contexto.registro()))
            if (buscado == c->inputName) canvases.push_back(c);
        if (canvases.empty()) {
            return ResultadoComando::fallo("not_found", "No hay ningun Canvas llamado '" + buscado + "'",
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else {
        canvases = RecolectorCanvas::recolectar(contexto.registro().getGameObjects());
    }

    const float fW = static_cast<float>(ancho);
    const float fH = static_cast<float>(alto);
    nlohmann::json elementosJson = nlohmann::json::array();
    nlohmann::json avisos = nlohmann::json::array();
    struct Boton {
        int id;
        std::string nombre;
        RectUI rect;
    };
    std::vector<Boton> botones;

    for (GameObject* canvas : canvases) {
        for (const auto& e : RecolectorCanvas::resolver(*canvas, fW, fH)) {
            const RectUI& r = e.rect;
            const float derecha = r.x + r.ancho;
            const float abajo = r.y + r.alto;
            elementosJson.push_back({
                {"canvasId", canvas->getId()},
                {"id", e.objeto->getId()},
                {"name", std::string(e.objeto->inputName)},
                {"type", tipoDeElemento(*e.objeto)},
                {"x", r.x},
                {"y", r.y},
                {"width", r.ancho},
                {"height", r.alto},
                {"right", derecha},
                {"bottom", abajo},
            });
            if (r.x < -0.5f || r.y < -0.5f || derecha > fW + 0.5f || abajo > fH + 0.5f) {
                avisos.push_back({
                    {"type", "out_of_bounds"},
                    {"id", e.objeto->getId()},
                    {"name", std::string(e.objeto->inputName)},
                    {"rect", {r.x, r.y, r.ancho, r.alto}},
                });
            }
            if (e.objeto->getComponent<BotonUI>())
                botones.push_back({e.objeto->getId(), e.objeto->inputName, r});
        }
    }

    for (std::size_t i = 0; i < botones.size(); ++i) {
        for (std::size_t j = i + 1; j < botones.size(); ++j) {
            const RectUI& a = botones[i].rect;
            const RectUI& b = botones[j].rect;
            const float ox = std::min(a.x + a.ancho, b.x + b.ancho) - std::max(a.x, b.x);
            const float oy = std::min(a.y + a.alto, b.y + b.alto) - std::max(a.y, b.y);
            if (ox > 0.5f && oy > 0.5f) {
                avisos.push_back({
                    {"type", "button_overlap"},
                    {"idA", botones[i].id},
                    {"a", botones[i].nombre},
                    {"idB", botones[j].id},
                    {"b", botones[j].nombre},
                    {"overlapWidth", ox},
                    {"overlapHeight", oy},
                });
            }
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"width", ancho},
        {"height", alto},
        {"count", elementosJson.size()},
        {"elements", std::move(elementosJson)},
        {"warningCount", avisos.size()},
        {"warnings", std::move(avisos)},
    });
}

}  // namespace funshi
