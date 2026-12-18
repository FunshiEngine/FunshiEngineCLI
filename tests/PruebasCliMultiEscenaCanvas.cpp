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

#include <fstream>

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

    // 8. scene.simulate: tareas, clickWidget, touchVirtual, transicion, partida, inspect, renderOutput.
    r = env.ejecutar("ms_simulate",
                     solicitudJson("scene.simulate",
                                   {{"project", proy},
                                    {"frames", 20},
                                    {"dt", 0.016},
                                    {"includeUI", true},
                                    {"renderOutput", "Memory/sim_canvas.png"},
                                    {"inspect", {"Controlador"}},
                                    {"inputsTimeline",
                                     nlohmann::json::array(
                                         {{{"frame", 1}, {"touchVirtual", {{"TOUCH_P1_UP", 1.0}}}, {"untilFrame", 4}},
                                          {{"frame", 2}, {"clickWidget", "btn_jugar_2p"}}})}}),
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
        CHECK(res.contains("renderOutput") &&
                  fs::is_regular_file(res["renderOutput"].get<std::string>()),
              "ms: renderOutput PNG generado con Canvas UI");
    }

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
}

}  // namespace pruebas_cli
