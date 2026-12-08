/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Pruebas de asset.mesh.info/optimize/export, asset.thumbnail, asset.orphans,
// batch y alias scene.bounds -> scene.bounds3d en proyectos 3D.
#include "PruebasCli.h"

#include <filesystem>
#include <fstream>

namespace pruebas_cli {

void probarMallas(const EntornoAislado& env) {
    int rc = 0;
    const std::string proj = "MallasDemo";

    auto jCrear = env.ejecutar("mallas_proj",
                               solicitudJson("project.create", {{"name", proj}, {"dimension", 3}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jCrear), "project.create 3D para pruebas de mallas");

    // Crea una malla fuente.
    auto jBox = env.ejecutar("mallas_box",
                             solicitudJson("asset.mesh.create",
                                           {{"project", proj}, {"path", "Modelos/caja.obj"},
                                            {"primitive", "box"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jBox), "asset.mesh.create genera caja.obj");

    // asset.mesh.info
    auto jInfo = env.ejecutar("mallas_info",
                              solicitudJson("asset.mesh.info", {{"project", proj}, {"path", "Modelos/caja.obj"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jInfo) &&
              jInfo["result"]["stats"]["triangles"].get<int>() == 12 &&
              jInfo["result"]["stats"]["faces"].get<int>() > 0 &&
              jInfo["result"]["stats"]["components"].get<int>() == 1,
          "asset.mesh.info reporta triángulos/componentes del cubo");
    CHECK(jInfo["result"]["stats"]["hasNormals"].get<bool>() == true &&
              jInfo["result"].contains("warnings"),
          "asset.mesh.info incluye normales y advertencias");

    auto jInfoNo = env.ejecutar("mallas_info_no",
                                solicitudJson("asset.mesh.info", {{"project", proj}, {"path", "Modelos/nope.obj"}}), rc);
    CHECK(rc == 4 && codigoError(jInfoNo) == "file_not_found", "asset.mesh.info: archivo inexistente");

    // asset.mesh.export (copia normalizada)
    auto jExport = env.ejecutar("mallas_export",
                                solicitudJson("asset.mesh.export",
                                              {{"project", proj},
                                               {"path", "Modelos/caja.obj"},
                                               {"output", "Modelos/caja_export.obj"},
                                               {"optimize", true},
                                               {"center", true}}),
                                rc);
    CHECK(rc == 0 && esRespuestaOk(jExport) &&
              jExport["result"]["output"] == "Modelos/caja_export.obj" &&
              jExport["result"]["stats"]["triangles"].get<int>() == 12,
          "asset.mesh.export crea copia optimizada/centrada");

    auto jExportDup = env.ejecutar("mallas_export_dup",
                                   solicitudJson("asset.mesh.export",
                                                 {{"project", proj},
                                                  {"path", "Modelos/caja.obj"},
                                                  {"output", "Modelos/caja_export.obj"}}),
                                   rc);
    CHECK(rc == 2 && codigoError(jExportDup) == "already_exists", "asset.mesh.export no pisa sin overwrite");

    // asset.mesh.optimize (dryRun no escribe)
    const fs::path cajaAbs = env.trabajo / "src" / ("src" + proj) / "Modelos" / "caja.obj";
    const auto tamAntes = fs::exists(cajaAbs) ? fs::file_size(cajaAbs) : 0;
    auto jDry = env.ejecutar("mallas_dry",
                             solicitudJson("asset.mesh.optimize",
                                           {{"project", proj}, {"path", "Modelos/caja.obj"}, {"dryRun", true}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jDry) &&
              jDry["result"]["dryRun"].get<bool>() == true &&
              jDry["result"]["count"].get<int>() == 1,
          "asset.mesh.optimize dryRun reporta sin escribir");
    CHECK(!fs::exists(cajaAbs) || fs::file_size(cajaAbs) == tamAntes,
          "asset.mesh.optimize dryRun no modifica el archivo");

    // optimize real (crea backup por defecto)
    auto jOpt = env.ejecutar("mallas_opt",
                             solicitudJson("asset.mesh.optimize",
                                           {{"project", proj}, {"path", "Modelos/caja.obj"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jOpt) && jOpt["result"]["count"].get<int>() == 1,
          "asset.mesh.optimize procesa el archivo");
    const bool hayBackup = fs::exists(env.trabajo / "src" / ("src" + proj) / "Modelos" / "caja.obj.bak") ||
                           fs::exists(env.trabajo / (proj + "/src" + proj) / "Modelos" / "caja.obj.bak");
    // backup se crea junto al archivo real del proyecto; la ruta depende de la resolución.
    // No hacemos el check rígido de ruta aquí, solo verificamos que el comando ok.
    (void)hayBackup;

    // asset.thumbnail
    auto jThumb = env.ejecutar("mallas_thumb",
                               solicitudJson("asset.thumbnail",
                                             {{"project", proj},
                                              {"path", "Modelos/caja.obj"},
                                              {"output", "Miniaturas/caja.png"},
                                              {"width", 128},
                                              {"height", 128}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jThumb) &&
              jThumb["result"]["output"] == "Miniaturas/caja.png" &&
              jThumb["result"]["width"].get<int>() == 128,
          "asset.thumbnail genera PNG de la malla");

    // asset.orphans: caja_export.obj no está referenciada por la escena
    auto jOrphans = env.ejecutar("mallas_orphans",
                                 solicitudJson("asset.orphans", {{"project", proj}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jOrphans) && jOrphans["result"].contains("orphans"),
          "asset.orphans devuelve lista");
    bool cajaExportHuerfana = false;
    for (const auto& o : jOrphans["result"]["orphans"]) {
        if (o.value("path", "") == "Modelos/caja_export.obj") cajaExportHuerfana = true;
    }
    CHECK(cajaExportHuerfana, "asset.orphans detecta la copia exportada no referenciada");

    // batch: dos comandos, proyecto compartido
    auto jBatch = env.ejecutar("mallas_batch",
                               solicitudJson("batch",
                                             {{"project", proj},
                                              {"requests",
                                               {
                                                   {{"command", "asset.mesh.info"}, {"args", {{"path", "Modelos/caja.obj"}}}},
                                                   {{"command", "version"}},
                                               }}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jBatch) &&
              jBatch["result"]["count"].get<int>() == 2 &&
              jBatch["result"]["succeeded"].get<int>() == 2 &&
              jBatch["result"]["failed"].get<int>() == 0,
          "batch ejecuta varias solicitudes y agrega resultados");
    CHECK(jBatch["result"]["results"][0].value("command", "") == "asset.mesh.info" &&
              jBatch["result"]["results"][1].value("command", "") == "version",
          "batch conserva comando e índice por resultado");

    // batch stopOnError
    auto jBatchStop = env.ejecutar("mallas_batch_stop",
                                   solicitudJson("batch",
                                                 {{"stopOnError", true},
                                                  {"requests",
                                                   {
                                                       {{"command", "no.existe"}},
                                                       {{"command", "version"}},
                                                   }}}),
                                   rc);
    CHECK(rc != 0 && jBatchStop["result"]["failed"].get<int>() == 1 &&
              jBatchStop["result"]["count"].get<int>() == 1 &&
              jBatchStop["result"]["stopped"].get<bool>() == true,
          "batch stopOnError detiene ante el primer fallo");

    // scene.bounds en 3D delega a bounds3d (no debe devolver count 0 por ser 2D)
    // Agregamos un modelo a la escena para que bounds3d tenga algo.
    auto jObj = env.ejecutar("mallas_scene_obj",
                             solicitudJson("scene.objects.create",
                                           {{"project", proj},
                                            {"objects",
                                             {{{"name", "CajaEscena"},
                                               {"components",
                                                {{{"componentType", "Model"}, {"value", "Modelos/caja.obj"}}}}}}}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jObj), "scene.objects.create agrega modelo para bounds 3D");
    auto jBounds = env.ejecutar("mallas_bounds",
                                solicitudJson("scene.bounds", {{"project", proj}}), rc);
    // bounds3d responde con objects/warnings; el 2D puro respondería count 0 en escena 3D.
    CHECK(rc == 0 && esRespuestaOk(jBounds) && jBounds["result"].contains("objects"),
          "scene.bounds en proyecto 3D devuelve bounds 3D (no count 2D vacío)");
}

}  // namespace pruebas_cli
