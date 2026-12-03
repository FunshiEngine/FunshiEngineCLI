/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Comandos de escena por conjuntos: crear varios objetos, agregar o quitar
// varios componentes a varios objetos. Cada lote carga y guarda la escena una
// sola vez; lo que falla de un elemento queda en su entrada y no frena al resto.
#include "Comandos/Escena/ComandosEscena.h"

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <Scenes/Registro/SceneRegistry.h>

#include <functional>
#include <string>
#include <vector>

namespace funshi {

namespace {

constexpr std::size_t kMaxPorLote = 200;

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

nlohmann::json errorJson(const ResultadoComando& r) {
    return {{"code", r.respuesta.codigoError}, {"message", r.respuesta.mensajeError}};
}

// Objeto del lote: por id, o por nombre (los modelos ponen nombres en "ids").
struct RefObjeto {
    int id = 0;
    std::string nombre;
};

// Ids del lote: "ids" (lista) o "id" (uno); cada uno entero positivo o nombre.
bool idsDelLote(const nlohmann::json& argumentos, std::vector<RefObjeto>& ids, std::string& error) {
    const auto agregar = [&](const nlohmann::json& v) {
        if (v.is_number_integer() && v.get<long long>() > 0) ids.push_back({v.get<int>(), {}});
        else if (v.is_string() && !v.get<std::string>().empty()) ids.push_back({0, v.get<std::string>()});
        else return false;
        return true;
    };
    if (argumentos.contains("ids")) {
        if (!argumentos["ids"].is_array() || argumentos["ids"].empty()) {
            error = "ids debe ser una lista de ids de objetos";
            return false;
        }
        for (const auto& v : argumentos["ids"]) {
            if (!agregar(v)) {
                error = "ids debe ser una lista de ids (enteros positivos) o nombres de objetos";
                return false;
            }
        }
    } else if (argumentos.contains("id") && agregar(argumentos["id"])) {
        // un solo objeto
    } else {
        error = "indica el objeto con id o los objetos con ids=[...]";
        return false;
    }
    if (ids.size() > kMaxPorLote) {
        error = "como mucho " + std::to_string(kMaxPorLote) + " objetos por lote";
        return false;
    }
    return true;
}

// Primer objeto con ese nombre (recorrido en profundidad desde la raíz).
GameObject* objetoPorNombre(SceneRegistry* registro, const std::string& nombre) {
    std::function<GameObject*(GameObject*)> buscar = [&](GameObject* o) -> GameObject* {
        for (Entity* hijo : o->getChildEntities()) {
            auto* go = dynamic_cast<GameObject*>(hijo);
            if (!go) continue;
            if (nombre == go->inputName) return go;
            if (GameObject* r = buscar(go)) return r;
        }
        return nullptr;
    };
    GameObject* raiz = registro->getRoot();
    return raiz ? buscar(raiz) : nullptr;
}

GameObject* resolver(SceneRegistry* registro, const RefObjeto& ref) {
    return ref.nombre.empty() ? findObjectById(registro, ref.id) : objetoPorNombre(registro, ref.nombre);
}

std::string textoRef(const RefObjeto& ref) { return ref.nombre.empty() ? std::to_string(ref.id) : ref.nombre; }

// Resultado de un lote: ok si algo se aplicó o no hubo fallos; si todo falló,
// error con el primer motivo (y el detalle en la respuesta igual).
ResultadoComando cerrarLote(ContextoEscena& contexto, const std::string& proyecto, nlohmann::json out,
                            int aplicados, int fallidos, const nlohmann::json& primerError) {
    out["project"] = proyecto;
    out["applied"] = aplicados;
    out["failed"] = fallidos;
    if (aplicados > 0) guardarEscena(contexto, proyecto);
    if (aplicados == 0 && fallidos > 0) {
        const std::string codigo = primerError.value("code", std::string("batch_failed"));
        const std::string mensaje = "No se aplicó nada del lote: " + primerError.value("message", std::string());
        registrarErrorUso(codigo, mensaje);
        return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
    }
    return ResultadoComando::exito(out);
}

}  // namespace

ResultadoComando escenaObjetosCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
    if (!argumentos.contains("objects") || !argumentos["objects"].is_array() || argumentos["objects"].empty()) {
        return falloUso("objects debe ser una lista de objetos {name, position?, components?, parentId?}");
    }
    if (argumentos["objects"].size() > kMaxPorLote) {
        return falloUso("como mucho " + std::to_string(kMaxPorLote) + " objetos por lote");
    }
    ContextoEscena contexto(proyecto);
    nlohmann::json creados = nlohmann::json::array();
    int aplicados = 0, fallidos = 0;
    nlohmann::json primerError;
    for (const auto& def : argumentos["objects"]) {
        if (!def.is_object()) {
            ++fallidos;
            const nlohmann::json e = {{"code", "invalid_request"}, {"message", "cada objeto es {name, ...}"}};
            if (primerError.is_null()) primerError = e;
            creados.push_back({{"error", e}});
            continue;
        }
        const ResultadoComando r = crearObjetoEnEscena(contexto, def, proyecto);
        if (r.respuesta.correcta) {
            ++aplicados;
            creados.push_back(r.respuesta.resultado);
        } else {
            ++fallidos;
            if (primerError.is_null()) primerError = errorJson(r);
            creados.push_back({{"name", def.value("name", std::string())}, {"error", errorJson(r)}});
        }
    }
    return cerrarLote(contexto, proyecto, {{"objects", creados}}, aplicados, fallidos, primerError);
}

ResultadoComando escenaObjetoAgregarComponentes(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
    std::vector<RefObjeto> ids;
    std::string error;
    if (!idsDelLote(argumentos, ids, error)) return falloUso(error);
    if (!argumentos.contains("components") || !argumentos["components"].is_array() || argumentos["components"].empty()) {
        return falloUso("components debe ser una lista de componentes {componentType, ...}");
    }
    ContextoEscena contexto(proyecto);
    nlohmann::json resultados = nlohmann::json::array();
    int aplicados = 0, fallidos = 0;
    nlohmann::json primerError;
    for (const RefObjeto& ref : ids) {
        GameObject* obj = resolver(&contexto.registro(), ref);
        const int id = obj ? obj->getId() : ref.id;
        for (const auto& c : argumentos["components"]) {
            nlohmann::json entrada = {{"id", id}, {"componentType", c.is_object() ? c.value("componentType", std::string()) : ""}};
            ResultadoComando r = !obj ? ResultadoComando::fallo("object_not_found", "No existe el objeto " + textoRef(ref),
                                                                codigosSalida::kRecursoNoEncontrado)
                                 : !c.is_object() ? ResultadoComando::fallo("invalid_request",
                                                                            "cada componente es un objeto {componentType, ...}",
                                                                            codigosSalida::kErrorUso)
                                                  : agregarComponenteAObjeto(obj, c, proyecto);
            if (r.respuesta.correcta) {
                ++aplicados;
                entrada.update(r.respuesta.resultado);
            } else {
                ++fallidos;
                if (primerError.is_null()) primerError = errorJson(r);
                entrada["error"] = errorJson(r);
            }
            resultados.push_back(entrada);
        }
    }
    return cerrarLote(contexto, proyecto, {{"results", resultados}}, aplicados, fallidos, primerError);
}

ResultadoComando escenaObjetoQuitarComponentes(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
    std::vector<RefObjeto> ids;
    std::string error;
    if (!idsDelLote(argumentos, ids, error)) return falloUso(error);
    std::vector<std::string> tipos;
    if (argumentos.contains("componentTypes") && argumentos["componentTypes"].is_array()) {
        for (const auto& t : argumentos["componentTypes"]) {
            if (t.is_string()) tipos.push_back(t.get<std::string>());
        }
    }
    if (tipos.empty()) return falloUso("componentTypes debe ser una lista de tipos (\"Script\", \"SpriteRenderer\"...)");
    ContextoEscena contexto(proyecto);
    nlohmann::json resultados = nlohmann::json::array();
    int aplicados = 0, fallidos = 0;
    nlohmann::json primerError;
    for (const RefObjeto& ref : ids) {
        GameObject* obj = resolver(&contexto.registro(), ref);
        const int id = obj ? obj->getId() : ref.id;
        for (const auto& tipo : tipos) {
            nlohmann::json entrada = {{"id", id}, {"componentType", tipo}};
            ResultadoComando r = obj ? quitarComponenteDeObjeto(obj, tipo)
                                     : ResultadoComando::fallo("object_not_found", "No existe el objeto " + textoRef(ref),
                                                               codigosSalida::kRecursoNoEncontrado);
            if (r.respuesta.correcta) {
                ++aplicados;
                entrada["removed"] = true;
                registrarOperacionUndo(proyecto, "removecomponent", id, nlohmann::json{{"componentType", tipo}},
                                       nlohmann::json{{"componentType", tipo}});
            } else {
                ++fallidos;
                if (primerError.is_null()) primerError = errorJson(r);
                entrada["error"] = errorJson(r);
            }
            resultados.push_back(entrada);
        }
    }
    return cerrarLote(contexto, proyecto, {{"results", resultados}}, aplicados, fallidos, primerError);
}

}  // namespace funshi
