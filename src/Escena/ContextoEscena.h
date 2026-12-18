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
#ifndef FUNSHI_ESCENA_CONTEXTO_H
#define FUNSHI_ESCENA_CONTEXTO_H

#include <Assets/Mallas/AssetManager.h>
#include <Assets/Mallas/AssimpMeshLoader.h>
#include <Events/EventBus.h>
#include <Fisicas/PhysicsEngine.h>
#include <Scenes/Editor/EditorController.h>
#include <Scenes/Registro/SceneRegistry.h>
#include <Scenes/Serializacion/SceneSerializer.h>

#include <memory>
#include <string>

namespace funshi {

// Resuelve la ruta prefijo de una escena (por nombre o id dentro de
// Memory/Escenas.json). Si `escenaNombreOId` esta vacio, devuelve la escena
// principal (Memory/Binarios/Scene) por compatibilidad.
struct EscenaResuelta {
    bool encontrada = false;
    std::string id;
    std::string nombre;
    std::string prefijoRelativo;
    std::string prefijoAbsoluto;
    std::string error;
};

EscenaResuelta resolverEscenaProyecto(const std::string& nombreProyecto,
                                      const std::string& escenaNombreOId);

// Ambito RAII que fija la escena seleccionada (--scene / args.scene) durante la
// ejecucion de una solicitud en el hilo actual.
class AmbitoEscenaCLI {
public:
    explicit AmbitoEscenaCLI(const std::string& escena);
    ~AmbitoEscenaCLI();
    AmbitoEscenaCLI(const AmbitoEscenaCLI&) = delete;
    AmbitoEscenaCLI& operator=(const AmbitoEscenaCLI&) = delete;

    static const std::string& actual() noexcept;

private:
    std::string anterior_;
};

// Contexto de escena cargado desde disco, con el mismo armazón que usa el
// editor (registro, física, eventos, assets, controlador y serializador).
class ContextoEscena {
public:
    // Carga la escena del proyecto indicado. Si `escenaNombreOId` esta vacio,
    // usa la fijada por AmbitoEscenaCLI (o la escena principal por defecto).
    explicit ContextoEscena(const std::string& nombreProyecto,
                            const std::string& escenaNombreOId = "");

    SceneRegistry& registro();
    EditorController& editor();
    SceneSerializer& serializer() { return serializer_; }

    const std::string& prefijoEscena() const noexcept { return prefijoEscena_; }
    const std::string& idEscena() const noexcept { return idEscena_; }
    const std::string& nombreEscena() const noexcept { return nombreEscena_; }
    bool escenaValida() const noexcept { return escenaValida_; }
    const std::string& errorEscena() const noexcept { return errorEscena_; }

private:
    class RaizAssets {
    public:
        explicit RaizAssets(const std::string& srcProyecto);
        ~RaizAssets();
        RaizAssets(const RaizAssets&) = delete;
        RaizAssets& operator=(const RaizAssets&) = delete;

    private:
        std::string anterior_;
    };
    RaizAssets raiz_;
    SceneRegistry registry_;
    PhysicsEngine physics_;
    EventBus events_;
    AssetManager assets_;
    EditorController editor_;
    SceneSerializer serializer_;
    std::string prefijoEscena_;
    std::string idEscena_;
    std::string nombreEscena_;
    bool escenaValida_ = true;
    std::string errorEscena_;
};

}  // namespace funshi

#endif  // FUNSHI_ESCENA_CONTEXTO_H
