/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#pragma once

// Juegos completos: lo que el agente necesita saber para armar un juego 2D
// entero (vista de la cámara, sprites, scripts de juego) y una receta
// completa de Pong con scripts que compilan contra el motor.

#include <string>

namespace funshi::agente::conocimiento {

// Juego 2D en general: lo que ve la cámara, sprites de color o con imagen,
// movimiento y choques desde scripts, puntaje.
std::string documentoJuego2D();

// Pong: objetos, scripts Paleta.cpp y Pelota.cpp, teclas y prueba.
std::string documentoPong();

// Código de los scripts de referencia del Pong.
const char* scriptPaletaPong();
const char* scriptPelotaPong();

}  // namespace funshi::agente::conocimiento
