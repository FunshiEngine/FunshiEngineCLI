/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// cli-tests: comandos de productividad y Android (project.src.patch,
// asset.audio.info, scene.ui.group.set, scene.ui.layout, project.save.*,
// export.inspect, android.devices e invocación directa <comando> clave=valor).
#include "PruebasCli.h"

#include <cmath>
#include <fstream>

namespace pruebas_cli {

namespace {

nlohmann::json resObj(const nlohmann::json& j) {
    if (j.is_object() && j.contains("result") && j["result"].is_object()) {
        return j["result"];
    }
    return nlohmann::json::object();
}

nlohmann::json ejecutarDirecto(const EntornoAislado& env, const std::string& nombre,
                               const std::string& argsLinea, int& rc) {
    const fs::path fOut = env.tmp / (nombre + "_directo.json");
    const std::string cmd =
        "cd \"" + env.trabajo.string() + "\" && \"" + env.bin.string() + "\" " +
        argsLinea + " > \"" + fOut.string() + "\"";
    rc = codigoSalidaSistema(std::system(cmd.c_str()));
    return leerJson(fOut);
}

}  // namespace

void probarProductividadYAndroid(const EntornoAislado& env) {
    const std::string proyecto = "CliProdTest";
    int rc = 0;

    // Crear proyecto limpio en el entorno aislado.
    nlohmann::json r = env.ejecutar(
        "prod_create", solicitudJson("project.create", {{"name", proyecto}}), rc);
    CHECK(rc == 0 && esRespuestaOk(r), "prod: project.create debe salir bien");

    // 1. project.src.patch (simple, multi-edit, atomicidad ante fallo y ambigüedad).
    {
        const std::string contenidoInicial =
            "int velocidad = 5;\nint puntos = 10;\nint x = 1;\nint y = 1;\n";
        r = env.ejecutar(
            "prod_src_create",
            solicitudJson("project.src.write",
                          {{"project", proyecto},
                           {"path", "Scripts/PruebaPatch.cpp"},
                           {"content", contenidoInicial}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: project.src.write inicial");

        // Parche simple
        r = env.ejecutar(
            "prod_patch_single",
            solicitudJson("project.src.patch",
                          {{"project", proyecto},
                           {"path", "Scripts/PruebaPatch.cpp"},
                           {"target", "int velocidad = 5;"},
                           {"replacement", "int velocidad = 9;"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: project.src.patch simple ok");
        CHECK(resObj(r).value("replacements", 0) == 1,
              "prod: patch simple debe reportar 1 reemplazo");

        // Parche multi-edit atómico que falla en el segundo edit -> archivo intacto.
        r = env.ejecutar(
            "prod_patch_fail_atomic",
            solicitudJson("project.src.patch",
                          {{"project", proyecto},
                           {"path", "Scripts/PruebaPatch.cpp"},
                           {"edits",
                            {{{"target", "int velocidad = 9;"},
                              {"replacement", "int velocidad = 999;"}},
                             {{"target", "BLOQUE_INEXISTENTE"},
                              {"replacement", "NADA"}}}}}),
            rc);
        CHECK(rc != 0 && !esRespuestaOk(r) && codigoError(r) == "patch_mismatch",
              "prod: patch atómico debe fallar con patch_mismatch");

        r = env.ejecutar(
            "prod_patch_read_after_fail",
            solicitudJson("project.src.read",
                          {{"project", proyecto}, {"path", "Scripts/PruebaPatch.cpp"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) &&
                  resObj(r).value("content", std::string()).find("int velocidad = 9;") !=
                      std::string::npos,
              "prod: el fallo atómico no debe mutar el archivo");

        // Ambigüedad sin all=true -> patch_ambiguous
        r = env.ejecutar(
            "prod_patch_ambiguous",
            solicitudJson("project.src.patch",
                          {{"project", proyecto},
                           {"path", "Scripts/PruebaPatch.cpp"},
                           {"target", "= 1;"},
                           {"replacement", "= 2;"}}),
            rc);
        CHECK(rc != 0 && codigoError(r) == "patch_ambiguous",
              "prod: target repetido sin all=true debe devolver patch_ambiguous");

        // Con all=true reemplaza ambas ocurrencias
        r = env.ejecutar(
            "prod_patch_all",
            solicitudJson("project.src.patch",
                          {{"project", proyecto},
                           {"path", "Scripts/PruebaPatch.cpp"},
                           {"target", "= 1;"},
                           {"replacement", "= 2;"},
                           {"all", true}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) && resObj(r).value("replacements", 0) == 2,
              "prod: patch con all=true debe reemplazar 2 ocurrencias");
    }

    // 2. asset.audio.info sobre un WAV generado con asset.create.
    {
        r = env.ejecutar(
            "prod_wav_create",
            solicitudJson("asset.create",
                          {{"project", proyecto},
                           {"path", "Sonidos/test_tono.wav"},
                           {"wave", "sine"},
                           {"frequency", 440},
                           {"duration", 0.25},
                           {"volume", 0.5},
                           {"overwrite", true}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: asset.create WAV");

        r = env.ejecutar(
            "prod_audio_info",
            solicitudJson("asset.audio.info",
                          {{"project", proyecto}, {"path", "Sonidos/test_tono.wav"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: asset.audio.info ok");
        if (esRespuestaOk(r)) {
            const auto& res = r["result"];
            CHECK(res.value("format", std::string()) == "PCM",
                  "prod: audio.info formato PCM");
            CHECK(res.value("sampleRate", 0) >= 8000,
                  "prod: audio.info sampleRate valido");
            CHECK(res.value("channels", 0) >= 1,
                  "prod: audio.info channels >= 1");
            CHECK(res.value("bitsPerSample", 0) == 16,
                  "prod: audio.info 16 bits");
            CHECK(std::abs(res.value("durationSeconds", 0.0) - 0.25) < 0.05,
                  "prod: audio.info duracion ~0.25s");
            CHECK(res.value("peakLinear", 0.0) > 0.2,
                  "prod: audio.info peakLinear > 0.2");
            CHECK(!res.value("clipping", true),
                  "prod: audio.info sin clipping a volumen 0.5");
        }
    }

    // 3. scene.ui.layout y scene.ui.group.set.
    {
        r = env.ejecutar(
            "prod_ui_obj",
            solicitudJson("scene.ui.create",
                          {{"project", proyecto},
                           {"type", "canvas"},
                           {"name", "MenuProd"},
                           {"canvas", {{"scaleMode", "constantPixels"}, {"scaleFactor", 1.0}}}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: crear Canvas MenuProd");
        const int uiId = resObj(r).value("id", 0);
        CHECK(uiId > 0, "prod: id valido de MenuProd");

        // Elementos centrados en la pantalla: dos botones que se pisan
        // (shop_btn_a y shop_btn_b) y un texto que se sale por la derecha.
        const auto crear = [&](const std::string& caso, const std::string& tipo, const std::string& nombre,
                               double x) {
            const nlohmann::json rect = {{"anchorMin", {0.5, 0.5}},
                                         {"anchorMax", {0.5, 0.5}},
                                         {"pivot", {0.5, 0.5}},
                                         {"position", {x, 0}},
                                         {"size", {200, 60}}};
            return env.ejecutar(caso,
                                solicitudJson("scene.ui.create",
                                              {{"project", proyecto},
                                               {"type", tipo},
                                               {"parentId", uiId},
                                               {"name", nombre},
                                               {"rect", rect}}),
                                rc);
        };
        r = crear("prod_ui_w1", "button", "shop_btn_a", -100);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: boton shop_btn_a");
        r = crear("prod_ui_w2", "button", "shop_btn_b", 0);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: boton shop_btn_b");
        r = crear("prod_ui_w3", "text", "hud_oob", 900);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: texto hud_oob");

        // Layout a 1920x1080 debe detectar button_overlap y out_of_bounds.
        r = env.ejecutar(
            "prod_ui_layout1",
            solicitudJson("scene.ui.layout",
                          {{"project", proyecto},
                           {"name", "MenuProd"},
                           {"width", 1920},
                           {"height", 1080}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: scene.ui.layout ok");
        bool vioOverlap = false;
        bool vioOob = false;
        if (esRespuestaOk(r)) {
            // Cada boton cuenta con su texto hijo.
            CHECK(r["result"].value("count", 0) == 5,
                  "prod: layout debe listar los 5 elementos activos");
            for (const auto& w : r["result"]["warnings"]) {
                const std::string t = w.value("type", std::string());
                if (t == "button_overlap") vioOverlap = true;
                if (t == "out_of_bounds") vioOob = true;
            }
        }
        CHECK(vioOverlap, "prod: layout debe reportar button_overlap");
        CHECK(vioOob, "prod: layout debe reportar out_of_bounds");

        // scene.ui.group.set desactiva y desplaza el grupo shop_ en una sola llamada.
        r = env.ejecutar(
            "prod_ui_group",
            solicitudJson("scene.ui.group.set",
                          {{"project", proyecto},
                           {"id", uiId},
                           {"prefix", "shop_"},
                           {"active", false},
                           {"deltaPosition", {0, 100}}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) && resObj(r).value("count", 0) == 2,
              "prod: scene.ui.group.set debe modificar los 2 botones shop_");

        // Con los botones inactivos solo queda el texto.
        r = env.ejecutar(
            "prod_ui_layout2",
            solicitudJson("scene.ui.layout",
                          {{"project", proyecto},
                           {"id", uiId},
                           {"width", 1920},
                           {"height", 1080}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) && resObj(r).value("count", 0) == 1,
              "prod: tras group.set active=false queda 1 elemento");
    }

    // 4. project.save.set / get / clear (modo local).
    {
        r = env.ejecutar(
            "prod_save_set",
            solicitudJson("project.save.set",
                          {{"project", proyecto},
                           {"file", "pong_stats.txt"},
                           {"content", "puntos=320\n"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: project.save.set ok");

        r = env.ejecutar(
            "prod_save_get",
            solicitudJson("project.save.get",
                          {{"project", proyecto}, {"file", "pong_stats.txt"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) &&
                  resObj(r).value("exists", false) &&
                  resObj(r).value("content", std::string()) == "puntos=320\n",
              "prod: project.save.get devuelve el contenido escrito");

        r = env.ejecutar(
            "prod_save_clear",
            solicitudJson("project.save.clear",
                          {{"project", proyecto}, {"file", "pong_stats.txt"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) && resObj(r).value("removed", 0) == 1,
              "prod: project.save.clear elimina el archivo");

        r = env.ejecutar(
            "prod_save_get_gone",
            solicitudJson("project.save.get",
                          {{"project", proyecto}, {"file", "pong_stats.txt"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r) && !resObj(r).value("exists", true),
              "prod: project.save.get reporta exists=false tras clear");
    }

    // 5. export.inspect sobre un directorio exportado sintético con dotfile y asset faltante.
    {
        // Script que referencia un WAV existente y uno faltante.
        r = env.ejecutar(
            "prod_src_refs",
            solicitudJson(
                "project.src.write",
                {{"project", proyecto},
                 {"path", "Scripts/Refs.cpp"},
                 {"content",
                  "const char* a = \"Sonidos/test_tono.wav\";\n"
                  "const char* b = \"Sonidos/inexistente.wav\";\n"}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: script con referencias de assets");

        const fs::path fakeExport = env.tmp / "fake_export_dir";
        fs::create_directories(fakeExport / "Sonidos");
        {
            std::ofstream f(fakeExport / "JuegoExportado.json");
            f << R"({"nombre":"CliProdTest"})";
        }
        {
            std::ofstream f(fakeExport / "funshi_manifest.txt");
            f << "JuegoExportado.json\nSonidos/test_tono.wav\n";
        }
        {
            std::ofstream f(fakeExport / "funshi_build_id.txt");
            f << "build-test-123\n";
        }
        {
            std::ofstream f(fakeExport / "Sonidos" / "test_tono.wav");
            f << "RIFF";
        }
        {
            std::ofstream f(fakeExport / ".DS_Store");
            f << "junk";
        }

        r = env.ejecutar(
            "prod_export_inspect",
            solicitudJson("export.inspect",
                          {{"project", proyecto},
                           {"path", fakeExport.string()},
                           {"checkScripts", true}}),
            rc);
        CHECK(rc == 0 && esRespuestaOk(r), "prod: export.inspect ok");
        if (esRespuestaOk(r)) {
            const auto& res = r["result"];
            CHECK(res.value("hasJuegoExportado", false), "prod: inspect detecta JuegoExportado.json");
            CHECK(res.value("hasAssetManifest", false), "prod: inspect detecta funshi_manifest.txt");
            CHECK(res.value("hasBuildId", false), "prod: inspect detecta funshi_build_id.txt");
            bool vioDotfile = false;
            for (const auto& d : res["dotfiles"]) {
                if (d.get<std::string>().find(".DS_Store") != std::string::npos) vioDotfile = true;
            }
            CHECK(vioDotfile, "prod: inspect detecta dotfile .DS_Store");
            bool vioFaltante = false;
            bool falsoPositivo = false;
            for (const auto& m : res["missingAssets"]) {
                const std::string s = m.get<std::string>();
                if (s == "Sonidos/inexistente.wav") vioFaltante = true;
                if (s == "Sonidos/test_tono.wav") falsoPositivo = true;
            }
            CHECK(vioFaltante, "prod: inspect detecta asset faltante citado en script");
            CHECK(!falsoPositivo, "prod: inspect no marca como faltante un asset presente");
        }
    }

    // 6. Invocación directa sin JSON: FunshiCLI --project <P> <comando> clave=valor
    {
        r = ejecutarDirecto(
            env, "direct_audio_info",
            "--project " + proyecto + " asset.audio.info path=Sonidos/test_tono.wav", rc);
        CHECK(rc == 0 && esRespuestaOk(r) &&
                  resObj(r).value("format", std::string()) == "PCM",
              "prod: invocacion directa asset.audio.info sin JSON");

        r = ejecutarDirecto(
            env, "direct_ui_layout",
            "scene.ui.layout --project " + proyecto + " name=MenuProd width=1280 height=720", rc);
        CHECK(rc == 0 && esRespuestaOk(r) &&
                  resObj(r).value("width", 0) == 1280,
              "prod: invocacion directa scene.ui.layout con --project tras comando");

        r = ejecutarDirecto(env, "direct_android_schema", "command.schema command=android.devices", rc);
        CHECK(rc == 0 && esRespuestaOk(r) &&
                  resObj(r).value("command", std::string()) == "android.devices",
              "prod: android.devices registrado y accesible via invocacion directa");

        r = ejecutarDirecto(env, "direct_unknown", "comando_que_no_existe_xyz", rc);
        CHECK(rc == 2 && codigoError(r) == "invalid_arguments",
              "prod: argumento desconocido sigue devolviendo invalid_arguments (exit 2)");
    }
}

}  // namespace pruebas_cli
