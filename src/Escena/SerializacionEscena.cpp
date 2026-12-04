/*
    FunshiEngineCLI - CLI de automación del motor FunshiEngineGL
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
#include "Escena/SerializacionEscena.h"

#include <Configuracion/EditorConfig.h>
#include <Objetos/Componentes/Render/Color.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Audio/AudioSource.h>
#include <Objetos/Componentes/Interfaz/InterfaceComponent.h>
#include <Objetos/Componentes/Juego2D/Tilemap.h>
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Skybox.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Inspeccion/PropiedadesComponentes.h>

#include <cmath>
#include <functional>
#include <typeinfo>

#if defined(__GNUG__)
#include <cxxabi.h>

#include <cstdlib>
#include <memory>
#endif

namespace funshi {

namespace {

// Nombre legible de la clase: GCC/Clang dan el nombre "mangled"
// (14SpriteRenderer) y MSVC "class SpriteRenderer".
std::string nombreDeClase(const std::type_info& tipo) {
    std::string nombre = tipo.name();
#if defined(__GNUG__)
    int estado = 0;
    std::unique_ptr<char, void (*)(void*)> legible(abi::__cxa_demangle(nombre.c_str(), nullptr, nullptr, &estado),
                                                   std::free);
    if (estado == 0 && legible) nombre = legible.get();
#endif
    if (nombre.rfind("class ", 0) == 0) nombre = nombre.substr(6);
    else if (nombre.rfind("struct ", 0) == 0) nombre = nombre.substr(7);
    return nombre;
}

nlohmann::json floats(const float* v, int n) {
    nlohmann::json a = nlohmann::json::array();
    for (int i = 0; i < n; ++i) a.push_back(std::round(static_cast<double>(v[i]) * 1000.0) / 1000.0);
    return a;
}

}  // namespace

nlohmann::json componenteJson(Component* comp) {
    nlohmann::json result;
    result["type"] = typeid(*comp).name();
    result["typeName"] = nombreDeClase(typeid(*comp));

    if (auto* transform = dynamic_cast<Transform*>(comp)) {
        float* pos = transform->getTranslatef();
        float* rot = transform->getRotatef();
        float* scale = transform->getScalef();
        result["position"] = {pos[0], pos[1], pos[2]};
        result["rotation"] = {rot[0], rot[1], rot[2], rot[3]};
        result["scale"] = {scale[0], scale[1], scale[2]};
    } else if (auto* script = dynamic_cast<Script*>(comp)) {
        result["scriptPath"] = EditorConfig::relativizarRuta(script->getPath());
        result["className"] = script->getNameClass();
        nlohmann::json campos = nlohmann::json::array();
        for (const auto& def : script->obtenerCampos()) {
            nlohmann::json campo;
            campo["name"] = def.nombre;
            campo["type"] = static_cast<int>(def.tag);
            campos.push_back(std::move(campo));
        }
        result["serializeFields"] = std::move(campos);
    } else if (auto* model = dynamic_cast<Model*>(comp)) {
        result["modelPath"] = EditorConfig::relativizarRuta(model->getPath());
    } else if (auto* color = dynamic_cast<Color*>(comp)) {
        const float* c = color->getColor();
        if (c) result["color"] = {c[0], c[1], c[2], c[3]};
    } else if (auto* audio = dynamic_cast<AudioSource*>(comp)) {
        result["clip"] = EditorConfig::relativizarRuta(audio->getRutaClip());
    } else if (auto* interfaz = dynamic_cast<InterfaceComponent*>(comp)) {
        result["html"] = EditorConfig::relativizarRuta(interfaz->getRutaHtml());
    } else if (auto* sprite = dynamic_cast<SpriteRenderer*>(comp)) {
        result["texture"] = EditorConfig::relativizarRuta(sprite->getRutaTextura());
        result["tint"] = floats(sprite->getTint(), 4);
        result["size"] = floats(sprite->getTamano(), 2);
        result["filter"] = sprite->getFiltroCercano() ? "nearest" : "linear";
    } else if (auto* tilemap = dynamic_cast<Tilemap*>(comp)) {
        result["tileset"] = EditorConfig::relativizarRuta(tilemap->getRutaTileset());
    } else if (auto* material = dynamic_cast<Material*>(comp)) {
        // Solo los mapas que tiene (texturas que usa) + tiling UV.
        for (const auto& [clave, ruta] : {std::pair<const char*, const std::string*>{"diffuseMap", &material->getDiffuseMapPath()},
                                          {"specularMap", &material->getSpecularMapPath()},
                                          {"normalMap", &material->getNormalMapPath()},
                                          {"emissionMap", &material->getEmissionMapPath()}}) {
            if (!ruta->empty()) result[clave] = EditorConfig::relativizarRuta(*ruta);
        }
        result["uvScale"] = floats(material->getUvScale(), 2);
        result["uvOffset"] = floats(material->getUvOffset(), 2);
        result["shininess"] = std::round(static_cast<double>(material->getShininess()) * 1000.0) / 1000.0;
    } else if (auto* sky = dynamic_cast<Skybox*>(comp)) {
        result["visible"] = sky->getVisible();
        result["fogEnabled"] = sky->getFogEnabled();
        result["fogColor"] = floats(sky->getFogColor(), 3);
        result["fogStart"] = sky->getFogStart();
        result["fogEnd"] = sky->getFogEnd();
        result["faces"] = {
            {"px", EditorConfig::relativizarRuta(sky->getCaraMasX())},
            {"nx", EditorConfig::relativizarRuta(sky->getCaraMenosX())},
            {"py", EditorConfig::relativizarRuta(sky->getCaraMasY())},
            {"ny", EditorConfig::relativizarRuta(sky->getCaraMenosY())},
            {"pz", EditorConfig::relativizarRuta(sky->getCaraMasZ())},
            {"nz", EditorConfig::relativizarRuta(sky->getCaraMenosZ())},
        };
    } else if (auto* cubo = dynamic_cast<CubeCollider*>(comp)) {
        result["radio"] = cubo->getRadio();
        result["halfExtents"] = floats(cubo->getHalfExtents(), 3);
    } else if (auto* cam = dynamic_cast<CameraComponent*>(comp)) {
        result["fov"] = cam->getFov();
        result["near"] = cam->getNearPlane();
        result["far"] = cam->getFarPlane();
        result["projection"] = cam->getProjection() == CameraComponent::Projection::Orthographic
                                   ? "orthographic"
                                   : "perspective";
        result["orthoSize"] = cam->getOrthoSize();
        result["pintar"] = cam->getPintar();
    }
    // Todo lo que el catalogo del motor sabe leer, con el nombre y el formato
    // de texto que acepta scene.object.setcomponent (component.schema).
    if (const auto* propiedades =
            MotorInspeccion::CatalogoPropiedades::instancia().de(result.value("typeName", ""))) {
        nlohmann::json valores = nlohmann::json::object();
        for (const auto& propiedad : *propiedades) valores[propiedad.nombre] = propiedad.leer(comp);
        result["properties"] = std::move(valores);
    }

    return result;
}

nlohmann::json gameObjectJson(GameObject* obj) {
    nlohmann::json result;
    result["id"] = obj->getId();
    result["name"] = obj->inputName;
    result["tag"] = obj->getTag();
    result["active"] = obj->getState();

    // Transform local del objeto.
    if (auto* transform = obj->getComponent<Transform>()) {
        float* pos = transform->getTranslatef();
        float* rot = transform->getRotatef();
        float* scale = transform->getScalef();
        result["transform"] = {
            {"position", {pos[0], pos[1], pos[2]}},
            {"rotation", {rot[0], rot[1], rot[2], rot[3]}},
            {"scale", {scale[0], scale[1], scale[2]}}
        };
    }

    nlohmann::json components = nlohmann::json::array();
    if (auto* componentsList = obj->getComponents()) {
        if (!componentsList->isEmpty()) {
            auto* pos = componentsList->first();
            while (pos != nullptr) {
                components.push_back(componenteJson(pos->getElement()));
                pos = (pos != componentsList->last()) ? componentsList->next(pos) : nullptr;
            }
        }
    }
    result["components"] = std::move(components);

    nlohmann::json children = nlohmann::json::array();
    for (Entity* child : obj->getChildEntities()) {
        if (auto* go = dynamic_cast<GameObject*>(child)) {
            children.push_back(gameObjectJson(go));
        }
    }
    result["children"] = std::move(children);

    return result;
}

nlohmann::json sceneHierarchyJson(SceneRegistry* registry) {
    GameObject* root = registry->getRoot();
    if (!root) return nlohmann::json::array();

    nlohmann::json result = nlohmann::json::array();
    for (Entity* child : root->getChildEntities()) {
        if (auto* go = dynamic_cast<GameObject*>(child)) {
            result.push_back(gameObjectJson(go));
        }
    }
    return result;
}

GameObject* findObjectById(SceneRegistry* registry, int id) {
    if (id == 0) return registry->getRoot();
    GameObject* root = registry->getRoot();
    if (!root) return nullptr;

    // Búsqueda recursiva por id.
    std::function<GameObject*(GameObject*)> search = [&](GameObject* obj) -> GameObject* {
        if (obj->getId() == id) return obj;
        for (Entity* child : obj->getChildEntities()) {
            if (auto* go = dynamic_cast<GameObject*>(child)) {
                if (auto* found = search(go)) return found;
            }
        }
        return nullptr;
    };

    return search(root);
}

GameObject* findObjectByTag(SceneRegistry* registry, const std::string& tag) {
    GameObject* root = registry->getRoot();
    if (!root) return nullptr;

    std::function<GameObject*(GameObject*)> search = [&](GameObject* obj) -> GameObject* {
        if (obj->getTag() == tag) return obj;
        for (Entity* child : obj->getChildEntities()) {
            if (auto* go = dynamic_cast<GameObject*>(child)) {
                if (auto* found = search(go)) return found;
            }
        }
        return nullptr;
    };

    return search(root);
}

}  // namespace funshi
