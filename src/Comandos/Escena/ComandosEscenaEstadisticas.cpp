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
// scene.stats: cuanto pesa una escena para el dibujo y la fisica, leyendo el
// archivo (sin editor): objetos, mallas unicas, triangulos, materiales, luces,
// cuerpos y los grupos de objetos que el motor podria instanciar.
#include "Comandos/Escena/ComandosEscena.h"

#include "Comandos/ComandosComun.h"
#include "Escena/ContextoEscena.h"
#include "Mallas/MallaObj.h"

#include <Configuracion/ProjectPaths.h>

#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Colliders/Collider.h>
#include <Objetos/Componentes/Efectos/AnimadorEsqueletico.h>
#include <Objetos/Componentes/Escena/Light.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Materiales.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Scenes/Registro/SceneRegistry.h>

// Assimp cuenta los triangulos de los modelos que no son OBJ (GLB, GLTF,
// FBX...). La CLI lo enlaza siempre; el chequeo evita romper la compilacion
// si falta el encabezado.
#if __has_include(<assimp/Importer.hpp>)
#define FUNSHI_CLI_STATS_ASSIMP 1
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace funshi {

namespace {

std::string extensionMinuscula(const std::string& ruta) {
    std::string ext = fs::path(ruta).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

// Triangulos de un modelo con Assimp, con los mismos pasos con que el motor
// arma los modelos estaticos (triangular y aplicar las transformaciones de
// los nodos, que repiten las mallas instanciadas). false si no se pudo leer.
bool contarTriangulosAssimp(const std::string& ruta, std::uint64_t& triangulos) {
#ifdef FUNSHI_CLI_STATS_ASSIMP
    Assimp::Importer importador;
    const aiScene* escena =
        importador.ReadFile(ruta, aiProcess_Triangulate | aiProcess_PreTransformVertices);
    if (!escena || !escena->mRootNode || (escena->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) return false;
    triangulos = 0;
    for (unsigned int mi = 0; mi < escena->mNumMeshes; ++mi) {
        const aiMesh* malla = escena->mMeshes[mi];
        if (!malla) continue;
        for (unsigned int fi = 0; fi < malla->mNumFaces; ++fi)
            if (malla->mFaces[fi].mNumIndices == 3) ++triangulos;
    }
    return true;
#else
    (void)ruta;
    (void)triangulos;
    return false;
#endif
}

// Firma del material de un objeto: dos objetos con la misma firma se dibujan
// con el mismo material. Las regiones (Materiales) cuentan como un material
// propio del objeto.
std::string firmaMaterial(GameObject* obj) {
    if (obj->getComponent<Materiales>())
        return "regiones:" + std::to_string(obj->getId());
    if (auto* m = obj->getComponent<Material>()) {
        return "material:" + m->getDiffuseMapPath() + "|" + m->getSpecularMapPath() + "|" +
               m->getNormalMapPath() + "|" + m->getEmissionMapPath();
    }
    return "porDefecto";
}

}  // namespace

ResultadoComando escenaEstadisticas(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    ContextoEscena contexto(nombreProyecto);
    auto* objs = contexto.registro().getGameObjects();

    int objetos = 0, activos = 0, modelos = 0, luces = 0, cuerpos = 0, colisionadores = 0;
    std::uint64_t triangulos = 0;
    std::map<std::string, std::uint64_t> trianglesPorMalla;  // malla -> triangulos (o 0)
    std::set<std::string> sinContar;                         // mallas que no se pudieron leer
    std::set<std::string> materiales;
    std::map<std::pair<std::string, std::string>, int> grupos;  // (malla, material) -> objetos

    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr;
             p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            ++objetos;
            if (!obj->estaActivoEnJerarquia()) continue;
            ++activos;
            if (obj->getComponent<Light>()) ++luces;
            if (obj->getComponent<RigidBody>()) ++cuerpos;
            if (obj->getComponent<Collider>()) ++colisionadores;
            Model* modelo = obj->getComponent<Model>();
            if (!modelo || modelo->getPath().empty()) continue;
            ++modelos;
            const std::string ruta = modelo->getPath();
            auto it = trianglesPorMalla.find(ruta);
            if (it == trianglesPorMalla.end()) {
                std::uint64_t t = 0;
                std::string error;
                mallas::MallaObj malla;
                const bool esObj = extensionMinuscula(ruta) == ".obj";
                if (esObj && mallas::leerObj(ruta, malla, error))
                    t = mallas::analizarMalla(malla).triangulos;
                else if (esObj || !contarTriangulosAssimp(ruta, t))
                    sinContar.insert(ruta);
                it = trianglesPorMalla.emplace(ruta, t).first;
            }
            triangulos += it->second;
            const std::string material = firmaMaterial(obj);
            materiales.insert(material);
            // Con esqueleto cada objeto tiene su pose: no se puede instanciar.
            if (!obj->getComponent<AnimadorEsqueletico>()) ++grupos[{ruta, material}];
        }
    }

    const fs::path raiz = fs::path(ProjectPaths::directorioSrc(nombreProyecto));
    const auto relativa = [&raiz](const std::string& ruta) {
        const fs::path rel = fs::path(ruta).lexically_relative(raiz);
        return (rel.empty() || rel.native()[0] == '.') ? ruta : rel.generic_string();
    };
    nlohmann::json candidatos = nlohmann::json::array();
    int objetosInstanciables = 0;
    for (const auto& [clave, cantidad] : grupos) {
        if (cantidad < 2) continue;
        objetosInstanciables += cantidad;
        candidatos.push_back({{"mesh", relativa(clave.first)},
                              {"objects", cantidad},
                              {"trianglesEach", trianglesPorMalla[clave.first]}});
    }
    std::sort(candidatos.begin(), candidatos.end(),
              [](const nlohmann::json& a, const nlohmann::json& b) {
                  return a["objects"].get<int>() > b["objects"].get<int>();
              });
    nlohmann::json noLeidas = nlohmann::json::array();
    for (const std::string& r : sinContar) noLeidas.push_back(relativa(r));

    return ResultadoComando::exito(
        {{"project", nombreProyecto},
         {"objects", objetos},
         {"activeObjects", activos},
         {"models", modelos},
         {"uniqueMeshes", static_cast<int>(trianglesPorMalla.size())},
         {"triangles", triangulos},
         {"materials", static_cast<int>(materiales.size())},
         {"lights", luces},
         {"rigidBodies", cuerpos},
         {"colliders", colisionadores},
         {"instancing", {{"groups", candidatos}, {"objects", objetosInstanciables}}},
         {"meshesNotCounted", noLeidas}});
}

}  // namespace funshi
