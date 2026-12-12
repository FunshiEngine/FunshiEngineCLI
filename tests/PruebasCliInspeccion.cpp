/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Pruebas de scene.viewport, scene.bounds, scene.render, scene.simulate,
// formas nuevas de asset.create y filtro/active/tag en objetos 2D.
#include "PruebasCli.h"

#include <cmath>
#include <filesystem>

namespace pruebas_cli {

void probarInspeccionYRender(const EntornoAislado& env) {
    int rc = 0;
    const std::string proj = "InspeccionDemo";

    auto jCrear = env.ejecutar("insp_create_proj",
                               solicitudJson("project.create", {{"name", proj}, {"dimension", 2}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jCrear), "project.create 2D para pruebas de inspección");

    // 1. asset.create con borderPx, pacman y ring
    auto jMarco = env.ejecutar("insp_asset_frame",
                               solicitudJson("asset.create",
                                             {{"project", proj}, {"path", "Texturas/marco_fino.png"},
                                              {"shape", "frame"}, {"width", 64}, {"height", 64},
                                              {"borderPx", 2}, {"color", "blanco"}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jMarco), "asset.create frame con borderPx=2");

    auto jPac = env.ejecutar("insp_asset_pacman",
                             solicitudJson("asset.create",
                                           {{"project", proj}, {"path", "Texturas/pac.png"},
                                            {"shape", "pacman"}, {"width", 64}, {"height", 64},
                                            {"mouthAngle", 60.0}, {"color", "amarillo"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jPac), "asset.create shape=pacman con mouthAngle");

    auto jRing = env.ejecutar("insp_asset_ring",
                              solicitudJson("asset.create",
                                            {{"project", proj}, {"path", "Texturas/aro.png"},
                                             {"shape", "ring"}, {"width", 64}, {"height", 64},
                                             {"borderPx", 6}, {"color", "cian"}}),
                              rc);
    CHECK(rc == 0 && esRespuestaOk(jRing), "asset.create shape=ring");

    // 2. scene.objects.create con active, tag y SpriteRenderer filter=nearest
    auto jLote = env.ejecutar(
        "insp_create_objs",
        solicitudJson(
            "scene.objects.create",
            {{"project", proj},
             {"objects",
              {
                  {{"name", "Heroe"},
                   {"tag", "Player"},
                   {"active", true},
                   {"position", {0.0, 0.0, 0.1}},
                   {"components",
                    {{{"componentType", "SpriteRenderer"},
                      {"value", "Texturas/pac.png"},
                      {"size", {1.0, 1.0}},
                      {"filter", "nearest"}}}}},
                  {{"name", "BorrosoEstirado"},
                   {"position", {0.0, 0.0, -0.1}},
                   {"components",
                    {{{"componentType", "SpriteRenderer"},
                      {"value", "Texturas/marco_fino.png"},
                      {"size", {10.0, 2.0}},
                      {"filter", "linear"}}}}},
                  {{"name", "Oculto"},
                   {"active", false},
                   {"position", {50.0, 0.0, 0.0}},
                   {"components",
                    {{{"componentType", "SpriteRenderer"}, {"size", {1.0, 1.0}}}}}},
              }}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jLote) && jLote["result"]["applied"].get<int>() == 3,
          "scene.objects.create acepta active, tag y filter=nearest");

    // 3. scene.viewport
    auto jVp = env.ejecutar("insp_viewport",
                            solicitudJson("scene.viewport", {{"project", proj}, {"width", 1280}, {"height", 720}}),
                            rc);
    CHECK(rc == 0 && esRespuestaOk(jVp) && jVp["result"]["dimension"].get<int>() == 2 &&
              jVp["result"]["maxY"].get<double>() == 5.0,
          "scene.viewport devuelve límites 2D exactos");

    // 4. scene.bounds detecta blurry_upscale + aspect_distortion en BorrosoEstirado, sin alertas en Heroe
    auto jBounds = env.ejecutar(
        "insp_bounds",
        solicitudJson("scene.bounds", {{"project", proj}, {"onlyWarnings", true}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jBounds) && jBounds["result"]["warningCount"].get<int>() == 1,
          "scene.bounds detecta exactamente 1 sprite con alertas (omite inactivo y nearest limpio)");
    bool tieneBorroso = false, tieneDistorsion = false;
    if (jBounds["result"]["objects"].is_array() && !jBounds["result"]["objects"].empty()) {
        for (const auto& w : jBounds["result"]["objects"][0]["warnings"]) {
            if (w == "blurry_upscale") tieneBorroso = true;
            if (w == "aspect_distortion") tieneDistorsion = true;
        }
    }
    CHECK(tieneBorroso && tieneDistorsion,
          "scene.bounds reporta blurry_upscale y aspect_distortion en textura lineal estirada");

    // 5. scene.render produce PNG válido
    const fs::path pngRender = env.tmp / "insp_render.png";
    auto jRender = env.ejecutar(
        "insp_render",
        solicitudJson("scene.render", {{"project", proj}, {"output", pngRender.string()}, {"width", 320}, {"height", 180}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jRender) && jRender["result"]["spritesDrawn"].get<int>() == 2 &&
              fs::is_regular_file(pngRender) && fs::file_size(pngRender) > 100,
          "scene.render genera un PNG válido con los 2 sprites activos");

    // 6. scene.simulate corre un script C++, mueve Heroe y captura consola + PNG final
    const std::string codigo = R"CPP(#include "Behaviour/IScriptBehaviour.h"
class FUNSHI_NOMBRE_CLASE : public IScriptBehaviour {
public:
    void onStart(GameObject* owner) override {
        if (api) api->imprimirConsola("SIM_START_OK");
        (void)owner;
    }
    void onUpdate(GameObject* owner, float dt) override {
        if (!api || !servicios) return;
        float x = api->posicionX(owner);
        if (servicios->teclaSostiene("RIGHT")) x += 2.0f * dt;
        api->fijarPosicion(owner, x, api->posicionY(owner), api->posicionZ(owner));
    }
};
extern "C" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(
    const MotorScript::ApiScriptGameObject*) { return new FUNSHI_NOMBRE_CLASE(); }
)CPP";
    auto jSrc = env.ejecutar(
        "insp_script_src",
        solicitudJson("project.src.create",
                      {{"project", proj}, {"path", "Scripts/Mover.cpp"}, {"file", true}, {"content", codigo}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jSrc), "project.src.create crea Scripts/Mover.cpp");

    const int heroeId = jLote["result"]["objects"][0]["id"].get<int>();
    auto jAddSc = env.ejecutar(
        "insp_add_script",
        solicitudJson("scene.object.addcomponent",
                      {{"project", proj}, {"id", heroeId}, {"componentType", "Script"}, {"value", "Scripts/Mover.cpp"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jAddSc), "asigna Scripts/Mover.cpp a Heroe");

    const fs::path pngSim = env.tmp / "insp_sim.png";
    auto jSim = env.ejecutar(
        "insp_simulate",
        solicitudJson("scene.simulate",
                      {{"project", proj},
                       {"frames", 30},
                       {"dt", 0.05},
                       {"keys", {"RIGHT"}},
                       {"renderOutput", pngSim.string()},
                       {"renderWidth", 320},
                       {"renderHeight", 180}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jSim) && jSim["result"]["scriptsLoaded"].get<int>() == 1 &&
              jSim["result"]["framesRun"].get<int>() == 30 && fs::is_regular_file(pngSim),
          "scene.simulate compila, ejecuta 30 frames con tecla RIGHT y genera PNG");
    bool vioLog = false;
    if (jSim["result"]["consoleOutput"].is_array()) {
        for (const auto& l : jSim["result"]["consoleOutput"]) {
            if (l.is_string() && l.get<std::string>().find("SIM_START_OK") != std::string::npos) vioLog = true;
        }
    }
    CHECK(vioLog, "scene.simulate captura la salida de api->imprimirConsola");

    // 7. inputsTimeline, includeUI y flags.saveState: la tecla se presiona en
    // el frame 5 (0..4 quieto) y el estado final queda guardado en la escena.
    auto jAntes = env.ejecutar("insp_pos_antes",
                               solicitudJson("scene.object.getglobaltransform",
                                             {{"project", proj}, {"id", heroeId}}),
                               rc);
    const double xAntes = jAntes["result"]["position"][0].get<double>();
    auto jTimeline = env.ejecutar(
        "insp_sim_timeline",
        solicitudJson("scene.simulate",
                      {{"project", proj},
                       {"frames", 10},
                       {"dt", 0.1},
                       {"inputsTimeline", {{{"frame", 5}, {"press", {"RIGHT"}}}}},
                       {"includeUI", false},
                       {"flags", {{"saveState", true}}}}),
        rc);
    const nlohmann::json rTimeline = jTimeline.value("result", nlohmann::json::object());
    CHECK(rc == 0 && rTimeline.value("timelineEvents", 0) == 1 &&
              rTimeline.value("includeUI", true) == false &&
              rTimeline.value("savedState", false) == true,
          "scene.simulate: inputsTimeline, includeUI y flags.saveState");
    auto jDespues = env.ejecutar("insp_pos_despues",
                                 solicitudJson("scene.object.getglobaltransform",
                                               {{"project", proj}, {"id", heroeId}}),
                                 rc);
    const double xDespues = jDespues["result"]["position"][0].get<double>();
    CHECK(std::fabs(xDespues - (xAntes + 1.0)) < 0.01,
          "scene.simulate: la tecla del timeline mueve el objeto solo desde su frame");

    // 8. scene.ui.create, scene.ui.set y scene.ui.list sobre un Canvas.
    auto jHudObj = env.ejecutar("insp_hud_crear",
                                solicitudJson("scene.ui.create",
                                              {{"project", proj}, {"type", "canvas"}, {"name", "HUD"}}),
                                rc);
    const int hudId = jHudObj["result"].value("id", -1);
    CHECK(rc == 0 && hudId > 0 && jHudObj["result"].value("type", "") == "canvas",
          "scene.ui.create crea un Canvas");

    auto jTexto = env.ejecutar("insp_ui_texto",
                               solicitudJson("scene.ui.create",
                                             {{"project", proj},
                                              {"type", "text"},
                                              {"parentId", hudId},
                                              {"name", "lbl_dialogo"},
                                              {"rect", {{"size", {300, 48}}}},
                                              {"text", {{"text", "Hola mundo"},
                                                        {"alignment", "right"},
                                                        {"wrap", true}}}}),
                               rc);
    const int textoId = jTexto["result"].value("id", -1);
    CHECK(rc == 0 && textoId > 0 && jTexto["result"].value("canvasId", -1) == hudId &&
              jTexto["result"].value("parentId", -1) == hudId &&
              jTexto["result"]["text"].value("alignment", "") == "right" &&
              jTexto["result"]["text"].value("wrap", false) == true &&
              jTexto["result"]["rect"]["size"][0].get<double>() == 300.0,
          "scene.ui.create agrega un texto dentro del Canvas con alineacion y ajuste");

    auto jBoton = env.ejecutar("insp_ui_boton",
                               solicitudJson("scene.ui.create",
                                             {{"project", proj}, {"type", "button"}, {"name", "Jugar"}}),
                               rc);
    CHECK(rc == 0 && jBoton["result"]["created"].size() == 3 &&
              jBoton["result"].value("canvasId", -1) != hudId,
          "scene.ui.create de un boton suelto crea su Canvas y el texto hijo");

    auto jMal = env.ejecutar("insp_ui_mal",
                             solicitudJson("scene.ui.set",
                                           {{"project", proj}, {"id", textoId},
                                            {"text", {{"alignment", "abajo"}}}}),
                             rc);
    CHECK(rc != 0, "scene.ui.set rechaza un valor que el campo no acepta");

    auto jSinComp = env.ejecutar("insp_ui_sincomp",
                                 solicitudJson("scene.ui.set",
                                               {{"project", proj}, {"id", textoId},
                                                {"button", {{"interactable", false}}}}),
                                 rc);
    CHECK(rc != 0 && jSinComp["error"].value("code", "") == "component_not_found",
          "scene.ui.set avisa si el elemento no tiene ese componente");

    auto jSet = env.ejecutar("insp_ui_set",
                             solicitudJson("scene.ui.set",
                                           {{"project", proj}, {"id", textoId},
                                            {"text", {{"text", "Chau"}}},
                                            {"rect", {{"position", {0, 12}}}}}),
                             rc);
    CHECK(rc == 0 && jSet["result"]["text"].value("text", "") == "Chau" &&
              jSet["result"]["text"].value("alignment", "") == "right",
          "scene.ui.set cambia solo los campos indicados");

    auto jUiList = env.ejecutar("insp_ui_list",
                                solicitudJson("scene.ui.list", {{"project", proj}, {"id", textoId}}),
                                rc);
    CHECK(rc == 0 && jUiList["result"].value("id", -1) == hudId &&
              jUiList["result"].value("elementCount", 0) == 1 &&
              jUiList["result"]["elements"][0]["text"].value("text", "") == "Chau",
          "scene.ui.list devuelve el Canvas guardado con sus elementos");

    auto jTodos = env.ejecutar("insp_ui_todos", solicitudJson("scene.ui.list", {{"project", proj}}), rc);
    CHECK(rc == 0 && jTodos["result"].value("count", 0) == 2,
          "scene.ui.list sin id lista los dos Canvas");

    // 9. scene.simulate con inputs ({frame, key, action}), includeUI=true, render2D y expect.
    auto jSimExp = env.ejecutar(
        "insp_sim_expect",
        solicitudJson("scene.simulate",
                      {{"project", proj},
                       {"frames", 4},
                       {"dt", 0.1},
                       {"inputs", {{{"frame", 0}, {"key", "RIGHT"}, {"action", "down"}}}},
                       {"includeUI", true},
                       {"renderOutput", "Memory/sim_hud_2d.png"},
                       {"expect", {{"noLoadErrors", true}, {"minScriptsLoaded", 1}}}}),
        rc);
    CHECK(rc == 0 && jSimExp["result"]["expectations"].value("passed", false) == true &&
              jSimExp["result"]["expectations"].value("total", 0) == 2 &&
              !jSimExp["result"].value("renderOutput", "").empty(),
          "scene.simulate evalua expect y renderiza 2D con la interfaz del Canvas");

    auto jBorrar = env.ejecutar("insp_ui_borrar",
                                solicitudJson("scene.object.delete", {{"project", proj}, {"id", textoId}}),
                                rc);
    CHECK(rc == 0 && esRespuestaOk(jBorrar), "scene.object.delete borra el texto del Canvas");
    auto jVacio = env.ejecutar("insp_ui_vacio",
                               solicitudJson("scene.ui.list", {{"project", proj}, {"id", hudId}}),
                               rc);
    CHECK(rc == 0 && jVacio["result"].value("elementCount", -1) == 0,
          "un elemento se quita borrando su objeto");

    // 10. asset.sprite.slice y asset.tileset.validate (delegados en FunshiEngineAssets)
    //     + scene.bounds sin falso positivo aspect_distortion con uvRect parcial.
    auto jSheet = env.ejecutar("insp_sheet_crear",
                               solicitudJson("asset.create",
                                             {{"project", proj},
                                              {"path", "Sprites/strip4.png"},
                                              {"kind", "image"},
                                              {"shape", "rect"},
                                              {"width", 128},
                                              {"height", 32},
                                              {"color", "azul"}}),
                               rc);
    CHECK(rc == 0 && esRespuestaOk(jSheet), "crea spritesheet 128x32 (4x1)");

    auto jSlice = env.ejecutar("insp_sprite_slice",
                               solicitudJson("asset.sprite.slice",
                                             {{"project", proj},
                                              {"path", "Sprites/strip4.png"},
                                              {"cols", 4},
                                              {"rows", 1},
                                              {"writeFiles", true},
                                              {"outputDir", "Sprites/cortes"},
                                              {"prefix", "f"}}),
                               rc);
    CHECK(rc == 0 && jSlice["result"].value("frameCount", 0) == 4 &&
              std::fabs(jSlice["result"]["frames"][1]["uvRect"][0].get<double>() - 0.25) < 1e-4,
          "asset.sprite.slice calcula uvRect y exporta frames via FunshiEngineAssets");

    auto jTsJson = env.ejecutar(
        "insp_tileset_json",
        solicitudJson("project.src.write",
                      {{"project", proj},
                       {"path", "Sprites/strip4_tileset.json"},
                       {"content",
                        R"({"tilewidth":32,"tileheight":32,"image":"strip4.png","imagewidth":128,"imageheight":32,"columns":4,"tilecount":4})"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jTsJson), "escribe tileset JSON de prueba");

    auto jTsVal = env.ejecutar("insp_tileset_val",
                               solicitudJson("asset.tileset.validate",
                                             {{"project", proj},
                                              {"path", "Sprites/strip4_tileset.json"}}),
                               rc);
    CHECK(rc == 0 && jTsVal["result"].value("valid", false) == true &&
              jTsVal["result"].value("expectedColumns", 0) == 4,
          "asset.tileset.validate valida tileset JSON via FunshiEngineAssets");

    // Sprite 1x1 con spritesheet 128x32 y uvRect=[0, 0, 0.25, 1] (celda 32x32 -> aspecto 1:1):
    // sin strict NO debe dar aspect_distortion; con strict=true SI lo reporta.
    auto jSubObj = env.ejecutar(
        "insp_subrect_crear",
        solicitudJson("scene.object.create",
                      {{"project", proj},
                       {"name", "HeroeSheet"},
                       {"position", {0, 0, 0}},
                       {"components",
                        {{{"componentType", "SpriteRenderer"},
                          {"texture", "Sprites/strip4.png"},
                          {"size", {1.0, 1.0}},
                          {"uvRect", {0.0, 0.0, 0.25, 1.0}}}}}}),
        rc);
    const int subId = jSubObj["result"].value("id", -1);
    CHECK(rc == 0 && subId > 0, "crea sprite con uvRect parcial");

    auto jBoundsDef = env.ejecutar("insp_bounds_subrect",
                                   solicitudJson("scene.bounds", {{"project", proj}, {"id", subId}}),
                                   rc);
    auto tieneAlerta = [](const nlohmann::json& j, const std::string& alerta) {
        if (!j.contains("result") || !j["result"].contains("objects") || j["result"]["objects"].empty())
            return false;
        for (const auto& w : j["result"]["objects"][0]["warnings"]) {
            if (w.is_string() && w.get<std::string>() == alerta) return true;
        }
        return false;
    };
    CHECK(rc == 0 && !tieneAlerta(jBoundsDef, "aspect_distortion"),
          "scene.bounds no genera falso positivo aspect_distortion con uvRect parcial");

    auto jBoundsStrict = env.ejecutar(
        "insp_bounds_strict",
        solicitudJson("scene.bounds", {{"project", proj}, {"id", subId}, {"strict", true}}),
        rc);
    CHECK(rc == 0 && tieneAlerta(jBoundsStrict, "aspect_distortion"),
          "scene.bounds con strict=true reporta aspect_distortion sobre textura completa");

    // --- Input Actions CLI (CRUD, presets y scene.simulate con action) ---
    auto jPreset = env.ejecutar(
        "input_preset",
        solicitudJson("input.preset.apply", {{"project", proj}, {"preset", "fps"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jPreset) &&
              jPreset["result"].value("count", 0) >= 6,
          "input.preset.apply aplica preset fps");

    auto jList = env.ejecutar(
        "input_list",
        solicitudJson("input.actions.list", {{"project", proj}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jList) &&
              jList["result"].value("exists", false) == true &&
              jList["result"].value("count", 0) >= 6,
          "input.actions.list lee Memory/InputActions.json");

    auto jSetAct = env.ejecutar(
        "input_set",
        solicitudJson("input.action.set",
                      {{"project", proj},
                       {"name", "Dash"},
                       {"type", "digital"},
                       {"bindings",
                        {{{"device", "teclado"}, {"code", "Q"}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jSetAct),
          "input.action.set crea accion Dash");

    auto jAddBind = env.ejecutar(
        "input_bind_add",
        solicitudJson("input.binding.add",
                      {{"project", proj},
                       {"name", "Dash"},
                       {"device", "gamepad_boton"},
                       {"code", "B"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jAddBind),
          "input.binding.add agrega gamepad B a Dash");

    auto jRemBind = env.ejecutar(
        "input_bind_rem",
        solicitudJson("input.binding.remove",
                      {{"project", proj},
                       {"name", "Dash"},
                       {"device", "teclado"},
                       {"code", "Q"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jRemBind),
          "input.binding.remove quita tecla Q de Dash");

    auto jRemAct = env.ejecutar(
        "input_rem",
        solicitudJson("input.action.remove", {{"project", proj}, {"name", "Dash"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jRemAct),
          "input.action.remove elimina accion Dash");

    auto jSimAcc = env.ejecutar(
        "input_sim_action",
        solicitudJson("scene.simulate",
                      {{"project", proj},
                       {"frames", 3},
                       {"runScripts", false},
                       {"inputs",
                        {{{"frame", 1}, {"action", "Saltar"}, {"state", "pressed"}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jSimAcc),
          "scene.simulate acepta eventos semanticos de Input Actions");

    // --- InterfazGrafica unificada (nativa + web + kotlin) ---
    auto jUiCapaNat = env.ejecutar(
        "ui_layer_add_nativa",
        solicitudJson("scene.ui.layer.add",
                      {{"project", proj},
                       {"id", hudId},
                       {"layerId", "hud_base"},
                       {"layerType", "nativa"},
                       {"z", 0.0}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jUiCapaNat) &&
              jUiCapaNat["result"].value("layerCount", 0) == 1,
          "scene.ui.layer.add incorpora capa nativa en InterfazGrafica");

    auto jUiCapaWeb = env.ejecutar(
        "ui_layer_add_web",
        solicitudJson("scene.ui.layer.add",
                      {{"project", proj},
                       {"id", hudId},
                       {"layerId", "chat_web"},
                       {"layerType", "web"},
                       {"z", 5.0},
                       {"html", "UI/chat.html"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jUiCapaWeb) &&
              jUiCapaWeb["result"].value("layerCount", 0) == 2,
          "scene.ui.layer.add incorpora capa web en InterfazGrafica");

    auto jUiCapaKt = env.ejecutar(
        "ui_layer_add_kotlin",
        solicitudJson("scene.ui.layer.add",
                      {{"project", proj},
                       {"id", hudId},
                       {"layerId", "inv_kt"},
                       {"layerType", "kotlin"},
                       {"z", 10.0},
                       {"script", "Scripts/InventarioUI.kt"},
                       {"className", "InventarioUI"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jUiCapaKt) &&
              jUiCapaKt["result"].value("layerCount", 0) == 3,
          "scene.ui.layer.add incorpora capa kotlin en InterfazGrafica");

    auto jUiCapaSet = env.ejecutar(
        "ui_layer_set",
        solicitudJson("scene.ui.layer.set",
                      {{"project", proj},
                       {"id", hudId},
                       {"layerId", "inv_kt"},
                       {"active", false},
                       {"z", 15.0},
                       {"state", {{"oro", "250"}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jUiCapaSet),
          "scene.ui.layer.set actualiza z, active y estado compartido");

    auto jUiCapaRem = env.ejecutar(
        "ui_layer_remove",
        solicitudJson("scene.ui.layer.remove",
                      {{"project", proj},
                       {"id", hudId},
                       {"layerId", "chat_web"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jUiCapaRem) &&
              jUiCapaRem["result"].value("remainingLayers", -1) == 2,
          "scene.ui.layer.remove retira capa por layerId");

    // --- Exportación Android (proyecto Gradle) vía CLI ---
    auto jExpAndroid = env.ejecutar(
        "export_android_gradle",
        solicitudJson("project.export",
                      {{"project", proj},
                       {"platform", "android"},
                       {"name", "InspeccionAndroidOut"},
                       {"packageName", "com.funshi.inspeccion"},
                       {"versionCode", 3},
                       {"versionName", "1.2.0"},
                       {"orientation", "landscape"},
                       {"abis", {"arm64-v8a", "x86_64"}},
                       {"gradleOnly", true}}),
        rc);
    const std::string outDirAndroid =
        jExpAndroid.contains("result") ? jExpAndroid["result"].value("outputDir", "") : "";
    CHECK(rc == 0 && esRespuestaOk(jExpAndroid) &&
              !outDirAndroid.empty() &&
              fs::exists(fs::path(outDirAndroid) / "app" / "build.gradle.kts") &&
              fs::exists(fs::path(outDirAndroid) / "app" / "src" / "main" / "AndroidManifest.xml"),
          "project.export platform=android gradleOnly=true genera proyecto Gradle completo");

    // --- Gestión de Toolchains y Pruebas y Entorno (toolchain.status) ---
    auto jTc = env.ejecutar("toolchain_status_all",
                            solicitudJson("toolchain.status", nlohmann::json::object()), rc);
    CHECK(rc == 0 && esRespuestaOk(jTc) &&
              jTc["result"].value("count", 0) == 7 &&
              !jTc["result"].value("toolchainsDir", "").empty(),
          "toolchain.status reporta los 7 sistemas de exportacion, scripting y entorno movil");

    auto jTcScrcpy = env.ejecutar(
        "toolchain_status_scrcpy",
        solicitudJson("toolchain.status", {{"target", "scrcpy"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(jTcScrcpy) &&
              jTcScrcpy["result"].value("count", 0) == 1 &&
              jTcScrcpy["result"]["toolchains"][0].value("id", "") == "scrcpy",
          "toolchain.status target=scrcpy filtra el entorno scrcpy Apache-2.0");
}

}  // namespace pruebas_cli
