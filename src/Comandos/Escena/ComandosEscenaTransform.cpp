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
// scene.object.settransform y scene.object.setcomponent.
#include "Comandos/Escena/ComandosEscena.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Assets/AssetPath.h>

#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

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

#include "Comandos/Escena/ComandosEscenaCatalogo.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
namespace funshi {

namespace {

// Vectores del Transform, como en scene.object.create: position y scale con
// 3 numeros y rotation con 4 ([angulo en grados, x, y, z]: el eje de giro).
// Devuelve el mensaje de error o vacio si el valor sirve.
std::string errorVectorTransform(const std::string& campo, const nlohmann::json& v) {
    const bool esRotacion = campo == "rotation";
    const std::size_t n = esRotacion ? 4 : 3;
    bool valido = v.is_array() && v.size() == n;
    if (valido) {
        for (const auto& e : v) valido = valido && e.is_number();
    }
    if (valido) return std::string();
    if (esRotacion) {
        return "rotation debe ser [angulo en grados, x, y, z]: el angulo y el eje de giro "
               "(por ejemplo [90, 0, 1, 0] gira 90 grados sobre Y)";
    }
    return campo + " debe ser [x, y, z] (3 numeros)";
}

}  // namespace

ResultadoComando escenaObjetoSetTransform(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    for (const char* campo : {"position", "rotation", "scale"}) {
        if (!argumentos.contains(campo)) continue;
        const std::string mensaje = errorVectorTransform(campo, argumentos[campo]);
        if (!mensaje.empty()) {
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
    }

    ContextoEscena contexto(nombreProyecto);

    GameObject* obj = nullptr;
    if (argumentos.contains("id") && (argumentos["id"].is_number_integer() || argumentos["id"].is_number_unsigned() || argumentos["id"].is_string())) {
        try {
            int id = argumentos["id"].is_string() ? std::stoi(argumentos["id"].get<std::string>()) : argumentos["id"].get<int>();
            obj = findObjectById(&contexto.registro(), id);
        } catch (...) {
            const std::string mensaje = "args.id debe ser un entero";
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
    } else if (argumentos.contains("tag") && argumentos["tag"].is_string()) {
        obj = findObjectByTag(&contexto.registro(), argumentos["tag"].get<std::string>());
    } else {
        const std::string mensaje = "args.id (entero) o args.tag (string) es requerido";
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    }

    if (!obj) {
        registrarErrorOperacional("object_not_found", "Objeto no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    Transform* t = obj->getComponent<Transform>();
    if (!t) {
        registrarErrorOperacional("no_transform", "El objeto no tiene componente Transform");
        return ResultadoComando::fallo("no_transform", "El objeto no tiene componente Transform",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    bool modificado = false;

    if (argumentos.contains("position") && argumentos["position"].is_array()) {
        const auto& arr = argumentos["position"];
        if (arr.size() >= 3) {
            t->setTranslatef(static_cast<float>(arr[0].get<double>()),
                             static_cast<float>(arr[1].get<double>()),
                             static_cast<float>(arr[2].get<double>()));
            modificado = true;
        }
    }

    if (argumentos.contains("rotation") && argumentos["rotation"].is_array()) {
        const auto& arr = argumentos["rotation"];
        if (arr.size() >= 4) {
            t->setRotatef(static_cast<float>(arr[0].get<double>()),
                          static_cast<float>(arr[1].get<double>()),
                          static_cast<float>(arr[2].get<double>()),
                          static_cast<float>(arr[3].get<double>()));
            modificado = true;
        }
    }

    if (argumentos.contains("scale") && argumentos["scale"].is_array()) {
        const auto& arr = argumentos["scale"];
        if (arr.size() >= 3) {
            t->setScalef(static_cast<float>(arr[0].get<double>()),
                         static_cast<float>(arr[1].get<double>()),
                         static_cast<float>(arr[2].get<double>()));
            modificado = true;
        }
    }

    if (!modificado) {
        const std::string mensaje = "Se requiere al menos uno de: position, rotation, scale";
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    }

    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"id", obj->getId()},
        {"name", obj->inputName},
        {"modified", true}
    });
}

ResultadoComando escenaObjetoSetComponente(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"componentType", true, nlohmann::json::value_t::string},
        {"field", true, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion, codigosSalida::kErrorUso);
    }

    const std::string componentType = argumentos["componentType"].get<std::string>();
    const std::string field = argumentos["field"].get<std::string>();

    if (componentType == "Transform" && (field == "position" || field == "rotation" || field == "scale")) {
        const std::string mensaje =
            errorVectorTransform(field, argumentos.value("value", nlohmann::json()));
        if (!mensaje.empty()) {
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
    }

    ContextoEscena contexto(nombreProyecto);

    GameObject* obj = nullptr;
    if (argumentos.contains("id") && (argumentos["id"].is_number_integer() || argumentos["id"].is_number_unsigned() || argumentos["id"].is_string())) {
        try {
            int id = argumentos["id"].is_string() ? std::stoi(argumentos["id"].get<std::string>()) : argumentos["id"].get<int>();
            obj = findObjectById(&contexto.registro(), id);
        } catch (...) {
            const std::string mensaje = "args.id debe ser un entero";
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
    } else if (argumentos.contains("tag") && argumentos["tag"].is_string()) {
        obj = findObjectByTag(&contexto.registro(), argumentos["tag"].get<std::string>());
    } else {
        const std::string mensaje = "args.id (entero) o args.tag (string) es requerido";
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    }

    if (!obj) {
        registrarErrorOperacional("object_not_found", "Objeto no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    bool modificado = false;
    const bool esCasoEspecial =
        componentType == "Transform" || componentType == "Model" || componentType == "Script" ||
        componentType == "Collider" || componentType == "RigidBody" || componentType == "Color" ||
        componentType == "AudioSource" || componentType == "SpriteRenderer" || componentType == "Sprite";

    if (componentType == "Transform") {
        if (auto* t = obj->getComponent<Transform>()) {
            if (field == "position") {
                if (argumentos.contains("value") && argumentos["value"].is_array()) {
                    const auto& arr = argumentos["value"];
                    if (arr.size() >= 3) {
                        t->setTranslatef(static_cast<float>(arr[0].get<double>()),
                                         static_cast<float>(arr[1].get<double>()),
                                         static_cast<float>(arr[2].get<double>()));
                        modificado = true;
                    }
                }
            } else if (field == "rotation") {
                if (argumentos.contains("value") && argumentos["value"].is_array()) {
                    const auto& arr = argumentos["value"];
                    if (arr.size() >= 4) {
                        t->setRotatef(static_cast<float>(arr[0].get<double>()),
                                      static_cast<float>(arr[1].get<double>()),
                                      static_cast<float>(arr[2].get<double>()),
                                      static_cast<float>(arr[3].get<double>()));
                        modificado = true;
                    }
                }
            } else if (field == "scale") {
                if (argumentos.contains("value") && argumentos["value"].is_array()) {
                    const auto& arr = argumentos["value"];
                    if (arr.size() >= 3) {
                        t->setScalef(static_cast<float>(arr[0].get<double>()),
                                     static_cast<float>(arr[1].get<double>()),
                                     static_cast<float>(arr[2].get<double>()));
                        modificado = true;
                    }
                }
            }
        }
    } else if (componentType == "Model") {
        if (auto* m = obj->getComponent<Model>()) {
            if (field == "modelPath") {
                if (argumentos.contains("value") && argumentos["value"].is_string()) {
                    const std::string pathValue =
                        rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto);
                    const bool existe = std::filesystem::exists(pathValue);
                    if (!existe) {
                        registrarErrorOperacional("asset_not_found", "El asset no existe: " + pathValue);
                    }
                    m->setPath(pathValue);
                    modificado = true;
                }
            }
        }
    } else if (componentType == "Script") {
        if (auto* s = obj->getComponent<Script>()) {
            if (field == "scriptPath") {
                if (argumentos.contains("value") && argumentos["value"].is_string()) {
                    const std::string pathValue =
                        rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto);
                    const bool existe = std::filesystem::exists(pathValue);
                    if (!existe) {
                        registrarErrorOperacional("asset_not_found", "El asset no existe: " + pathValue);
                    }
                    s->setDllPath(pathValue);
                    modificado = true;
                }
            }
        }
    } else if (componentType == "Collider") {
        if (auto* col = obj->getComponent<Collider>()) {
            auto leerFloat = [&](float& out) -> bool {
                if (!argumentos.contains("value")) return false;
                const auto& v = argumentos["value"];
                if (v.is_number()) { out = static_cast<float>(v.get<double>()); return true; }
                if (v.is_string()) {
                    try { out = std::stof(v.get<std::string>()); return true; } catch (...) {}
                }
                return false;
            };
            if (field == "radio") {
                float r = 1.0f;
                if (leerFloat(r)) { col->setRadio(r); modificado = true; }
            } else if (field == "tipo") {
                if (argumentos.contains("value") && argumentos["value"].is_string()) {
                    std::string tipo = argumentos["value"].get<std::string>();
                    Transform* t = obj->getComponent<Transform>();
                    if (t) {
                        Collider* nuevo = nullptr;
                        if (tipo == "cubo") nuevo = new CubeCollider(col->getRadio(), t, obj);
                        else nuevo = new EsfereCollider(col->getRadio(), t, obj);
                        obj->addComponent(std::unique_ptr<Component>(nuevo));
                        modificado = true;
                    }
                }
            }
        }
    } else if (componentType == "RigidBody") {
        if (auto* rb = obj->getComponent<RigidBody>()) {
            auto leerFloat = [&](float& out) -> bool {
                if (!argumentos.contains("value")) return false;
                const auto& v = argumentos["value"];
                if (v.is_number()) { out = static_cast<float>(v.get<double>()); return true; }
                if (v.is_string()) {
                    try { out = std::stof(v.get<std::string>()); return true; } catch (...) {}
                }
                return false;
            };
            if (field == "masa") {
                float masa = 1.0f;
                if (leerFloat(masa)) { rb->fijarMasa(masa); modificado = true; }
            } else if (field == "gravedad") {
                if (argumentos.contains("value") && argumentos["value"].is_boolean()) {
                    rb->fijarUsoGravedad(argumentos["value"].get<bool>());
                    modificado = true;
                } else if (argumentos.contains("value") && argumentos["value"].is_string()) {
                    const auto sv = argumentos["value"].get<std::string>();
                    rb->fijarUsoGravedad(sv == "true" || sv == "1");
                    modificado = true;
                }
            }
        }
    } else if (componentType == "Color") {
        if (auto* c = obj->getComponent<Color>()) {
            if (field == "value" && argumentos.contains("value") && argumentos["value"].is_array()) {
                const auto& arr = argumentos["value"];
                if (arr.size() >= 4) {
                    c->setColor(static_cast<float>(arr[0].get<double>()),
                                static_cast<float>(arr[1].get<double>()),
                                static_cast<float>(arr[2].get<double>()));
                    // Alpha: Color no expone setAlpha; se ignora si no hay API.
                    modificado = true;
                }
            }
        }
    } else if (componentType == "AudioSource") {
        if (auto* a = obj->getComponent<AudioSource>()) {
            auto leerFloat = [&](float& out) -> bool {
                if (!argumentos.contains("value")) return false;
                const auto& v = argumentos["value"];
                if (v.is_number()) { out = static_cast<float>(v.get<double>()); return true; }
                if (v.is_string()) {
                    try { out = std::stof(v.get<std::string>()); return true; } catch (...) {}
                }
                return false;
            };
            if (field == "clip" && argumentos.contains("value") && argumentos["value"].is_string()) {
                a->setRutaClip(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto)); modificado = true;
            } else if (field == "volume") {
                float vol = 1.0f; if (leerFloat(vol)) { a->setVolume(vol); modificado = true; }
            } else if (field == "loop" && argumentos.contains("value")) {
                const auto& v = argumentos["value"];
                bool b = v.is_boolean() ? v.get<bool>() : (v.is_string() && v.get<std::string>() == "true");
                a->setLoop(b); modificado = true;
            } else if (field == "autoplay" && argumentos.contains("value")) {
                const auto& v = argumentos["value"];
                bool b = v.is_boolean() ? v.get<bool>() : (v.is_string() && v.get<std::string>() == "true");
                a->setReproduccionAutomatica(b); modificado = true;
            } else if (field == "espacial" && argumentos.contains("value")) {
                const auto& v = argumentos["value"];
                bool b = v.is_boolean() ? v.get<bool>() : (v.is_string() && v.get<std::string>() == "true");
                a->setEspacial(b); modificado = true;
            }
        }
    } else if (componentType == "SpriteRenderer" || componentType == "Sprite") {
        if (auto* sprite = obj->getComponent<SpriteRenderer>()) {
            const auto numeros = [&](std::size_t minimo, float* out) {
                if (!argumentos.contains("value") || !argumentos["value"].is_array()) return false;
                const auto& v = argumentos["value"];
                if (v.size() < minimo) return false;
                for (std::size_t i = 0; i < minimo; ++i) {
                    if (!v[i].is_number()) return false;
                    out[i] = static_cast<float>(v[i].get<double>());
                }
                return true;
            };
            if ((field == "texture" || field == "value") && argumentos.contains("value") &&
                argumentos["value"].is_string()) {
                sprite->setRutaTextura(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
                modificado = true;
            } else if (field == "tint") {
                float t[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                const bool conAlfa = argumentos.contains("value") && argumentos["value"].is_array() &&
                                     argumentos["value"].size() >= 4;
                if (numeros(conAlfa ? 4 : 3, t)) {
                    sprite->setTint(t[0], t[1], t[2], t[3]);
                    modificado = true;
                }
            } else if (field == "size") {
                float tam[2] = {1.0f, 1.0f};
                if (numeros(2, tam)) {
                    sprite->setTamano(tam[0], tam[1]);
                    modificado = true;
                }
            } else if (field == "filter" && argumentos.contains("value") && argumentos["value"].is_string()) {
                const std::string f = argumentos["value"].get<std::string>();
                if (f == "nearest" || f == "pixel" || f == "cercano") {
                    sprite->setFiltroCercano(true);
                    modificado = true;
                } else if (f == "linear" || f == "lineal") {
                    sprite->setFiltroCercano(false);
                    modificado = true;
                }
            } else if (field == "nearestFilter" && argumentos.contains("value") && argumentos["value"].is_boolean()) {
                sprite->setFiltroCercano(argumentos["value"].get<bool>());
                modificado = true;
            }
        }
    }

    // Lo que los casos de arriba no conocen (otro componente, como la camara,
    // u otro campo) va por el catalogo de propiedades del motor, con el tipo
    // y el rango que declara.
    if (!modificado && !tipoEnCatalogo(componentType).empty())
        return asignarComponenteDesdeCatalogo(contexto, nombreProyecto, obj, componentType, field,
                                              argumentos);
    if (!modificado && !esCasoEspecial) {
        std::string mensaje = "Tipo de componente no soportado: " + componentType;
        registrarErrorUso("unsupported", mensaje);
        return ResultadoComando::fallo("unsupported", mensaje, codigosSalida::kErrorUso);
    }
    if (!modificado) {
        std::string mensaje = "No se pudo establecer el campo '" + field +
                              "' en el componente '" + componentType + "'";
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
    }

    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"id", obj->getId()},
        {"name", obj->inputName},
        {"componentType", componentType},
        {"field", field},
        {"modified", true}
    });
}

}  // namespace funshi
