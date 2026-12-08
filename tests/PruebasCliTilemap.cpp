/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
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
// Tilemap: alta de capas, pintado por layout/tiles/celda, lectura de celdas
// y edición de nombre/visibilidad/colisión de capas.
#include "PruebasCli.h"

namespace pruebas_cli {

namespace {

nlohmann::json res(const nlohmann::json& j) {
    return j.is_object() ? j.value("result", nlohmann::json::object()) : nlohmann::json::object();
}

}  // namespace

void probarTilemaps(const EntornoAislado& env) {
    int rc = 0;
    const std::string P = "TilemapDemo";

    auto jProj = env.ejecutar("tm_proj",
                              solicitudJson("project.create", {{"name", P}, {"dimension", 2}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jProj), "tilemap: project.create 2D");

    // Atlas de 2 tiles (64x32, celdas de 32) y tileset Tiled mínimo.
    auto jImg = env.ejecutar("tm_img",
                             solicitudJson("asset.create",
                                           {{"project", P}, {"path", "Texturas/tiles.png"},
                                            {"shape", "square"}, {"width", 64}, {"height", 32},
                                            {"color", "azul"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jImg), "tilemap: atlas PNG creado");

    const nlohmann::json tileset = {
        {"image", "tiles.png"}, {"imagewidth", 64}, {"imageheight", 32},
        {"tilewidth", 32}, {"tileheight", 32}, {"columns", 2}, {"tilecount", 2},
        {"tiles", {{{"id", 1}, {"properties", {{{"name", "solid"}, {"value", true}}}}}}}};
    auto jSrc = env.ejecutar("tm_src",
                             solicitudJson("project.src.write",
                                           {{"project", P}, {"path", "Texturas/atlas.json"},
                                            {"content", tileset.dump()}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jSrc), "tilemap: tileset JSON escrito en src/");

    auto jObj = env.ejecutar("tm_obj",
                             solicitudJson("scene.object.create",
                                           {{"project", P}, {"name", "Mapa"}}),
                             rc);
    CHECK(rc == 0 && esRespuestaOk(jObj), "tilemap: scene.object.create");
    const int id = res(jObj).value("id", -1);
    CHECK(id >= 0, "tilemap: el objeto creado reporta su id");

    auto jComp = env.ejecutar("tm_comp",
                              solicitudJson("scene.object.addcomponent",
                                            {{"project", P}, {"id", id},
                                             {"componentType", "Tilemap"},
                                             {"tileset", "Texturas/atlas.json"},
                                             {"layer", {{"name", "Suelo"}, {"width", 4},
                                                        {"height", 3}, {"collision", true}}}}),
                              rc);
    CHECK(rc == 0 && esRespuestaOk(jComp), "tilemap: addcomponent Tilemap con tileset y capa");

    auto jInfo = env.ejecutar("tm_info",
                              solicitudJson("scene.tilemap.info", {{"project", P}, {"id", id}}),
                              rc);
    const nlohmann::json rInfo = res(jInfo);
    CHECK(rc == 0 && rInfo.value("tilesetValid", false) == true &&
              rInfo.value("tileWidth", 0) == 32 && rInfo.value("tileHeight", 0) == 32 &&
              rInfo.value("layerCount", 0) == 1,
          "tilemap.info: tileset válido y una capa de 32x32");
    CHECK(rInfo.contains("layers") && rInfo["layers"].size() == 1 &&
              rInfo["layers"][0].value("name", "") == "Suelo" &&
              rInfo["layers"][0].value("width", 0) == 4 &&
              rInfo["layers"][0].value("height", 0) == 3 &&
              rInfo["layers"][0].value("collision", false) == true,
          "tilemap.info: describe la capa Suelo 4x3 con colisión");

    // pintar por layout desde (0,0)
    auto jPaint = env.ejecutar("tm_paint",
                               solicitudJson("scene.tilemap.paint",
                                             {{"project", P}, {"id", id}, {"layer", "Suelo"},
                                              {"layout", {{1, 1, 1, 1}, {1, 0, 0, 1}, {1, 1, 1, 1}}}}),
                               rc);
    CHECK(rc == 0 && res(jPaint).value("painted", 0) == 10 &&
              res(jPaint).value("cleared", 0) == 2,
          "tilemap.paint: layout de 4x3 pinta 10 celdas y vacía 2");

    auto jTile = env.ejecutar("tm_tile",
                              solicitudJson("scene.tilemap.tile.get",
                                            {{"project", P}, {"id", id}, {"layer", 0}, {"x", 0}, {"y", 0}}),
                              rc);
    CHECK(rc == 0 && res(jTile).value("tile", 0) == 1,
          "tilemap.tile.get: la celda (0,0) tiene tile 1");
    auto jVacio = env.ejecutar("tm_tile_vacio",
                               solicitudJson("scene.tilemap.tile.get",
                                             {{"project", P}, {"id", id}, {"name", "Suelo"}, {"x", 1}, {"y", 1}}),
                               rc);
    CHECK(rc == 0 && res(jVacio).value("tile", 99) == 0,
          "tilemap.tile.get: la celda (1,1) está vacía (0)");

    // pintar celdas sueltas y borrar con tile 0
    auto jTiles = env.ejecutar("tm_tiles",
                               solicitudJson("scene.tilemap.paint",
                                             {{"project", P}, {"id", id}, {"layer", 0},
                                              {"tiles", {{{"x", 2}, {"y", 1}, {"tile", 1}},
                                                         {{"x", 0}, {"y", 0}, {"tile", 0}}}}}),
                               rc);
    CHECK(rc == 0 && res(jTiles).value("painted", 0) == 1 &&
              res(jTiles).value("cleared", 0) == 1,
          "tilemap.paint: tiles sueltos pintan y borran celdas");
    auto jTile2 = env.ejecutar("tm_tile2",
                               solicitudJson("scene.tilemap.tile.get",
                                             {{"project", P}, {"id", id}, {"layer", 0}, {"x", 0}, {"y", 0}}),
                               rc);
    CHECK(rc == 0 && res(jTile2).value("tile", 99) == 0,
          "tilemap.paint: tile 0 borra la celda");

    // una sola celda con x/y/tile
    auto jUno = env.ejecutar("tm_uno",
                             solicitudJson("scene.tilemap.paint",
                                           {{"project", P}, {"id", id}, {"layer", 0},
                                            {"x", 3}, {"y", 2}, {"tile", 1}}),
                             rc);
    CHECK(rc == 0 && res(jUno).value("painted", 0) == 1,
          "tilemap.paint: x/y/tile pinta una celda");

    // capa nueva, renombrar/ocultar, quitar
    auto jAdd = env.ejecutar("tm_add",
                             solicitudJson("scene.tilemap.layer.add",
                                           {{"project", P}, {"id", id}, {"name", "Detalle"},
                                            {"width", 2}, {"height", 2}}),
                             rc);
    CHECK(rc == 0 && res(jAdd).value("layerCount", 0) == 2,
          "tilemap.layer.add: agrega una segunda capa");
    auto jSet = env.ejecutar("tm_set",
                             solicitudJson("scene.tilemap.layer.set",
                                           {{"project", P}, {"id", id}, {"layer", "Detalle"},
                                            {"newName", "DetalleOculto"}, {"visible", false}}),
                             rc);
    CHECK(rc == 0 && res(jSet)["layer"].value("name", "") == "DetalleOculto" &&
              res(jSet)["layer"].value("visible", true) == false,
          "tilemap.layer.set: renombra y oculta la capa");
    auto jDel = env.ejecutar("tm_del",
                             solicitudJson("scene.tilemap.layer.remove",
                                           {{"project", P}, {"id", id}, {"name", "DetalleOculto"}}),
                             rc);
    CHECK(rc == 0 && res(jDel).value("layerCount", 0) == 1,
          "tilemap.layer.remove: quita la capa por nombre");

    // errores: capa inexistente y celda fuera de rango
    auto jErrCapa = env.ejecutar("tm_err_capa",
                                 solicitudJson("scene.tilemap.paint",
                                               {{"project", P}, {"id", id}, {"layer", "Nope"},
                                                {"tile", 1}}),
                                 rc);
    CHECK(rc == 2 && codigoError(jErrCapa) == "invalid_request",
          "tilemap: capa inexistente -> invalid_request");
    auto jErrCelda = env.ejecutar("tm_err_celda",
                                  solicitudJson("scene.tilemap.tile.get",
                                                {{"project", P}, {"id", id}, {"layer", 0},
                                                 {"x", 99}, {"y", 0}}),
                                  rc);
    CHECK(rc == 2 && codigoError(jErrCelda) == "invalid_request",
          "tilemap: celda fuera de rango -> invalid_request");
}

}  // namespace pruebas_cli
