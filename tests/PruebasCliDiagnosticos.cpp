/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// cli-tests: historial de diagnósticos por proyecto (cada proyecto lee y
// borra el suyo; sin project se usa el global).
#include "PruebasCli.h"

namespace pruebas_cli {

namespace {

bool hayMensaje(const nlohmann::json& respuesta, const std::string& mensaje, const std::string& proyecto)
{
    for (const auto& e : respuesta["result"].value("items", nlohmann::json::array())) {
        if (e.value("message", "") == mensaje && e.value("project", "") == proyecto) return true;
    }
    return false;
}

}  // namespace

void probarDiagnosticos(const EntornoAislado& env)
{
    int rc = 0;
    env.ejecutar("diag-proyecto-a", solicitudJson("project.create", {{"name", "DiagA"}, {"dimension", "3d"}}), rc);
    env.ejecutar("diag-proyecto-b", solicitudJson("project.create", {{"name", "DiagB"}, {"dimension", "3d"}}), rc);

    auto a = env.ejecutar("diag-lista-a", solicitudJson("diagnostics.list", {{"project", "DiagA"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(a) && a["result"].value("project", "") == "DiagA",
          "diagnostics.list: lee el log del proyecto");
    CHECK(hayMensaje(a, "Proyecto creado", "DiagA") && !hayMensaje(a, "Proyecto creado", "DiagB"),
          "diagnostics.list: el log de un proyecto no trae eventos de otro");

    const auto global = env.ejecutar("diag-lista-global", solicitudJson("diagnostics.list"), rc);
    CHECK(rc == 0 && esRespuestaOk(global) && global["result"].value("project", "x").empty(),
          "diagnostics.list: sin project lee el global");
    CHECK(!hayMensaje(global, "Proyecto creado", "DiagA"),
          "diagnostics.list: los eventos de un proyecto no van al global");

    const auto limpio = env.ejecutar("diag-limpiar-a", solicitudJson("diagnostics.clear", {{"project", "DiagA"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(limpio), "diagnostics.clear: borra el log del proyecto");
    a = env.ejecutar("diag-lista-a-2", solicitudJson("diagnostics.list", {{"project", "DiagA"}}), rc);
    CHECK(a["result"].value("count", -1) == 1 && hayMensaje(a, "Archivo de diagnosticos limpiado", "DiagA"),
          "diagnostics.clear: el log del proyecto queda solo con la limpieza");
    const auto b = env.ejecutar("diag-lista-b", solicitudJson("diagnostics.list", {{"project", "DiagB"}}), rc);
    CHECK(hayMensaje(b, "Proyecto creado", "DiagB"), "diagnostics.clear: no toca el log de otro proyecto");

    const auto inexistente =
        env.ejecutar("diag-lista-inexistente", solicitudJson("diagnostics.list", {{"project", "NoExiste"}}), rc);
    CHECK(rc == 3 && codigoError(inexistente) == "invalid_project",
          "diagnostics.list: proyecto inexistente -> invalid_project");
}

}  // namespace pruebas_cli
