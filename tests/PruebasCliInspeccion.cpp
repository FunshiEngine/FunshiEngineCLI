/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Pruebas de scene.viewport, scene.bounds, scene.render, scene.simulate,
// formas nuevas de asset.create y filtro/active/tag en objetos 2D.
#include "PruebasCli.h"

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
}

}  // namespace pruebas_cli
