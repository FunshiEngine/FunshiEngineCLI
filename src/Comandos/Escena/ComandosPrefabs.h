/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Gestión de prefabs nativos (.prefab) del motor desde la CLI.
#ifndef FUNSHI_COMANDOS_PREFABS_H
#define FUNSHI_COMANDOS_PREFABS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// prefab.create: guarda un objeto existente de la escena (objectId / objectName)
// o una definición JSON (`spec`) como archivo .prefab en src/<proyecto>/Prefabs/.
ResultadoComando prefabCrear(const nlohmann::json& argumentos);

// prefabs.create: crea múltiples archivos .prefab en una sola invocación.
ResultadoComando prefabsCrear(const nlohmann::json& argumentos);

// prefab.instantiate: instancia 1 o N copias de un .prefab en la escena.
ResultadoComando prefabInstanciar(const nlohmann::json& argumentos);

// prefab.list: lista los archivos .prefab disponibles en src/<proyecto>.
ResultadoComando prefabListar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_PREFABS_H
