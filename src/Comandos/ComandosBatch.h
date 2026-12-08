/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// batch: ejecuta varias solicitudes en un mismo proceso y devuelve todas las
// respuestas. Comparte un --project con los pedidos que no traigan el suyo.
#ifndef FUNSHI_COMANDOS_BATCH_H
#define FUNSHI_COMANDOS_BATCH_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

ResultadoComando ejecutarBatch(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_BATCH_H
