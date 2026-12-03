/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Plan de trabajo de un pedido grande: la lista de pasos que el modelo se fija
// con la herramienta plan_trabajo y va marcando. El bucle la usa para no
// terminar el turno con pasos pendientes y para recordarle al modelo en qué
// va, en lugar de que lo repita él.
#ifndef FUNSHI_AGENTE_LLM_PLAN_TRABAJO_H
#define FUNSHI_AGENTE_LLM_PLAN_TRABAJO_H

#include "Agente/LLM/Bucle/ToolRegistry.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace funshi::agente::llm {

class PlanTrabajo {
public:
    struct Paso {
        std::string texto;
        bool hecho = false;
    };

    // Reemplaza los pasos (todos pendientes). Ignora los vacíos.
    void fijar(const std::vector<std::string>& pasos);
    // Marca el paso (1 = el primero); false si no existe.
    bool marcarHecho(int numero);

    std::vector<Paso> pasos() const;
    bool vacio() const;
    int pendientes() const;
    // "1. [x] Crear paletas\n2. [ ] Script de la pelota"
    std::string texto() const;
    // "Plan: 2/5 hechos. Siguiente: 3. Script de la pelota." (vacío sin plan)
    std::string estadoCorto() const;

private:
    mutable std::mutex mutex_;
    std::vector<Paso> pasos_;
};

// plan_trabajo {pasos?: [texto], hecho?: entero | [enteros]}: fija el plan y/o
// marca pasos como hechos; devuelve el plan con lo que falta.
class PlanTrabajoTool : public Tool {
public:
    explicit PlanTrabajoTool(std::shared_ptr<PlanTrabajo> plan) : plan_(std::move(plan)) {}
    ToolSpec spec() const override;
    ToolResult execute(const nlohmann::json& args, const ToolContext& ctx) override;

private:
    std::shared_ptr<PlanTrabajo> plan_;
};

}  // namespace funshi::agente::llm

#endif  // FUNSHI_AGENTE_LLM_PLAN_TRABAJO_H
