/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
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
// Pruebas de multi-escena (--scene, scenes.*), Canvas UI (scene.canvas.*),
// SerializeField en scene.object.get, script.compile recursivo,
// script.cache.clear, logs.tail y scene.simulate avanzado.
#include "PruebasCli.h"

#include <cmath>
#include <fstream>
#include <map>

namespace pruebas_cli {

void probarMultiEscenaCanvasYSimulacion(const EntornoAislado& env) {
    int rc = 0;
    const std::string proy = "ProyectoMultiPong";

    // 1. Crear proyecto.
    auto r = env.ejecutar("ms_create_proj",
                          solicitudJson("project.create", {{"name", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: project.create ok");

    // 2. scenes.list inicial.
    r = env.ejecutar("ms_scenes_list0",
                     solicitudJson("scenes.list", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scenes.list inicial ok");
    CHECK(r["result"]["count"].get<int>() == 1, "ms: 1 escena inicial");

    // 3. scenes.create, rename, set_initial.
    r = env.ejecutar("ms_scenes_create_menu",
                     solicitudJson("scenes.create", {{"project", proy}, {"name", "Menu"}}), rc);
    CHECK(esRespuestaOk(r), "ms: scenes.create Menu ok");
    const std::string menuId = r["result"]["scene"]["id"].get<std::string>();
    CHECK(!menuId.empty(), "ms: menuId no vacio");

    r = env.ejecutar("ms_scenes_create_juego",
                     solicitudJson("scenes.create",
                                   {{"project", proy}, {"name", "Juego"}, {"setInitial", true}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scenes.create Juego ok");
    const std::string juegoId = r["result"]["scene"]["id"].get<std::string>();
    CHECK(r["result"]["initial"].get<std::string>() == juegoId, "ms: Juego es inicial");

    r = env.ejecutar("ms_scenes_rename",
                     solicitudJson("scenes.rename",
                                   {{"project", proy}, {"id", menuId}, {"newName", "MenuPrincipal"}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scenes.rename ok");
    CHECK(r["result"]["scene"]["name"].get<std::string>() == "MenuPrincipal",
          "ms: nombre renombrado a MenuPrincipal");

    r = env.ejecutar("ms_scenes_set_initial",
                     solicitudJson("scenes.set_initial",
                                   {{"project", proy}, {"name", "MenuPrincipal"}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scenes.set_initial ok");
    CHECK(r["result"]["initial"].get<std::string>() == menuId, "ms: MenuPrincipal es inicial");

    // 4. Flag global --scene aisla objetos entre escenas.
    r = env.ejecutarCon("ms_create_obj_juego", {"--scene", "Juego"},
                        solicitudJson("scene.object.create",
                                      {{"project", proy}, {"name", "PelotaJuego"}}),
                        rc);
    CHECK(esRespuestaOk(r), "ms: scene.object.create --scene Juego ok");

    r = env.ejecutarCon("ms_objects_juego", {"--scene", "Juego"},
                        solicitudJson("scene.objects", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scene.objects --scene Juego ok");
    bool encontroEnJuego = false;
    for (const auto& o : r["result"]["root"]) {
        if (o.value("name", "") == "PelotaJuego") encontroEnJuego = true;
    }
    CHECK(encontroEnJuego, "ms: PelotaJuego existe en Juego");

    r = env.ejecutar("ms_objects_principal",
                     solicitudJson("scene.objects", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scene.objects en Principal ok");
    bool encontroEnPrincipal = false;
    for (const auto& o : r["result"]["root"]) {
        if (o.value("name", "") == "PelotaJuego") encontroEnPrincipal = true;
    }
    CHECK(!encontroEnPrincipal, "ms: PelotaJuego no aparece en Principal");

    // Escena inexistente con --scene debe fallar con scene_not_found.
    r = env.ejecutarCon("ms_scene_missing", {"--scene", "NoExiste"},
                        solicitudJson("scene.objects", {{"project", proy}}), rc);
    CHECK(!esRespuestaOk(r) && codigoError(r) == "scene_not_found",
          "ms: --scene inexistente devuelve scene_not_found");

    // 5. scenes.validate limpio y luego con errores/huerfanos.
    r = env.ejecutar("ms_save_principal",
                     solicitudJson("scene.save", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scene.save Principal ok");
    r = env.ejecutar("ms_validate_ok",
                     solicitudJson("scenes.validate", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scenes.validate ok");
    CHECK(r["result"]["valid"].get<bool>(), "ms: proyecto limpio es valido: " + r.dump());
    CHECK(r["result"]["warningCount"].get<int>() == 0,
          "ms: proyecto limpio no reporta orphan_object_db falsos: " + r.dump());
    CHECK(r["result"]["scenesChecked"].get<int>() == 3, "ms: audito 3 escenas");

    // Agregar SpriteRenderer con textura rota en Juego para probar validacion.
    r = env.ejecutarCon("ms_add_broken_sprite", {"--scene", "Juego"},
                        solicitudJson("scene.object.create",
                                      {{"project", proy},
                                       {"name", "SpriteRoto"},
                                       {"components",
                                        nlohmann::json::array(
                                            {{{"componentType", "SpriteRenderer"},
                                              {"texture", "Texturas/no_existe.png"}}})}}),
                        rc);
    CHECK(esRespuestaOk(r), "ms: objeto con sprite inexistente creado");

    // Crear ObjectN999.db huerfano en Principal.
    r = env.ejecutar("ms_data_paths", solicitudJson("data.paths"), rc);
    const fs::path dataDir(r["result"]["cli"]["root"].get<std::string>());
    const fs::path huerfano = dataDir / "Proyects" / proy / "Memory" / "Binarios" / "Scene" / "ObjectN999.db";
    {
        std::ofstream ofs(huerfano, std::ios::binary);
        ofs << "dummy";
    }

    r = env.ejecutar("ms_validate_fail",
                     solicitudJson("scenes.validate", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scenes.validate ejecuto");
    CHECK(!r["result"]["valid"].get<bool>(), "ms: detecto errores en proyecto roto");
    CHECK(r["result"]["errorCount"].get<int>() >= 1, "ms: al menos 1 error");
    CHECK(r["result"]["warningCount"].get<int>() >= 1, "ms: al menos 1 warning por huerfano");
    bool vioAssetFaltante = false, vioHuerfano = false;
    for (const auto& issue : r["result"]["issues"]) {
        if (issue.value("code", "") == "missing_asset") vioAssetFaltante = true;
        if (issue.value("code", "") == "orphan_object_db") vioHuerfano = true;
    }
    CHECK(vioAssetFaltante, "ms: issue missing_asset reportado");
    CHECK(vioHuerfano, "ms: issue orphan_object_db reportado");
    fs::remove(huerfano);

    // 6. Canvas UI: crear Canvas + panel + boton + texto, editar y consultar tree.
    r = env.ejecutar("ms_canvas_add",
                     solicitudJson("scene.canvas.element.add",
                                   {{"project", proy},
                                    {"type", "canvas"},
                                    {"name", "CanvasHud"},
                                    {"reference", {1280, 720}}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.element.add canvas ok");

    r = env.ejecutar("ms_canvas_btn",
                     solicitudJson("scene.canvas.element.add",
                                   {{"project", proy},
                                    {"type", "button"},
                                    {"name", "btn_jugar_2p"},
                                    {"text", "Jugar 2P"},
                                    {"anchorMin", {0.5, 0.5}},
                                    {"anchorMax", {0.5, 0.5}},
                                    {"pivot", {0.5, 0.5}},
                                    {"position", {0, 0}},
                                    {"size", {240, 64}}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.element.add button ok");

    r = env.ejecutar("ms_canvas_set",
                     solicitudJson("scene.canvas.element.set",
                                   {{"project", proy},
                                    {"name", "btn_jugar_2p"},
                                    {"position", {12, -8}},
                                    {"interactable", true}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.element.set ok");

    r = env.ejecutar("ms_canvas_tree",
                     solicitudJson("scene.canvas.tree",
                                   {{"project", proy}, {"width", 1280}, {"height", 720}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.tree ok");
    CHECK(r["result"]["count"].get<int>() == 1, "ms: 1 canvas en tree");
    CHECK(r["result"]["canvases"][0]["children"].size() == 1, "ms: 1 hijo en canvas");
    CHECK(r["result"]["canvases"][0]["children"][0]["name"].get<std::string>() == "btn_jugar_2p",
          "ms: boton en tree");
    CHECK(r["result"]["canvases"][0]["children"][0].contains("resolvedRect"),
          "ms: resolvedRect presente");

    // 7. Script en subcarpeta Assets/Scripts/ + SerializeField + scene.simulate completo.
    const std::string codigoScript = R"CPP(
#include "Behaviour/IScriptBehaviour.h"
#include "Behaviour/Reflection/BehaviourReflection.h"
#include <iostream>

class ControladorPong : public IScriptBehaviour {
public:
    int puntaje = 5;
    bool clickVisto = false;
    bool touchVisto = false;
    bool tareaHecha = false;

    REFLECT_INICIO(ControladorPong)
        REFLECT_CAMPO(puntaje)
        REFLECT_CAMPO(clickVisto)
        REFLECT_CAMPO(touchVisto)
        REFLECT_CAMPO(tareaHecha)
    REFLECT_FIN
    std::vector<ReflejoScripts::DefCampo> camposReflejados() const override { return reflexion(); }

    void onStart(GameObject*) override {
        if (servicios && servicios->partidaFijarNumero) {
            servicios->partidaFijarNumero("score", 42.0);
        }
        if (servicios && servicios->accionDefinir && servicios->accionAgregarBinding) {
            servicios->accionDefinir("SubirP1", 1);
            servicios->accionAgregarBinding("SubirP1", "tactil_virtual", "TOUCH_P1_UP", 1.0f, 0);
        }
        if (servicios && servicios->tareaDespues) {
            servicios->tareaDespues(
                0.02f,
                [](void* d) {
                    auto* self = static_cast<ControladorPong*>(d);
                    self->tareaHecha = true;
                    std::cout << "TAREA_OK\n";
                },
                nullptr, this);
        }
    }

    void onUpdate(GameObject* owner, float) override {
        if (!servicios) return;
        if (servicios->accionValor && servicios->accionValor("SubirP1") > 0.5f) {
            touchVisto = true;
            if (servicios->partidaFijarLogico) servicios->partidaFijarLogico("touch_ok", true);
        }
        if (servicios->interfazNativaDeObjeto && servicios->interfazNativaBotonPulsado) {
            void* ui = servicios->interfazNativaDeObjeto("CanvasHud");
            if (ui && servicios->interfazNativaBotonPulsado(ui, "btn_jugar_2p")) {
                clickVisto = true;
                puntaje += 10;
                if (servicios->partidaFijarLogico) servicios->partidaFijarLogico("click_ok", true);
                std::cout << "CLICK_OK\n";
            }
        }
        if (clickVisto && tareaHecha && touchVisto && servicios->cargarEscena) {
            servicios->cargarEscena("MenuPrincipal");
        }
        (void)owner;
    }

    void onStop(GameObject*) override {}
};

extern "C" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(
    const MotorScript::ApiScriptGameObject*) { return new ControladorPong(); }
)CPP";

    r = env.ejecutar("ms_write_script",
                     solicitudJson("project.src.write",
                                   {{"project", proy},
                                    {"path", "Assets/Scripts/ControladorPong.cpp"},
                                    {"content", codigoScript}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: script escrito en Assets/Scripts/");

    r = env.ejecutar("ms_script_list",
                     solicitudJson("script.list", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r) && r["result"]["count"].get<int>() >= 1,
          "ms: script.list recursivo encontro el script");

    r = env.ejecutar("ms_script_compile",
                     solicitudJson("script.compile", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: script.compile recursivo ok");
    CHECK(r["result"]["compiled"].get<int>() >= 1 && r["result"]["failed"].get<int>() == 0,
          "ms: script compilado en subcarpeta");

    r = env.ejecutar("ms_obj_ctrl",
                     solicitudJson("scene.object.create",
                                   {{"project", proy},
                                    {"name", "Controlador"},
                                    {"components",
                                     nlohmann::json::array(
                                         {{{"componentType", "Script"},
                                           {"value", "Assets/Scripts/ControladorPong.cpp"}}})}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: objeto Controlador creado");
    const int ctrlId = r["result"]["id"].get<int>();

    r = env.ejecutar("ms_setfield",
                     solicitudJson("scene.object.setfield",
                                   {{"project", proy},
                                    {"id", ctrlId},
                                    {"field", "puntaje"},
                                    {"value", {{"v", 77}}}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.object.setfield puntaje=77 ok: " + r.dump());

    r = env.ejecutar("ms_obj_get",
                     solicitudJson("scene.object.get", {{"project", proy}, {"id", ctrlId}}), rc);
    CHECK(esRespuestaOk(r), "ms: scene.object.get ok");
    bool vioValorSerializeField = false;
    for (const auto& c : r["result"]["object"]["components"]) {
        if (c.value("typeName", "") == "Script" && c.contains("values") &&
            c["values"].contains("puntaje") && c["values"]["puntaje"].get<int>() == 77) {
            vioValorSerializeField = true;
        }
    }
    CHECK(vioValorSerializeField, "ms: scene.object.get devolvio valor SerializeField=77: " + r.dump());

    // 8. scene.simulate: tareas, clickWidget, touchVirtual, transicion, partida, inspect, renderOutput,
    // captureFrames, sceneHistory, activeMusic, scriptErrors y releaseWidget/pointerId.
    r = env.ejecutar("ms_simulate",
                     solicitudJson("scene.simulate",
                                   {{"project", proy},
                                    {"frames", 20},
                                    {"dt", 0.016},
                                    {"includeUI", true},
                                    {"renderOutput", "Memory/sim_canvas.png"},
                                    {"captureFrames", nlohmann::json::array({0, 4})},
                                    {"inspect", {"Controlador"}},
                                    {"inputsTimeline",
                                     nlohmann::json::array(
                                         {{{"frame", 1}, {"touchVirtual", {{"TOUCH_P1_UP", 1.0}}}, {"untilFrame", 4}},
                                          {{"frame", 2}, {"clickWidget", "btn_jugar_2p"}, {"pointerId", 7}},
                                          {{"frame", 2}, {"holdWidget", "btn_jugar_2p"}, {"pointerId", 8}},
                                          {{"frame", 4}, {"releaseWidget", "btn_jugar_2p"}, {"pointerId", 8}}})}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.simulate ok: " + r.dump());
    if (esRespuestaOk(r)) {
        const auto& res = r["result"];
        CHECK(res["partida"].value("score", 0.0) == 42.0,
              "ms: partida.score persistio tras transicion: " + res.dump());
        CHECK(res["partida"].value("touch_ok", false),
              "ms: touchVirtual activo accion SubirP1: " + res.dump());
        CHECK(res["partida"].value("click_ok", false),
              "ms: clickWidget disparo btn_jugar_2p: " + res.dump());
        CHECK(res["tasks"].value("completed", 0) >= 1,
              "ms: ScriptRuntime::tareas bombeo tareaDespues: " + res.dump());
        CHECK(res["activeScene"].value("name", std::string()) == "MenuPrincipal",
              "ms: transicion real a MenuPrincipal: " + res.dump());
        CHECK(!res["sceneTransitions"].empty(), "ms: sceneTransitions reportado");
        CHECK(res.contains("sceneHistory") && res["sceneHistory"].is_array() &&
                  !res["sceneHistory"].empty() &&
                  res["sceneHistory"][0].value("to", "") == "MenuPrincipal",
              "ms: sceneHistory detallado reportado: " + res.dump());
        CHECK(res.contains("activeMusic") && res.contains("musicPlaying"),
              "ms: activeMusic y musicPlaying presentes");
        CHECK(res.contains("scriptErrors") && res["scriptErrors"].is_array() &&
                  res["scriptErrors"].empty(),
              "ms: scriptErrors vacio en script sano");
        CHECK(res.contains("captures") && res["captures"].size() == 2 &&
                  res["captures"][0].value("ok", false) &&
                  fs::is_regular_file(res["captures"][0]["output"].get<std::string>()),
              "ms: captureFrames genero los PNG solicitados: " + res.dump());
        CHECK(res.contains("renderOutput") &&
                  fs::is_regular_file(res["renderOutput"].get<std::string>()),
              "ms: renderOutput PNG generado con Canvas UI");
    }

    // 8b. C1: scenes.duplicate, scene.list --scene, scene.camera.setActive --scene y batch con scene.
    r = env.ejecutar("ms_scenes_duplicate",
                     solicitudJson("scenes.duplicate",
                                   {{"project", proy}, {"source", "Juego"}, {"newName", "JuegoCopia"}}),
                     rc);
    CHECK(esRespuestaOk(r) && r["result"].value("duplicated", false),
          "ms: scenes.duplicate ok: " + r.dump());

    r = env.ejecutarCon("ms_objects_copia", {"--scene", "JuegoCopia"},
                        solicitudJson("scene.objects", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r), "ms: scene.objects --scene JuegoCopia ok");
    bool encontroEnCopia = false;
    for (const auto& o : r["result"]["root"]) {
        if (o.value("name", "") == "PelotaJuego") encontroEnCopia = true;
    }
    CHECK(encontroEnCopia, "ms: PelotaJuego fue duplicado en JuegoCopia");

    r = env.ejecutarCon("ms_scene_list_juego", {"--scene", "Juego"},
                        solicitudJson("scene.list", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r) && r["result"].value("sceneName", "") == "Juego",
          "ms: scene.list respeta --scene Juego: " + r.dump());

    r = env.ejecutar("ms_batch_scene",
                     solicitudJson("batch",
                                   {{"project", proy},
                                    {"scene", "Juego"},
                                    {"requests",
                                     nlohmann::json::array(
                                         {{{"command", "scene.object.create"},
                                           {"args",
                                            {{"name", "CamJuego"},
                                             {"components",
                                              nlohmann::json::array(
                                                  {{{"componentType", "CameraComponent"}}})}}}},
                                          {{"command", "scene.objects"}}})}}),
                     rc);
    CHECK(esRespuestaOk(r) && r["result"].value("failed", 1) == 0,
          "ms: batch propago scene=Juego: " + r.dump());
    const int camJuegoId = r["result"]["results"][0]["result"]["id"].get<int>();

    r = env.ejecutarCon("ms_cam_juego", {"--scene", "Juego"},
                        solicitudJson("scene.camera.setActive",
                                      {{"project", proy}, {"id", camJuegoId}}),
                        rc);
    CHECK(esRespuestaOk(r) && r["result"].value("sceneId", "") == juegoId,
          "ms: scene.camera.setActive en escena secundaria: " + r.dump());

    // 8c. C2: scene.ui.list / scene.ui.layout sobre Canvas + scene.ui.audit.
    r = env.ejecutar("ms_ui_list_canvas",
                     solicitudJson("scene.ui.list", {{"project", proy}}), rc);
    CHECK(esRespuestaOk(r) && r["result"]["count"].get<int>() >= 1 &&
              r["result"]["interfaces"][0]["widgetCount"].get<int>() >= 1,
          "ms: scene.ui.list devuelve widgets de Canvas nativo: " + r.dump());

    r = env.ejecutar("ms_ui_layout_canvas",
                     solicitudJson("scene.ui.layout",
                                   {{"project", proy}, {"width", 1280}, {"height", 720}}),
                     rc);
    CHECK(esRespuestaOk(r) && r["result"]["count"].get<int>() >= 1,
          "ms: scene.ui.layout resuelve widgets de Canvas nativo: " + r.dump());

    // Agregar segundo boton solapado, un elemento fuera de pantalla y una ImagenUI rota.
    r = env.ejecutar("ms_canvas_btn2",
                     solicitudJson("scene.canvas.element.add",
                                   {{"project", proy},
                                    {"type", "button"},
                                    {"name", "btn_solapado"},
                                    {"text", "Solapado"},
                                    {"anchorMin", {0.5, 0.5}},
                                    {"anchorMax", {0.5, 0.5}},
                                    {"pivot", {0.5, 0.5}},
                                    {"position", {20, 0}},
                                    {"size", {240, 64}}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: btn_solapado agregado");

    r = env.ejecutar("ms_canvas_img_rota",
                     solicitudJson("scene.canvas.element.add",
                                   {{"project", proy},
                                    {"type", "image"},
                                    {"name", "img_rota"},
                                    {"texture", "Texturas/no_existe_ui.png"},
                                    {"anchorMin", {1.0, 1.0}},
                                    {"anchorMax", {1.0, 1.0}},
                                    {"pivot", {0.0, 0.0}},
                                    {"position", {50, 50}},
                                    {"size", {100, 100}}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: img_rota agregada");

    r = env.ejecutar("ms_ui_audit",
                     solicitudJson("scene.ui.audit",
                                   {{"project", proy},
                                    {"resolutions",
                                     nlohmann::json::array({{1920, 1080}, {1280, 720}})}}),
                     rc);
    CHECK(esRespuestaOk(r) && !r["result"].value("valid", true),
          "ms: scene.ui.audit detecto problemas UI: " + r.dump());
    bool vioOverlap = false, vioOob = false, vioMissingTex = false;
    for (const auto& iss : r["result"]["issues"]) {
        const std::string t = iss.value("type", "");
        if (t == "overlap") vioOverlap = true;
        if (t == "out_of_bounds") vioOob = true;
        if (t == "missing_texture") vioMissingTex = true;
    }
    CHECK(vioOverlap && vioOob && vioMissingTex,
          "ms: scene.ui.audit reporto overlap, out_of_bounds y missing_texture: " + r.dump());

    // 8c2. scene.ui.layout da el id de cada elemento del Canvas y scene.ui.group.set
    // cambia de verdad los objetos hijos (antes respondia ok sobre un lienzo temporal).
    r = env.ejecutar("ms_ui_tree_ids",
                     solicitudJson("scene.canvas.tree",
                                   {{"project", proy}, {"width", 1280}, {"height", 720}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.tree para ids ok");
    const int canvasHudId = r["result"]["canvases"][0]["id"].get<int>();
    std::map<std::string, nlohmann::json> antesGrupo;
    for (const auto& h : r["result"]["canvases"][0]["children"])
        antesGrupo[h.value("name", "")] = h;
    CHECK(antesGrupo.count("btn_jugar_2p") && antesGrupo.count("btn_solapado"),
          "ms: los dos botones estan en el Canvas: " + r.dump());

    r = env.ejecutar("ms_ui_layout_ids",
                     solicitudJson("scene.ui.layout",
                                   {{"project", proy}, {"id", canvasHudId}, {"width", 1280}, {"height", 720}}),
                     rc);
    bool overlapConIds = false;
    for (const auto& w : r["result"]["warnings"]) {
        if (w.value("type", "") == "button_overlap" && w.value("elementIdA", 0) > 0 &&
            w.value("elementIdB", 0) > 0 && w.value("elementIdA", 0) != w.value("elementIdB", 0))
            overlapConIds = true;
    }
    CHECK(esRespuestaOk(r) && overlapConIds,
          "ms: scene.ui.layout informa elementIdA/elementIdB en button_overlap: " + r.dump());

    r = env.ejecutar("ms_ui_group_canvas",
                     solicitudJson("scene.ui.group.set",
                                   {{"project", proy},
                                    {"id", canvasHudId},
                                    {"prefix", "btn_"},
                                    {"visible", false},
                                    {"deltaPosition", {5, 0}},
                                    {"color", {1.0, 0.0, 0.0, 1.0}}}),
                     rc);
    CHECK(esRespuestaOk(r) && r["result"].value("count", 0) == 2 &&
              r["result"]["modified"].size() == 2,
          "ms: scene.ui.group.set modifica 2 elementos btn_ sin repetir: " + r.dump());

    r = env.ejecutar("ms_ui_tree_despues",
                     solicitudJson("scene.canvas.tree",
                                   {{"project", proy}, {"width", 1280}, {"height", 720}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: scene.canvas.tree despues del grupo ok");
    int cambiadosBien = 0;
    for (const auto& h : r["result"]["canvases"][0]["children"]) {
        const std::string n = h.value("name", "");
        if (n.rfind("btn_", 0) != 0 || !antesGrupo.count(n)) continue;
        const float x0 = antesGrupo[n]["rectTransform"]["position"][0].get<float>();
        const float x1 = h["rectTransform"]["position"][0].get<float>();
        const bool oculto = !h.value("active", true);
        const bool rojo = h.contains("button") && h["button"]["normalColor"][0].get<float>() > 0.99f &&
                          h["button"]["normalColor"][1].get<float>() < 0.01f;
        if (oculto && std::abs(x1 - (x0 + 5.0f)) < 0.01f && rojo) ++cambiadosBien;
    }
    CHECK(cambiadosBien == 2,
          "ms: los hijos btn_ quedaron ocultos, desplazados y en rojo en la escena: " + r.dump());

    // 8d. C4: asset.audio.audit (WAV sano, WAV corto y archivos corruptos).
    r = env.ejecutar("ms_audio_ok",
                     solicitudJson("asset.create",
                                   {{"project", proy},
                                    {"path", "Sonidos/bueno.wav"},
                                    {"duration", 0.3},
                                    {"volume", 0.5}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: WAV sano creado");
    r = env.ejecutar("ms_audio_corto",
                     solicitudJson("asset.create",
                                   {{"project", proy},
                                    {"path", "Sonidos/corto.wav"},
                                    {"duration", 0.02},
                                    {"volume", 1.0}}),
                     rc);
    CHECK(esRespuestaOk(r), "ms: WAV corto creado");
    const fs::path dirSonidos = dataDir / "Proyects" / proy / ("src" + proy) / "Sonidos";
    {
        std::ofstream badWav(dirSonidos / "corrupto.wav", std::ios::binary);
        badWav << "NOT_A_WAV";
        std::ofstream badOgg(dirSonidos / "roto.ogg", std::ios::binary);
        badOgg << "BAD!";
    }
    r = env.ejecutar("ms_audio_audit",
                     solicitudJson("asset.audio.audit",
                                   {{"project", proy}, {"minDuration", 0.05}}),
                     rc);
    CHECK(esRespuestaOk(r) && r["result"].value("scanned", 0) >= 4 &&
              !r["result"].value("valid", true),
          "ms: asset.audio.audit escaneo audios y detecto errores: " + r.dump());
    bool vioInvalidWav = false, vioCorruptOgg = false, vioTooShort = false;
    for (const auto& iss : r["result"]["issues"]) {
        const std::string c = iss.value("code", "");
        if (c == "invalid_wav") vioInvalidWav = true;
        if (c == "corrupt_audio") vioCorruptOgg = true;
        if (c == "too_short") vioTooShort = true;
    }
    CHECK(vioInvalidWav && vioCorruptOgg && vioTooShort,
          "ms: asset.audio.audit reporto invalid_wav, corrupt_audio y too_short: " + r.dump());

    // 9. script.cache.clear.
    r = env.ejecutar("ms_cache_clear", solicitudJson("script.cache.clear"), rc);
    CHECK(esRespuestaOk(r) && r["result"].contains("cacheDir"), "ms: script.cache.clear ok");

    // 10. logs.tail con filtro module.
    const fs::path logsDir = dataDir / "logs";
    fs::create_directories(logsDir);
    const fs::path logPrueba = logsDir / "FunshiEngineGL_2026-12-18_999999.log";
    {
        std::ofstream lf(logPrueba);
        lf << "[Audio] inicializado ok\n";
        lf << "[escena] cargada escena principal\n";
        lf << "[SpriteRenderer] textura lista\n";
        lf << "[escena] guardada escena principal\n";
    }
    r = env.ejecutar("ms_logs_tail",
                     solicitudJson("logs.tail", {{"lines", 10}, {"module", "escena"}}), rc);
    CHECK(esRespuestaOk(r), "ms: logs.tail ok");
    CHECK(r["result"]["lines"].size() == 2, "ms: logs.tail filtro exactamente 2 lineas [escena]");
    fs::remove(logPrueba);

    // 11. scenes.delete.
    r = env.ejecutar("ms_scenes_delete",
                     solicitudJson("scenes.delete", {{"project", proy}, {"name", "Juego"}}), rc);
    CHECK(esRespuestaOk(r) && r["result"]["deleted"].get<bool>(), "ms: scenes.delete Juego ok");

    // 12. T-P3-C2: script.compile_all (alias + command.schema + captureWarnings + strict).
    {
        r = env.ejecutar("ms_schema_compile_all",
                         solicitudJson("command.schema", {{"command", "script.compile_all"}}), rc);
        CHECK(esRespuestaOk(r) && r["result"].value("command", "") == "script.compile",
              "ms: command.schema resuelve alias script.compile_all: " + r.dump());

        const std::string srcWarn =
            "#include \"Behaviour/IScriptBehaviour.h\"\n"
            "class WarnScript : public IScriptBehaviour {\n"
            "public:\n"
            "    void onStart(GameObject*) override {}\n"
            "    void onUpdate(GameObject*, float) override { int sinUsar = 7; }\n"
            "};\n"
            "extern \"C\" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(\n"
            "    const MotorScript::ApiScriptGameObject*) { return new WarnScript(); }\n";
        r = env.ejecutar("ms_write_warn_script",
                         solicitudJson("project.src.write",
                                       {{"project", proy},
                                        {"path", "Assets/Scripts/WarnScript.cpp"},
                                        {"content", srcWarn}}),
                         rc);
        CHECK(esRespuestaOk(r), "ms: script con warning creado");

        r = env.ejecutar("ms_compile_warn",
                         solicitudJson("script.compile_all",
                                       {{"project", proy},
                                        {"path", "Assets/Scripts/WarnScript.cpp"},
                                        {"captureWarnings", true}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("compiled", 0) == 1 &&
                  r["result"].value("warningCount", 0) >= 1,
              "ms: script.compile_all captureWarnings captura warning: " + r.dump());

        r = env.ejecutar("ms_compile_strict",
                         solicitudJson("script.compile_all",
                                       {{"project", proy},
                                        {"path", "Assets/Scripts/WarnScript.cpp"},
                                        {"strict", true}}),
                         rc);
        CHECK(!esRespuestaOk(r) && codigoError(r) == "compile_failed",
              "ms: script.compile_all strict=true falla ante warning: " + r.dump());

        r = env.ejecutar("ms_del_warn_script",
                         solicitudJson("script.delete",
                                       {{"project", proy}, {"path", "Assets/Scripts/WarnScript.cpp"}}),
                         rc);
        CHECK(esRespuestaOk(r), "ms: script con warning eliminado");
    }

    // 13. T-P3-C3: scene.object.copy_to_scene (subarbol, replaceExistingByName, includeChildren=false, id=0 error).
    {
        r = env.ejecutar("ms_copy_esc_dst",
                         solicitudJson("scenes.create", {{"project", proy}, {"name", "ArenaCopia"}}), rc);
        CHECK(esRespuestaOk(r), "ms: escena ArenaCopia creada");

        r = env.ejecutar("ms_copy_padre",
                         solicitudJson("scene.object.create",
                                       {{"project", proy},
                                        {"scene", "MenuPrincipal"},
                                        {"name", "FondoCompartido_Arena"},
                                        {"tag", "Escenario"}}),
                         rc);
        CHECK(esRespuestaOk(r), "ms: objeto padre creado en MenuPrincipal");
        const int padreId = r["result"]["id"].get<int>();

        r = env.ejecutar("ms_copy_hijo",
                         solicitudJson("scene.object.create",
                                       {{"project", proy},
                                        {"scene", "MenuPrincipal"},
                                        {"name", "BrilloIzq"},
                                        {"parentId", padreId}}),
                         rc);
        CHECK(esRespuestaOk(r), "ms: objeto hijo creado en MenuPrincipal");

        r = env.ejecutar("ms_copy_subarbol",
                         solicitudJson("scene.object.copy_to_scene",
                                       {{"project", proy},
                                        {"sourceScene", "MenuPrincipal"},
                                        {"targetScene", "ArenaCopia"},
                                        {"id", padreId}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("copiedCount", 0) == 2 &&
                  r["result"].value("replacedCount", 0) == 0 &&
                  r["result"]["idMap"].size() == 2,
              "ms: scene.object.copy_to_scene copia subarbol completo: " + r.dump());

        r = env.ejecutar("ms_copy_replace",
                         solicitudJson("scene.object.copy_to_scene",
                                       {{"project", proy},
                                        {"sourceScene", "MenuPrincipal"},
                                        {"targetScene", "ArenaCopia"},
                                        {"name", "FondoCompartido_Arena"},
                                        {"includeChildren", false},
                                        {"replaceExistingByName", true}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("copiedCount", 0) == 1 &&
                  r["result"].value("replacedCount", 0) == 1,
              "ms: scene.object.copy_to_scene replaceExistingByName ok: " + r.dump());

        r = env.ejecutar("ms_copy_root_err",
                         solicitudJson("scene.object.copy_to_scene",
                                       {{"project", proy},
                                        {"sourceScene", "MenuPrincipal"},
                                        {"targetScene", "ArenaCopia"},
                                        {"id", 0}}),
                         rc);
        CHECK(!esRespuestaOk(r), "ms: scene.object.copy_to_scene rechaza id=0");
    }

    // 14. T-P3-C1: scene.simulate paridad SDK v33+ (mantenerUnico, onEnable/onDisable,
    //     AvisosEscenaScript, guardarEnUsuario aislado y nuevas aserciones expect).
    {
        const std::string proySim = "SimSdkV33Test";
        r = env.ejecutar("sim33_create", solicitudJson("project.create", {{"name", proySim}}), rc);
        CHECK(esRespuestaOk(r), "sim33: proyecto creado");

        r = env.ejecutar("sim33_esc_dest",
                         solicitudJson("scenes.create", {{"project", proySim}, {"name", "Destino"}}), rc);
        CHECK(esRespuestaOk(r), "sim33: escena Destino creada");

        const std::string srcPersist =
            "#include \"Behaviour/IScriptBehaviour.h\"\n"
            "#include <string>\n"
            "class GestorPersistente : public IScriptBehaviour {\n"
            "    int enables_ = 0;\n"
            "    int disables_ = 0;\n"
            "    int cargas_ = 0;\n"
            "    int descargas_ = 0;\n"
            "    int frames_ = 0;\n"
            "    bool cargoDestino_ = false;\n"
            "    int subCarga_ = 0;\n"
            "    int subDescarga_ = 0;\n"
            "public:\n"
            "    void onStart(GameObject* self) override {\n"
            "        escenas().mantenerUnico(self, \"gestor_unico\", true);\n"
            "        partida().fijar(\"persistente_ok\", escenas().esPersistente(self) ? \"1\" : \"0\");\n"
            "        subCarga_ = escenas().alCargarEscena([this](const std::string& esc, const std::string&) {\n"
            "            ++cargas_;\n"
            "            partida().fijar(\"ultima_cargada\", esc);\n"
            "            partida().fijar(\"cargas\", std::to_string(cargas_));\n"
            "        });\n"
            "        subDescarga_ = escenas().alDescargarEscena([this](const std::string&, const std::string&) {\n"
            "            ++descargas_;\n"
            "            partida().fijar(\"descargas\", std::to_string(descargas_));\n"
            "        });\n"
            "        partida().guardarEnUsuario(\"progreso_sim.txt\");\n"
            "    }\n"
            "    void onEnable(GameObject*) override {\n"
            "        ++enables_;\n"
            "        partida().fijar(\"enables\", std::to_string(enables_));\n"
            "    }\n"
            "    void onDisable(GameObject*) override {\n"
            "        ++disables_;\n"
            "        partida().fijar(\"disables\", std::to_string(disables_));\n"
            "    }\n"
            "    void onUpdate(GameObject*, float) override {\n"
            "        ++frames_;\n"
            "        if (frames_ == 2 && !cargoDestino_) {\n"
            "            cargoDestino_ = true;\n"
            "            escenas().cargar(\"Destino\");\n"
            "        }\n"
            "    }\n"
            "    void onStop(GameObject*) override {\n"
            "        escenas().quitarOyente(subCarga_);\n"
            "        escenas().quitarOyente(subDescarga_);\n"
            "    }\n"
            "};\n"
            "extern \"C\" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(\n"
            "    const MotorScript::ApiScriptGameObject*) { return new GestorPersistente(); }\n";

        r = env.ejecutar("sim33_write_script",
                         solicitudJson("project.src.write",
                                       {{"project", proySim},
                                        {"path", "Scripts/GestorPersistente.cpp"},
                                        {"content", srcPersist}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: script GestorPersistente escrito");

        // Crear objeto Gestor en escena principal Y un duplicado en Destino para validar deduplicacion.
        r = env.ejecutar("sim33_obj_p",
                         solicitudJson("scene.object.create",
                                       {{"project", proySim},
                                        {"name", "Gestor"},
                                        {"components",
                                         {{{"componentType", "Script"},
                                           {"value", "Scripts/GestorPersistente.cpp"}}}}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: Gestor con Script creado en principal: " + r.dump());

        r = env.ejecutar("sim33_dup_dest",
                         solicitudJson("scene.object.create",
                                       {{"project", proySim},
                                        {"scene", "Destino"},
                                        {"name", "Gestor"}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: copia Gestor creada en Destino");

        // Agregar Canvas con TextoUI visible en Destino para probar expect.widgetText y widgetVisible.
        r = env.ejecutar("sim33_canvas",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proySim},
                                        {"scene", "Destino"},
                                        {"type", "canvas"},
                                        {"name", "HudDestino"}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: Canvas creado en Destino");

        r = env.ejecutar("sim33_lbl",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proySim},
                                        {"scene", "Destino"},
                                        {"type", "text"},
                                        {"name", "lbl_estado"},
                                        {"text", "Listo en Destino"}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: lbl_estado creado en Destino");

        const fs::path saveAislado = env.tmp / "sim33_saves";
        r = env.ejecutar("sim33_run",
                         solicitudJson("scene.simulate",
                                       {{"project", proySim},
                                        {"frames", 10},
                                        {"saveDir", saveAislado.string()},
                                        {"expect",
                                         {{"activeScene", "Destino"},
                                          {"noRuntimeErrors", true},
                                          {"musicPlaying", false},
                                          {"partida",
                                           {{"persistente_ok", "1"},
                                            {"ultima_cargada", "Destino"},
                                            {"enables", "1"}}},
                                          {"widgetText", {{"lbl_estado", "Listo en Destino"}}},
                                          {"widgetVisible", {{"lbl_estado", true}}}}}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"]["expectations"].value("passed", false) &&
                  r["result"]["activeScene"].value("name", "") == "Destino",
              "sim33: scene.simulate SDK v33+ y expect pasaron: " + r.dump());
        CHECK(fs::exists(saveAislado / "progreso_sim.txt"),
              "sim33: guardarEnUsuario escribio dentro de saveDir aislado");

        // 13. Regresion: musica tras cambio de escena (ContextoEscena::RaizAssets +
        //     BackendAudioSimulado reportando musicPlaying=true y activeMusic).
        {
            r = env.ejecutar("sim33_data_paths", solicitudJson("data.paths"), rc);
            CHECK(esRespuestaOk(r), "sim33: data.paths ok");
            const fs::path dataRoot(r["result"]["cli"]["root"].get<std::string>());
            const fs::path rutaWav =
                dataRoot / "Proyects" / proySim / ("src" + proySim) / "Musica" / "tema.wav";
            fs::create_directories(rutaWav.parent_path());
            // WAV PCM mono 22050 Hz de 16 muestras (valido para is_regular_file y audio audit).
            const std::uint32_t dataSize = 32;
            const std::uint32_t chunkSize = 36 + dataSize;
            const std::uint32_t sampleRate = 22050;
            const std::uint32_t byteRate = sampleRate * 2;
            const std::uint16_t audioFmt = 1, channels = 1, blockAlign = 2, bps = 16;
            const std::uint32_t subchunk1 = 16;
            std::ofstream wav(rutaWav, std::ios::binary | std::ios::trunc);
            wav.write("RIFF", 4);
            wav.write(reinterpret_cast<const char*>(&chunkSize), 4);
            wav.write("WAVEfmt ", 8);
            wav.write(reinterpret_cast<const char*>(&subchunk1), 4);
            wav.write(reinterpret_cast<const char*>(&audioFmt), 2);
            wav.write(reinterpret_cast<const char*>(&channels), 2);
            wav.write(reinterpret_cast<const char*>(&sampleRate), 4);
            wav.write(reinterpret_cast<const char*>(&byteRate), 4);
            wav.write(reinterpret_cast<const char*>(&blockAlign), 2);
            wav.write(reinterpret_cast<const char*>(&bps), 2);
            wav.write("data", 4);
            wav.write(reinterpret_cast<const char*>(&dataSize), 4);
            const char silencio[32] = {};
            wav.write(silencio, sizeof(silencio));
            CHECK(wav.good() && fs::exists(rutaWav), "sim33: WAV de prueba creado en Musica/tema.wav");
        }

        const std::string srcMusicaDest =
            "#include <Behaviour/IScriptBehaviour.h>\n"
            "class MusicaDestino : public IScriptBehaviour {\n"
            "public:\n"
            "    void onStart(GameObject*) override {\n"
            "        if (servicios && servicios->reproducirMusicaBucle) {\n"
            "            const bool ok = servicios->reproducirMusicaBucle(\n"
            "                \"Musica/tema.wav\", 0.5f, 0.2f, true);\n"
            "            partida().fijar(\"musica_ok\", ok ? \"1\" : \"0\");\n"
            "        }\n"
            "    }\n"
            "    void onUpdate(GameObject*, float) override {}\n"
            "};\n"
            "extern \"C\" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(\n"
            "    const MotorScript::ApiScriptGameObject*) { return new MusicaDestino(); }\n";
        r = env.ejecutar("sim33_write_mus",
                         solicitudJson("project.src.write",
                                       {{"project", proySim},
                                        {"path", "Scripts/MusicaDestino.cpp"},
                                        {"content", srcMusicaDest}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: script MusicaDestino escrito");

        r = env.ejecutar("sim33_obj_mus",
                         solicitudJson("scene.object.create",
                                       {{"project", proySim},
                                        {"scene", "Destino"},
                                        {"name", "ReproductorMusica"},
                                        {"components",
                                         {{{"componentType", "Script"},
                                           {"value", "Scripts/MusicaDestino.cpp"}}}}}),
                         rc);
        CHECK(esRespuestaOk(r), "sim33: ReproductorMusica creado en Destino");

        r = env.ejecutar("sim33_run_musica",
                         solicitudJson("scene.simulate",
                                       {{"project", proySim},
                                        {"frames", 12},
                                        {"saveDir", saveAislado.string()},
                                        {"expect",
                                         {{"activeScene", "Destino"},
                                          {"noRuntimeErrors", true},
                                          {"musicPlaying", true},
                                          {"partida", {{"musica_ok", "1"}}}}}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"]["expectations"].value("passed", false) &&
                  r["result"].value("musicPlaying", false) &&
                  r["result"].value("activeMusic", std::string()).find("tema.wav") != std::string::npos,
              "sim33: musica tras cambio de escena suena y raizAssets persiste: " + r.dump());
    }

    // --- V42: BUG-1 (scene.ui.widget.set/remove sobre Canvas nativo),
    //          MEJORA-6 (asset.mesh.animations schema), MEJORA-7 (initialTransforms) ---
    {
        const std::string proyV42 = "ProyV42CanvasSim";
        int rc = 0;
        nlohmann::json r = env.ejecutar("v42_create",
                                        solicitudJson("project.create", {{"name", proyV42}}), rc);
        CHECK(esRespuestaOk(r), "v42: proyecto creado");

        // 1) BUG-1: Canvas nativo + scene.ui.widget.set persiste entre procesos + widget.remove
        r = env.ejecutar("v42_add_canvas",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV42},
                                        {"type", "canvas"},
                                        {"name", "HUD_V42"}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].contains("element"), "v42: Canvas nativo creado");
        const int canvasId = r["result"]["element"]["id"].get<int>();

        r = env.ejecutar("v42_widget_set",
                         solicitudJson("scene.ui.widget.set",
                                       {{"project", proyV42},
                                        {"id", canvasId},
                                        {"widgetId", "HS_Granada_V42"},
                                        {"type", "label"},
                                        {"anchor", "top_left"},
                                        {"position", {120.0, 80.0}},
                                        {"size", {220.0, 40.0}},
                                        {"text", "[HE x3]"},
                                        {"textSize", 28.0},
                                        {"visible", true}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("created", false) &&
                  r["result"].contains("canvasElementId"),
              "v42: scene.ui.widget.set crea elemento real en Canvas nativo: " + r.dump());

        // Verificar persistencia real recargando desde disco en un proceso nuevo
        r = env.ejecutar("v42_ui_list_post",
                         solicitudJson("scene.ui.list",
                                       {{"project", proyV42}, {"id", canvasId}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("widgetCount", 0) == 1 &&
                  r["result"]["widgets"][0].value("widgetId", std::string()) == "HS_Granada_V42" &&
                  r["result"]["widgets"][0].value("text", std::string()) == "[HE x3]",
              "v42: widget creado via scene.ui.widget.set sobre Canvas persiste en disco: " + r.dump());

        r = env.ejecutar("v42_widget_remove",
                         solicitudJson("scene.ui.widget.remove",
                                       {{"project", proyV42},
                                        {"id", canvasId},
                                        {"widgetId", "HS_Granada_V42"}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("remaining", -1) == 0,
              "v42: scene.ui.widget.remove elimina elemento real del Canvas: " + r.dump());

        r = env.ejecutar("v42_ui_list_after_rm",
                         solicitudJson("scene.ui.list",
                                       {{"project", proyV42}, {"id", canvasId}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("widgetCount", -1) == 0,
              "v42: eliminacion via scene.ui.widget.remove persiste en disco");

        // 2) MEJORA-6: asset.mesh.animations registrado en schema
        r = env.ejecutar("v42_schema_mesh_anim",
                         solicitudJson("command.schema", {{"command", "asset.mesh.animations"}}), rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("command", std::string()) == "asset.mesh.animations",
              "v42: command.schema reconoce asset.mesh.animations");

        // 3) MEJORA-7: scene.simulate con initialTransforms efimeros (no modifica escena en disco)
        r = env.ejecutar("v42_obj_sim",
                         solicitudJson("scene.object.create",
                                       {{"project", proyV42},
                                        {"name", "ObjTestV42"},
                                        {"position", {0.0, 0.0, 0.0}}}),
                         rc);
        CHECK(esRespuestaOk(r), "v42: ObjTestV42 creado en origen");
        const int objSimId = r["result"]["id"].get<int>();

        r = env.ejecutar("v42_sim_initial_tr",
                         solicitudJson("scene.simulate",
                                       {{"project", proyV42},
                                        {"frames", 3},
                                        {"stepPhysics", false},
                                        {"runScripts", false},
                                        {"initialTransforms",
                                         {{{"name", "ObjTestV42"},
                                           {"position", {12.5, 3.0, -7.0}}}}},
                                        {"inspect", {"ObjTestV42"}}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("initialTransformsApplied", 0) == 1 &&
                  r["result"]["inspected"].size() == 1 &&
                  std::fabs(r["result"]["inspected"][0]["transform"]["position"][0].get<double>() - 12.5) < 0.01 &&
                  std::fabs(r["result"]["inspected"][0]["transform"]["position"][2].get<double>() - (-7.0)) < 0.01,
              "v42: scene.simulate aplica initialTransforms en memoria: " + r.dump());

        r = env.ejecutar("v42_get_obj_post_sim",
                         solicitudJson("scene.object.get",
                                       {{"project", proyV42}, {"id", objSimId}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  std::fabs(r["result"]["object"]["transform"]["position"][0].get<double>()) < 0.01 &&
                  std::fabs(r["result"]["object"]["transform"]["position"][2].get<double>()) < 0.01,
              "v42: initialTransforms no modifica la escena en disco");
    }

    // --- V43: C-3..C-8 + nuevos controles Canvas + timeScale/quitRequested en scene.simulate ---
    {
        const std::string proyV43 = "ProyV43Suites";
        int rc = 0;
        nlohmann::json r = env.ejecutar("v43_create",
                                        solicitudJson("project.create", {{"name", proyV43}, {"dimension", 3}}), rc);
        CHECK(esRespuestaOk(r), "v43: proyecto 3D creado");

        // C-7: command.schema name=X filtra exactamente al comando X
        r = env.ejecutar("v43_schema_name",
                         solicitudJson("command.schema", {{"name", "scene.level.audit"}}), rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("command", std::string()) == "scene.level.audit" &&
                  r["result"]["commands"].size() == 1,
              "v43 C-7: command.schema name=scene.level.audit devuelve solo ese comando: " + r.dump());

        r = env.ejecutar("v43_schema_name_bad",
                         solicitudJson("command.schema", {{"name", "no.existe.jamaz"}}), rc);
        CHECK(!esRespuestaOk(r) && codigoError(r) == "unknown_command",
              "v43 C-7: command.schema name desconocido -> unknown_command");

        // C-6: project.dir.import exitoso NO registra error operacional dir_imported
        const fs::path carpetaOrigen = env.tmp / "v43_import_src";
        fs::create_directories(carpetaOrigen);
        {
            std::ofstream f(carpetaOrigen / "nota.txt");
            f << "hola v43\n";
        }
        env.ejecutar("v43_diag_clear", solicitudJson("diagnostics.clear", {{"project", proyV43}}), rc);
        r = env.ejecutar("v43_dir_import",
                         solicitudJson("project.dir.import",
                                       {{"project", proyV43},
                                        {"source", carpetaOrigen.string()},
                                        {"path", "Importados"}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("filesCopied", 0) == 1,
              "v43 C-6: project.dir.import ok");
        r = env.ejecutar("v43_diag_after_import",
                         solicitudJson("diagnostics.list", {{"project", proyV43}}), rc);
        bool hayErrorDirImported = false;
        if (esRespuestaOk(r) && r["result"].contains("events")) {
            for (const auto& ev : r["result"]["events"]) {
                if (ev.value("type", "") == "dir_imported" ||
                    ev.value("level", "") == "Error") {
                    hayErrorDirImported = true;
                }
            }
        }
        CHECK(!hayErrorDirImported,
              "v43 C-6: project.dir.import no registra error operacional: " + r.dump());

        // C-5: asset.audio.audit con LUFS (BS.1770-4) y comparacion por carpeta
        r = env.ejecutar("v43_wav_musica",
                         solicitudJson("asset.create",
                                       {{"project", proyV43},
                                        {"path", "Musica/fuerte.wav"},
                                        {"wave", "sine"},
                                        {"frequency", 440.0},
                                        {"duration", 0.6},
                                        {"volume", 0.85}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-5: WAV fuerte en Musica/");
        r = env.ejecutar("v43_wav_sfx",
                         solicitudJson("asset.create",
                                       {{"project", proyV43},
                                        {"path", "Sonidos/suave.wav"},
                                        {"wave", "sine"},
                                        {"frequency", 880.0},
                                        {"duration", 0.6},
                                        {"volume", 0.12}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-5: WAV suave en Sonidos/");

        r = env.ejecutar("v43_audio_audit",
                         solicitudJson("asset.audio.audit",
                                       {{"project", proyV43}, {"maxFolderDeltaLufs", 6.0}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("scanned", 0) == 2 &&
                  r["result"].contains("byFolder") && r["result"]["byFolder"].size() == 2 &&
                  r["result"].contains("folderComparisons") &&
                  r["result"]["folderComparisons"].size() == 1 &&
                  r["result"]["folderComparisons"][0].value("mismatch", false) &&
                  r["result"]["files"][0].contains("lufs"),
              "v43 C-5: asset.audio.audit reporta LUFS, byFolder y folderComparisons: " + r.dump());

        // C-4: scene.level.audit detecta inside_collider, blocked_door, overlap y floating_object
        r = env.ejecutar("v43_mesh_cubo",
                         solicitudJson("asset.mesh.create",
                                       {{"project", proyV43},
                                        {"path", "Modelos/bloque.obj"},
                                        {"primitive", "box"}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-4: malla cubo creada");

        // Muro estatico en (0, 1, 0) tamano 2x2x2
        env.ejecutar("v43_muro",
                     solicitudJson("scene.object.create",
                                   {{"project", proyV43},
                                    {"name", "MuroSolido"},
                                    {"position", {0.0, 1.0, 0.0}},
                                    {"components",
                                     nlohmann::json::array(
                                         {{{"componentType", "Model"}, {"value", "Modelos/bloque.obj"}},
                                          {{"componentType", "CubeCollider"}, {"halfExtents", {1.0, 1.0, 1.0}}},
                                          {{"componentType", "RigidBody"}, {"masa", 0.0}}})}}),
                     rc);
        // Enemigo metido dentro del muro
        env.ejecutar("v43_enemigo_atrapado",
                     solicitudJson("scene.object.create",
                                   {{"project", proyV43},
                                    {"name", "EnemigoAtrapado"},
                                    {"position", {0.0, 1.0, 0.0}}}),
                     rc);
        // Puerta tapada por el mismo muro
        env.ejecutar("v43_puerta_tapada",
                     solicitudJson("scene.object.create",
                                   {{"project", proyV43},
                                    {"name", "PuertaPrincipal"},
                                    {"position", {0.0, 1.0, 0.0}},
                                    {"components",
                                     nlohmann::json::array(
                                         {{{"componentType", "Model"}, {"value", "Modelos/bloque.obj"}}})}}),
                     rc);
        // Dos mallas coplanares solapadas en (10, 0.5, 0)
        for (const char* nm : {"PlacaA", "PlacaB"}) {
            env.ejecutar(std::string("v43_") + nm,
                         solicitudJson("scene.object.create",
                                       {{"project", proyV43},
                                        {"name", nm},
                                        {"position", {10.0, 0.5, 0.0}},
                                        {"components",
                                         nlohmann::json::array(
                                             {{{"componentType", "Model"}, {"value", "Modelos/bloque.obj"}}})}}),
                         rc);
        }
        // Caja flotando a 5m del suelo sin soporte
        env.ejecutar("v43_flotante",
                     solicitudJson("scene.object.create",
                                   {{"project", proyV43},
                                    {"name", "CajaFlotante"},
                                    {"position", {25.0, 5.0, 0.0}},
                                    {"components",
                                     nlohmann::json::array(
                                         {{{"componentType", "Model"}, {"value", "Modelos/bloque.obj"}}})}}),
                     rc);

        r = env.ejecutar("v43_level_audit",
                         solicitudJson("scene.level.audit",
                                       {{"project", proyV43},
                                        {"floorY", 0.0},
                                        {"maxFloatingGap", 0.25},
                                        {"points", nlohmann::json::array({{{"name", "SpawnMal"}, {"position", {0.0, 1.0, 0.0}}}})}}),
                         rc);
        CHECK(esRespuestaOk(r) && !r["result"].value("valid", true) &&
                  r["result"]["summary"].value("insideCollider", 0) >= 2 &&
                  r["result"]["summary"].value("blockedDoor", 0) >= 1 &&
                  r["result"]["summary"].value("overlap", 0) >= 1 &&
                  r["result"]["summary"].value("floatingObject", 0) >= 1,
              "v43 C-4: scene.level.audit detecta las 4 categorias: " + r.dump());

        // M-4 y M-7 en CLI Canvas: group, slider, checkbox, dropdown
        r = env.ejecutar("v43_canvas",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV43}, {"type", "canvas"}, {"name", "CanvasV43"}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 Canvas: creado");
        const int cv43Id = r["result"]["element"]["id"].get<int>();

        r = env.ejecutar("v43_grp",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV43},
                                        {"parentId", cv43Id},
                                        {"type", "group"},
                                        {"name", "GrupoOpciones"},
                                        {"alpha", 0.6}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  std::fabs(r["result"]["element"]["group"]["alpha"].get<double>() - 0.6) < 0.01,
              "v43 Canvas: GrupoUI creado con alpha=0.6");
        const int grp43Id = r["result"]["element"]["id"].get<int>();

        r = env.ejecutar("v43_sld",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV43},
                                        {"parentId", grp43Id},
                                        {"type", "slider"},
                                        {"name", "SldVol"},
                                        {"min", 0.0},
                                        {"max", 100.0},
                                        {"step", 5.0},
                                        {"value", 65.0}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  std::fabs(r["result"]["element"]["slider"]["value"].get<double>() - 65.0) < 0.01,
              "v43 Canvas: DeslizadorUI creado");

        r = env.ejecutar("v43_chk",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV43},
                                        {"parentId", grp43Id},
                                        {"type", "checkbox"},
                                        {"name", "ChkVsync"},
                                        {"checked", true},
                                        {"text", "VSync"}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"]["element"]["checkbox"].value("checked", false),
              "v43 Canvas: CasillaUI creada");

        r = env.ejecutar("v43_dd",
                         solicitudJson("scene.canvas.element.add",
                                       {{"project", proyV43},
                                        {"parentId", grp43Id},
                                        {"type", "dropdown"},
                                        {"name", "DdRes"},
                                        {"options", {"720p", "1080p", "4K"}},
                                        {"selectedIndex", 1}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"]["element"]["dropdown"].value("selectedIndex", -1) == 1 &&
                  r["result"]["element"]["dropdown"]["options"].size() == 3,
              "v43 Canvas: DesplegableUI creado");

        // C-3: deferCompile en addcomponent + setfield, cache reuse en script.compile strict=true,
        // y verificacion de escalaTiempo + cerrarJuego en scene.simulate.
        const std::string scriptV43 = R"CPP(
#include "Behaviour/IScriptBehaviour.h"

class FUNSHI_NOMBRE_CLASE : public IScriptBehaviour {
public:
    int meta = 1;
    float factor = 1.0f;
    int ticks = 0;

    REFLECT_INICIO(FUNSHI_NOMBRE_CLASE)
        REFLECT_CAMPO(meta)
        REFLECT_CAMPO(factor)
    REFLECT_FIN
    std::vector<ReflejoScripts::DefCampo> camposReflejados() const override { return reflexion(); }

    void onStart(GameObject*) override {
        fijarEscalaTiempo(factor);
        if (servicios && servicios->partidaFijarNumero) {
            servicios->partidaFijarNumero("meta_leida", static_cast<double>(meta));
        }
    }
    void onUpdate(GameObject*, float dt) override {
        ++ticks;
        if (servicios && servicios->partidaFijarNumero) {
            servicios->partidaFijarNumero("ultimo_dt", static_cast<double>(dt));
            servicios->partidaFijarNumero("ticks", static_cast<double>(ticks));
        }
        if (ticks >= 3) {
            cerrarJuego();
        }
    }
    void onStop(GameObject*) override {}
};

extern "C" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(
    const MotorScript::ApiScriptGameObject*) { return new FUNSHI_NOMBRE_CLASE(); }
)CPP";
        r = env.ejecutar("v43_write_script",
                         solicitudJson("project.src.write",
                                       {{"project", proyV43},
                                        {"path", "Scripts/ControlV43.cpp"},
                                        {"content", scriptV43}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-3: script escrito");

        r = env.ejecutar("v43_obj_defer",
                         solicitudJson("scene.object.create",
                                       {{"project", proyV43},
                                        {"name", "CtrlV43"},
                                        {"components",
                                         nlohmann::json::array(
                                             {{{"componentType", "Script"},
                                               {"value", "Scripts/ControlV43.cpp"},
                                               {"deferCompile", true},
                                               {"fields", {{"meta", 99}, {"factor", 0.5}}}}})}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-3: addcomponent con fields y deferCompile=true ok");
        const int ctrl43Id = r["result"]["id"].get<int>();

        r = env.ejecutar("v43_setfield_defer",
                         solicitudJson("scene.object.setfield",
                                       {{"project", proyV43},
                                        {"id", ctrl43Id},
                                        {"field", "meta"},
                                        {"value", 123},
                                        {"deferCompile", true}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("deferred", false),
              "v43 C-3: setfield con deferCompile=true ok: " + r.dump());

        // Primera compilacion estricta (desde cero con force=true), luego reutilizacion desde cache.
        r = env.ejecutar("v43_compile_1",
                         solicitudJson("script.compile",
                                       {{"project", proyV43}, {"strict", true}, {"force", true}, {"jobs", 2}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("compiled", 0) == 1 &&
                  r["result"].value("cachedCount", -1) == 0,
              "v43 C-3: primera compilacion strict+force compila: " + r.dump());

        r = env.ejecutar("v43_compile_2",
                         solicitudJson("script.compile",
                                       {{"project", proyV43}, {"strict", true}, {"jobs", 2}}),
                         rc);
        CHECK(esRespuestaOk(r) && r["result"].value("compiled", 0) == 1 &&
                  r["result"].value("cachedCount", 0) == 1,
              "v43 C-3: segunda compilacion strict reutiliza cache sin recompilar: " + r.dump());

        // Simular: los campos diferidos llegan al script, dt escala a 0.5x y cerrarJuego detiene en frame 3.
        r = env.ejecutar("v43_sim_v32",
                         solicitudJson("scene.simulate",
                                       {{"project", proyV43}, {"frames", 20}, {"dt", 0.02}, {"stepPhysics", false}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("quitRequested", false) &&
                  r["result"].value("framesRun", 0) == 3 &&
                  std::fabs(r["result"].value("timeScale", 0.0) - 0.5) < 0.01 &&
                  std::fabs(r["result"]["partida"].value("meta_leida", 0.0) - 123.0) < 0.01 &&
                  std::fabs(r["result"]["partida"].value("ultimo_dt", 0.0) - 0.01) < 0.002,
              "v43: campos diferidos + escalaTiempo + cerrarJuego verificados en scene.simulate: " + r.dump());

        // C-8: project.sync preserva imgui.ini, undo_history.json y estado de editor del destino
        const std::string proyDst = "ProyV43Destino";
        r = env.ejecutar("v43_dst_create",
                         solicitudJson("project.create", {{"name", proyDst}, {"dimension", 3}}), rc);
        CHECK(esRespuestaOk(r), "v43 C-8: proyecto destino creado");
        const fs::path dstRoot(r["result"]["path"].get<std::string>());
        const fs::path dstMem = dstRoot / "Memory";
        fs::create_directories(dstMem);
        {
            std::ofstream fIni(dstMem / "imgui.ini");
            fIni << "[Window][MiLayoutPersonalizado]\nPos=42,84\n";
            std::ofstream fUndo(dstMem / "undo_history.json");
            fUndo << R"([{"op":"test_preserve"}])";
        }
        r = env.ejecutar("v43_dst_cfg",
                         solicitudJson("project.config.set",
                                       {{"project", proyDst},
                                        {"gizmoGlobal", true},
                                        {"estadoVentanas", {{"PanelPropio", true}}}}),
                         rc);
        CHECK(esRespuestaOk(r), "v43 C-8: config de editor destino fijada");

        r = env.ejecutar("v43_sync",
                         solicitudJson("project.sync",
                                       {{"source", proyV43},
                                        {"target", proyDst},
                                        {"preserveEditorState", true},
                                        {"preserveHistory", true}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("preservedEditorState", false) &&
                  r["result"].value("preservedImGuiIni", false) &&
                  r["result"].value("preservedHistory", false) &&
                  r["result"].value("filesCopied", 0) > 0,
              "v43 C-8: project.sync ok: " + r.dump());

        const std::string iniPost = leerArchivo(dstMem / "imgui.ini");
        const std::string undoPost = leerArchivo(dstMem / "undo_history.json");
        CHECK(iniPost.find("MiLayoutPersonalizado") != std::string::npos,
              "v43 C-8: imgui.ini preservado");
        CHECK(undoPost.find("test_preserve") != std::string::npos,
              "v43 C-8: undo_history.json preservado");
        CHECK(fs::is_regular_file(dstRoot / ("src" + proyDst) / "Scripts" / "ControlV43.cpp"),
              "v43 C-8: scripts de src sincronizados al destino");

        r = env.ejecutar("v43_dst_cfg_post",
                         solicitudJson("project.config.get", {{"project", proyDst}}), rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"].value("gizmoGlobal", false) &&
                  r["result"]["estadoVentanas"].value("PanelPropio", false),
              "v43 C-8: gizmoGlobal y estadoVentanas preservados en destino: " + r.dump());

        // Optimizacion de clusteres visibles + precarga cercana configurable via CLI
        r = env.ejecutar("v43_perf_clusteres",
                         solicitudJson("project.performance.set",
                                       {{"project", proyV43},
                                        {"values",
                                         {{"dibujado.clusteresMinTriangulos", 256},
                                          {"dibujado.clusteresMargenFrustum", 0.2},
                                          {"dibujado.clusteresRadioCercano", 3.5}}}}),
                         rc);
        CHECK(esRespuestaOk(r) &&
                  r["result"]["settings"]["dibujado"].value("clusteresMinTriangulos", 0) == 256 &&
                  std::fabs(r["result"]["settings"]["dibujado"].value("clusteresMargenFrustum", 0.0) - 0.2) < 1e-3 &&
                  std::fabs(r["result"]["settings"]["dibujado"].value("clusteresRadioCercano", 0.0) - 3.5) < 1e-3,
              "v43: project.performance.set configura clusteresMinTriangulos/MargenFrustum/RadioCercano: " + r.dump());
    }
}

}  // namespace pruebas_cli
