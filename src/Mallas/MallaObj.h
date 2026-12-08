/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Malla Wavefront OBJ en memoria: lectura, escritura, métricas de geometría y
// optimización (soldadura, limpieza, normales, suavizado y cubos sueltos).
// No depende de OpenGL ni de Assimp: es lógica pura de archivo, para que
// asset.mesh.info / optimize / export y asset.thumbnail funcionen headless.
#ifndef FUNSHI_MALLAS_MALLA_OBJ_H
#define FUNSHI_MALLAS_MALLA_OBJ_H

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace funshi::mallas {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Vec2 {
    double u = 0.0;
    double v = 0.0;
};

// Referencia de una esquina de cara. Los índices son 0-based; -1 = ausente.
struct Esquina {
    int v = -1;
    int vt = -1;
    int vn = -1;
};

struct Cara {
    std::vector<Esquina> esquinas;
    std::string material;
};

struct MallaObj {
    std::vector<Vec3> posiciones;
    std::vector<Vec2> uvs;
    std::vector<Vec3> normales;
    std::vector<Cara> caras;
    // Nombres tal como aparecen en "mtllib" (se conservan al reescribir).
    std::vector<std::string> mtllibs;
    // Nombres de "o"/"g" en orden de aparición (informativo).
    std::vector<std::string> grupos;
};

// Lee un OBJ en texto. Devuelve false solo si no se puede abrir o si no tiene
// ninguna posición; las líneas mal formadas se ignoran.
bool leerObj(const std::filesystem::path& ruta, MallaObj& malla, std::string& error);

// Escribe el OBJ con v/vt/vn/f, mtllib y usemtl. Crea la carpeta destino.
bool escribirObj(const std::filesystem::path& ruta, const MallaObj& malla, std::string& error);

// Estadísticas de una malla. Las métricas topológicas (componentes, bordes
// abiertos, no-manifold, duplicados) se calculan sobre posiciones soldadas con
// la tolerancia indicada, que es lo que vería el motor al cargar la malla.
struct EstadisticasMalla {
    std::size_t posiciones = 0;
    std::size_t uvsDeclaradas = 0;
    std::size_t normalesDeclaradas = 0;
    std::size_t caras = 0;
    std::size_t triangulos = 0;
    std::size_t verticesUsados = 0;
    std::size_t verticesSoldados = 0;
    std::size_t verticesDuplicados = 0;
    std::size_t componentes = 0;
    std::size_t bordesAbiertos = 0;
    std::size_t aristasNoManifold = 0;
    std::size_t materiales = 0;
    bool tieneUVs = false;
    bool tieneNormales = false;
    bool cerrada = false;
    Vec3 bboxMin;
    Vec3 bboxMax;
    Vec3 tamano;
    Vec3 centro;
    double volumen = 0.0;  // con signo; positivo = normales hacia afuera
};

struct OpcionesAnalisis {
    double toleranciaSoldadura = 0.0003;
};

EstadisticasMalla analizarMalla(const MallaObj& malla,
                                const OpcionesAnalisis& opciones = {});

struct OpcionesOptimizar {
    bool soldar = true;
    double distanciaSoldadura = 0.0003;
    bool quitarVerticesSueltos = true;
    bool recalcularNormales = true;
    bool suavizar = true;
    double anguloSuavizado = 40.0;
    bool quitarCubosBasura = false;
    // Un componente se considera cubo basura si tiene exactamente 8 vértices,
    // 12 triángulos y sus tres dimensiones caen en este rango (metros).
    double cuboMinimo = 0.85;
    double cuboMaximo = 1.20;
};

struct ResumenOptimizar {
    EstadisticasMalla antes;
    EstadisticasMalla despues;
    std::size_t verticesSoldados = 0;
    std::size_t verticesSueltosQuitados = 0;
    std::size_t cubosQuitados = 0;
    std::size_t carasQuitadas = 0;
    std::size_t carasReorientadas = 0;
};

// Aplica la optimización en memoria. El llamador decide si escribe el archivo.
ResumenOptimizar optimizarMalla(MallaObj& malla, const OpcionesOptimizar& opciones = {});

// Serializa las estadísticas con los nombres que documenta la CLI.
nlohmann::json estadisticasAJson(const EstadisticasMalla& estadisticas);

}  // namespace funshi::mallas

#endif  // FUNSHI_MALLAS_MALLA_OBJ_H
