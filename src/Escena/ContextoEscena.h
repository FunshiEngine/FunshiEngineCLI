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
// Escena cargada de un proyecto para un comando. Sin sesion, cada
// ContextoEscena carga su propia copia de la escena. Dentro de una
// SesionEscenas (batch con session:true) los contextos de la misma escena
// comparten el estado cargado, y guardarEscena solo la marca como pendiente:
// la sesion la guarda una vez.
class ContextoEscena {
public:
    explicit ContextoEscena(const std::string& nombreProyecto,
                            const std::string& escenaNombreOId = "");
    ContextoEscena(const ContextoEscena&) = delete;
    ContextoEscena& operator=(const ContextoEscena&) = delete;

    SceneRegistry& registro();
    EditorController& editor();
    PhysicsEngine& fisica() { return estado_->physics; }
    SceneSerializer& serializer() { return estado_->serializer; }

    const std::string& prefijoEscena() const noexcept { return estado_->prefijoEscena; }
    const std::string& idEscena() const noexcept { return estado_->idEscena; }
    const std::string& nombreEscena() const noexcept { return estado_->nombreEscena; }
    bool escenaValida() const noexcept { return estado_->escenaValida; }
    const std::string& errorEscena() const noexcept { return estado_->errorEscena; }

    // Guarda la escena en disco o, si es compartida en una sesion, la deja
    // pendiente para el guardado de la sesion.
    void guardar(const std::string& nombreProyecto);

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

    struct Estado {
        Estado();
        Estado(const Estado&) = delete;
        Estado& operator=(const Estado&) = delete;

        SceneRegistry registry;
        PhysicsEngine physics;
        EventBus events;
        AssetManager assets;
        EditorController editor;
        SceneSerializer serializer;
        std::string proyecto;
        std::string prefijoEscena;
        std::string idEscena;
        std::string nombreEscena;
        bool escenaValida = true;
        std::string errorEscena;
        bool compartido = false;
        bool pendiente = false;
    };

    static void guardarEstado(Estado& estado, const std::string& nombreProyecto);

    RaizAssets raiz_;
    std::shared_ptr<Estado> estado_;

    friend class SesionEscenas;
};

// Sesion de escenas compartidas para un batch (RAII). Solo una a la vez por
// hilo: una sesion abierta dentro de otra no hace nada y usa la de afuera.
class SesionEscenas {
public:
    struct Guardado {
        std::size_t guardadas = 0;
        std::string error;
    };

    SesionEscenas();
    ~SesionEscenas();  // descarta lo que no se haya guardado
    SesionEscenas(const SesionEscenas&) = delete;
    SesionEscenas& operator=(const SesionEscenas&) = delete;

    bool duenia() const noexcept { return duenia_; }

    static bool activa() noexcept;
    // Guarda las escenas pendientes; la cache sigue cargada.
    static Guardado guardarPendientes();
    // Guarda las pendientes y vacia la cache (para que el siguiente comando
    // lea del disco).
    static Guardado guardarYVaciar();
    // Vacia la cache sin guardar; devuelve cuantas escenas pendientes se descartaron.
    static std::size_t descartar();

    // Mientras exista, los ContextoEscena nuevos no se comparten.
    class Suspension {
    public:
        explicit Suspension(bool suspender);
        ~Suspension();
        Suspension(const Suspension&) = delete;
        Suspension& operator=(const Suspension&) = delete;

    private:
        bool anterior_;
    };

private:
    bool duenia_ = false;
};

}  // namespace funshi

#endif  // FUNSHI_ESCENA_CONTEXTO_H
