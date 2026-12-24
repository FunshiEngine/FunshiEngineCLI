/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// cli-tests: crear y ver assets (asset.create / asset.info), rutas de assets
// en componentes, sprites (JSON, setcomponent, clone con nombre).
#include "PruebasCli.h"

namespace pruebas_cli {

namespace {

// Componente de un tipo dentro de scene.object.get; null si no está.
nlohmann::json componente(const nlohmann::json& respuesta, const std::string& tipo)
{
    for (const auto& c : respuesta["result"]["object"].value("components", nlohmann::json::array())) {
        if (c.value("typeName", "") == tipo) return c;
    }
    return nullptr;
}

}  // namespace

void probarAssets(const EntornoAislado& env)
{
    int rc = 0;
    const std::string P = "AssetsVista";
    env.ejecutar("av-proyecto", solicitudJson("project.create", {{"name", P}, {"dimension", 2}}), rc);

    // Imagen: sin carpeta va a Texturas/; la descripción trae medidas, color y vista.
    const auto img = env.ejecutar("av-imagen", solicitudJson("asset.create", {{"project", P},
                                                                             {"path", "bola.png"},
                                                                             {"shape", "circle"},
                                                                             {"width", 16},
                                                                             {"color", "rojo"}}), rc);
    const auto& ri = img["result"];
    CHECK(rc == 0 && esRespuestaOk(img) && ri.value("path", "") == "Texturas/bola.png" && ri.value("created", false),
          "asset.create: PNG creado en Texturas/");
    CHECK(ri["image"].value("width", 0) == 16 && ri["image"].value("height", 0) == 16 &&
              ri["image"].value("hasAlpha", false) && ri["image"]["averageColor"].value("name", "") == "rojo",
          "asset.create: la imagen tiene el tamaño, la transparencia y el color pedidos");
    const auto vista = ri["image"].value("preview", nlohmann::json::array());
    CHECK(vista.size() == 8 && vista[0].get<std::string>().front() == '.' && vista[4].get<std::string>().find('A') != std::string::npos,
          "asset.create: la vista en letras muestra un círculo (esquinas transparentes)");

    // Sonido WAV.
    const auto snd = env.ejecutar("av-sonido", solicitudJson("asset.create", {{"project", P},
                                                                             {"path", "Sonidos/pip.wav"},
                                                                             {"frequency", 880},
                                                                             {"duration", 0.25},
                                                                             {"wave", "square"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(snd) && snd["result"]["audio"].value("durationSeconds", 0.0) == 0.25 &&
              !snd["result"]["audio"].value("silent", true) && snd["result"]["audio"].value("envelope", "").size() == 20,
          "asset.create: WAV con la duración pedida, no silencioso y con envolvente");

    // Errores de uso.
    const auto ext = env.ejecutar("av-ext", solicitudJson("asset.create", {{"project", P}, {"path", "a.jpg"}}), rc);
    CHECK(rc == 2 && codigoError(ext) == "unsupported_extension", "asset.create: extensión no soportada -> uso");
    const auto dup = env.ejecutar("av-dup", solicitudJson("asset.create", {{"project", P}, {"path", "bola.png"}}), rc);
    CHECK(rc == 2 && codigoError(dup) == "already_exists", "asset.create: no pisa un asset sin overwrite");
    const auto forma = env.ejecutar("av-forma", solicitudJson("asset.create", {{"project", P},
                                                                              {"path", "x.png"},
                                                                              {"shape", "estrella"}}), rc);
    CHECK(rc == 2 && codigoError(forma) == "invalid_request", "asset.create: forma desconocida -> uso");
    const auto fuera = env.ejecutar("av-fuera", solicitudJson("asset.create", {{"project", P}, {"path", "../../x.png"}}), rc);
    CHECK(rc != 0 && !esRespuestaOk(fuera), "asset.create: no escribe fuera de src/");

    // Sprite con la imagen (ruta relativa) → asset.info la ve usada.
    env.ejecutar("av-obj", solicitudJson("scene.object.create", {{"project", P}, {"name", "Bola"}}), rc);
    env.ejecutar("av-sprite", solicitudJson("scene.object.addcomponent", {{"project", P},
                                                                          {"id", 1},
                                                                          {"componentType", "SpriteRenderer"},
                                                                          {"value", "Texturas/bola.png"},
                                                                          {"size", {0.5, 0.5}}}), rc);
    const auto info = env.ejecutar("av-info", solicitudJson("asset.info", {{"project", P}, {"path", "Texturas/bola.png"}}), rc);
    const auto usos = info["result"].value("usedBy", nlohmann::json::array());
    CHECK(rc == 0 && usos.size() == 1 && usos[0].value("name", "") == "Bola" &&
              usos[0].value("componentType", "") == "SpriteRenderer",
          "asset.info: dice qué objeto usa el asset");
    const auto noHay = env.ejecutar("av-info-no", solicitudJson("asset.info", {{"project", P}, {"path", "nada.png"}}), rc);
    CHECK(rc == 4 && codigoError(noHay) == "file_not_found", "asset.info: archivo inexistente -> no encontrado");

    // JSON del sprite: tipo legible, ruta relativa, tinte y tamaño.
    auto obj = env.ejecutar("av-get", solicitudJson("scene.object.get", {{"project", P}, {"id", 1}}), rc);
    auto sprite = componente(obj, "SpriteRenderer");
    CHECK(!sprite.is_null() && sprite.value("texture", "") == "Texturas/bola.png" && sprite["size"][0] == 0.5,
          "scene.object.get: SpriteRenderer con typeName legible, textura relativa y tamaño");

    // Segundo addcomponent de sprite: actualiza el existente.
    const auto otra = env.ejecutar("av-sprite-2", solicitudJson("scene.object.addcomponent", {{"project", P},
                                                                                              {"id", 1},
                                                                                              {"componentType", "SpriteRenderer"},
                                                                                              {"tint", {0, 1, 0, 1}}}), rc);
    obj = env.ejecutar("av-get-2", solicitudJson("scene.object.get", {{"project", P}, {"id", 1}}), rc);
    int sprites = 0;
    for (const auto& c : obj["result"]["object"]["components"]) sprites += c.value("typeName", "") == "SpriteRenderer";
    CHECK(otra["result"].value("updated", false) && sprites == 1 && componente(obj, "SpriteRenderer")["tint"][1] == 1.0,
          "scene.object.addcomponent: un segundo SpriteRenderer actualiza el que ya tiene");

    // setcomponent del sprite.
    const auto tam = env.ejecutar("av-setsize", solicitudJson("scene.object.setcomponent", {{"project", P},
                                                                                            {"id", 1},
                                                                                            {"componentType", "SpriteRenderer"},
                                                                                            {"field", "size"},
                                                                                            {"value", {2, 1}}}), rc);
    obj = env.ejecutar("av-get-3", solicitudJson("scene.object.get", {{"project", P}, {"id", 1}}), rc);
    CHECK(rc == 0 && esRespuestaOk(tam) && componente(obj, "SpriteRenderer")["size"][0] == 2.0,
          "scene.object.setcomponent: cambia el tamaño del sprite");

    // Clon con nombre: conserva el sprite.
    const auto clon = env.ejecutar("av-clone", solicitudJson("scene.object.clone", {{"project", P}, {"id", 1}, {"name", "Bola2"}}), rc);
    const int idClon = clon["result"].value("id", 0);
    obj = env.ejecutar("av-get-clon", solicitudJson("scene.object.get", {{"project", P}, {"id", idClon}}), rc);
    CHECK(clon["result"].value("name", "") == "Bola2" && obj["result"]["object"].value("name", "") == "Bola2" &&
              componente(obj, "SpriteRenderer").value("texture", "") == "Texturas/bola.png",
          "scene.object.clone: con name y con el sprite del original");

    // Script: ruta relativa (también con el prefijo src<Proyecto>/ de script.list) y script inexistente.
    env.ejecutar("av-src", solicitudJson("project.src.create", {{"project", P},
                                                                {"path", "Scripts/Mover.cpp"},
                                                                {"file", true},
                                                                {"content", "// vacio\n"}}), rc);
    const auto sinScript = env.ejecutar("av-script-no", solicitudJson("scene.object.addcomponent", {{"project", P},
                                                                                                    {"id", 1},
                                                                                                    {"componentType", "Script"},
                                                                                                    {"value", "Scripts/NoEsta.cpp"}}), rc);
    CHECK(rc == 4 && codigoError(sinScript) == "script_not_found", "scene.object.addcomponent: Script inexistente -> no encontrado");
    env.ejecutar("av-script", solicitudJson("scene.object.addcomponent", {{"project", P},
                                                                          {"id", 1},
                                                                          {"componentType", "Script"},
                                                                          {"value", "src" + P + "/Scripts/Mover.cpp"}}), rc);
    obj = env.ejecutar("av-get-script", solicitudJson("scene.object.get", {{"project", P}, {"id", 1}}), rc);
    CHECK(rc == 0 && componente(obj, "Script").value("scriptPath", "") == "Scripts/Mover.cpp",
          "scene.object.addcomponent: la ruta del script queda relativa a src/ aunque llegue con src<Proyecto>/");

    // Pixel art: render, palette, quantize, tileset 16 + validacion Tiled.
    const auto pxRender = env.ejecutar(
        "px-render",
        solicitudJson("asset.pixel.render",
                      {{"project", P},
                       {"path", "Sprites/tile_base.png"},
                       {"width", 16},
                       {"height", 16},
                       {"palettePreset", "terreno16"},
                       {"ops",
                        {{{"op", "fill_rect"}, {"x1", 0}, {"y1", 0}, {"x2", 15}, {"y2", 15}, {"color", 3}},
                         {{"op", "noise_rect"}, {"x1", 0}, {"y1", 0}, {"x2", 15}, {"y2", 15}, {"colors", {2, 3, 4}}, {"seed", 5}}}}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(pxRender) && pxRender["result"].value("opsApplied", 0) == 2 &&
              pxRender["result"]["grid"].size() == 16,
          "asset.pixel.render crea PNG de pixel art y grilla ASCII");

    const auto pxPal = env.ejecutar(
        "px-palette",
        solicitudJson("asset.pixel.palette", {{"project", P}, {"path", "Sprites/tile_base.png"}, {"maxColors", 8}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(pxPal) && pxPal["result"].value("count", 0) >= 2,
          "asset.pixel.palette extrae paleta dominante de imagen en src/");

    const auto pxQuant = env.ejecutar(
        "px-quantize",
        solicitudJson("asset.pixel.quantize",
                      {{"project", P},
                       {"input", "Sprites/tile_base.png"},
                       {"path", "Sprites/tile_8x8.png"},
                       {"scaleFactor", 2},
                       {"method", "cell_mode"},
                       {"maxColors", 4}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(pxQuant) && pxQuant["result"].value("width", 0) == 8 &&
              pxQuant["result"].value("height", 0) == 8,
          "asset.pixel.quantize reduce y cuantiza en src/");

    const auto pxTiles = env.ejecutar(
        "px-tileset",
        solicitudJson("asset.pixel.tileset",
                      {{"project", P},
                       {"input", "Sprites/tile_base.png"},
                       {"spritesheet", "Tiles/tierra_sheet.png"},
                       {"tilesetJson", "Tiles/tierra_sheet.json"},
                       {"name", "tierra"}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(pxTiles) && pxTiles["result"].value("variantCount", 0) == 16,
          "asset.pixel.tileset genera 16 variantes autotile + Tiled JSON");

    const auto pxVal = env.ejecutar(
        "px-tileset-val",
        solicitudJson("asset.tileset.validate", {{"project", P}, {"path", "Tiles/tierra_sheet.json"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(pxVal) && pxVal["result"].value("valid", false) &&
              pxVal["result"].value("expectedTileCount", 0) == 16,
          "asset.tileset.validate aprueba el tileset generado por asset.pixel.tileset");

    // asset.shader.validate: glslang va dentro de la CLI (sin GPU).
    {
        auto escribir = [&](const char* id, const std::string& ruta, const std::string& codigo) {
            env.ejecutar(id, solicitudJson("project.src.write",
                                           {{"project", P}, {"path", ruta}, {"content", codigo}}),
                         rc);
        };
        // Igual a la plantilla que crea el editor para un efecto nuevo.
        escribir("sh-ok", "Efectos/plantilla.frag",
                 "#version 330 core\n#include \"efecto_comun\"\n"
                 "uniform vec4 uTinte;  // color del tinte\nuniform float uVineta;\n"
                 "void main() {\n    vec3 original = muestra(vUv);\n"
                 "    vec3 conEfecto = original * uTinte.rgb;\n"
                 "    conEfecto *= vineta(vUv, uVineta);\n"
                 "    FragColor = vec4(mix(original, conEfecto, uIntensidad * uTinte.a), 1.0);\n}\n");
        escribir("sh-mal", "Efectos/roto.frag",
                 "#version 330 core\n#include \"efecto_comun\"\nvoid main() {\n"
                 "    FragColor = vec4(noExiste, 1.0);\n}\n");
        escribir("sh-inc", "Efectos/sin_include.frag",
                 "#version 330 core\n#include \"no_existe\"\nvoid main() {}\n");

        auto ok = env.ejecutar("sh-val-ok", solicitudJson("asset.shader.validate",
                                                          {{"project", P}, {"path", "Efectos/plantilla.frag"}}),
                               rc);
        CHECK(rc == 0 && esRespuestaOk(ok) && ok["result"].value("valid", false) &&
                  ok["result"]["shaders"][0].value("stage", "") == "fragment",
              "asset.shader.validate aprueba la plantilla de efectos del motor: " + ok.dump());

        auto mal = env.ejecutar("sh-val-mal", solicitudJson("asset.shader.validate",
                                                            {{"project", P}, {"path", "Efectos/roto.frag"}}),
                                rc);
        const auto errores = mal["result"]["shaders"][0].value("errors", nlohmann::json::array());
        CHECK(rc == 0 && esRespuestaOk(mal) && !mal["result"].value("valid", true) && !errores.empty() &&
                  errores[0].value("line", 0) == 4 &&
                  errores[0].value("source", "") == "Efectos/roto.frag",
              "asset.shader.validate marca el error en la linea 4 del archivo: " + mal.dump());

        auto inc = env.ejecutar("sh-val-inc", solicitudJson("asset.shader.validate",
                                                            {{"project", P}, {"path", "Efectos/sin_include.frag"}}),
                                rc);
        CHECK(rc == 0 && !inc["result"].value("valid", true),
              "asset.shader.validate avisa un #include que no existe");

        auto todos = env.ejecutar("sh-val-all", solicitudJson("asset.shader.validate",
                                                              {{"project", P}, {"all", true}}),
                                  rc);
        CHECK(rc == 0 && todos["result"].value("checked", 0) >= 3 &&
                  todos["result"].value("invalid", 0) == 2,
              "asset.shader.validate all revisa todos los shaders de src/: " + todos.dump());

        env.ejecutar("sh-val-ambos", solicitudJson("asset.shader.validate", {{"project", P}}), rc);
        CHECK(rc == 2, "asset.shader.validate sin path ni all es invalid_request");
    }

    // Terrenos procedurales (.ftern): generate, info y resize.
    const auto terGen = env.ejecutar(
        "ter-gen",
        solicitudJson("asset.terrain.generate",
                      {{"project", P}, {"path", "Terrenos/isla.ftern"}, {"preset", "islas"}, {"resolution", 33}, {"seed", 9}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(terGen) && terGen["result"].value("resolution", 0) == 33,
          "asset.terrain.generate crea terreno .ftern en src/");

    const auto terInfo = env.ejecutar(
        "ter-info",
        solicitudJson("asset.terrain.info", {{"project", P}, {"path", "Terrenos/isla.ftern"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(terInfo) && terInfo["result"]["terrain"].value("resolution", 0) == 33,
          "asset.terrain.info inspecciona .ftern");

    const auto terRes = env.ejecutar(
        "ter-resize",
        solicitudJson("asset.terrain.resize",
                      {{"project", P}, {"input", "Terrenos/isla.ftern"}, {"path", "Terrenos/isla_65.ftern"}, {"resolution", 65}}),
        rc);
    CHECK(rc == 0 && esRespuestaOk(terRes) && terRes["result"].value("resolution", 0) == 65,
          "asset.terrain.resize redimensiona .ftern de 33 a 65");
}

}  // namespace pruebas_cli
