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
// Utilidades compartidas por los comandos de escena (ComandosEscena*.cpp).
#include "Comandos/Escena/ComandosEscena.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Assets/AssetPath.h>
#include <Scenes/Serializacion/ManifiestoAssets.h>

#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Grid.h>
#include <Objetos/Componentes/Escena/Light.h>
#include <Objetos/Componentes/Render/Model.h>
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
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Objetos/Componentes/Colliders/TilemapCollider.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfaceComponent.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/Componentes/Juego2D/Animador2D.h>
#include <Objetos/Componentes/Juego2D/Tilemap.h>
#include <Objetos/Componentes/Efectos/AnimadorEsqueletico.h>
#include <Objetos/Componentes/Efectos/AnimadorTransform.h>
#include <Objetos/Componentes/Efectos/EfectoPantalla.h>
#include <Objetos/Componentes/Efectos/EmisorParticulas.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Materiales.h>
#include <Objetos/Componentes/Render/Skybox.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Objetos/Componentes/Sombras/Sombras.h>
#include <Objetos/Componentes/Terreno/Terreno.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "Comandos/Escena/ComandosEscenaInterno.h"
namespace funshi {
// ---------------------------------------------------------------------------
// Helper: obtiene el nombre legible del tipo de un componente usando dynamic_cast
// ---------------------------------------------------------------------------
std::string tipoComponenteNombre(Component* comp) {
    // Los nombres coinciden con el catalogo del motor (CatalogoComponentes),
    // que es el mismo que usan component.schema y scene.object.setcomponent.
    // Asi scene.object.components no devuelve "Unknown" para los tipos que el
    // catalogo si conoce y el cliente puede volver a pasar ese nombre a
    // addcomponent/removecomponent.
    if (dynamic_cast<Transform*>(comp)) return "Transform";
    if (dynamic_cast<Script*>(comp)) return "Script";
    if (dynamic_cast<Model*>(comp)) return "Model";
    if (dynamic_cast<Color*>(comp)) return "Color";
    if (dynamic_cast<AudioSource*>(comp)) return "AudioSource";
    if (dynamic_cast<Musica*>(comp)) return "Musica";
    if (dynamic_cast<SpriteRenderer*>(comp)) return "SpriteRenderer";
    if (dynamic_cast<Tilemap*>(comp)) return "Tilemap";
    if (dynamic_cast<Materiales*>(comp)) return "Materiales";
    if (dynamic_cast<Material*>(comp)) return "Material";
    if (dynamic_cast<Light*>(comp)) return "Light";
    if (dynamic_cast<Grid*>(comp)) return "Grid";
    if (dynamic_cast<Skybox*>(comp)) return "Skybox";
    if (dynamic_cast<Terreno*>(comp)) return "Terreno";
    if (dynamic_cast<Sombras*>(comp)) return "Sombras";
    if (dynamic_cast<EmisorParticulas*>(comp)) return "EmisorParticulas";
    if (dynamic_cast<EfectoPantalla*>(comp)) return "EfectoPantalla";
    if (dynamic_cast<Animador2D*>(comp)) return "Animador2D";
    if (dynamic_cast<AnimadorTransform*>(comp)) return "AnimadorTransform";
    if (dynamic_cast<AnimadorEsqueletico*>(comp)) return "AnimadorEsqueletico";
    if (dynamic_cast<InterfaceComponent*>(comp)) return "InterfaceComponent";
    if (dynamic_cast<InterfazGrafica*>(comp)) return "InterfazGrafica";
    if (dynamic_cast<Canvas*>(comp)) return "Canvas";
    if (dynamic_cast<RectTransformUI*>(comp)) return "RectTransformUI";
    if (dynamic_cast<ImagenUI*>(comp)) return "ImagenUI";
    if (dynamic_cast<PanelUI*>(comp)) return "PanelUI";
    if (dynamic_cast<TextoUI*>(comp)) return "TextoUI";
    if (dynamic_cast<BotonUI*>(comp)) return "BotonUI";
    if (dynamic_cast<CameraComponent*>(comp)) return "CameraComponent";
    // Las clases de colision derivan de Collider: van antes.
    if (dynamic_cast<TilemapCollider*>(comp)) return "TilemapCollider";
    if (dynamic_cast<MallaCollider*>(comp)) return "MallaCollider";
    if (dynamic_cast<TerrenoCollider*>(comp)) return "TerrenoCollider";
    if (dynamic_cast<CubeCollider*>(comp)) return "CubeCollider";
    if (dynamic_cast<EsfereCollider*>(comp)) return "EsfereCollider";
    if (dynamic_cast<Collider*>(comp)) return "Collider";
    if (dynamic_cast<RigidBody*>(comp)) return "RigidBody";
    return "Unknown";
}

void sincronizarAnimador2D(GameObject* obj) {
    if (!obj) return;
    auto* animador = obj->getComponent<Animador2D>();
    auto* sprite = obj->getComponent<SpriteRenderer>();
    if (!animador || !sprite) return;

    const int columnas = animador->getColumnas();
    const int filas = animador->getFilas();
    if (columnas <= 0 || filas <= 0) return;

    const int frame = std::clamp(animador->getFrameActual(), 0, columnas * filas - 1);
    const int columna = frame % columnas;
    const int fila = frame / columnas;
    const float invColumnas = 1.0f / static_cast<float>(columnas);
    const float invFilas = 1.0f / static_cast<float>(filas);
    sprite->setUvRect(columna * invColumnas, fila * invFilas,
                      (columna + 1) * invColumnas, (fila + 1) * invFilas);
}

std::string rutaAssetDeComponente(const std::string& valor, const std::string& nombreProyecto) {
    std::string rel = AssetPath::normalize(valor);
    if (rel.empty() || AssetPath::isAbsolute(rel)) return rel;
    for (const std::string& prefijo : {std::string("./"), std::string("src/"), "src" + nombreProyecto + "/"}) {
        if (rel.rfind(prefijo, 0) == 0) rel = rel.substr(prefijo.size());
    }
    return ProjectPaths::directorioSrc(nombreProyecto) + "/" + rel;
}

std::string rutaHistorialUndo(const std::string& nombreProyecto) {
    return ProjectPaths::directorioMemory(nombreProyecto) + "/undo_history.json";
}

bool cargarHistorial(const std::string& ruta, nlohmann::json& historial) {
    std::ifstream f(ruta);
    if (!f.is_open()) {
        historial = nlohmann::json::array();
        return true;
    }
    try {
        f >> historial;
        return true;
    } catch (...) {
        historial = nlohmann::json::array();
        return true;
    }
}

bool guardarHistorial(const std::string& ruta, const nlohmann::json& historial) {
    std::error_code ec;
    std::filesystem::create_directories(
        std::filesystem::path(ruta).parent_path(), ec);
    std::ofstream f(ruta);
    if (!f.is_open()) return false;
    f << historial.dump(2);
    return f.good();
}

void registrarOperacionUndo(const std::string& nombreProyecto,
                            const std::string& tipo,
                            int idObjeto,
                            const nlohmann::json& antes,
                            const nlohmann::json& despues) {
    std::string ruta = rutaHistorialUndo(nombreProyecto);
    nlohmann::json historial;
    if (!cargarHistorial(ruta, historial)) return;

    nlohmann::json operacion;
    operacion["type"] = tipo;
    operacion["id"] = idObjeto;
    operacion["before"] = antes;
    operacion["after"] = despues;
    historial.push_back(operacion);

    // Mantener solo las últimas 100 operaciones
    if (historial.size() > 100)
        while (historial.size() > 100) { historial.erase(historial.begin()); };

    guardarHistorial(ruta, historial);
}

// Guarda la escena usando la convención del motor: el serializador recibe el
// prefijo del archivo de índice, escribe los binarios de objetos en la
// subcarpeta Scene y sincroniza el manifiesto SceneAssets.json para que el
// editor no pise los cambios al reabrir el proyecto.
void guardarEscena(ContextoEscena& contexto, const std::string& nombreProyecto) {
    const std::string prefijo = contexto.prefijoEscena().empty()
                                    ? ProjectPaths::rutaScenePrefijo(nombreProyecto)
                                    : contexto.prefijoEscena();
    std::error_code ec;
    std::filesystem::create_directories(prefijo, ec);
    contexto.serializer().save(prefijo);
    ManifiestoAssets::guardar(prefijo + "SceneAssets.json",
                              contexto.registro().getGameObjects());
}

}  // namespace funshi
