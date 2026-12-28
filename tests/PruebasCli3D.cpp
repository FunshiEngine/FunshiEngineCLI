/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Pruebas de herramientas 3D: asset.material.create, asset.skybox.create,
// asset.mesh.create, Skybox + Material con uvScale, CubeCollider con halfExtents,
// scene.material.apply y scene.render3d.
#include "PruebasCli.h"

#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace pruebas_cli {

void probarHerramientas3D(const EntornoAislado& env) {
    int rc = 0;
    const std::string proj = "Demo3DMaps";

    auto jCrear = env.ejecutar("3d_create_proj",
                               solicitudJson("project.create", {{"name", proj}, {"dimension", 3}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jCrear), "project.create 3D para pruebas de herramientas 3D");

    // 1. asset.material.create (diffuse + normal + specular)
    auto jMat = env.ejecutar("3d_mat_create",
                             solicitudJson("asset.material.create",
                                           {{"project", proj}, {"path", "Texturas/arenisca"},
                                            {"pattern", "sandstone"}, {"width", 128}, {"height", 128},
                                            {"color", {0.78, 0.68, 0.52}}, {"accentColor", {0.50, 0.43, 0.34}}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jMat) && jMat["result"]["diffuseMap"] == "Texturas/arenisca_diffuse.png" &&
              jMat["result"]["normalMap"] == "Texturas/arenisca_normal.png" &&
              jMat["result"]["specularMap"] == "Texturas/arenisca_specular.png",
          "asset.material.create genera diffuse + normal + specular");

    // 2. asset.skybox.create (6 caras)
    auto jSky = env.ejecutar("3d_sky_create",
                             solicitudJson("asset.skybox.create",
                                           {{"project", proj}, {"path", "Texturas/Skybox/desierto"},
                                            {"preset", "desert"}, {"size", 64}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jSky) && jSky["result"]["faces"]["px"] == "Texturas/Skybox/desierto_px.png",
          "asset.skybox.create genera las 6 caras del cubemap");

    // 3. asset.mesh.create (primitiva ramp y compuesta parts)
    auto jRamp = env.ejecutar("3d_mesh_ramp",
                              solicitudJson("asset.mesh.create",
                                            {{"project", proj}, {"path", "Modelos/rampa.obj"},
                                             {"primitive", "ramp"}, {"uvWorldScale", true},
                                             {"scale", {4.0, 2.0, 6.0}}}),
                              rc);
    CHECK(rc == 0 && esRespuestaOk(jRamp) && jRamp["result"]["triangles"].get<int>() >= 8,
          "asset.mesh.create genera rampa .obj");

    auto jBox = env.ejecutar("3d_mesh_box",
                             solicitudJson("asset.mesh.create",
                                           {{"project", proj}, {"path", "Modelos/cubo_3d.obj"},
                                            {"primitive", "box"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jBox) && jBox["result"]["triangles"].get<int>() == 12,
          "asset.mesh.create genera cubo .obj de 12 triangulos");

    // 4. Escena con Skybox + fog, muro con CubeCollider(halfExtents) y Camara
    auto jObjs = env.ejecutar(
        "3d_scene_objs",
        solicitudJson(
            "scene.objects.create",
            {{"project", proj},
             {"objects",
              {
                  {{"name", "CieloDesierto"},
                   {"components",
                    {{{"componentType", "Skybox"},
                      {"prefix", "Texturas/Skybox/desierto"},
                      {"fogEnabled", true},
                      {"fogColor", {0.82, 0.74, 0.60}},
                      {"fogStart", 18.0},
                      {"fogEnd", 80.0}}}}},
                  {{"name", "MuroPrueba"},
                   {"tag", "Pared"},
                   {"position", {0.0, 2.0, -8.0}},
                   {"scale", {12.0, 4.0, 1.0}},
                   {"components",
                    {{{"componentType", "Model"}, {"value", "Modelos/cubo_3d.obj"}},
                     {{"componentType", "Collider"},
                      {"value", {{"tipo", "cubo"}, {"halfExtents", {6.0, 2.0, 0.5}}}}}}}},
                  {{"name", "RampaPrueba"},
                   {"position", {0.0, 1.0, -3.0}},
                   {"components",
                    {{{"componentType", "Model"}, {"value", "Modelos/rampa.obj"}},
                     {{"componentType", "Material"},
                      {"materialPrefix", "Texturas/arenisca"},
                      {"uvScale", {2.0, 2.0}}}}}},
                  {{"name", "Camara3D"},
                   {"tag", "MainCamera"},
                   {"position", {0.0, 2.0, 6.0}},
                   {"components",
                    {{{"componentType", "CameraComponent"}, {"fov", 70.0}, {"near", 0.1}, {"far", 150.0}}}}},
              }}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jObjs) && jObjs["result"]["applied"].get<int>() == 4,
          "scene.objects.create crea Skybox, Muro con halfExtents, Rampa y Camara");

    // 5. scene.material.apply con autoUvScale
    auto jApply = env.ejecutar("3d_mat_apply",
                               solicitudJson("scene.material.apply",
                                             {{"project", proj}, {"tag", "Pared"},
                                              {"materialPrefix", "Texturas/arenisca"},
                                              {"autoUvScale", true}, {"metersPerTile", 2.0}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jApply) && jApply["result"]["applied"].get<int>() == 1,
          "scene.material.apply aplica paquete PBR con autoUvScale");

    // Verificar persistencia de uvScale en MuroPrueba
    const int idMuro = (jApply.contains("result") && jApply["result"].contains("ids") &&
                        !jApply["result"]["ids"].empty())
                           ? jApply["result"]["ids"][0].get<int>()
                           : -1;
    auto jGet = env.ejecutar("3d_get_muro",
                             solicitudJson("scene.object.get", {{"project", proj}, {"id", idMuro}}), rc);
    bool uvOk = false;
    bool halfOk = false;
    if (rc == 0 && esRespuestaOk(jGet)) {
        for (const auto& c : jGet["result"]["object"]["components"]) {
            if (c.value("typeName", std::string()) == "Material" && c.contains("uvScale")) {
                uvOk = (c["uvScale"][0].get<double>() >= 5.5 && c["uvScale"][1].get<double>() >= 1.9);
            }
            if (c.value("typeName", std::string()) == "CubeCollider" && c.contains("halfExtents")) {
                halfOk = (c["halfExtents"][0].get<double>() > 5.5 && c["halfExtents"][2].get<double>() < 0.6);
            }
        }
    }
    CHECK(uvOk, "Material persiste uvScale calculado automaticamente (6x2)");
    CHECK(halfOk, "CubeCollider persiste halfExtents no-uniformes (6, 2, 0.5)");

    // 6. scene.render3d (camara activa + camara libre)
    auto jRender = env.ejecutar("3d_render",
                                solicitudJson("scene.render3d",
                                              {{"project", proj}, {"width", 320}, {"height", 180},
                                               {"output", "Memory/render3d_test.png"}}),
                                rc);
    CHECK(rc == 0 && esRespuestaOk(jRender) && jRender["result"]["mode"] == "3d" &&
              jRender["result"]["objectsDrawn"].get<int>() == 2 &&
              jRender["result"]["skybox"].get<bool>() && jRender["result"]["fog"].get<bool>() &&
              fs::exists(jRender["result"]["output"].get<std::string>()),
          "scene.render3d genera PNG 3D con mallas, skybox y niebla");

    // 7. Malla low-poly multi-material (dome + frustum + tapered_box + usemtl) + componente Materiales
    auto jSold = env.ejecutar(
        "3d_mesh_lowpoly",
        solicitudJson("asset.mesh.create",
                      {{"project", proj},
                       {"path", "Modelos/soldado_test.obj"},
                       {"parts",
                        {{{"primitive", "tapered_box"}, {"pos", {0, 0.9, 0}}, {"scale", {0.5, 0.6, 0.3}},
                          {"topScale", {1.2, 1.1}}, {"material", "uniforme"}},
                         {{"primitive", "dome"}, {"pos", {0, 1.5, 0}}, {"scale", {0.36, 0.28, 0.36}},
                          {"segments", 10}, {"material", "casco"}},
                         {{"primitive", "frustum"}, {"pos", {-0.14, 0.35, 0}}, {"scale", {0.18, 0.7, 0.18}},
                          {"topScale", 1.2}, {"segments", 8}, {"material", "botas"}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jSold) && jSold["result"]["parts"].get<int>() == 3,
          "asset.mesh.create genera malla low-poly multi-material (tapered_box + dome + frustum)");

    auto jObjMats = env.ejecutar(
        "3d_obj_materiales",
        solicitudJson("scene.object.create",
                      {{"project", proj},
                       {"name", "SoldadoPreview"},
                       {"position", {0, 0, -2}},
                       {"components",
                        {{{"componentType", "Model"}, {"value", "Modelos/soldado_test.obj"}},
                         {{"componentType", "Materiales"},
                          {"regions",
                           {{"uniforme", {{"diffuse", {0.18, 0.32, 0.56}}}},
                            {"casco", {{"diffuse", {0.14, 0.18, 0.26}}}},
                            {"botas", {{"diffuse", {0.12, 0.12, 0.14}}}}}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jObjMats), "scene.object.create acepta componente Materiales por region");

    // 8. asset.music.create (sintetizador multi-instrumento)
    auto jMus = env.ejecutar(
        "3d_music_create",
        solicitudJson("asset.music.create",
                      {{"project", proj},
                       {"path", "Musica/prueba_loop.wav"},
                       {"bpm", 128.0},
                       {"bars", 2},
                       {"tracks",
                        {{{"instrument", "kick"}, {"volume", 0.7}, {"pattern", "x---x---x---x---"}},
                         {{"instrument", "snare"}, {"volume", 0.5}, {"pattern", "----x-------x---"}},
                         {{"instrument", "bass"}, {"volume", 0.55}, {"notes", {{{"step", 0}, {"note", "E2"}, {"len", 4}}, {{"step", 8}, {"note", "G2"}, {"len", 4}}}}},
                         {{"instrument", "guitar"}, {"volume", 0.45}, {"notes", {{{"step", 0}, {"note", "E3"}, {"len", 4}}, {{"step", 16}, {"note", "B3"}, {"len", 4}}}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jMus) && jMus["result"]["tracks"].get<int>() == 4 &&
              jMus["result"]["durationSeconds"].get<double>() > 2.5,
          "asset.music.create sintetiza pista WAV multi-instrumento");

    // 9. project.src.write_batch / scripts.create (lote de scripts/headers)
    auto jBatchScripts = env.ejecutar(
        "batch_scripts_create",
        solicitudJson("scripts.create",
                      {{"project", proj},
                       {"files",
                        {{{"path", "Scripts/Mod/A.hpp"}, {"content", "#pragma once\ninline int valorA() { return 7; }\n"}},
                         {{"path", "Scripts/Mod/B.hpp"}, {"content", "#pragma once\n#include \"A.hpp\"\ninline int valorB() { return valorA() + 3; }\n"}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jBatchScripts) && jBatchScripts["result"]["written"].get<int>() == 2 &&
              jBatchScripts["result"]["failed"].get<int>() == 0,
          "scripts.create / project.src.write_batch escribe multiples scripts en lote");

    // 10. assets.create (lote mixto de imagen + material PBR + malla + musica)
    auto jBatchAssets = env.ejecutar(
        "batch_assets_create",
        solicitudJson("assets.create",
                      {{"project", proj},
                       {"overwrite", true},
                       {"items",
                        {{{"kind", "image"}, {"path", "Texturas/lote_icono.png"}, {"width", 32}, {"height", 32}, {"shape", "circle"}},
                         {{"kind", "material"}, {"path", "Texturas/lote_pbr"}, {"pattern", "concrete"}, {"width", 64}},
                         {{"kind", "mesh"}, {"path", "Modelos/lote_caja.obj"}, {"primitive", "box"}},
                         {{"kind", "music"}, {"path", "Musica/lote_tema.wav"}, {"bpm", 120.0}, {"bars", 1},
                          {"tracks", {{{"instrument", "kick"}, {"pattern", "x---x---x---x---"}}}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jBatchAssets) && jBatchAssets["result"]["created"].get<int>() == 4 &&
              jBatchAssets["result"]["failed"].get<int>() == 0,
          "assets.create genera multiples tipos de assets en una sola llamada");

    // 11. prefab.create (desde objeto existente) + prefabs.create (lote desde spec con hijos)
    auto jPrefabObj = env.ejecutar(
        "prefab_from_object",
        solicitudJson("prefab.create",
                      {{"project", proj}, {"name", "SoldadoPrefab"}, {"objectName", "SoldadoPreview"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jPrefabObj) && jPrefabObj["result"]["valid"].get<bool>() &&
              jPrefabObj["result"]["objects"].get<int>() == 1,
          "prefab.create serializa objeto existente a .prefab valido");

    auto jPrefabsLote = env.ejecutar(
        "prefabs_batch_create",
        solicitudJson("prefabs.create",
                      {{"project", proj},
                       {"prefabs",
                        {{{"name", "Torreta"},
                          {"spec",
                           {{"name", "TorretaRaiz"},
                            {"tag", "Enemy"},
                            {"components", {{{"componentType", "Model"}, {"value", "Modelos/lote_caja.obj"}}}},
                            {"children",
                             {{{"name", "TorretaCanon"},
                               {"position", {0, 1, 0}},
                               {"components", {{{"componentType", "Model"}, {"value", "Modelos/lote_caja.obj"}}}}}}}}}},
                         {{"name", "CajaTactica"},
                          {"spec",
                           {{"name", "CajaTactica"},
                            {"components", {{{"componentType", "Model"}, {"value", "Modelos/lote_caja.obj"}}}}}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jPrefabsLote) && jPrefabsLote["result"]["created"].get<int>() == 2 &&
              jPrefabsLote["result"]["failed"].get<int>() == 0,
          "prefabs.create genera multiples prefabs con jerarquias en lote");

    // 12. prefab.list + prefab.instantiate (multiples copias con posiciones)
    auto jPrefList = env.ejecutar("prefab_list", solicitudJson("prefab.list", {{"project", proj}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jPrefList) && jPrefList["result"]["count"].get<int>() == 3,
          "prefab.list lista los 3 prefabs creados");

    auto jPrefInst = env.ejecutar(
        "prefab_instantiate",
        solicitudJson("prefab.instantiate",
                      {{"project", proj},
                       {"name", "Torreta"},
                       {"instances",
                        {{{"name", "Torreta_A"}, {"position", {4.0, 0.0, 0.0}}},
                         {{"name", "Torreta_B"}, {"position", {-4.0, 0.0, 0.0}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jPrefInst) && jPrefInst["result"]["instantiated"].get<int>() == 2 &&
              jPrefInst["result"]["ids"].size() == 2 &&
              jPrefInst["result"]["instances"][0]["objects"].get<int>() == 2,
          "prefab.instantiate instancia multiples copias conservando hijos y posiciones");

    // 13. scene.bounds3d (medicion real 3D de mallas)
    auto jB3d = env.ejecutar("bounds3d_soldado",
                             solicitudJson("scene.bounds3d", {{"project", proj}, {"namePrefix", "Soldado"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jB3d) && jB3d["result"]["count"].get<int>() >= 1 &&
              jB3d["result"]["objects"][0].contains("meshBounds") &&
              jB3d["result"]["objects"][0]["meshBounds"]["size"][1].get<double>() > 1.2,
          "scene.bounds3d devuelve AABB 3D real de mallas en mundo");

    // 14. Bloqueo por cambios sin guardar del editor (Memory/.editor_dirty)
    const fs::path dirtyPath = env.trabajo / "datos" / "Proyects" / proj / "Memory" / ".editor_dirty";
    {
        std::error_code ec;
        fs::create_directories(dirtyPath.parent_path(), ec);
        std::ofstream f(dirtyPath);
#ifdef _WIN32
        f << "pid=" << _getpid() << "\n";
#else
        f << "pid=" << getpid() << "\n";
#endif
    }
    auto jBloq = env.ejecutar("dirty_block",
                              solicitudJson("scene.object.create", {{"project", proj}, {"name", "Bloqueado"}}),
                              rc);
    CHECK(rc != 0 && !esRespuestaOk(jBloq) && codigoError(jBloq) == "editor_unsaved_changes",
          "CLI avisa editor_unsaved_changes cuando el editor tiene cambios sin guardar");

    auto jForce = env.ejecutar("dirty_force",
                               solicitudJson("scene.object.create",
                                             {{"project", proj}, {"name", "Forzado"}, {"force", true}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jForce),
          "CLI permite mutar escena con force=true incluso con .editor_dirty");

    {
        std::error_code ec;
        fs::remove(dirtyPath, ec);
    }

    // 11. scene.render3d con modelos que el lector OBJ no entiende: un .glb
    // ilegible (antes abortaba todo con "stoi") y un OBJ con una cara corrupta.
    const std::string projGlb = "Render3DModelosRaros";
    auto jCrearGlb = env.ejecutar("glb_create_proj",
                                  solicitudJson("project.create", {{"name", projGlb}, {"dimension", 3}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jCrearGlb), "project.create para render con modelos raros");
    auto jGlb = env.ejecutar("glb_write",
                             solicitudJson("project.src.write",
                                           {{"project", projGlb},
                                            {"path", "Modelos/roto.glb"},
                                            {"content", "glTF\nf abc def ghi\nf 1/x/2 3 4\n"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jGlb), "project.src.write crea un .glb ilegible");
    auto jObjRoto = env.ejecutar("glb_obj_write",
                                 solicitudJson("project.src.write",
                                               {{"project", projGlb},
                                                {"path", "Modelos/cara_rota.obj"},
                                                {"content",
                                                 "v -1 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf a/b/c 1 2\n"}}),
                                 rc);
    CHECK(rc == 0 && esRespuestaOk(jObjRoto), "project.src.write crea un OBJ con una cara corrupta");
    auto jObjsGlb = env.ejecutar(
        "glb_scene_objs",
        solicitudJson("scene.objects.create",
                      {{"project", projGlb},
                       {"objects",
                        {{{"name", "ModeloRoto"},
                          {"position", {0.0, 0.0, -4.0}},
                          {"components", {{{"componentType", "Model"}, {"value", "Modelos/roto.glb"}}}}},
                         {{"name", "TrianguloObj"},
                          {"position", {0.0, 0.0, -4.0}},
                          {"components", {{{"componentType", "Model"}, {"value", "Modelos/cara_rota.obj"}}}}},
                         {{"name", "CamaraGlb"},
                          {"tag", "MainCamera"},
                          {"position", {0.0, 0.5, 2.0}},
                          {"components", {{{"componentType", "CameraComponent"}, {"fov", 60.0}}}}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jObjsGlb), "scene.objects.create con un .glb ilegible y un OBJ roto");
    auto jRenderGlb = env.ejecutar("glb_render",
                                   solicitudJson("scene.render3d",
                                                 {{"project", projGlb}, {"width", 160}, {"height", 90},
                                                  {"output", "Memory/render_glb.png"}}),
                                   rc);
    bool omitidoOk = false;
    if (esRespuestaOk(jRenderGlb) && jRenderGlb["result"].contains("skippedModels")) {
        for (const auto& ruta : jRenderGlb["result"]["skippedModels"]) {
            if (ruta.is_string() && ruta.get<std::string>().find("roto.glb") != std::string::npos)
                omitidoOk = true;
        }
    }
    CHECK(rc == 0 && esRespuestaOk(jRenderGlb) && fs::exists(jRenderGlb["result"]["output"].get<std::string>()),
          "scene.render3d no aborta con un .glb ilegible ni con una cara OBJ corrupta");
    CHECK(omitidoOk, "scene.render3d informa el .glb que no pudo dibujar en skippedModels");
    CHECK(esRespuestaOk(jRenderGlb) && jRenderGlb["result"]["objectsDrawn"].get<int>() == 1,
          "scene.render3d dibuja el OBJ descartando solo la cara corrupta");

    // 12. scene.stats: tres cajas con la misma malla y material forman un grupo
    // instanciable; el .glb que no se puede leer queda en meshesNotCounted.
    auto jCajaStats = env.ejecutar("stats_mesh",
                                   solicitudJson("asset.mesh.create",
                                                 {{"project", projGlb}, {"path", "Modelos/stats_caja.obj"},
                                                  {"primitive", "box"}}),
                                   rc);
    CHECK(rc == 0 && esRespuestaOk(jCajaStats), "asset.mesh.create para scene.stats");
    nlohmann::json cajas = nlohmann::json::array();
    for (int i = 0; i < 3; ++i) {
        cajas.push_back({{"name", "CajaStats" + std::to_string(i)},
                         {"position", {i * 2.0, 0.0, 0.0}},
                         {"components", {{{"componentType", "Model"}, {"value", "Modelos/stats_caja.obj"}}}}});
    }
    auto jCajas = env.ejecutar("stats_objects",
                               solicitudJson("scene.objects.create", {{"project", projGlb}, {"objects", cajas}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jCajas), "scene.objects.create con tres cajas");
    auto jStats = env.ejecutar("scene_stats", solicitudJson("scene.stats", {{"project", projGlb}}), rc);
    bool grupoOk = false;
    if (esRespuestaOk(jStats)) {
        for (const auto& g : jStats["result"]["instancing"]["groups"]) {
            if (g.value("mesh", std::string()) == "Modelos/stats_caja.obj" && g.value("objects", 0) == 3 &&
                g.value("trianglesEach", 0) == 12)
                grupoOk = true;
        }
    }
    CHECK(rc == 0 && esRespuestaOk(jStats) && jStats["result"]["models"].get<int>() == 5 &&
              jStats["result"]["triangles"].get<std::uint64_t>() >= 36,
          "scene.stats cuenta modelos y triangulos");
    CHECK(grupoOk, "scene.stats agrupa los objetos con la misma malla y material");
    bool glbOk = false;
    if (esRespuestaOk(jStats)) {
        for (const auto& r : jStats["result"]["meshesNotCounted"])
            if (r.is_string() && r.get<std::string>().find("roto.glb") != std::string::npos) glbOk = true;
    }
    CHECK(glbOk, "scene.stats informa la malla que no pudo leer");

    // 13. scene.stats cuenta con Assimp los modelos que no son OBJ: un .gltf
    // valido de dos triangulos (buffer embebido) suma 2 y no queda sin contar.
    const std::string gltf = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
        R"("nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],)"
        R"("buffers":[{"byteLength":72,"uri":"data:application/octet-stream;base64,)"
        R"(AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAACAPwAAAAAAAAAAAACAPwAAgD8AAAAAAAAAAAAAgD8AAAAA"}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":72}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":6,"type":"VEC3",)"
        R"("min":[0,0,0],"max":[1,1,0]}]})";
    auto jGltf = env.ejecutar("stats_gltf_write",
                              solicitudJson("project.src.write",
                                            {{"project", projGlb}, {"path", "Modelos/dos_tris.gltf"}, {"content", gltf}}),
                              rc);
    CHECK(rc == 0 && esRespuestaOk(jGltf), "project.src.write crea un .gltf valido");
    auto jObjGltf = env.ejecutar(
        "stats_gltf_obj",
        solicitudJson("scene.object.create",
                      {{"project", projGlb},
                       {"name", "DosTris"},
                       {"components", {{{"componentType", "Model"}, {"value", "Modelos/dos_tris.gltf"}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jObjGltf), "scene.object.create con el .gltf");
    auto jStats2 = env.ejecutar("scene_stats_gltf", solicitudJson("scene.stats", {{"project", projGlb}}), rc);
    bool gltfSinContar = false;
    if (esRespuestaOk(jStats2)) {
        for (const auto& r : jStats2["result"]["meshesNotCounted"])
            if (r.is_string() && r.get<std::string>().find("dos_tris.gltf") != std::string::npos) gltfSinContar = true;
    }
    CHECK(esRespuestaOk(jStats) && esRespuestaOk(jStats2) && !gltfSinContar &&
              jStats2["result"]["triangles"].get<std::uint64_t>() ==
                  jStats["result"]["triangles"].get<std::uint64_t>() + 2,
          "scene.stats cuenta los triangulos de un .gltf con Assimp: " + jStats2.dump());

    // 14. B2 + M2 + B1: collider_conflict, replaceCollider, bounds3d con MallaCollider,
    //     scene.collider.autofit y scene.simulate con stepPhysics real (Bullet).
    {
        // Objeto con Model escalado (1.5x) + MallaCollider + RigidBody
        auto jObjMalla = env.ejecutar(
            "malla_obj_create",
            solicitudJson("scene.object.create",
                          {{"project", proj},
                           {"name", "PropAutofit"},
                           {"position", {2.0, 5.0, 0.0}},
                           {"scale", {1.5, 1.5, 1.5}},
                           {"components",
                            {{{"componentType", "Model"}, {"value", "Modelos/lote_caja.obj"}},
                             {{"componentType", "MallaCollider"}, {"concave", false}},
                             {{"componentType", "RigidBody"}, {"masa", 0.0}}}}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jObjMalla), "crear PropAutofit con Model + MallaCollider + RigidBody");
        const int idProp = jObjMalla["result"]["id"].get<int>();

        // bounds3d debe reconocer MallaCollider y reportar colliderMismatch=false
        auto jB3Malla = env.ejecutar(
            "bounds3d_malla",
            solicitudJson("scene.bounds3d", {{"project", proj}, {"id", idProp}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jB3Malla) &&
                  jB3Malla["result"]["objects"].size() == 1 &&
                  jB3Malla["result"]["objects"][0].value("colliderType", std::string()) == "MallaCollider" &&
                  !jB3Malla["result"]["objects"][0].value("colliderMismatch", true),
              "scene.bounds3d reconoce MallaCollider alineado sin falsos positivos: " + jB3Malla.dump());

        // Intentar agregar CubeCollider sin replaceCollider debe devolver collider_conflict
        auto jConflicto = env.ejecutar(
            "addcomp_collider_conflict",
            solicitudJson("scene.object.addcomponent",
                          {{"project", proj},
                           {"id", idProp},
                           {"componentType", "CubeCollider"},
                           {"halfExtents", {0.2, 0.2, 0.2}}}),
            rc);
        CHECK(rc != 0 && !esRespuestaOk(jConflicto) && codigoError(jConflicto) == "collider_conflict",
              "addcomponent devuelve collider_conflict cuando ya existe otro Collider: " + jConflicto.dump());

        // Con replaceCollider=true reemplaza el MallaCollider y reconecta el RigidBody
        auto jReemp = env.ejecutar(
            "addcomp_collider_replace",
            solicitudJson("scene.object.addcomponent",
                          {{"project", proj},
                           {"id", idProp},
                           {"componentType", "CubeCollider"},
                           {"halfExtents", {0.2, 0.2, 0.2}},
                           {"replaceCollider", true}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jReemp) && jReemp["result"]["updated"].get<bool>(),
              "addcomponent replaceCollider=true reemplaza MallaCollider por CubeCollider");

        // Verificar que bounds3d detecta el desajuste del CubeCollider mal dimensionado (0.2 != 0.5)
        auto jB3Antes = env.ejecutar(
            "bounds3d_antes_autofit",
            solicitudJson("scene.bounds3d", {{"project", proj}, {"id", idProp}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jB3Antes) && jB3Antes["result"]["mismatchCount"].get<int>() == 1,
              "scene.bounds3d detecta desajuste en CubeCollider antes de autofit");

        // scene.collider.autofit ajusta halfExtents y offset locales al AABB exacto del Model
        auto jAutofit = env.ejecutar(
            "collider_autofit",
            solicitudJson("scene.collider.autofit", {{"project", proj}, {"id", idProp}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jAutofit) && jAutofit["result"]["fittedCount"].get<int>() == 1,
              "scene.collider.autofit ajusta CubeCollider al AABB local del Model: " + jAutofit.dump());

        auto jB3Despues = env.ejecutar(
            "bounds3d_despues_autofit",
            solicitudJson("scene.bounds3d", {{"project", proj}, {"id", idProp}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jB3Despues) && jB3Despues["result"]["mismatchCount"].get<int>() == 0,
              "tras scene.collider.autofit, scene.bounds3d reporta mismatchCount=0: " + jB3Despues.dump());

        // scene.simulate con stepPhysics=true simula caida libre real (Bullet) vs stepPhysics=false
        auto jDyn = env.ejecutar(
            "dyn_obj_create",
            solicitudJson("scene.object.create",
                          {{"project", proj},
                           {"name", "CajaCaidaLibre"},
                           {"position", {10.0, 12.0, 0.0}},
                           {"components",
                            {{{"componentType", "CubeCollider"}, {"halfExtents", {0.5, 0.5, 0.5}}},
                             {{"componentType", "RigidBody"}, {"masa", 1.0}}}}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(jDyn), "crear CajaCaidaLibre dinamica para scene.simulate");

        auto jSimNoPhys = env.ejecutar(
            "sim_no_phys",
            solicitudJson("scene.simulate",
                          {{"project", proj},
                           {"frames", 30},
                           {"dt", 0.033},
                           {"runScripts", false},
                           {"stepPhysics", false},
                           {"inspect", {"CajaCaidaLibre"}}}),
            rc);
        double ySinFis = 0.0;
        if (esRespuestaOk(jSimNoPhys) && !jSimNoPhys["result"]["inspected"].empty()) {
            for (const auto& c : jSimNoPhys["result"]["inspected"][0]["components"]) {
                if (c.value("typeName", std::string()) == "Transform") ySinFis = c["position"][1].get<double>();
            }
        }
        CHECK(rc == 0 && esRespuestaOk(jSimNoPhys) && std::fabs(ySinFis - 12.0) < 0.01,
              "scene.simulate con stepPhysics=false mantiene posicion inicial (y=" + std::to_string(ySinFis) + ")");

        auto jSimPhys = env.ejecutar(
            "sim_with_phys",
            solicitudJson("scene.simulate",
                          {{"project", proj},
                           {"frames", 30},
                           {"dt", 0.033},
                           {"runScripts", false},
                           {"stepPhysics", true},
                           {"inspect", {"CajaCaidaLibre"}}}),
            rc);
        double yConFis = 12.0;
        if (esRespuestaOk(jSimPhys) && !jSimPhys["result"]["inspected"].empty()) {
            for (const auto& c : jSimPhys["result"]["inspected"][0]["components"]) {
                if (c.value("typeName", std::string()) == "Transform") yConFis = c["position"][1].get<double>();
            }
        }
        CHECK(rc == 0 && esRespuestaOk(jSimPhys) && yConFis < 9.5,
              "scene.simulate con stepPhysics=true simula gravedad Bullet (y=" + std::to_string(yConFis) + ")");
    }
}

}  // namespace pruebas_cli
