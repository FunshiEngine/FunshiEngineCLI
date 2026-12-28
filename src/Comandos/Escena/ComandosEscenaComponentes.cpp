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
// Alta, baja y listado de componentes de un objeto.
#include "Escena/ParametrosEfecto.h"
#include "Comandos/Escena/ComandosEscena.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Assets/AssetPath.h>

#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Grid.h>
#include <Objetos/Componentes/Escena/Light.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Interfaz/InterfaceComponent.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Materiales.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Render/Skybox.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Behaviour/ScriptRuntime.h>
#include <Behaviour/Reflection/BehaviourReflection.h>
#include <Objetos/Componentes/Render/Color.h>
#include <Objetos/Componentes/Audio/AudioSource.h>
#include <Objetos/Componentes/Audio/Musica.h>
#include <Objetos/Componentes/Colliders/EsfereCollider.h>
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/Colliders/MallaCollider.h>
#include <Objetos/Componentes/Colliders/TerrenoCollider.h>
#include <Objetos/Componentes/Colliders/TilemapCollider.h>
#include <Objetos/Componentes/Sombras/Sombras.h>
#include <Objetos/Componentes/Terreno/Terreno.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Objetos/Componentes/Juego2D/Animador2D.h>
#include <Objetos/Componentes/Juego2D/Tilemap.h>
#include <Objetos/Componentes/Efectos/AnimadorEsqueletico.h>
#include <Objetos/Componentes/Efectos/AnimadorTransform.h>
#include <Objetos/Componentes/Efectos/EfectoPantalla.h>
#include <Objetos/Componentes/Efectos/EmisorParticulas.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>

#include <filesystem>
#include <fstream>

#include "Comandos/Escena/ComandosEscenaCatalogo.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
namespace funshi {
// ---------------------------------------------------------------------------
// scene.object.addcomponent
// ---------------------------------------------------------------------------
// Agrega al objeto el componente que describen los argumentos (componentType
// y los suyos), o actualiza el que ya tiene si es de los que van uno por
// objeto. No guarda la escena. Éxito: {componentType, added, updated}.
ResultadoComando agregarComponenteAObjeto(GameObject* obj, nlohmann::json argumentos,
                                          const std::string& nombreProyecto) {
    const std::vector<RequisitoArg> requisitos = {
        {"componentType", true, nlohmann::json::value_t::string},
        {"loop", false, nlohmann::json::value_t::boolean},
        {"autoplay", false, nlohmann::json::value_t::boolean},
        {"espacial", false, nlohmann::json::value_t::boolean},
        {"replaceCollider", false, nlohmann::json::value_t::boolean},
        {"deferCompile", false, nlohmann::json::value_t::boolean},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }
    std::string componentType = argumentos["componentType"].get<std::string>();
    // Ruta de un script existente, con o sin extensión: ".cpp"/".java" si falta.
    const auto scriptExistente = [&](const std::string& ruta) -> std::string {
        for (const std::string& ext : {std::string(), std::string(".cpp"), std::string(".java")}) {
            const std::string candidata = ruta + ext;
            const std::string e = std::filesystem::path(candidata).extension().string();
            if ((e == ".cpp" || e == ".java") &&
                std::filesystem::is_regular_file(rutaAssetDeComponente(candidata, nombreProyecto))) {
                return candidata;
            }
        }
        return {};
    };
    // La ruta del script en componentType ("Scripts/Nave" o "Scripts/Nave.cpp"):
    // es un componente Script con ese fuente.
    if (componentType.find('/') != std::string::npos || componentType.find(".cpp") != std::string::npos ||
        componentType.find(".java") != std::string::npos) {
        const std::string ruta = scriptExistente(componentType);
        if (!ruta.empty()) {
            argumentos["value"] = ruta;
            componentType = "Script";
        }
    }
    if (componentType == "Script" && argumentos.contains("value") && argumentos["value"].is_string() &&
        std::filesystem::path(argumentos["value"].get<std::string>()).extension().empty()) {
        const std::string ruta = scriptExistente(argumentos["value"].get<std::string>());
        if (!ruta.empty()) argumentos["value"] = ruta;
    }
    for (const char* clave : {"volume", "masa"}) {
        if (argumentos.contains(clave) && !argumentos[clave].is_number()) {
            const std::string mensaje = std::string("args.") + clave + " debe ser un número";
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje,
                                          codigosSalida::kErrorUso);
        }
    }
    bool actualizado = false;  // el componente ya existía y se cambió

    if (componentType == "Script") {
        if (!argumentos.contains("value") || !argumentos["value"].is_string()) {
            registrarErrorUso("invalid_request", "Script requiere campo 'value' con scriptPath");
            return ResultadoComando::fallo("invalid_request", "Falta scriptPath",
                                          codigosSalida::kErrorUso);
        }
        const std::string fuente = rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto);
        std::error_code ecFuente;
        if (!std::filesystem::is_regular_file(fuente, ecFuente)) {
            const std::string mensaje = "No existe el script " + argumentos["value"].get<std::string>() +
                                        " en src/: créalo antes con project.src.create (script.list muestra los que hay)";
            registrarErrorUso("script_not_found", mensaje);
            return ResultadoComando::fallo("script_not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
        }
        auto* script = new Script();
        script->setDllPath(fuente);
        if (argumentos.contains("fields") && argumentos["fields"].is_object()) {
            auto& valores = script->obtenerValores();
            for (auto it = argumentos["fields"].begin(); it != argumentos["fields"].end(); ++it) {
                const std::string& campoNombre = it.key();
                const nlohmann::json& raw = it.value();
                const nlohmann::json& val =
                    (raw.is_object() && raw.contains("v")) ? raw["v"] : raw;
                const std::string tipoHint =
                    (raw.is_object() && raw.contains("type") && raw["type"].is_string())
                        ? raw["type"].get<std::string>()
                        : std::string();

                ReflejoScripts::ValorCampo vc;
                vc.nombre = campoNombre;
                bool okCampo = true;
                if (tipoHint == "int" || tipoHint == "entero") {
                    vc.tag = ReflejoScripts::TagTipo::Entero;
                    vc.contenido = val.is_number() ? static_cast<int>(val.get<double>()) : 0;
                } else if (tipoHint == "float" || tipoHint == "flotante") {
                    vc.tag = ReflejoScripts::TagTipo::Flotante;
                    vc.contenido = val.is_number() ? static_cast<float>(val.get<double>()) : 0.0f;
                } else if (tipoHint == "double" || tipoHint == "doble") {
                    vc.tag = ReflejoScripts::TagTipo::Doble;
                    vc.contenido = val.is_number() ? val.get<double>() : 0.0;
                } else if (tipoHint == "bool" || tipoHint == "booleano") {
                    vc.tag = ReflejoScripts::TagTipo::Booleano;
                    vc.contenido = val.is_boolean() ? val.get<bool>() : false;
                } else if (tipoHint == "string" || tipoHint == "texto") {
                    vc.tag = ReflejoScripts::TagTipo::Texto;
                    vc.contenido = val.is_string() ? val.get<std::string>() : val.dump();
                } else if (tipoHint == "object" || tipoHint == "objeto") {
                    vc.tag = ReflejoScripts::TagTipo::Objeto;
                    vc.contenido = val.is_string() ? val.get<std::string>() : std::string();
                } else if (tipoHint == "vec3") {
                    if (val.is_array() && val.size() >= 3 &&
                        val[0].is_number() && val[1].is_number() && val[2].is_number()) {
                        vc.tag = ReflejoScripts::TagTipo::Vec3;
                        vc.contenido = vec3{static_cast<float>(val[0].get<double>()),
                                            static_cast<float>(val[1].get<double>()),
                                            static_cast<float>(val[2].get<double>())};
                    } else {
                        okCampo = false;
                    }
                } else if (val.is_boolean()) {
                    vc.tag = ReflejoScripts::TagTipo::Booleano;
                    vc.contenido = val.get<bool>();
                } else if (val.is_number_integer()) {
                    vc.tag = ReflejoScripts::TagTipo::Entero;
                    vc.contenido = static_cast<int>(val.get<long long>());
                } else if (val.is_number()) {
                    vc.tag = ReflejoScripts::TagTipo::Flotante;
                    vc.contenido = static_cast<float>(val.get<double>());
                } else if (val.is_string()) {
                    vc.tag = ReflejoScripts::TagTipo::Texto;
                    vc.contenido = val.get<std::string>();
                } else if (val.is_array() && val.size() == 3 &&
                           val[0].is_number() && val[1].is_number() && val[2].is_number()) {
                    vc.tag = ReflejoScripts::TagTipo::Vec3;
                    vc.contenido = vec3{static_cast<float>(val[0].get<double>()),
                                        static_cast<float>(val[1].get<double>()),
                                        static_cast<float>(val[2].get<double>())};
                } else {
                    okCampo = false;
                }
                if (okCampo) {
                    bool reemplazado = false;
                    for (auto& prev : valores) {
                        if (prev.nombre == vc.nombre) {
                            prev = vc;
                            reemplazado = true;
                            break;
                        }
                    }
                    if (!reemplazado) valores.push_back(std::move(vc));
                }
            }
        }
        const bool deferCompile = argumentos.value("deferCompile", true);
        if (!deferCompile) {
            script->cargarSiNecesario();
        }
        obj->addComponent(std::unique_ptr<Component>(script));
    } else if (componentType == "Model") {
        if (!argumentos.contains("value") || !argumentos["value"].is_string()) {
            registrarErrorUso("invalid_request", "Model requiere campo 'value' con modelPath");
            return ResultadoComando::fallo("invalid_request", "Falta modelPath",
                                          codigosSalida::kErrorUso);
        }
        auto* model = new Model();
        model->setPath(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        obj->addComponent(std::unique_ptr<Component>(model));
    } else if (componentType == "Color") {
        auto* color = new Color();
        if (argumentos.contains("value") && argumentos["value"].is_array()) {
            const auto& arr = argumentos["value"];
            if (arr.size() >= 3) {
                color->setColor(static_cast<float>(arr[0].get<double>()),
                                static_cast<float>(arr[1].get<double>()),
                                static_cast<float>(arr[2].get<double>()));
            }
        }
        obj->addComponent(std::unique_ptr<Component>(color));
    } else if (componentType == "AudioSource") {
        auto* audio = new AudioSource();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            audio->setRutaClip(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("volume") && argumentos["volume"].is_number()) {
            audio->setVolume(static_cast<float>(argumentos["volume"].get<double>()));
        }
        audio->setLoop(argumentos.value("loop", false));
        audio->setReproduccionAutomatica(argumentos.value("autoplay", false));
        audio->setEspacial(argumentos.value("espacial", false));
        obj->addComponent(std::unique_ptr<Component>(audio));
    } else if (componentType == "Collider" || componentType == "EsfereCollider" ||
               componentType == "CubeCollider" || componentType == "MallaCollider" ||
               componentType == "TerrenoCollider") {
        nlohmann::json val = nlohmann::json::object();
        if (argumentos.contains("value") && argumentos["value"].is_object()) {
            val = argumentos["value"];
        } else if (argumentos.contains("value") && argumentos["value"].is_string()) {
            // Tolerar "esfera"/"cubo" o JSON serializado simple.
            const std::string s = argumentos["value"].get<std::string>();
            if (s == "esfera" || s == "cubo") val["tipo"] = s;
        }
        std::string tipo = val.value("tipo", std::string("esfera"));
        // El tipo del catalogo (EsfereCollider, CubeCollider...) ya dice la
        // forma; "Collider" la toma de value.tipo.
        if (componentType == "CubeCollider") tipo = "cubo";
        else if (componentType == "EsfereCollider") tipo = "esfera";
        else if (componentType == "MallaCollider") tipo = "malla";
        else if (componentType == "TerrenoCollider") tipo = "terreno";
        const bool esCubo = (tipo == "cubo" || tipo == "caja" || tipo == "box");
        const bool esMalla = (tipo == "malla" || tipo == "mesh");
        const bool esTerreno = (tipo == "terreno" || tipo == "terrain");
        const std::string tipoCanonico = esCubo ? "CubeCollider"
                                       : (esMalla ? "MallaCollider"
                                       : (esTerreno ? "TerrenoCollider" : "EsfereCollider"));
        // Para CubeCollider, 0.5 coincide 1:1 con mallas unitarias (1x1x1 en [-0.5, +0.5]).
        const double radioDefecto = esCubo ? 0.5 : 1.0;
        float radio = static_cast<float>(val.contains("radio")
                                             ? val["radio"].get<double>()
                                             : (argumentos.contains("radio") && argumentos["radio"].is_number()
                                                    ? argumentos["radio"].get<double>()
                                                    : radioDefecto));
        const bool tieneHalfExtents =
            (val.contains("halfExtents") && val["halfExtents"].is_array() && val["halfExtents"].size() >= 3) ||
            (argumentos.contains("halfExtents") && argumentos["halfExtents"].is_array() &&
             argumentos["halfExtents"].size() >= 3);
        const nlohmann::json& heArr =
            (val.contains("halfExtents") && val["halfExtents"].is_array() && val["halfExtents"].size() >= 3)
                ? val["halfExtents"]
                : (argumentos.contains("halfExtents") ? argumentos["halfExtents"] : nlohmann::json());
        const bool concava = val.value("concave", false) || argumentos.value("concave", false);
        const bool reemplazar = argumentos.value("replaceCollider", false);

        Transform* transform = obj->getComponent<Transform>();
        if (!transform) {
            registrarErrorUso("invalid_request", "El objeto no tiene Transform; no se puede agregar Collider");
            return ResultadoComando::fallo("invalid_request", "Falta Transform",
                                          codigosSalida::kErrorUso);
        }

        Collider* previo = obj->getComponent<Collider>();
        if (previo) {
            const std::string tipoPrevio = tipoComponenteNombre(previo);
            if (!reemplazar) {
                if (tipoPrevio == tipoCanonico) {
                    // Mismo tipo de collider: actualizar sus parametros in-place.
                    if (auto* c = dynamic_cast<CubeCollider*>(previo)) {
                        if (tieneHalfExtents) {
                            c->setHalfExtents(static_cast<float>(heArr[0].get<double>()),
                                              static_cast<float>(heArr[1].get<double>()),
                                              static_cast<float>(heArr[2].get<double>()));
                        } else if (val.contains("radio") || argumentos.contains("radio")) {
                            c->setHalfExtents(radio, radio, radio);
                        }
                    } else if (auto* m = dynamic_cast<MallaCollider*>(previo)) {
                        if (val.contains("concave") || argumentos.contains("concave")) {
                            m->setConcava(concava);
                        }
                    } else if (auto* s = dynamic_cast<EsfereCollider*>(previo)) {
                        if (val.contains("radio") || argumentos.contains("radio")) {
                            s->setRadio(radio);
                        }
                    }
                    if (RigidBody* rb = obj->getComponent<RigidBody>()) {
                        rb->syncGameObjectToPhysics(true);
                    }
                    actualizado = true;
                    componentType = tipoCanonico;
                } else {
                    const std::string msg =
                        "El objeto ya tiene un collider de tipo " + tipoPrevio +
                        " y solo admite uno. Pasa replaceCollider=true para reemplazarlo por " +
                        tipoCanonico + " o quitalo antes con scene.object.removecomponent.";
                    registrarErrorUso("collider_conflict", msg);
                    return ResultadoComando::fallo("collider_conflict", msg, codigosSalida::kErrorUso);
                }
            } else {
                // Reemplazo explicito: desacoplar RigidBody antes de liberar el collider previo.
                RigidBody* rb = obj->getComponent<RigidBody>();
                if (rb) rb->detachCollider();
                obj->deleteComponent(previo);
                previo = nullptr;
                actualizado = true;
            }
        }

        if (!previo) {
            Collider* collider = nullptr;
            if (esCubo) {
                if (tieneHalfExtents) {
                    collider = new CubeCollider(
                        static_cast<float>(heArr[0].get<double>()),
                        static_cast<float>(heArr[1].get<double>()),
                        static_cast<float>(heArr[2].get<double>()),
                        transform, obj);
                } else {
                    collider = new CubeCollider(radio, transform, obj);
                }
                componentType = "CubeCollider";
            } else if (esMalla) {
                auto* mallaCol = new MallaCollider(radio, transform, obj);
                if (concava) mallaCol->setConcava(true);
                collider = mallaCol;
                componentType = "MallaCollider";
            } else if (esTerreno) {
                collider = new TerrenoCollider(radio, transform, obj);
                componentType = "TerrenoCollider";
            } else {
                collider = new EsfereCollider(radio, transform, obj);
                componentType = "EsfereCollider";
            }
            obj->addComponent(std::unique_ptr<Component>(collider));
            if (RigidBody* rb = obj->getComponent<RigidBody>()) {
                rb->setCollider(collider);
            }
        }
    } else if (componentType == "RigidBody") {
        float masa = static_cast<float>(argumentos.contains("masa")
                                            ? argumentos["masa"].get<double>()
                                            : argumentos.value("mass", 1.0));
        Collider* collider = obj->getComponent<Collider>();
        if (!collider) {
            Transform* transform = obj->getComponent<Transform>();
            if (!transform) {
                registrarErrorUso("invalid_request", "El objeto no tiene Transform; no se puede agregar RigidBody");
                return ResultadoComando::fallo("invalid_request", "Falta Transform",
                                              codigosSalida::kErrorUso);
            }
            collider = new EsfereCollider(1.0f, transform, obj);
            obj->addComponent(std::unique_ptr<Component>(collider));
        }
        auto* rigidBody = new RigidBody(collider, masa);
        obj->addComponent(std::unique_ptr<Component>(rigidBody));
    } else if (componentType == "SpriteRenderer" || componentType == "Sprite") {
        // Un objeto se dibuja con un solo sprite: si ya tiene, se actualiza.
        SpriteRenderer* existente = obj->getComponent<SpriteRenderer>();
        actualizado = existente != nullptr;
        auto* sprite = existente ? existente : new SpriteRenderer();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            sprite->setRutaTextura(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("texture") && argumentos["texture"].is_string()) {
            sprite->setRutaTextura(rutaAssetDeComponente(argumentos["texture"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("tint") && argumentos["tint"].is_array() && argumentos["tint"].size() >= 4) {
            const auto& t = argumentos["tint"];
            sprite->setTint(static_cast<float>(t[0].get<double>()), static_cast<float>(t[1].get<double>()),
                            static_cast<float>(t[2].get<double>()), static_cast<float>(t[3].get<double>()));
        }
        if (argumentos.contains("size") && argumentos["size"].is_array() && argumentos["size"].size() >= 2) {
            const auto& s = argumentos["size"];
            sprite->setTamano(static_cast<float>(s[0].get<double>()), static_cast<float>(s[1].get<double>()));
        }
        // Region del spritesheet (u0, v0, u1, v1): con esto se usa una celda
        // sin duplicar la textura.
        if (argumentos.contains("uvRect") && argumentos["uvRect"].is_array() && argumentos["uvRect"].size() >= 4) {
            const auto& uv = argumentos["uvRect"];
            sprite->setUvRect(static_cast<float>(uv[0].get<double>()),
                              static_cast<float>(uv[1].get<double>()),
                              static_cast<float>(uv[2].get<double>()),
                              static_cast<float>(uv[3].get<double>()));
        }
        if (argumentos.contains("flipX") && argumentos["flipX"].is_boolean()) {
            sprite->setFlipX(argumentos["flipX"].get<bool>());
        }
        if (argumentos.contains("filter") && argumentos["filter"].is_string()) {
            const std::string f = argumentos["filter"].get<std::string>();
            if (f == "nearest" || f == "pixel" || f == "cercano") sprite->setFiltroCercano(true);
            else if (f == "linear" || f == "lineal") sprite->setFiltroCercano(false);
        } else if (argumentos.contains("nearestFilter") && argumentos["nearestFilter"].is_boolean()) {
            sprite->setFiltroCercano(argumentos["nearestFilter"].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(sprite));
        componentType = "SpriteRenderer";
    } else if (componentType == "Tilemap") {
        auto* tilemap = new Tilemap();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            tilemap->setRutaTileset(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("tileset") && argumentos["tileset"].is_string()) {
            tilemap->setRutaTileset(rutaAssetDeComponente(argumentos["tileset"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("layer") && argumentos["layer"].is_object()) {
            const auto& l = argumentos["layer"];
            const std::string nombre = l.value("name", std::string("Capa"));
            const int ancho = l.value("width", 0);
            const int alto = l.value("height", 0);
            const bool colision = l.value("collision", false);
            if (ancho > 0 && alto > 0) tilemap->agregarCapa(nombre, ancho, alto, colision);
        }
        obj->addComponent(std::unique_ptr<Component>(tilemap));
    } else if (componentType == "TilemapCollider") {
        Transform* transform = obj->getComponent<Transform>();
        if (!transform) {
            registrarErrorUso("invalid_request", "El objeto no tiene Transform; no se puede agregar TilemapCollider");
            return ResultadoComando::fallo("invalid_request", "Falta Transform",
                                          codigosSalida::kErrorUso);
        }
        auto* collider = new TilemapCollider(1.0f, transform, obj);
        obj->addComponent(std::unique_ptr<Component>(collider));
    } else if (componentType == "EmisorParticulas") {
        EmisorParticulas* existente = obj->getComponent<EmisorParticulas>();
        actualizado = existente != nullptr;
        auto* emisor = existente ? existente : new EmisorParticulas();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            emisor->setRutaPerfil(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("texture") && argumentos["texture"].is_string()) {
            emisor->setTexturaParticula(rutaAssetDeComponente(argumentos["texture"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("rate") && argumentos["rate"].is_number_integer()) {
            emisor->parametros().cantidadPorSegundo = argumentos["rate"].get<int>();
        }
        if (argumentos.contains("active") && argumentos["active"].is_boolean()) {
            emisor->setActiva(argumentos["active"].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(emisor));
    } else if (componentType == "EfectoPantalla") {
        // value: el shader del proyecto. params: reemplaza los parametros del
        // shader. Los demas campos van por setcomponent (component.schema).
        std::vector<funshi::escena::ParametroEfecto> parametros;
        if (argumentos.contains("params")) {
            std::string error;
            const auto resolver = [&](const std::string& ruta) {
                return rutaAssetDeComponente(ruta, nombreProyecto);
            };
            if (!leerParametrosEfecto(argumentos["params"], resolver, parametros, error)) {
                registrarErrorUso("invalid_request", error);
                return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
            }
        }
        EfectoPantalla* existente = obj->getComponent<EfectoPantalla>();
        actualizado = existente != nullptr;
        auto* efecto = existente ? existente : new EfectoPantalla();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            const std::string ruta = rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto);
            if (!std::filesystem::exists(ruta))
                registrarErrorOperacional("asset_not_found", "El shader no existe: " + ruta);
            efecto->datos().shader = ruta;
        }
        if (argumentos.contains("params")) efecto->datos().parametros = std::move(parametros);
        if (!existente) obj->addComponent(std::unique_ptr<Component>(efecto));
    } else if (componentType == "Animador2D") {
        Animador2D* existente = obj->getComponent<Animador2D>();
        actualizado = existente != nullptr;
        auto* anim = existente ? existente : new Animador2D();
        if (argumentos.contains("columns") && argumentos["columns"].is_number_integer()) {
            anim->setColumnas(argumentos["columns"].get<int>());
        }
        if (argumentos.contains("rows") && argumentos["rows"].is_number_integer()) {
            anim->setFilas(argumentos["rows"].get<int>());
        }
        if (argumentos.contains("fps") && argumentos["fps"].is_number()) {
            anim->setFps(static_cast<float>(argumentos["fps"].get<double>()));
        }
        if (argumentos.contains("loop") && argumentos["loop"].is_boolean()) {
            anim->setBucle(argumentos["loop"].get<bool>());
        }
        if (argumentos.contains("firstFrame") && argumentos["firstFrame"].is_number_integer()) {
            anim->setPrimerFrame(argumentos["firstFrame"].get<int>());
        }
        if (argumentos.contains("lastFrame") && argumentos["lastFrame"].is_number_integer()) {
            anim->setUltimoFrame(argumentos["lastFrame"].get<int>());
        }
        if (argumentos.contains("playing") && argumentos["playing"].is_boolean()) {
            anim->setReproduciendo(argumentos["playing"].get<bool>());
        }
        // Un animador recien creado (o con otro primer fotograma) arranca en
        // ese fotograma; onUpdate no avanza si esta pausado, asi que la region
        // UV se escribe ya para que el sprite no quede con la textura entera.
        if (!existente || argumentos.contains("firstFrame")) anim->reiniciar();
        if (!existente) obj->addComponent(std::unique_ptr<Component>(anim));
        sincronizarAnimador2D(obj);
    } else if (componentType == "AnimadorTransform") {
        AnimadorTransform* existente = obj->getComponent<AnimadorTransform>();
        actualizado = existente != nullptr;
        auto* anim = existente ? existente : new AnimadorTransform();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            anim->setRutaClip(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("speed") && argumentos["speed"].is_number()) {
            anim->setVelocidad(static_cast<float>(argumentos["speed"].get<double>()));
        }
        if (argumentos.contains("loop") && argumentos["loop"].is_boolean()) {
            anim->setBucle(argumentos["loop"].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(anim));
    } else if (componentType == "AnimadorEsqueletico") {
        AnimadorEsqueletico* existente = obj->getComponent<AnimadorEsqueletico>();
        actualizado = existente != nullptr;
        auto* anim = existente ? existente : new AnimadorEsqueletico();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            anim->setClipActivo(argumentos["value"].get<std::string>());
        }
        if (argumentos.contains("clip") && argumentos["clip"].is_string()) {
            anim->setClipActivo(argumentos["clip"].get<std::string>());
        }
        if (argumentos.contains("speed") && argumentos["speed"].is_number()) {
            anim->setVelocidad(static_cast<float>(argumentos["speed"].get<double>()));
        }
        if (argumentos.contains("loop") && argumentos["loop"].is_boolean()) {
            anim->setBucle(argumentos["loop"].get<bool>());
        }
        if (argumentos.contains("ignoreRootMotion") && argumentos["ignoreRootMotion"].is_boolean()) {
            anim->setIgnorarRootMotion(argumentos["ignoreRootMotion"].get<bool>());
        }
        if (argumentos.contains("hiddenBones") && argumentos["hiddenBones"].is_string()) {
            anim->setHuesosOcultos(argumentos["hiddenBones"].get<std::string>());
        }
        if (argumentos.contains("hideBonesInShadows") && argumentos["hideBonesInShadows"].is_boolean()) {
            anim->setOcultarHuesosEnSombras(argumentos["hideBonesInShadows"].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(anim));
    } else if (componentType == "Light") {
        Light* existente = obj->getComponent<Light>();
        actualizado = existente != nullptr;
        auto* luz = existente ? existente : new Light();
        const char* claveLuz = argumentos.contains("lightType") ? "lightType" : "type";
        if (argumentos.contains(claveLuz) && argumentos[claveLuz].is_string()) {
            const std::string t = argumentos[claveLuz].get<std::string>();
            if (t == "point" || t == "Point" || t == "Punto" || t == "punto") luz->setType(LightType::POINT);
            else if (t == "spot" || t == "Spot" || t == "Foco" || t == "foco") luz->setType(LightType::SPOT);
            else luz->setType(LightType::DIRECTIONAL);
        }
        auto leerRgb = [&](const char* k, float out[3]) {
            if (!argumentos.contains(k) || !argumentos[k].is_array() || argumentos[k].size() < 3) return false;
            out[0] = static_cast<float>(argumentos[k][0].get<double>());
            out[1] = static_cast<float>(argumentos[k][1].get<double>());
            out[2] = static_cast<float>(argumentos[k][2].get<double>());
            return true;
        };
        float rgb[3];
        if (leerRgb("ambient", rgb)) luz->setAmbient(rgb[0], rgb[1], rgb[2]);
        if (leerRgb("diffuse", rgb)) luz->setDiffuse(rgb[0], rgb[1], rgb[2]);
        if (leerRgb("specular", rgb)) luz->setSpecular(rgb[0], rgb[1], rgb[2]);
        if (argumentos.contains("attenuation") && argumentos["attenuation"].is_array() &&
            argumentos["attenuation"].size() >= 3) {
            luz->setAttenuation(static_cast<float>(argumentos["attenuation"][0].get<double>()),
                                static_cast<float>(argumentos["attenuation"][1].get<double>()),
                                static_cast<float>(argumentos["attenuation"][2].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(luz));
    } else if (componentType == "Material") {
        Material* existente = obj->getComponent<Material>();
        actualizado = existente != nullptr;
        auto* mat = existente ? existente : new Material();
        auto leerRgb = [&](const char* k, float out[3]) {
            if (!argumentos.contains(k) || !argumentos[k].is_array() || argumentos[k].size() < 3) return false;
            out[0] = static_cast<float>(argumentos[k][0].get<double>());
            out[1] = static_cast<float>(argumentos[k][1].get<double>());
            out[2] = static_cast<float>(argumentos[k][2].get<double>());
            return true;
        };
        float rgb[3];
        if (leerRgb("ambient", rgb)) mat->setAmbient(rgb[0], rgb[1], rgb[2]);
        if (leerRgb("diffuse", rgb)) mat->setDiffuse(rgb[0], rgb[1], rgb[2]);
        if (leerRgb("specular", rgb)) mat->setSpecular(rgb[0], rgb[1], rgb[2]);
        if (leerRgb("emission", rgb)) mat->setEmission(rgb[0], rgb[1], rgb[2]);
        if (argumentos.contains("shininess") && argumentos["shininess"].is_number()) {
            mat->setShininess(static_cast<float>(argumentos["shininess"].get<double>()));
        }
        if (argumentos.contains("materialPrefix") && argumentos["materialPrefix"].is_string()) {
            const std::string pref = argumentos["materialPrefix"].get<std::string>();
            mat->setDiffuseMapPath(rutaAssetDeComponente(pref + "_diffuse.png", nombreProyecto));
            mat->setNormalMapPath(rutaAssetDeComponente(pref + "_normal.png", nombreProyecto));
            mat->setSpecularMapPath(rutaAssetDeComponente(pref + "_specular.png", nombreProyecto));
        }
        if (argumentos.contains("diffuseMap") && argumentos["diffuseMap"].is_string()) {
            mat->setDiffuseMapPath(rutaAssetDeComponente(argumentos["diffuseMap"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("normalMap") && argumentos["normalMap"].is_string()) {
            mat->setNormalMapPath(rutaAssetDeComponente(argumentos["normalMap"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("specularMap") && argumentos["specularMap"].is_string()) {
            mat->setSpecularMapPath(rutaAssetDeComponente(argumentos["specularMap"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("emissionMap") && argumentos["emissionMap"].is_string()) {
            mat->setEmissionMapPath(rutaAssetDeComponente(argumentos["emissionMap"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("uvScale") && argumentos["uvScale"].is_array() && argumentos["uvScale"].size() >= 2) {
            mat->setUvScale(static_cast<float>(argumentos["uvScale"][0].get<double>()),
                            static_cast<float>(argumentos["uvScale"][1].get<double>()));
        }
        if (argumentos.contains("uvOffset") && argumentos["uvOffset"].is_array() && argumentos["uvOffset"].size() >= 2) {
            mat->setUvOffset(static_cast<float>(argumentos["uvOffset"][0].get<double>()),
                             static_cast<float>(argumentos["uvOffset"][1].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(mat));
    } else if (componentType == "Materiales") {
        Materiales* existente = obj->getComponent<Materiales>();
        actualizado = existente != nullptr;
        auto* mats = existente ? existente : new Materiales();
        if (argumentos.contains("regions") && argumentos["regions"].is_object()) {
            for (auto it = argumentos["regions"].begin(); it != argumentos["regions"].end(); ++it) {
                if (!it.value().is_object()) continue;
                const std::string regNombre = it.key();
                mats->agregarRegion(regNombre);
                Material* m = mats->materialDe(regNombre);
                if (!m) continue;
                const auto& jr = it.value();
                auto leerRgbR = [&](const char* k, float out[3]) {
                    if (!jr.contains(k) || !jr[k].is_array() || jr[k].size() < 3) return false;
                    out[0] = static_cast<float>(jr[k][0].get<double>());
                    out[1] = static_cast<float>(jr[k][1].get<double>());
                    out[2] = static_cast<float>(jr[k][2].get<double>());
                    return true;
                };
                float rgb[3];
                if (leerRgbR("ambient", rgb)) m->setAmbient(rgb[0], rgb[1], rgb[2]);
                if (leerRgbR("diffuse", rgb)) m->setDiffuse(rgb[0], rgb[1], rgb[2]);
                if (leerRgbR("specular", rgb)) m->setSpecular(rgb[0], rgb[1], rgb[2]);
                if (leerRgbR("emission", rgb)) m->setEmission(rgb[0], rgb[1], rgb[2]);
                if (jr.contains("shininess") && jr["shininess"].is_number())
                    m->setShininess(static_cast<float>(jr["shininess"].get<double>()));
                if (jr.contains("materialPrefix") && jr["materialPrefix"].is_string()) {
                    const std::string pref = jr["materialPrefix"].get<std::string>();
                    m->setDiffuseMapPath(rutaAssetDeComponente(pref + "_diffuse.png", nombreProyecto));
                    m->setNormalMapPath(rutaAssetDeComponente(pref + "_normal.png", nombreProyecto));
                    m->setSpecularMapPath(rutaAssetDeComponente(pref + "_specular.png", nombreProyecto));
                }
                if (jr.contains("diffuseMap") && jr["diffuseMap"].is_string())
                    m->setDiffuseMapPath(rutaAssetDeComponente(jr["diffuseMap"].get<std::string>(), nombreProyecto));
                if (jr.contains("normalMap") && jr["normalMap"].is_string())
                    m->setNormalMapPath(rutaAssetDeComponente(jr["normalMap"].get<std::string>(), nombreProyecto));
                if (jr.contains("specularMap") && jr["specularMap"].is_string())
                    m->setSpecularMapPath(rutaAssetDeComponente(jr["specularMap"].get<std::string>(), nombreProyecto));
                if (jr.contains("uvScale") && jr["uvScale"].is_array() && jr["uvScale"].size() >= 2)
                    m->setUvScale(static_cast<float>(jr["uvScale"][0].get<double>()),
                                  static_cast<float>(jr["uvScale"][1].get<double>()));
            }
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(mats));
    } else if (componentType == "Skybox") {
        Skybox* existente = obj->getComponent<Skybox>();
        actualizado = existente != nullptr;
        auto* sky = existente ? existente : new Skybox();
        if (argumentos.contains("prefix") && argumentos["prefix"].is_string()) {
            const std::string pref = argumentos["prefix"].get<std::string>();
            sky->setCaraMasX(rutaAssetDeComponente(pref + "_px.png", nombreProyecto));
            sky->setCaraMenosX(rutaAssetDeComponente(pref + "_nx.png", nombreProyecto));
            sky->setCaraMasY(rutaAssetDeComponente(pref + "_py.png", nombreProyecto));
            sky->setCaraMenosY(rutaAssetDeComponente(pref + "_ny.png", nombreProyecto));
            sky->setCaraMasZ(rutaAssetDeComponente(pref + "_pz.png", nombreProyecto));
            sky->setCaraMenosZ(rutaAssetDeComponente(pref + "_nz.png", nombreProyecto));
        }
        if (argumentos.contains("px") && argumentos["px"].is_string())
            sky->setCaraMasX(rutaAssetDeComponente(argumentos["px"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("nx") && argumentos["nx"].is_string())
            sky->setCaraMenosX(rutaAssetDeComponente(argumentos["nx"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("py") && argumentos["py"].is_string())
            sky->setCaraMasY(rutaAssetDeComponente(argumentos["py"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("ny") && argumentos["ny"].is_string())
            sky->setCaraMenosY(rutaAssetDeComponente(argumentos["ny"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("pz") && argumentos["pz"].is_string())
            sky->setCaraMasZ(rutaAssetDeComponente(argumentos["pz"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("nz") && argumentos["nz"].is_string())
            sky->setCaraMenosZ(rutaAssetDeComponente(argumentos["nz"].get<std::string>(), nombreProyecto));
        if (argumentos.contains("visible") && argumentos["visible"].is_boolean())
            sky->setVisible(argumentos["visible"].get<bool>());
        if (argumentos.contains("fogEnabled") && argumentos["fogEnabled"].is_boolean())
            sky->setFogEnabled(argumentos["fogEnabled"].get<bool>());
        if (argumentos.contains("fogColor") && argumentos["fogColor"].is_array() && argumentos["fogColor"].size() >= 3) {
            sky->setFogColor(static_cast<float>(argumentos["fogColor"][0].get<double>()),
                             static_cast<float>(argumentos["fogColor"][1].get<double>()),
                             static_cast<float>(argumentos["fogColor"][2].get<double>()));
        }
        if (argumentos.contains("fogStart") && argumentos["fogStart"].is_number())
            sky->setFogStart(static_cast<float>(argumentos["fogStart"].get<double>()));
        if (argumentos.contains("fogEnd") && argumentos["fogEnd"].is_number())
            sky->setFogEnd(static_cast<float>(argumentos["fogEnd"].get<double>()));
        if (!existente) obj->addComponent(std::unique_ptr<Component>(sky));
    } else if (componentType == "Canvas") {
        Canvas* existente = obj->getComponent<Canvas>();
        actualizado = existente != nullptr;
        auto* canvas = existente ? existente : new Canvas();
        if (argumentos.contains("orden") && argumentos["orden"].is_number_integer())
            canvas->datos().orden = argumentos["orden"].get<int>();
        if (!existente) obj->addComponent(std::unique_ptr<Component>(canvas));
    } else if (componentType == "RectTransformUI") {
        actualizado = obj->getComponent<RectTransformUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<RectTransformUI>());
    } else if (componentType == "ImagenUI") {
        actualizado = obj->getComponent<ImagenUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<ImagenUI>());
    } else if (componentType == "PanelUI") {
        actualizado = obj->getComponent<PanelUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<PanelUI>());
    } else if (componentType == "TextoUI") {
        actualizado = obj->getComponent<TextoUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<TextoUI>());
    } else if (componentType == "BotonUI") {
        actualizado = obj->getComponent<BotonUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<BotonUI>());
    } else if (componentType == "GrupoUI") {
        actualizado = obj->getComponent<GrupoUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<GrupoUI>());
    } else if (componentType == "DeslizadorUI") {
        actualizado = obj->getComponent<DeslizadorUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<DeslizadorUI>());
    } else if (componentType == "CasillaUI") {
        actualizado = obj->getComponent<CasillaUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<CasillaUI>());
    } else if (componentType == "DesplegableUI") {
        actualizado = obj->getComponent<DesplegableUI>() != nullptr;
        if (!actualizado) obj->addComponent(std::make_unique<DesplegableUI>());
    } else if (componentType == "UIComponent" || componentType == "InterfazGrafica") {
        // UIComponent fue retirado en el motor v0.6.32+ en favor de Canvas e
        // InterfazGrafica: se respalda con una capa nativa de InterfazGrafica
        // para conservar compatibilidad de comandos scene.ui.* y serializacion.
        InterfazGrafica* existente = obj->getComponent<InterfazGrafica>();
        actualizado = existente != nullptr;
        auto* ig = existente ? existente : new InterfazGrafica();
        if (argumentos.contains("active") && argumentos["active"].is_boolean()) {
            ig->setActiva(argumentos["active"].get<bool>());
        }
        if (argumentos.contains("z") && argumentos["z"].is_number()) {
            ig->setZ(static_cast<float>(argumentos["z"].get<double>()));
        }
        if (argumentos.contains("widgets") && argumentos["widgets"].is_array() &&
            !argumentos["widgets"].empty()) {
            CapaInterfaz* capaNativa = nullptr;
            for (CapaInterfaz& c : ig->capas()) {
                if (c.tipo == TipoCapaInterfaz::Nativa) {
                    capaNativa = &c;
                    break;
                }
            }
            if (!capaNativa) {
                capaNativa = &ig->agregarCapaNativa("__auto_nativa", 0.0f);
            }
            auto parseAncla = [](const std::string& a) {
                if (a == "top_center" || a == "ArribaCentro") return AnclaUI::ArribaCentro;
                if (a == "top_right" || a == "ArribaDerecha") return AnclaUI::ArribaDerecha;
                if (a == "mid_left" || a == "MedioIzquierda") return AnclaUI::MedioIzquierda;
                if (a == "center" || a == "Centro") return AnclaUI::Centro;
                if (a == "mid_right" || a == "MedioDerecha") return AnclaUI::MedioDerecha;
                if (a == "bottom_left" || a == "AbajoIzquierda") return AnclaUI::AbajoIzquierda;
                if (a == "bottom_center" || a == "AbajoCentro") return AnclaUI::AbajoCentro;
                if (a == "bottom_right" || a == "AbajoDerecha") return AnclaUI::AbajoDerecha;
                return AnclaUI::ArribaIzquierda;
            };
            for (const auto& jw : argumentos["widgets"]) {
                if (!jw.is_object()) continue;
                WidgetUI w;
                w.id = jw.value("id", std::string());
                const std::string t = jw.value("type", std::string("label"));
                if (t == "panel") w.tipo = TipoWidgetUI::Panel;
                else if (t == "image") w.tipo = TipoWidgetUI::Imagen;
                else if (t == "button") w.tipo = TipoWidgetUI::Boton;
                else w.tipo = TipoWidgetUI::Etiqueta;
                w.ancla = parseAncla(jw.value("anchor", std::string("top_left")));
                if (jw.contains("offset") && jw["offset"].is_array() && jw["offset"].size() >= 2) {
                    w.desplazamiento = {static_cast<float>(jw["offset"][0].get<double>()),
                                        static_cast<float>(jw["offset"][1].get<double>())};
                }
                if (jw.contains("size") && jw["size"].is_array() && jw["size"].size() >= 2) {
                    w.tamano = {static_cast<float>(jw["size"][0].get<double>()),
                                static_cast<float>(jw["size"][1].get<double>())};
                }
                auto leerColor = [&](const char* k, ColorUI& out) {
                    if (!jw.contains(k) || !jw[k].is_array() || jw[k].size() < 3) return;
                    out.r = static_cast<float>(jw[k][0].get<double>());
                    out.g = static_cast<float>(jw[k][1].get<double>());
                    out.b = static_cast<float>(jw[k][2].get<double>());
                    out.a = jw[k].size() >= 4 ? static_cast<float>(jw[k][3].get<double>()) : 1.0f;
                };
                leerColor("color", w.color);
                leerColor("textColor", w.colorTexto);
                w.texto = jw.value("text", std::string());
                if (jw.contains("texture") && jw["texture"].is_string()) {
                    w.rutaTextura = rutaAssetDeComponente(jw["texture"].get<std::string>(), nombreProyecto);
                }
                w.tamanoTexto = static_cast<float>(jw.value("fontSize", 18.0));
                w.visible = jw.value("visible", true);
                capaNativa->lienzoNativo.agregar(std::move(w));
            }
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(ig));
    } else if (componentType == "Camera" || componentType == "CameraComponent") {
        CameraComponent* existente = obj->getComponent<CameraComponent>();
        actualizado = existente != nullptr;
        auto* cam = existente ? existente : new CameraComponent();
        if (argumentos.contains("projection")) {
            const auto& p = argumentos["projection"];
            bool ortografica = false;
            bool conocida = false;
            if (p.is_number_integer()) {
                ortografica = p.get<int>() != 0;
                conocida = true;
            } else if (p.is_string()) {
                const std::string t = p.get<std::string>();
                ortografica = t == "orthographic" || t == "Orthographic" || t == "ortho" ||
                              t == "Ortografica" || t == "ortografica" ||
                              t == "Ortográfica" || t == "ortográfica";
                conocida = ortografica || t == "perspective" || t == "Perspective" ||
                           t == "perspectiva" || t == "Perspectiva";
            }
            if (conocida) {
                cam->setProjection(ortografica ? CameraComponent::Projection::Orthographic
                                               : CameraComponent::Projection::Perspective);
            }
        }
        if (argumentos.contains("orthoSize") && argumentos["orthoSize"].is_number()) {
            const float valor = static_cast<float>(argumentos["orthoSize"].get<double>());
            if (valor > 0.0f) cam->setOrthoSize(valor);
        }
        if (argumentos.contains("fov") && argumentos["fov"].is_number()) {
            cam->setFov(static_cast<float>(argumentos["fov"].get<double>()));
        }
        const char* claveCerca = argumentos.contains("nearPlane") ? "nearPlane" : "near";
        if (argumentos.contains(claveCerca) && argumentos[claveCerca].is_number()) {
            cam->setNearPlane(static_cast<float>(argumentos[claveCerca].get<double>()));
        }
        const char* claveLejos = argumentos.contains("farPlane") ? "farPlane" : "far";
        if (argumentos.contains(claveLejos) && argumentos[claveLejos].is_number()) {
            cam->setFarPlane(static_cast<float>(argumentos[claveLejos].get<double>()));
        }
        if (argumentos.contains("speed") && argumentos["speed"].is_number()) {
            cam->setSpeed(static_cast<float>(argumentos["speed"].get<double>()));
        }
        if (argumentos.contains("pintar") && argumentos["pintar"].is_boolean()) {
            cam->setPintar(argumentos["pintar"].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(cam));
        componentType = "CameraComponent";
    } else if (componentType == "Interface" || componentType == "InterfaceComponent") {
        // Interfaz HTML del jugador (HUD): una por objeto.
        InterfaceComponent* existente = obj->getComponent<InterfaceComponent>();
        actualizado = existente != nullptr;
        auto* interfaz = existente ? existente : new InterfaceComponent();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            interfaz->setRutaHtml(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        } else if (argumentos.contains("html") && argumentos["html"].is_string()) {
            interfaz->setRutaHtml(rutaAssetDeComponente(argumentos["html"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("active") && argumentos["active"].is_boolean()) {
            interfaz->setActivo(argumentos["active"].get<bool>());
        }
        if (argumentos.contains("anchor") && argumentos["anchor"].is_string()) {
            const std::string a = argumentos["anchor"].get<std::string>();
            AnclaInterfaz ancla = AnclaInterfaz::Centro;
            if (a == "top_left" || a == "ArribaIzquierda") ancla = AnclaInterfaz::ArribaIzquierda;
            else if (a == "top_center" || a == "ArribaCentro") ancla = AnclaInterfaz::ArribaCentro;
            else if (a == "top_right" || a == "ArribaDerecha") ancla = AnclaInterfaz::ArribaDerecha;
            else if (a == "mid_left" || a == "MedioIzquierda") ancla = AnclaInterfaz::MedioIzquierda;
            else if (a == "center" || a == "Centro") ancla = AnclaInterfaz::Centro;
            else if (a == "mid_right" || a == "MedioDerecha") ancla = AnclaInterfaz::MedioDerecha;
            else if (a == "bottom_left" || a == "AbajoIzquierda") ancla = AnclaInterfaz::AbajoIzquierda;
            else if (a == "bottom_center" || a == "AbajoCentro") ancla = AnclaInterfaz::AbajoCentro;
            else if (a == "bottom_right" || a == "AbajoDerecha") ancla = AnclaInterfaz::AbajoDerecha;
            interfaz->setAncla(ancla);
        }
        if (argumentos.contains("offset") && argumentos["offset"].is_array() && argumentos["offset"].size() >= 2) {
            interfaz->setDesplazamiento({static_cast<float>(argumentos["offset"][0].get<double>()),
                                         static_cast<float>(argumentos["offset"][1].get<double>())});
        }
        if (argumentos.contains("autoSize") && argumentos["autoSize"].is_boolean()) {
            interfaz->setTamanoAuto(argumentos["autoSize"].get<bool>());
        }
        if (argumentos.contains("size") && argumentos["size"].is_array() && argumentos["size"].size() >= 2) {
            interfaz->setTamano({static_cast<float>(argumentos["size"][0].get<double>()),
                                 static_cast<float>(argumentos["size"][1].get<double>())});
        }
        if (argumentos.contains("z") && argumentos["z"].is_number()) {
            interfaz->setZ(static_cast<float>(argumentos["z"].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(interfaz));
        componentType = "InterfaceComponent";
    } else if (componentType == "Grid") {
        Grid* existente = obj->getComponent<Grid>();
        actualizado = existente != nullptr;
        auto* grilla = existente ? existente : new Grid();
        if (argumentos.contains("visible") && argumentos["visible"].is_boolean()) {
            grilla->setVisible(argumentos["visible"].get<bool>());
        }
        auto leerRgb = [&](const char* k, float out[3]) {
            if (!argumentos.contains(k) || !argumentos[k].is_array() || argumentos[k].size() < 3) return false;
            out[0] = static_cast<float>(argumentos[k][0].get<double>());
            out[1] = static_cast<float>(argumentos[k][1].get<double>());
            out[2] = static_cast<float>(argumentos[k][2].get<double>());
            return true;
        };
        float rgb[3];
        if (leerRgb("color", rgb)) grilla->setColor(rgb[0], rgb[1], rgb[2]);
        const char* claveTam = argumentos.contains("tam") ? "tam" : "size";
        if (argumentos.contains(claveTam) && argumentos[claveTam].is_number()) {
            grilla->setTam(static_cast<float>(argumentos[claveTam].get<double>()));
        }
        const char* claveSep = argumentos.contains("separation") ? "separation"
                              : argumentos.contains("separacion") ? "separacion"
                                                                  : "spacing";
        if (argumentos.contains(claveSep) && argumentos[claveSep].is_number()) {
            grilla->setSeparacion(static_cast<float>(argumentos[claveSep].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(grilla));
    } else if (componentType == "Musica") {
        Musica* existente = obj->getComponent<Musica>();
        actualizado = existente != nullptr;
        auto* musica = existente ? existente : new Musica();
        auto leerPistas = [&](const nlohmann::json& valor) {
            std::vector<std::string> pistas;
            if (valor.is_string()) {
                pistas.push_back(rutaAssetDeComponente(valor.get<std::string>(), nombreProyecto));
            } else if (valor.is_array()) {
                for (const auto& p : valor) {
                    if (p.is_string()) {
                        pistas.push_back(rutaAssetDeComponente(p.get<std::string>(), nombreProyecto));
                    }
                }
            }
            if (!pistas.empty()) musica->setRutas(std::move(pistas));
        };
        if (argumentos.contains("value")) leerPistas(argumentos["value"]);
        if (argumentos.contains("tracks")) leerPistas(argumentos["tracks"]);
        if (argumentos.contains("volume") && argumentos["volume"].is_number()) {
            musica->setVolume(static_cast<float>(argumentos["volume"].get<double>()));
        }
        const char* claveFundido = argumentos.contains("fade") ? "fade" : "duracionFundido";
        if (argumentos.contains(claveFundido) && argumentos[claveFundido].is_number()) {
            musica->setDuracionFundido(static_cast<float>(argumentos[claveFundido].get<double>()));
        }
        const char* claveAuto = argumentos.contains("autoplay") ? "autoplay" : "reproduccionAutomatica";
        if (argumentos.contains(claveAuto) && argumentos[claveAuto].is_boolean()) {
            musica->setReproduccionAutomatica(argumentos[claveAuto].get<bool>());
        }
        const char* claveRepetir = argumentos.contains("loop") ? "loop" : "repetirLista";
        if (argumentos.contains(claveRepetir) && argumentos[claveRepetir].is_boolean()) {
            musica->setRepetirLista(argumentos[claveRepetir].get<bool>());
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(musica));
    } else if (componentType == "Terreno") {
        Terreno* existente = obj->getComponent<Terreno>();
        actualizado = existente != nullptr;
        auto* terreno = existente ? existente : new Terreno();
        if (argumentos.contains("value") && argumentos["value"].is_string()) {
            terreno->setRutaDatos(rutaAssetDeComponente(argumentos["value"].get<std::string>(), nombreProyecto));
        } else if (argumentos.contains("path") && argumentos["path"].is_string()) {
            terreno->setRutaDatos(rutaAssetDeComponente(argumentos["path"].get<std::string>(), nombreProyecto));
        }
        if (argumentos.contains("size") && argumentos["size"].is_array() && argumentos["size"].size() >= 3) {
            terreno->setTamano(static_cast<float>(argumentos["size"][0].get<double>()),
                               static_cast<float>(argumentos["size"][1].get<double>()),
                               static_cast<float>(argumentos["size"][2].get<double>()));
        }
        if (argumentos.contains("detailDistance") && argumentos["detailDistance"].is_number()) {
            terreno->setDistanciaDetalle(static_cast<float>(argumentos["detailDistance"].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(terreno));
    } else if (componentType == "Sombras") {
        if (!obj->getComponent<Light>()) {
            registrarErrorUso("invalid_request", "Sombras necesita que el objeto tenga una Light");
            return ResultadoComando::fallo("invalid_request", "Falta Light",
                                          codigosSalida::kErrorUso);
        }
        Sombras* existente = obj->getComponent<Sombras>();
        actualizado = existente != nullptr;
        auto* sombras = existente ? existente : new Sombras();
        const char* claveActivo = argumentos.contains("enabled") ? "enabled" : "active";
        if (argumentos.contains(claveActivo) && argumentos[claveActivo].is_boolean()) {
            sombras->setActivado(argumentos[claveActivo].get<bool>());
        }
        if (argumentos.contains("resolution") && argumentos["resolution"].is_number_integer()) {
            sombras->setResolucion(argumentos["resolution"].get<int>());
        }
        if (argumentos.contains("bias") && argumentos["bias"].is_number()) {
            sombras->setSesgo(static_cast<float>(argumentos["bias"].get<double>()));
        }
        if (argumentos.contains("strength") && argumentos["strength"].is_number()) {
            sombras->setFuerza(static_cast<float>(argumentos["strength"].get<double>()));
        }
        if (argumentos.contains("radius") && argumentos["radius"].is_number()) {
            sombras->setRadio(static_cast<float>(argumentos["radius"].get<double>()));
        }
        if (argumentos.contains("distance") && argumentos["distance"].is_number()) {
            sombras->setDistancia(static_cast<float>(argumentos["distance"].get<double>()));
        }
        if (!existente) obj->addComponent(std::unique_ptr<Component>(sombras));
    } else {
        std::string mensaje = "Tipo de componente no soportado para agregar: " + componentType;
        registrarErrorUso("unsupported", mensaje);
        return ResultadoComando::fallo("unsupported", mensaje, codigosSalida::kErrorUso);
    }

    obj->setDirty(true);
    return ResultadoComando::exito({
        {"componentType", componentType},
        {"added", !actualizado},
        {"updated", actualizado}
    });
}

ResultadoComando escenaObjetoAddComponente(const nlohmann::json& argumentosIn) {
    // Con una lista de componentes (o de ids) es el lote.
    if (argumentosIn.is_object() && !argumentosIn.contains("componentType") &&
        ((argumentosIn.contains("components") && argumentosIn["components"].is_array()) ||
         (argumentosIn.contains("ids") && argumentosIn["ids"].is_array()))) {
        return escenaObjetoAgregarComponentes(argumentosIn);
    }
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    std::string errorValidacion;
    if (!validarArgumentos(argumentos, {{"id", true, nlohmann::json::value_t::number_unsigned},
                                        {"componentType", true, nlohmann::json::value_t::string}},
                           errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }
    const int id = static_cast<int>(argumentos["id"].get<unsigned>());

    ContextoEscena contexto(nombreProyecto);
    GameObject* obj = findObjectById(&contexto.registro(), id);
    if (!obj) {
        registrarErrorOperacional("not_found", "Objeto no encontrado: " + std::to_string(id));
        return ResultadoComando::fallo("not_found", "Objeto no encontrado",
                                      codigosSalida::kRecursoNoEncontrado);
    }
    ResultadoComando r = agregarComponenteAObjeto(obj, argumentos, nombreProyecto);
    if (!r.respuesta.correcta) return r;
    guardarEscena(contexto, nombreProyecto);
    nlohmann::json out = {{"project", nombreProyecto}, {"id", id}};
    out.update(r.respuesta.resultado);
    return ResultadoComando::exito(out);
}
// Quita del objeto el primer componente del tipo. No guarda la escena; el
// error dice qué componentes tiene.
ResultadoComando quitarComponenteDeObjeto(GameObject* obj, const std::string& componentType) {
    // Acepta el nombre canonico y los alias del catalogo ("Camera" ->
    // "CameraComponent", "Interface" -> "InterfaceComponent"), igual que
    // scene.object.setcomponent.
    const std::string canonico = tipoEnCatalogo(componentType);
    const std::string& tipoBuscado = canonico.empty() ? componentType : canonico;
    bool eliminado = false;
    ListaDE<Component*>* componentes = obj->getComponents();
    if (componentes && !componentes->isEmpty()) {
        Position<Component*>* pos = componentes->first();
        while (pos != nullptr) {
            Component* comp = pos->getElement();
            // "Collider" es el nombre generico: vale para cualquier forma.
            const bool coincide = tipoComponenteNombre(comp) == tipoBuscado ||
                                  (tipoBuscado == "Collider" && dynamic_cast<Collider*>(comp) != nullptr);
            if (coincide) {
                if (dynamic_cast<Collider*>(comp) != nullptr) {
                    if (RigidBody* rb = obj->getComponent<RigidBody>()) {
                        rb->detachCollider();
                    }
                }
                obj->deleteComponent(comp);
                eliminado = true;
                break;
            }
            pos = (pos != componentes->last()) ? componentes->next(pos) : nullptr;
        }
    }

    if (!eliminado) {
        nlohmann::json presentes = nlohmann::json::array();
        if (componentes && !componentes->isEmpty()) {
            Position<Component*>* p = componentes->first();
            while (p != nullptr) {
                presentes.push_back(tipoComponenteNombre(p->getElement()));
                p = (p != componentes->last()) ? componentes->next(p) : nullptr;
            }
        }
        std::string mensaje = "Componente no encontrado en el objeto: " + componentType;
        mensaje += ". Componentes presentes: " + presentes.dump();
        mensaje += ". Usa scene.object.components para inspeccionar el objeto antes de quitar.";
        registrarErrorUso("component_not_found", mensaje);
        return ResultadoComando::fallo("component_not_found", mensaje,
                                      codigosSalida::kRecursoNoEncontrado);
    }

    obj->setDirty(true);
    return ResultadoComando::exito({{"componentType", componentType}, {"removed", true}});
}

// ---------------------------------------------------------------------------
// scene.object.removecomponent
// ---------------------------------------------------------------------------
ResultadoComando escenaObjetoQuitarComponente(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"componentType", true, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    int id = static_cast<int>(argumentos["id"].get<unsigned>());
    std::string componentType = argumentos["componentType"].get<std::string>();

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry* registro = &contexto.registro();

    GameObject* obj = findObjectById(registro, id);
    if (!obj) {
        registrarErrorUso("object_not_found", "Objeto no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                      codigosSalida::kRecursoNoEncontrado);
    }

    {
        ResultadoComando r = quitarComponenteDeObjeto(obj, componentType);
        if (!r.respuesta.correcta) return r;
    }
    obj->setDirty(true);

    registrarOperacionUndo(nombreProyecto, "removecomponent", id,
                           nlohmann::json{{"componentType", componentType}},
                           nlohmann::json{{"componentType", componentType}});

    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"id", id},
        {"componentType", componentType},
        {"removed", true}
    });
}
// ---------------------------------------------------------------------------
// scene.object.components
// ---------------------------------------------------------------------------
ResultadoComando escenaObjetoComponentes(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    int id = static_cast<int>(argumentos["id"].get<unsigned>());

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry* registro = &contexto.registro();

    GameObject* obj = findObjectById(registro, id);
    if (!obj) {
        registrarErrorUso("object_not_found", "Objeto no encontrado");
        return ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                      codigosSalida::kRecursoNoEncontrado);
    }

    nlohmann::json listaComponentes = nlohmann::json::array();
    ListaDE<Component*>* componentesObj = obj->getComponents();
    if (componentesObj && !componentesObj->isEmpty()) {
        Position<Component*>* pos = componentesObj->first();
        while (pos != nullptr) {
            Component* comp = pos->getElement();
            nlohmann::json entry;
            entry["type"] = tipoComponenteNombre(comp);
            listaComponentes.push_back(entry);
            pos = (pos != componentesObj->last()) ? componentesObj->next(pos) : nullptr;
        }
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"id", id},
        {"components", listaComponentes}
    });
}

ResultadoComando escenaMaterialAplicar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    ContextoEscena contexto(nombreProyecto);
    SceneRegistry& registro = contexto.registro();

    std::vector<GameObject*> objetivos;
    if (argumentos.contains("ids") && argumentos["ids"].is_array()) {
        for (const auto& jid : argumentos["ids"]) {
            if (!jid.is_number_integer()) continue;
            if (GameObject* o = findObjectById(&registro, jid.get<int>())) objetivos.push_back(o);
        }
    } else {
        const std::string filtroTag = argumentos.value("tag", std::string());
        const std::string filtroPrefijo = argumentos.value("namePrefix", std::string());
        if (filtroTag.empty() && filtroPrefijo.empty()) {
            registrarErrorUso("invalid_request", "Se requiere ids, tag o namePrefix");
            return ResultadoComando::fallo("invalid_request", "Especifica ids, tag o namePrefix",
                                           codigosSalida::kErrorUso);
        }
        auto* lista = registro.getGameObjects();
        if (lista && !lista->isEmpty()) {
            for (auto* p = lista->first(); p != nullptr; p = (p != lista->last()) ? lista->next(p) : nullptr) {
                GameObject* o = p->getElement();
                if (!o) continue;
                if (!filtroTag.empty() && o->getTag() != filtroTag) continue;
                if (!filtroPrefijo.empty() && std::string(o->inputName).rfind(filtroPrefijo, 0) != 0) continue;
                objetivos.push_back(o);
            }
        }
    }

    const bool autoUvScale = argumentos.value("autoUvScale", false);
    const float metrosPorTile = std::max(0.1f, static_cast<float>(argumentos.value("metersPerTile", 2.0)));
    nlohmann::json baseMat = argumentos;
    baseMat["componentType"] = "Material";

    nlohmann::json idsAplicados = nlohmann::json::array();
    for (GameObject* obj : objetivos) {
        nlohmann::json argsObj = baseMat;
        if (autoUvScale && !argsObj.contains("uvScale")) {
            if (Transform* t = obj->getComponent<Transform>()) {
                const float* sc = t->getScalef();
                const float sx = std::fabs(sc[0]);
                const float sy = std::fabs(sc[1]);
                const float sz = std::fabs(sc[2]);
                // Para pisos planos (sy mucho menor que sx/sz), tilear en X x Z; para muros, mayor(sx,sz) x sy.
                float uTile = 1.0f;
                float vTile = 1.0f;
                if (sy < 0.75f && std::max(sx, sz) > 2.0f) {
                    uTile = std::max(1.0f, sx / metrosPorTile);
                    vTile = std::max(1.0f, sz / metrosPorTile);
                } else {
                    uTile = std::max(1.0f, std::max(sx, sz) / metrosPorTile);
                    vTile = std::max(1.0f, sy / metrosPorTile);
                }
                argsObj["uvScale"] = {uTile, vTile};
            }
        }
        ResultadoComando r = agregarComponenteAObjeto(obj, argsObj, nombreProyecto);
        if (r.respuesta.correcta) idsAplicados.push_back(obj->getId());
    }

    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"applied", static_cast<int>(idsAplicados.size())},
        {"ids", std::move(idsAplicados)},
    });
}

}  // namespace funshi
