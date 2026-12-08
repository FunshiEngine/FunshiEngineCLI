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
// Inspección y edición de Tilemap: capas y celdas.
#include "Comandos/Escena/ComandosEscena.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ProjectPaths.h>
#include <Objetos/Componentes/Juego2D/Tilemap.h>
#include <Objetos/GameObject.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace {

constexpr int kMaxLadoTilemap = 4096;

ResultadoComando fallo(const std::string& codigo, const std::string& mensaje,
                       int salida) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, salida);
}

// Indice de capa por numero (0-based) o por nombre (primera coincidencia).
int indiceDeCapa(Tilemap* tilemap, const nlohmann::json& valor, std::string& error) {
    if (!tilemap) {
        error = "El objeto no tiene Tilemap";
        return -1;
    }
    if (valor.is_number_integer() || valor.is_number_unsigned()) {
        const int indice = valor.get<int>();
        if (indice < 0 || indice >= tilemap->cantidadCapas()) {
            error = "Indice de capa fuera de rango (0.." +
                    std::to_string(tilemap->cantidadCapas() - 1) + ")";
            return -1;
        }
        return indice;
    }
    if (valor.is_string()) {
        const std::string nombre = valor.get<std::string>();
        for (int i = 0; i < tilemap->cantidadCapas(); ++i) {
            if (const CapaTilemap* capa = tilemap->capa(i)) {
                if (capa->nombre == nombre) return i;
            }
        }
        error = "No hay una capa llamada '" + nombre + "'";
        return -1;
    }
    error = "layer tiene que ser el indice (entero) o el nombre (texto) de la capa";
    return -1;
}

nlohmann::json capaAJson(const CapaTilemap& capa, int indice) {
    std::size_t pintadas = 0;
    for (std::uint32_t id : capa.tiles)
        if (id != 0) ++pintadas;
    return {{"index", indice},
            {"name", capa.nombre},
            {"width", capa.ancho},
            {"height", capa.alto},
            {"visible", capa.visible},
            {"collision", capa.colision},
            {"painted", static_cast<std::uint64_t>(pintadas)}};
}

nlohmann::json capasAJson(Tilemap* tilemap) {
    nlohmann::json capas = nlohmann::json::array();
    for (int i = 0; i < tilemap->cantidadCapas(); ++i) {
        if (const CapaTilemap* capa = tilemap->capa(i))
            capas.push_back(capaAJson(*capa, i));
    }
    return capas;
}

// Carga el objeto y su Tilemap; deja listo el contexto para guardar.
struct EscenaTilemap {
    std::unique_ptr<ContextoEscena> contexto;
    GameObject* objeto = nullptr;
    Tilemap* tilemap = nullptr;
};

bool abrir(const std::string& proyecto, int id, EscenaTilemap& salida,
           ResultadoComando& falloResultado) {
    salida.contexto = std::make_unique<ContextoEscena>(proyecto);
    salida.objeto = findObjectById(&salida.contexto->registro(), id);
    if (!salida.objeto) {
        falloResultado = ResultadoComando::fallo("object_not_found", "Objeto no encontrado",
                                                 codigosSalida::kRecursoNoEncontrado);
        return false;
    }
    salida.tilemap = salida.objeto->getComponent<Tilemap>();
    if (!salida.tilemap) {
        falloResultado = ResultadoComando::fallo("component_not_found",
                                                 "El objeto no tiene Tilemap",
                                                 codigosSalida::kRecursoNoEncontrado);
        return false;
    }
    return true;
}

bool validadId(const nlohmann::json& argumentos, int& id, ResultadoComando& falloResultado) {
    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error)) {
        falloResultado = fallo("invalid_request", error, codigosSalida::kErrorUso);
        return false;
    }
    id = static_cast<int>(argumentos["id"].get<unsigned>());
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// scene.tilemap.info
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapInfo(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    int id = 0;
    if (!validadId(argumentos, id, resultado)) return resultado;

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    Tilemap* tilemap = escena.tilemap;
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"name", escena.objeto->inputName},
        {"tileset", tilemap->getRutaTileset()},
        {"tilesetValid", tilemap->tilesetValido()},
        {"tilesetError", tilemap->getUltimoErrorTileset()},
        {"tilesetImage", tilemap->rutaImagenTileset()},
        {"tileWidth", tilemap->getTileset().tileWidth},
        {"tileHeight", tilemap->getTileset().tileHeight},
        {"layerCount", tilemap->cantidadCapas()},
        {"layers", capasAJson(tilemap)},
        {"revision", tilemap->revision()},
    });
}

// ---------------------------------------------------------------------------
// scene.tilemap.layer.add
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapCapaAgregar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"width", true, nlohmann::json::value_t::number_unsigned},
        {"height", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
        {"collision", false, nlohmann::json::value_t::boolean},
        {"visible", false, nlohmann::json::value_t::boolean},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error))
        return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    const int ancho = static_cast<int>(argumentos["width"].get<unsigned>());
    const int alto = static_cast<int>(argumentos["height"].get<unsigned>());
    if (ancho <= 0 || alto <= 0 || ancho > kMaxLadoTilemap || alto > kMaxLadoTilemap)
        return fallo("invalid_request",
                     "width/height tienen que estar entre 1 y " +
                         std::to_string(kMaxLadoTilemap),
                     codigosSalida::kErrorUso);

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    const std::string nombre =
        argumentos.value("name", "Capa " + std::to_string(escena.tilemap->cantidadCapas() + 1));
    const bool colision = argumentos.value("collision", false);
    const int indice = escena.tilemap->agregarCapa(nombre, ancho, alto, colision);
    if (indice < 0)
        return fallo("invalid_request", "No se pudo agregar la capa (dimensiones invalidas)",
                     codigosSalida::kErrorUso);
    if (argumentos.contains("visible"))
        escena.tilemap->setCapaVisible(indice, argumentos["visible"].get<bool>());
    escena.objeto->setDirty(true);

    guardarEscena(*escena.contexto, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"layer", nombre},
        {"index", indice},
        {"width", ancho},
        {"height", alto},
        {"collision", colision},
        {"added", true},
        {"layerCount", escena.tilemap->cantidadCapas()},
    });
}

// ---------------------------------------------------------------------------
// scene.tilemap.layer.remove
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapCapaQuitar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error))
        return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    nlohmann::json capaValor = argumentos.contains("layer")
                                   ? argumentos["layer"]
                                   : (argumentos.contains("name") ? argumentos["name"]
                                                                  : nlohmann::json());
    if (capaValor.is_null())
        return fallo("invalid_request", "Falta layer (indice o nombre) o name",
                     codigosSalida::kErrorUso);

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    const int indice = indiceDeCapa(escena.tilemap, capaValor, error);
    if (indice < 0) return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const std::string nombre = escena.tilemap->capa(indice)->nombre;
    if (!escena.tilemap->eliminarCapa(indice))
        return fallo("invalid_request", "No se pudo quitar la capa", codigosSalida::kErrorUso);
    escena.objeto->setDirty(true);

    guardarEscena(*escena.contexto, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"layer", nombre},
        {"index", indice},
        {"removed", true},
        {"layerCount", escena.tilemap->cantidadCapas()},
        {"layers", capasAJson(escena.tilemap)},
    });
}

// ---------------------------------------------------------------------------
// scene.tilemap.layer.set
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapCapaEditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
        {"newName", false, nlohmann::json::value_t::string},
        {"visible", false, nlohmann::json::value_t::boolean},
        {"collision", false, nlohmann::json::value_t::boolean},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error))
        return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    nlohmann::json capaValor = argumentos.contains("layer")
                                   ? argumentos["layer"]
                                   : (argumentos.contains("name") ? argumentos["name"]
                                                                  : nlohmann::json());
    if (capaValor.is_null())
        return fallo("invalid_request", "Falta layer (indice o nombre) o name",
                     codigosSalida::kErrorUso);
    if (!argumentos.contains("newName") && !argumentos.contains("visible") &&
        !argumentos.contains("collision"))
        return fallo("invalid_request",
                     "Nada que cambiar: usa newName, visible o collision",
                     codigosSalida::kErrorUso);

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    const int indice = indiceDeCapa(escena.tilemap, capaValor, error);
    if (indice < 0) return fallo("invalid_request", error, codigosSalida::kErrorUso);

    if (argumentos.contains("newName"))
        escena.tilemap->setCapaNombre(indice, argumentos["newName"].get<std::string>());
    if (argumentos.contains("visible"))
        escena.tilemap->setCapaVisible(indice, argumentos["visible"].get<bool>());
    if (argumentos.contains("collision"))
        escena.tilemap->setCapaColision(indice, argumentos["collision"].get<bool>());
    escena.objeto->setDirty(true);

    guardarEscena(*escena.contexto, proyecto);
    const CapaTilemap* capa = escena.tilemap->capa(indice);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"index", indice},
        {"layer", capaAJson(*capa, indice)},
        {"changed", true},
    });
}

// ---------------------------------------------------------------------------
// scene.tilemap.paint
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapPintar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
        {"x", false, nlohmann::json::value_t::number_integer},
        {"y", false, nlohmann::json::value_t::number_integer},
        {"tile", false, nlohmann::json::value_t::number_unsigned},
        {"tiles", false, nlohmann::json::value_t::array},
        {"layout", false, nlohmann::json::value_t::array},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error))
        return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    nlohmann::json capaValor = argumentos.contains("layer")
                                   ? argumentos["layer"]
                                   : (argumentos.contains("name") ? argumentos["name"]
                                                                  : nlohmann::json());
    if (capaValor.is_null())
        return fallo("invalid_request", "Falta layer (indice o nombre) o name",
                     codigosSalida::kErrorUso);

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    const int indice = indiceDeCapa(escena.tilemap, capaValor, error);
    if (indice < 0) return fallo("invalid_request", error, codigosSalida::kErrorUso);
    const CapaTilemap* capa = escena.tilemap->capa(indice);
    if (!capa) return fallo("invalid_request", "Capa invalida", codigosSalida::kErrorUso);

    const int origenX = argumentos.value("x", 0);
    const int origenY = argumentos.value("y", 0);
    int pintadas = 0;
    int borradas = 0;

    const auto pintarCelda = [&](int x, int y, std::uint32_t tile) {
        if (x < 0 || y < 0 || x >= capa->ancho || y >= capa->alto) return false;
        escena.tilemap->pintar(indice, x, y, tile);
        if (tile == 0) ++borradas; else ++pintadas;
        return true;
    };

    if (argumentos.contains("layout")) {
        const auto& layout = argumentos["layout"];
        if (!layout.is_array())
            return fallo("invalid_request", "layout tiene que ser un array de filas",
                         codigosSalida::kErrorUso);
        for (std::size_t fila = 0; fila < layout.size(); ++fila) {
            if (!layout[fila].is_array())
                return fallo("invalid_request", "Cada fila de layout tiene que ser un array",
                             codigosSalida::kErrorUso);
            for (std::size_t columna = 0; columna < layout[fila].size(); ++columna) {
                const auto& valor = layout[fila][columna];
                if (!valor.is_number_unsigned() && !valor.is_number_integer())
                    return fallo("invalid_request", "layout solo admite ids de tile enteros",
                                 codigosSalida::kErrorUso);
                pintarCelda(origenX + static_cast<int>(columna),
                            origenY + static_cast<int>(fila),
                            static_cast<std::uint32_t>(valor.get<long long>()));
            }
        }
    } else if (argumentos.contains("tiles")) {
        const auto& tiles = argumentos["tiles"];
        if (!tiles.is_array())
            return fallo("invalid_request", "tiles tiene que ser un array",
                         codigosSalida::kErrorUso);
        for (const auto& entrada : tiles) {
            int x = origenX;
            int y = origenY;
            std::uint32_t tile = 0;
            if (entrada.is_object()) {
                if (!entrada.contains("x") || !entrada.contains("y") ||
                    !entrada.contains("tile"))
                    return fallo("invalid_request",
                                 "Cada tile necesita {x, y, tile}",
                                 codigosSalida::kErrorUso);
                x = entrada["x"].get<int>();
                y = entrada["y"].get<int>();
                tile = static_cast<std::uint32_t>(entrada["tile"].get<long long>());
            } else if (entrada.is_array() && entrada.size() >= 3) {
                x = entrada[0].get<int>();
                y = entrada[1].get<int>();
                tile = static_cast<std::uint32_t>(entrada[2].get<long long>());
            } else {
                return fallo("invalid_request",
                             "Cada tile tiene que ser {x,y,tile} o [x,y,tile]",
                             codigosSalida::kErrorUso);
            }
            pintarCelda(x, y, tile);
        }
    } else {
        if (!argumentos.contains("tile"))
            return fallo("invalid_request", "Falta tile (o tiles/layout)",
                         codigosSalida::kErrorUso);
        const std::uint32_t tile =
            static_cast<std::uint32_t>(argumentos["tile"].get<unsigned>());
        if (!pintarCelda(origenX, origenY, tile))
            return fallo("invalid_request", "La celda queda fuera de la capa",
                         codigosSalida::kErrorUso);
    }

    escena.objeto->setDirty(true);
    guardarEscena(*escena.contexto, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"index", indice},
        {"layer", capa->nombre},
        {"painted", pintadas},
        {"cleared", borradas},
        {"revision", escena.tilemap->revision()},
    });
}

// ---------------------------------------------------------------------------
// scene.tilemap.tile.get
// ---------------------------------------------------------------------------
ResultadoComando escenaTilemapLeerTile(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::vector<RequisitoArg> requisitos = {
        {"id", true, nlohmann::json::value_t::number_unsigned},
        {"name", false, nlohmann::json::value_t::string},
        {"x", true, nlohmann::json::value_t::number_integer},
        {"y", true, nlohmann::json::value_t::number_integer},
    };
    std::string error;
    if (!validarArgumentos(argumentos, requisitos, error))
        return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int id = static_cast<int>(argumentos["id"].get<unsigned>());
    nlohmann::json capaValor = argumentos.contains("layer")
                                   ? argumentos["layer"]
                                   : (argumentos.contains("name") ? argumentos["name"]
                                                                  : nlohmann::json());
    if (capaValor.is_null())
        return fallo("invalid_request", "Falta layer (indice o nombre) o name",
                     codigosSalida::kErrorUso);

    EscenaTilemap escena;
    if (!abrir(proyecto, id, escena, resultado)) return resultado;

    const int indice = indiceDeCapa(escena.tilemap, capaValor, error);
    if (indice < 0) return fallo("invalid_request", error, codigosSalida::kErrorUso);

    const int x = argumentos["x"].get<int>();
    const int y = argumentos["y"].get<int>();
    const CapaTilemap* capa = escena.tilemap->capa(indice);
    if (!capa || x < 0 || y < 0 || x >= capa->ancho || y >= capa->alto)
        return fallo("invalid_request", "La celda queda fuera de la capa",
                     codigosSalida::kErrorUso);

    return ResultadoComando::exito({
        {"project", proyecto},
        {"id", id},
        {"index", indice},
        {"layer", capa->nombre},
        {"x", x},
        {"y", y},
        {"tile", escena.tilemap->tileEn(indice, x, y)},
    });
}

}  // namespace funshi
