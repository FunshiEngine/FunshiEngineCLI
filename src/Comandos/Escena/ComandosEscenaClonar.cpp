/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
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
// scene.object.clone.
#include "Comandos/Escena/ComandosEscena.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Assets/AssetPath.h>

#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <Objetos/ClonadorObjetos.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Behaviour/ScriptRuntime.h>
#include <Behaviour/Reflection/BehaviourReflection.h>
#include <Objetos/Componentes/Render/Color.h>
#include <Objetos/Componentes/Audio/AudioSource.h>
#include <Objetos/Componentes/Colliders/EsfereCollider.h>
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>

#include <filesystem>
#include <fstream>

#include "Comandos/Escena/ComandosEscenaInterno.h"
namespace funshi {
// ---------------------------------------------------------------------------
// scene.object.clone
// ---------------------------------------------------------------------------
ResultadoComando escenaObjetoClonar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    int idOrigen = static_cast<int>(argumentos["id"].get<unsigned>());
    int parentIdDestino = 0;
    if (argumentos.contains("parentId") && argumentos["parentId"].is_number_unsigned()) {
        parentIdDestino = static_cast<int>(argumentos["parentId"].get<unsigned>());
    }

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry* registro = &contexto.registro();

    GameObject* origen = findObjectById(registro, idOrigen);
    if (!origen) {
        registrarErrorUso("object_not_found", "Objeto origen no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto origen no encontrado",
                                      codigosSalida::kRecursoNoEncontrado);
    }

    GameObject* padreDestino = registro->getRoot();
    if (parentIdDestino != 0) {
        GameObject* candidato = findObjectById(registro, parentIdDestino);
        if (candidato) padreDestino = candidato;
    }

    // Clonar con nuevo id y los mismos componentes
    auto* clon = new GameObject();
    clon->setTag(origen->getTag());
    // Nombre del clon: el pedido, o el del original.
    const std::string nombreClon = argumentos.value("name", std::string());
    strncpy(clon->inputName, nombreClon.empty() ? origen->inputName : nombreClon.c_str(), sizeof(clon->inputName) - 1);
    clon->inputName[sizeof(clon->inputName) - 1] = '\0';
    // Copiar transform
    Transform* transformOrigen = origen->getComponent<Transform>();
    if (transformOrigen) {
        Transform* transformClon = clon->getComponent<Transform>();
        if (transformClon) {
            transformClon->setTranslatef(transformOrigen->getTranslatef()[0],
                                         transformOrigen->getTranslatef()[1],
                                         transformOrigen->getTranslatef()[2]);
            transformClon->setRotatef(transformOrigen->getRotatef()[0],
                                      transformOrigen->getRotatef()[1],
                                      transformOrigen->getRotatef()[2],
                                      transformOrigen->getRotatef()[3]);
            transformClon->setScalef(transformOrigen->getScalef()[0],
                                     transformOrigen->getScalef()[1],
                                     transformOrigen->getScalef()[2]);
        }
    }

    GameObject* creado = registro->createObject(
        std::unique_ptr<GameObject>(clon), padreDestino);

    if (!creado) {
        registrarErrorOperacional("clone_failed", "No se pudo clonar el objeto");
        return ResultadoComando::fallo("clone_failed", "No se pudo clonar el objeto",
                                      codigosSalida::kFalloGeneral);
    }

    // Clonar componentes del origen (menos Transform, ya existe)
    ListaDE<Component*>* compsOrigen = origen->getComponents();
    if (compsOrigen && !compsOrigen->isEmpty()) {
        Position<Component*>* pos = compsOrigen->first();
        while (pos != nullptr) {
            Component* compRaw = pos->getElement();
            if (dynamic_cast<Transform*>(compRaw)) {
                pos = (pos != compsOrigen->last()) ? compsOrigen->next(pos) : nullptr;
                continue;
            }
            const std::string& tipo = tipoComponenteNombre(compRaw);

            if (tipo == "Script") {
                Script* scriptOrig = dynamic_cast<Script*>(compRaw);
                if (scriptOrig) {
                    auto* scriptClon = new Script();
                    scriptClon->setDllPath(scriptOrig->getPath());
                    creado->addComponent(std::unique_ptr<Component>(scriptClon));
                }
            } else if (tipo == "Model") {
                Model* modelOrig = dynamic_cast<Model*>(compRaw);
                if (modelOrig) {
                    auto* modelClon = new Model();
                    modelClon->setPath(modelOrig->getPath());
                    creado->addComponent(std::unique_ptr<Component>(modelClon));
                }
            } else if (tipo == "Color") {
                Color* colorOrig = dynamic_cast<Color*>(compRaw);
                if (colorOrig) {
                    auto* colorClon = new Color();
                    colorClon->setColor(colorOrig->getColor());
                    creado->addComponent(std::unique_ptr<Component>(colorClon));
                }
            } else if (tipo == "AudioSource") {
                AudioSource* audioOrig = dynamic_cast<AudioSource*>(compRaw);
                if (audioOrig) {
                    auto* audioClon = new AudioSource();
                    audioClon->setRutaClip(audioOrig->getRutaClip());
                    audioClon->setReproduccionAutomatica(audioOrig->isReproduccionAutomatica());
                    audioClon->setEspacial(audioOrig->isEspacial());
                    creado->addComponent(std::unique_ptr<Component>(audioClon));
                }
            } else if (tipo == "SpriteRenderer") {
                if (auto* spriteOrig = dynamic_cast<SpriteRenderer*>(compRaw)) {
                    auto* spriteClon = new SpriteRenderer();
                    spriteClon->setRutaTextura(spriteOrig->getRutaTextura());
                    const float* t = spriteOrig->getTint();
                    spriteClon->setTint(t[0], t[1], t[2], t[3]);
                    const float* tam = spriteOrig->getTamano();
                    spriteClon->setTamano(tam[0], tam[1]);
                    const float* uv = spriteOrig->getUvRect();
                    spriteClon->setUvRect(uv[0], uv[1], uv[2], uv[3]);
                    creado->addComponent(std::unique_ptr<Component>(spriteClon));
                }
            } else if (tipo == "Collider") {
                Collider* colliderOrig = dynamic_cast<Collider*>(compRaw);
                if (colliderOrig) {
                    Transform* t = creado->getComponent<Transform>();
                    if (t) {
                        auto* colliderClon = new EsfereCollider(colliderOrig->getRadio(), t, creado);
                        creado->addComponent(std::unique_ptr<Component>(colliderClon));
                    }
                }
            } else if (tipo == "RigidBody") {
                RigidBody* rbOrig = dynamic_cast<RigidBody*>(compRaw);
                if (rbOrig) {
                    Collider* colliderClon = creado->getComponent<Collider>();
                    if (!colliderClon) {
                        Transform* t = creado->getComponent<Transform>();
                        if (t) {
                            colliderClon = new EsfereCollider(1.0f, t, creado);
                            creado->addComponent(std::unique_ptr<Component>(colliderClon));
                        }
                    }
                    if (colliderClon) {
                        auto* rbClon = new RigidBody(colliderClon, rbOrig->masa());
                        creado->addComponent(std::unique_ptr<Component>(rbClon));
                    }
                }
            }
            pos = (pos != compsOrigen->last()) ? compsOrigen->next(pos) : nullptr;
        }
    }

    creado->setDirty(true);
    if (padreDestino) padreDestino->setDirty(true);

    registrarOperacionUndo(nombreProyecto, "clone", creado->getId(),
                           nlohmann::json{{"sourceId", idOrigen}},
                           nlohmann::json{{"name", creado->inputName}, {"parentId", padreDestino->getId()}});

    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"id", creado->getId()},
        {"name", creado->inputName},
        {"parentId", padreDestino->getId()},
        {"cloned", true}
    });
}

namespace {

void recolectarIdsSubarbol(GameObject* nodo, bool incluirHijos, std::vector<int>& idsOut) {
    if (!nodo) return;
    idsOut.push_back(nodo->getId());
    if (!incluirHijos) return;
    for (Entity* hijo : nodo->getChildEntities()) {
        if (auto* go = dynamic_cast<GameObject*>(hijo)) {
            recolectarIdsSubarbol(go, true, idsOut);
        }
    }
}

GameObject* buscarObjetoPorNombreEnRegistro(SceneRegistry* registro, const std::string& nombre) {
    if (!registro || nombre.empty()) return nullptr;
    auto* lista = registro->getGameObjects();
    if (!lista || lista->isEmpty()) return nullptr;
    for (auto* pos = lista->first(); pos; pos = (pos != lista->last()) ? lista->next(pos) : nullptr) {
        GameObject* o = pos->getElement();
        if (o && o != registro->getRoot() && o->getName() == nombre) return o;
    }
    return nullptr;
}

std::unique_ptr<GameObject> clonarNodoSinHijos(GameObject* origen) {
    auto copia = std::make_unique<GameObject>();
    copia->setName(origen->getName());
    copia->setTag(origen->getTag());
    copia->setState(origen->getState());
    if (Transform* tOrig = origen->getComponent<Transform>()) {
        if (Transform* tDst = copia->getComponent<Transform>()) {
            const float* tr = tOrig->getTranslatef();
            const float* rt = tOrig->getRotatef();
            const float* sc = tOrig->getScalef();
            tDst->setTranslatef(tr[0], tr[1], tr[2]);
            tDst->setRotatef(rt[0], rt[1], rt[2], rt[3]);
            tDst->setScalef(sc[0], sc[1], sc[2]);
            tDst->childsFreeze = tOrig->childsFreeze;
        }
    }
    if (auto* comps = origen->getComponents(); comps && !comps->isEmpty()) {
        for (auto* pos = comps->first(); pos; pos = (pos != comps->last()) ? comps->next(pos) : nullptr) {
            Component* comp = pos->getElement();
            if (!comp || dynamic_cast<Transform*>(comp)) continue;
            if (auto clonComp = ClonadorObjetos::clonarComponente(comp, *copia)) {
                copia->addComponent(std::move(clonComp));
            }
        }
    }
    return copia;
}

}  // namespace

// ---------------------------------------------------------------------------
// scene.object.copy_to_scene
// ---------------------------------------------------------------------------
ResultadoComando escenaObjetoCopiarAEscena(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"sourceScene", false, nlohmann::json::value_t::string},
        {"fromScene", false, nlohmann::json::value_t::string},
        {"targetScene", false, nlohmann::json::value_t::string},
        {"toScene", false, nlohmann::json::value_t::string},
        {"id", false, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
        {"includeChildren", false, nlohmann::json::value_t::boolean},
        {"replaceExistingByName", false, nlohmann::json::value_t::boolean},
        {"parentId", false, nlohmann::json::value_t::number_unsigned},
        {"parentName", false, nlohmann::json::value_t::string},
        {"newName", false, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                       codigosSalida::kErrorUso);
    }

    const std::string srcRef = !argumentos.value("sourceScene", std::string()).empty()
                                   ? argumentos.value("sourceScene", std::string())
                                   : (!argumentos.value("fromScene", std::string()).empty()
                                          ? argumentos.value("fromScene", std::string())
                                          : AmbitoEscenaCLI::actual());
    const std::string dstRef = !argumentos.value("targetScene", std::string()).empty()
                                   ? argumentos.value("targetScene", std::string())
                                   : argumentos.value("toScene", std::string());
    if (dstRef.empty()) {
        return ResultadoComando::fallo("invalid_request",
                                       "targetScene (o toScene) es requerido",
                                       codigosSalida::kErrorUso);
    }

    const bool tieneId = argumentos.contains("id") && argumentos["id"].is_number_unsigned();
    const std::string nombreBuscar = argumentos.value("name", std::string());
    if (!tieneId && nombreBuscar.empty()) {
        return ResultadoComando::fallo("invalid_request",
                                       "Debe indicar 'id' o 'name' del objeto origen",
                                       codigosSalida::kErrorUso);
    }

    const EscenaResuelta escSrc = resolverEscenaProyecto(nombreProyecto, srcRef);
    if (!escSrc.encontrada) {
        return ResultadoComando::fallo("scene_not_found",
                                       escSrc.error.empty() ? "Escena origen no encontrada" : escSrc.error,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    const EscenaResuelta escDst = resolverEscenaProyecto(nombreProyecto, dstRef);
    if (!escDst.encontrada) {
        return ResultadoComando::fallo("scene_not_found",
                                       escDst.error.empty() ? "Escena destino no encontrada" : escDst.error,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    const bool incluirHijos = argumentos.value("includeChildren", true);
    const bool reemplazarExistentes = argumentos.value("replaceExistingByName", false);
    const std::string nuevoNombre = argumentos.value("newName", std::string());

    ContextoEscena ctxOrigen(nombreProyecto, escSrc.id);
    std::unique_ptr<ContextoEscena> ctxDestinoPropia;
    ContextoEscena* ctxDestino = &ctxOrigen;
    if (escDst.id != escSrc.id) {
        ctxDestinoPropia = std::make_unique<ContextoEscena>(nombreProyecto, escDst.id);
        ctxDestino = ctxDestinoPropia.get();
    }

    GameObject* origen = tieneId
                             ? findObjectById(&ctxOrigen.registro(),
                                              static_cast<int>(argumentos["id"].get<unsigned>()))
                             : buscarObjetoPorNombreEnRegistro(&ctxOrigen.registro(), nombreBuscar);
    if (!origen) {
        return ResultadoComando::fallo("object_not_found",
                                       "Objeto origen no encontrado en la escena '" + escSrc.nombre + "'",
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (origen == ctxOrigen.registro().getRoot() || origen->getId() == 0) {
        return ResultadoComando::fallo("invalid_request",
                                       "No se puede copiar la raiz de la escena (id=0)",
                                       codigosSalida::kErrorUso);
    }

    GameObject* padreDestino = ctxDestino->registro().getRoot();
    if (argumentos.contains("parentId") && argumentos["parentId"].is_number_unsigned()) {
        const int pid = static_cast<int>(argumentos["parentId"].get<unsigned>());
        if (pid != 0) {
            padreDestino = findObjectById(&ctxDestino->registro(), pid);
            if (!padreDestino) {
                return ResultadoComando::fallo("object_not_found",
                                               "Objeto padre destino no encontrado (parentId=" + std::to_string(pid) + ")",
                                               codigosSalida::kRecursoNoEncontrado);
            }
        }
    } else if (!argumentos.value("parentName", std::string()).empty()) {
        const std::string pName = argumentos.value("parentName", std::string());
        padreDestino = buscarObjetoPorNombreEnRegistro(&ctxDestino->registro(), pName);
        if (!padreDestino) {
            return ResultadoComando::fallo("object_not_found",
                                           "Objeto padre destino no encontrado (parentName='" + pName + "')",
                                           codigosSalida::kRecursoNoEncontrado);
        }
    }

    std::vector<int> idsOriginales;
    recolectarIdsSubarbol(origen, incluirHijos, idsOriginales);

    std::vector<std::pair<std::unique_ptr<GameObject>, GameObject*>> clones;
    if (incluirHijos) {
        clones = ClonadorObjetos::clonar(origen, padreDestino, {});
    } else {
        clones.emplace_back(clonarNodoSinHijos(origen), padreDestino);
    }
    if (clones.empty() || !clones[0].first) {
        return ResultadoComando::fallo("copy_failed",
                                       "No se pudo clonar el objeto origen",
                                       codigosSalida::kFalloGeneral);
    }
    if (!nuevoNombre.empty()) {
        clones[0].first->setName(nuevoNombre);
    }
    const std::string nombreRaizFinal = clones[0].first->getName();

    int reemplazados = 0;
    if (reemplazarExistentes && !nombreRaizFinal.empty()) {
        std::vector<GameObject*> aBorrar;
        if (auto* lista = ctxDestino->registro().getGameObjects(); lista && !lista->isEmpty()) {
            for (auto* pos = lista->first(); pos; pos = (pos != lista->last()) ? lista->next(pos) : nullptr) {
                GameObject* cand = pos->getElement();
                if (cand && cand != ctxDestino->registro().getRoot() &&
                    cand != padreDestino && cand->getName() == nombreRaizFinal) {
                    aBorrar.push_back(cand);
                }
            }
        }
        for (GameObject* cand : aBorrar) {
            if (ctxDestino->registro().contains(cand)) {
                ctxDestino->editor().deleteGameObject(cand);
                reemplazados++;
            }
        }
    }

    nlohmann::json idMap = nlohmann::json::object();
    int rootNewId = -1;
    int copiedCount = 0;
    for (std::size_t i = 0; i < clones.size(); ++i) {
        auto& par = clones[i];
        if (!par.first) continue;
        GameObject* insertado =
            ctxDestino->editor().createGameObject(std::move(par.first), par.second);
        if (!insertado) continue;
        insertado->setDirty(true);
        if (par.second) par.second->setDirty(true);
        if (rootNewId < 0) rootNewId = insertado->getId();
        if (i < idsOriginales.size()) {
            idMap[std::to_string(idsOriginales[i])] = insertado->getId();
        }
        copiedCount++;
    }

    if (padreDestino) padreDestino->setDirty(true);
    guardarEscena(*ctxDestino, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"sourceScene", {{"id", escSrc.id}, {"name", escSrc.nombre}}},
        {"targetScene", {{"id", escDst.id}, {"name", escDst.nombre}}},
        {"copiedCount", copiedCount},
        {"replacedCount", reemplazados},
        {"rootNewId", rootNewId},
        {"rootName", nombreRaizFinal},
        {"parentId", padreDestino ? padreDestino->getId() : 0},
        {"idMap", std::move(idMap)}
    });
}

}  // namespace funshi
