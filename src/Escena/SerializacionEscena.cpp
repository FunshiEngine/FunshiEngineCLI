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
#include "Escena/ParametrosEfecto.h"
#include "Escena/SerializacionEscena.h"

#include <Objetos/Componentes/Efectos/EfectoPantalla.h>
#include <Configuracion/EditorConfig.h>
#include <Objetos/Componentes/Render/Color.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Audio/AudioSource.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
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
#include <unordered_map>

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

nlohmann::json valorCampoAJson(const ReflejoScripts::ValorCampo& v) {
    using Tag = ReflejoScripts::TagTipo;
    switch (v.tag) {
        case Tag::Entero:
            if (auto* p = std::get_if<int>(&v.contenido)) return *p;
            return 0;
        case Tag::Flotante:
            if (auto* p = std::get_if<float>(&v.contenido)) return *p;
            return 0.0f;
        case Tag::Doble:
            if (auto* p = std::get_if<double>(&v.contenido)) return *p;
            return 0.0;
        case Tag::Booleano:
            if (auto* p = std::get_if<bool>(&v.contenido)) return *p;
            return false;
        case Tag::Texto:
        case Tag::Objeto:
        case Tag::Componente:
            if (auto* p = std::get_if<std::string>(&v.contenido)) return *p;
            return "";
        case Tag::Vec3:
            if (auto* p = std::get_if<vec3>(&v.contenido)) return nlohmann::json::array({p->x, p->y, p->z});
            return nlohmann::json::array({0.0f, 0.0f, 0.0f});
        case Tag::Enteros:
            if (auto* p = std::get_if<std::vector<int>>(&v.contenido)) return *p;
            return nlohmann::json::array();
        case Tag::Flotantes:
            if (auto* p = std::get_if<std::vector<float>>(&v.contenido)) return *p;
            return nlohmann::json::array();
        case Tag::Dobles:
            if (auto* p = std::get_if<std::vector<double>>(&v.contenido)) return *p;
            return nlohmann::json::array();
        case Tag::Booleanos:
            if (auto* p = std::get_if<std::vector<bool>>(&v.contenido)) return *p;
            return nlohmann::json::array();
        case Tag::Textos:
        case Tag::Objetos:
            if (auto* p = std::get_if<std::vector<std::string>>(&v.contenido)) return *p;
            return nlohmann::json::array();
        case Tag::Vec3s: {
            nlohmann::json arr = nlohmann::json::array();
            if (auto* p = std::get_if<std::vector<vec3>>(&v.contenido)) {
                for (const auto& elem : *p) arr.push_back({elem.x, elem.y, elem.z});
            }
            return arr;
        }
        case Tag::Grupo: {
            nlohmann::json obj = nlohmann::json::object();
            if (auto* p = std::get_if<std::vector<ReflejoScripts::ValorCampo>>(&v.contenido)) {
                for (const auto& sub : *p) obj[sub.nombre] = valorCampoAJson(sub);
            }
            return obj;
        }
        case Tag::Grupos: {
            nlohmann::json arr = nlohmann::json::array();
            if (auto* p = std::get_if<std::vector<std::vector<ReflejoScripts::ValorCampo>>>(&v.contenido)) {
                for (const auto& grp : *p) {
                    nlohmann::json obj = nlohmann::json::object();
                    for (const auto& sub : grp) obj[sub.nombre] = valorCampoAJson(sub);
                    arr.push_back(std::move(obj));
                }
            }
            return arr;
        }
    }
    return nullptr;
}

}  // namespace

nlohmann::json componenteJson(Component* comp) {
    nlohmann::json result;
    result["type"] = typeid(*comp).name();
    result["typeName"] = nombreDeClase(typeid(*comp));

    if (auto* transform = dynamic_cast<Transform*>(comp)) {
        const float* pos = transform->getTranslatef();
        const float* rot = transform->getRotatef();
        const float* scale = transform->getScalef();
        result["position"] = {pos[0], pos[1], pos[2]};
        result["rotation"] = {rot[0], rot[1], rot[2], rot[3]};
        result["scale"] = {scale[0], scale[1], scale[2]};
    } else if (auto* script = dynamic_cast<Script*>(comp)) {
        result["scriptPath"] = EditorConfig::relativizarRuta(script->getPath());
        result["className"] = script->getNameClass();
        std::unordered_map<std::string, const ReflejoScripts::ValorCampo*> porNombre;
        for (const auto& val : script->obtenerValores()) {
            porNombre[val.nombre] = &val;
        }
        nlohmann::json campos = nlohmann::json::array();
        nlohmann::json mapaValores = nlohmann::json::object();
        const auto& defs = script->obtenerCampos();
        if (!defs.empty()) {
            for (const auto& def : defs) {
                nlohmann::json campo;
                campo["name"] = def.nombre;
                campo["type"] = static_cast<int>(def.tag);
                campo["typeName"] = ReflejoScripts::nombreDeTag(def.tag);
                auto itVal = porNombre.find(def.nombre);
                if (itVal != porNombre.end()) {
                    const nlohmann::json jv = valorCampoAJson(*itVal->second);
                    campo["value"] = jv;
                    mapaValores[def.nombre] = jv;
                }
                campos.push_back(std::move(campo));
            }
        } else {
            for (const auto& val : script->obtenerValores()) {
                nlohmann::json campo;
                campo["name"] = val.nombre;
                campo["type"] = static_cast<int>(val.tag);
                campo["typeName"] = ReflejoScripts::nombreDeTag(val.tag);
                const nlohmann::json jv = valorCampoAJson(val);
                campo["value"] = jv;
                mapaValores[val.nombre] = jv;
                campos.push_back(std::move(campo));
            }
        }
        result["serializeFields"] = std::move(campos);
        result["values"] = std::move(mapaValores);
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
    } else if (auto* canvas = dynamic_cast<Canvas*>(comp)) {
        const auto& d = canvas->datos();
        result["mode"] = d.modo;
        result["order"] = d.orden;
        result["scaleMode"] = d.modoEscalado;
        result["reference"] = floats(d.referencia, 2);
        result["match"] = d.mezcla;
        result["scaleFactor"] = d.factorFijo;
    } else if (auto* rt = dynamic_cast<RectTransformUI*>(comp)) {
        const auto& d = rt->datos();
        result["anchorMin"] = floats(d.anclaMin, 2);
        result["anchorMax"] = floats(d.anclaMax, 2);
        result["pivot"] = floats(d.pivote, 2);
        result["position"] = floats(d.posicion, 2);
        result["size"] = floats(d.tamano, 2);
    } else if (auto* panel = dynamic_cast<PanelUI*>(comp)) {
        result["color"] = floats(panel->datos().color, 4);
        result["blocksRaycasts"] = panel->datos().bloqueaRaton;
    } else if (auto* btn = dynamic_cast<BotonUI*>(comp)) {
        result["interactable"] = btn->datos().interactivo;
        result["normalColor"] = floats(btn->datos().colorNormal, 4);
        result["hoverColor"] = floats(btn->datos().colorSobre, 4);
        result["pressedColor"] = floats(btn->datos().colorPulsado, 4);
    } else if (auto* txt = dynamic_cast<TextoUI*>(comp)) {
        result["text"] = txt->datos().texto;
        result["fontSize"] = txt->datos().tamanoFuente;
        result["color"] = floats(txt->datos().color, 4);
        result["alignment"] = txt->datos().alineacion;
        result["wordWrap"] = txt->datos().ajustarLinea;
    } else if (auto* img = dynamic_cast<ImagenUI*>(comp)) {
        result["texture"] = EditorConfig::relativizarRuta(img->datos().rutaTextura);
        result["color"] = floats(img->datos().color, 4);
        result["blocksRaycasts"] = img->datos().bloqueaRaton;
    } else if (auto* grp = dynamic_cast<GrupoUI*>(comp)) {
        result["alpha"] = grp->datos().alfa;
        result["interactable"] = grp->datos().interactivo;
    } else if (auto* sl = dynamic_cast<DeslizadorUI*>(comp)) {
        result["value"] = sl->datos().valor;
        result["min"] = sl->datos().valorMin;
        result["max"] = sl->datos().valorMax;
        result["step"] = sl->datos().paso;
        result["interactable"] = sl->datos().interactivo;
        result["backgroundColor"] = floats(sl->datos().colorFondo, 4);
        result["fillColor"] = floats(sl->datos().colorRelleno, 4);
        result["handleColor"] = floats(sl->datos().colorPerilla, 4);
    } else if (auto* cb = dynamic_cast<CasillaUI*>(comp)) {
        result["checked"] = cb->datos().marcada;
        result["text"] = cb->datos().texto;
        result["fontSize"] = cb->datos().tamanoFuente;
        result["interactable"] = cb->datos().interactivo;
        result["backgroundColor"] = floats(cb->datos().colorFondo, 4);
        result["checkColor"] = floats(cb->datos().colorMarca, 4);
        result["textColor"] = floats(cb->datos().colorTexto, 4);
    } else if (auto* dd = dynamic_cast<DesplegableUI*>(comp)) {
        result["options"] = dd->datos().opciones;
        result["selectedIndex"] = dd->datos().indiceSeleccionado;
        result["fontSize"] = dd->datos().tamanoFuente;
        result["interactable"] = dd->datos().interactivo;
        result["backgroundColor"] = floats(dd->datos().colorFondo, 4);
        result["listColor"] = floats(dd->datos().colorLista, 4);
        result["textColor"] = floats(dd->datos().colorTexto, 4);
    } else if (auto* efecto = dynamic_cast<EfectoPantalla*>(comp)) {
        // Los valores escalares salen en properties (catalogo del motor).
        result["params"] = parametrosEfectoAJson(efecto->datos().parametros);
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
        const float* pos = transform->getTranslatef();
        const float* rot = transform->getRotatef();
        const float* scale = transform->getScalef();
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
