/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Agente/LLM/Bucle/PlanTrabajo.h"

#include <algorithm>

namespace funshi::agente::llm {

namespace {

constexpr std::size_t kMaxPasos = 20;

std::string recortado(const std::string& s) {
    const auto ini = s.find_first_not_of(" \t\r\n-*");
    if (ini == std::string::npos) return {};
    const auto fin = s.find_last_not_of(" \t\r\n");
    return s.substr(ini, fin - ini + 1);
}

}  // namespace

void PlanTrabajo::fijar(const std::vector<std::string>& pasos) {
    std::lock_guard<std::mutex> lock(mutex_);
    pasos_.clear();
    for (const auto& p : pasos) {
        const std::string t = recortado(p);
        if (!t.empty() && pasos_.size() < kMaxPasos) pasos_.push_back({t, false});
    }
}

bool PlanTrabajo::marcarHecho(int numero) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (numero < 1 || numero > static_cast<int>(pasos_.size())) return false;
    pasos_[static_cast<std::size_t>(numero - 1)].hecho = true;
    return true;
}

std::vector<PlanTrabajo::Paso> PlanTrabajo::pasos() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pasos_;
}

bool PlanTrabajo::vacio() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pasos_.empty();
}

int PlanTrabajo::pendientes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(std::count_if(pasos_.begin(), pasos_.end(), [](const Paso& p) { return !p.hecho; }));
}

std::string PlanTrabajo::texto() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string s;
    for (std::size_t i = 0; i < pasos_.size(); ++i) {
        s += std::to_string(i + 1) + ". [" + (pasos_[i].hecho ? "x" : " ") + "] " + pasos_[i].texto + "\n";
    }
    return s;
}

std::string PlanTrabajo::estadoCorto() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pasos_.empty()) return {};
    std::size_t hechos = 0;
    std::string siguiente;
    for (std::size_t i = 0; i < pasos_.size(); ++i) {
        if (pasos_[i].hecho) ++hechos;
        else if (siguiente.empty()) siguiente = std::to_string(i + 1) + ". " + pasos_[i].texto;
    }
    std::string s = "Plan: " + std::to_string(hechos) + "/" + std::to_string(pasos_.size()) + " hechos.";
    s += siguiente.empty() ? " Todos los pasos están hechos: responde al usuario."
                           : " Siguiente: " + siguiente + " (márcalo con plan_trabajo {\"hecho\":N} al terminarlo).";
    return s;
}

ToolSpec PlanTrabajoTool::spec() const {
    return ToolSpec{
        "plan_trabajo",
        "Plan para un pedido grande (un juego, varias partes): \"pasos\" fija la lista de pasos; "
        "\"hecho\" marca un paso terminado (su número). Devuelve el plan con lo que falta.",
        R"J({"type":"object","properties":{)J"
        R"J("pasos":{"type":"array","items":{"type":"string"},"description":"Lista de pasos en orden (lista)"},)J"
        R"J("hecho":{"type":"integer","description":"Número del paso terminado"}}})J"};
}

ToolResult PlanTrabajoTool::execute(const nlohmann::json& args, const ToolContext&) {
    if (!args.is_object() || (!args.contains("pasos") && !args.contains("hecho"))) {
        return ToolResult::error("plan_trabajo necesita \"pasos\" (lista de textos) o \"hecho\" (número de paso).");
    }
    std::string avisos;
    // Con un plan ya fijado, "pasos" junto a "hecho" es el plan copiado de
    // nuevo: se conserva el que hay (reemplazarlo borraría lo marcado).
    const bool soloMarcar = args.contains("hecho") && !plan_->vacio();
    if (soloMarcar && args.contains("pasos")) {
        avisos += "Conservé el plan que ya tenías (para cambiarlo, manda solo \"pasos\"). ";
    }
    if (args.contains("pasos") && !soloMarcar) {
        std::vector<std::string> pasos;
        nlohmann::json p = args["pasos"];
        // La lista escrita como texto JSON ("[\"Crear nave\", ...]").
        if (p.is_string()) {
            const auto lista = nlohmann::json::parse(p.get<std::string>(), nullptr, false);
            if (lista.is_array()) p = lista;
        }
        if (p.is_array()) {
            for (const auto& x : p) {
                if (x.is_string()) pasos.push_back(x.get<std::string>());
                else if (x.is_object() && x.contains("texto") && x["texto"].is_string()) pasos.push_back(x["texto"].get<std::string>());
            }
        } else if (p.is_string()) {
            // Un único texto con un paso por línea.
            std::string linea;
            for (char c : p.get<std::string>() + "\n") {
                if (c == '\n') {
                    pasos.push_back(linea);
                    linea.clear();
                } else {
                    linea += c;
                }
            }
        }
        plan_->fijar(pasos);
        if (plan_->vacio()) return ToolResult::error("\"pasos\" debe ser una lista de textos con al menos un paso.");
    }
    if (args.contains("hecho")) {
        std::vector<int> numeros;
        const auto& h = args["hecho"];
        const auto agregar = [&](const nlohmann::json& v) {
            if (v.is_number_integer()) numeros.push_back(v.get<int>());
            else if (v.is_string()) {
                try { numeros.push_back(std::stoi(v.get<std::string>())); } catch (...) {}
            }
        };
        if (h.is_array()) for (const auto& v : h) agregar(v);
        else agregar(h);
        for (int n : numeros) {
            if (!plan_->marcarHecho(n)) avisos += "No existe el paso " + std::to_string(n) + ". ";
        }
        if (numeros.empty()) avisos += "\"hecho\" debe ser el número del paso. ";
    }
    if (plan_->vacio()) return ToolResult::error("Todavía no hay plan: llama primero con \"pasos\".");
    return ToolResult::ok(avisos + plan_->texto() + plan_->estadoCorto());
}

}  // namespace funshi::agente::llm
