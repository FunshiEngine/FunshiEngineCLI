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
#include "Escena/ContextoEscena.h"

#include <Configuracion/EditorConfig.h>
#include <Configuracion/ProjectPaths.h>
#include <Scenes/Indice/IndiceEscenas.h>

namespace funshi {

namespace {

thread_local std::string g_escenaActualCLI;

}  // namespace

AmbitoEscenaCLI::AmbitoEscenaCLI(const std::string& escena)
    : anterior_(g_escenaActualCLI) {
    g_escenaActualCLI = escena;
}

AmbitoEscenaCLI::~AmbitoEscenaCLI() {
    g_escenaActualCLI = anterior_;
}

const std::string& AmbitoEscenaCLI::actual() noexcept {
    return g_escenaActualCLI;
}

EscenaResuelta resolverEscenaProyecto(const std::string& nombreProyecto,
                                      const std::string& escenaNombreOId) {
    EscenaResuelta out;
    IndiceEscenas::Indice indice;
    std::string errIndice;
    if (!IndiceEscenas::leer(ProjectPaths::rutaIndiceEscenas(nombreProyecto), indice, errIndice)) {
        indice = IndiceEscenas::porDefecto();
    }

    if (escenaNombreOId.empty()) {
        // Sin --scene: mantener compatibilidad historica con Binarios/Scene
        // (la entrada "principal" si existe, o el prefijo por defecto).
        const IndiceEscenas::Entrada* principal =
            IndiceEscenas::buscarPorId(indice, IndiceEscenas::kIdPrincipal);
        if (principal) {
            out.encontrada = true;
            out.id = principal->id;
            out.nombre = principal->nombre;
            out.prefijoRelativo = principal->prefijo;
            out.prefijoAbsoluto = ProjectPaths::rutaEscena(nombreProyecto, principal->prefijo);
            return out;
        }
        out.encontrada = true;
        out.id = IndiceEscenas::kIdPrincipal;
        out.nombre = IndiceEscenas::kNombrePrincipal;
        out.prefijoRelativo = IndiceEscenas::kPrefijoPrincipal;
        out.prefijoAbsoluto = ProjectPaths::rutaScenePrefijo(nombreProyecto);
        return out;
    }

    const IndiceEscenas::Entrada* entrada =
        IndiceEscenas::buscarPorId(indice, escenaNombreOId);
    if (!entrada) {
        entrada = IndiceEscenas::buscarPorNombre(indice, escenaNombreOId);
    }
    if (!entrada) {
        out.encontrada = false;
        out.error = "No existe la escena '" + escenaNombreOId +
                    "' en Memory/Escenas.json del proyecto '" + nombreProyecto + "'";
        return out;
    }

    out.encontrada = true;
    out.id = entrada->id;
    out.nombre = entrada->nombre;
    out.prefijoRelativo = entrada->prefijo;
    out.prefijoAbsoluto = ProjectPaths::rutaEscena(nombreProyecto, entrada->prefijo);
    return out;
}

ContextoEscena::RaizAssets::RaizAssets(const std::string& srcProyecto)
    : anterior_(EditorConfig::raizAssetsFijada()) {
    EditorConfig::fijarRaizAssets(srcProyecto);
}

ContextoEscena::RaizAssets::~RaizAssets() {
    if (anterior_.empty()) EditorConfig::limpiarRaizAssets();
    else EditorConfig::fijarRaizAssets(anterior_);
}

ContextoEscena::ContextoEscena(const std::string& nombreProyecto,
                               const std::string& escenaNombreOId)
    : raiz_(ProjectPaths::directorioSrc(nombreProyecto)),
      assets_(std::make_unique<AssimpMeshLoader>()),
      editor_(&registry_, &physics_, &events_, &assets_),
      serializer_(&registry_, &editor_, &assets_) {
    editor_.setAssetManager(&assets_);
    const std::string objetivo =
        escenaNombreOId.empty() ? AmbitoEscenaCLI::actual() : escenaNombreOId;
    const EscenaResuelta res = resolverEscenaProyecto(nombreProyecto, objetivo);
    escenaValida_ = res.encontrada;
    errorEscena_ = res.error;
    if (!res.encontrada) {
        prefijoEscena_ = ProjectPaths::rutaScenePrefijo(nombreProyecto);
        return;
    }
    prefijoEscena_ = res.prefijoAbsoluto;
    idEscena_ = res.id;
    nombreEscena_ = res.nombre;
    const std::string pathTxt = prefijoEscena_ + "BBDDObjetos.txt";
    const std::string semiPath = prefijoEscena_ + "/";
    serializer_.load(pathTxt, semiPath);
    editor_.registerSceneRigidBodies();
}

SceneRegistry& ContextoEscena::registro() {
    return registry_;
}

EditorController& ContextoEscena::editor() {
    return editor_;
}

}  // namespace funshi
