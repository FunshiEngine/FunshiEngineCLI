/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Renderizador 3D CPU headless (Z-buffer, mallas .obj y, con Assimp, GLB/GLTF/FBX, materiales/texturas con UV tiling,
// luces, skybox, niebla atmosférica y overlay de UIComponent) + utilidades de detección 3D.
#ifndef FUNSHI_COMANDOS_ESCENA_RENDER_3D_H
#define FUNSHI_COMANDOS_ESCENA_RENDER_3D_H

#include <filesystem>
#include <string>
#include <vector>

class SceneRegistry;
class SistemaParticulas;

namespace funshi {

struct OpcionesRender3D {
    int width = 640;
    int height = 360;
    bool usarCamaraLibre = false;
    float camPos[3] = {0.0f, 5.0f, 12.0f};
    float lookAt[3] = {0.0f, 0.0f, 0.0f};
    float up[3] = {0.0f, 1.0f, 0.0f};
    float fov = 65.0f;
    float nearPlane = 0.08f;
    float farPlane = 200.0f;
    int cameraId = -1;
    bool dibujarHud = true;
    bool mostrarColliders = false;
    bool evaluarAnimaciones = true;
    const SistemaParticulas* particulas = nullptr;
    float fondo[3] = {0.35f, 0.52f, 0.74f};
};

struct ResumenRender3D {
    int objetosDibujados = 0;
    int triangulosDibujados = 0;
    int widgetsHudDibujados = 0;
    int collidersDibujados = 0;
    int particulasDibujadas = 0;
    float camPos[3] = {0.0f, 0.0f, 0.0f};
    float camForward[3] = {0.0f, 0.0f, -1.0f};
    float fov = 65.0f;
    bool usoSkybox = false;
    bool usoNiebla = false;
    // Modelos que no se pudieron dibujar (formato no soportado o archivo
    // ilegible); la imagen sale igual, sin esos objetos.
    std::vector<std::string> modelosOmitidos;
};

// true si la escena contiene mallas 3D (Model) y no es puramente 2D (SpriteRenderer).
bool escenaTieneContenido3D(SceneRegistry& registro);

// Rasteriza la escena 3D en un archivo PNG.
bool renderizarEscena3DPng(SceneRegistry& registro, const OpcionesRender3D& op,
                           const std::filesystem::path& destino,
                           ResumenRender3D& resumen, std::string& error);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_RENDER_3D_H
