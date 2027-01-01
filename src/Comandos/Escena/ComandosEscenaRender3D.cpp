/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/Escena/ComandosEscenaRender3D.h"

#include <Assets/Mallas/Mesh.h>
#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Colliders/CapsuleCollider.h>
#include <Objetos/Componentes/Colliders/Collider.h>
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/Colliders/EsfereCollider.h>
#include <Objetos/Componentes/Colliders/MallaCollider.h>
#include <Objetos/Componentes/Efectos/AnimadorEsqueletico.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Particulas/SistemaParticulas.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Light.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Scenes/Juego/RecolectorCanvas.h>
#include <Objetos/Componentes/Render/Color.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Materiales.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Render/Skybox.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Scenes/Registro/SceneRegistry.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stb_image/stb_image.h>

#include <funshi_assets/ImagenesAsset.h>

// Assimp para los modelos que no son OBJ (GLB, GLTF, FBX...). La CLI lo enlaza
// siempre; el chequeo evita romper la compilacion si falta el encabezado.
#if __has_include(<assimp/Importer.hpp>)
#define FUNSHI_CLI_RENDER_ASSIMP 1
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

struct TexturaCpu3D {
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> rgba;
};

const TexturaCpu3D* cargarTex(const std::string& ruta,
                              std::unordered_map<std::string, TexturaCpu3D>& cache) {
    if (ruta.empty()) return nullptr;
    auto it = cache.find(ruta);
    if (it != cache.end()) return it->second.rgba.empty() ? nullptr : &it->second;

    TexturaCpu3D t;
    std::ifstream in(ruta, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
    if (!bytes.empty()) {
        int w = 0, h = 0, ch = 0;
        unsigned char* data = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &ch, 4);
        if (data) {
            t.w = w;
            t.h = h;
            t.rgba.assign(data, data + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
            stbi_image_free(data);
        }
    }
    auto [pos, _] = cache.emplace(ruta, std::move(t));
    return pos->second.rgba.empty() ? nullptr : &pos->second;
}

glm::vec3 muestrearRepeat(const TexturaCpu3D& tex, float u, float v) {
    float fu = u - std::floor(u);
    float fv = v - std::floor(v);
    if (fu < 0.0f) fu += 1.0f;
    if (fv < 0.0f) fv += 1.0f;
    const int x = std::clamp(static_cast<int>(fu * static_cast<float>(tex.w)), 0, tex.w - 1);
    const int y = std::clamp(static_cast<int>(fv * static_cast<float>(tex.h)), 0, tex.h - 1);
    const std::uint8_t* p = &tex.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(tex.w) +
                                       static_cast<std::size_t>(x)) * 4];
    return {p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
}

struct TriObj {
    glm::vec3 p[3];
    glm::vec3 n[3];
    glm::vec2 uv[3];
    std::string material;
};

struct MallaObjCpu {
    std::vector<TriObj> tris;
};

// Lee un indice de cara OBJ sin excepciones: false si el texto no es un entero
// completo (archivo corrupto o binario leido como texto).
bool leerIndiceObj(const std::string& texto, int& salida) {
    if (texto.empty()) return false;
    errno = 0;
    char* fin = nullptr;
    const long valor = std::strtol(texto.c_str(), &fin, 10);
    if (fin == texto.c_str() || *fin != '\0' || errno == ERANGE ||
        valor < std::numeric_limits<int>::min() || valor > std::numeric_limits<int>::max())
        return false;
    salida = static_cast<int>(valor);
    return true;
}

int resolverIndiceObj(int idx, int tam) {
    if (idx > 0) return idx - 1;
    if (idx < 0) return tam + idx;
    return -1;
}

const MallaObjCpu* cargarObj(const std::string& ruta,
                             std::unordered_map<std::string, MallaObjCpu>& cache) {
    if (ruta.empty()) return nullptr;
    auto it = cache.find(ruta);
    if (it != cache.end()) return it->second.tris.empty() ? nullptr : &it->second;

    MallaObjCpu m;
    std::ifstream in(ruta);
    if (in.is_open()) {
        std::vector<glm::vec3> pos;
        std::vector<glm::vec2> uvs;
        std::vector<glm::vec3> norms;
        std::string matActual;
        std::string linea;
        while (std::getline(in, linea)) {
            if (linea.size() < 2 || linea[0] == '#') continue;
            std::istringstream iss(linea);
            std::string tag;
            iss >> tag;
            if (tag == "usemtl") {
                iss >> matActual;
            } else if (tag == "v") {
                glm::vec3 v(0.0f);
                iss >> v.x >> v.y >> v.z;
                pos.push_back(v);
            } else if (tag == "vt") {
                glm::vec2 vt(0.0f);
                iss >> vt.x >> vt.y;
                uvs.push_back(vt);
            } else if (tag == "vn") {
                glm::vec3 vn(0.0f, 1.0f, 0.0f);
                iss >> vn.x >> vn.y >> vn.z;
                norms.push_back(vn);
            } else if (tag == "f") {
                struct Ref { int v = -1, vt = -1, vn = -1; };
                std::vector<Ref> cara;
                std::string tok;
                bool caraValida = true;
                while (iss >> tok) {
                    Ref r;
                    // v, v/vt, v//vn o v/vt/vn; un campo vacio queda en -1.
                    const std::size_t s1 = tok.find('/');
                    const std::size_t s2 = (s1 == std::string::npos) ? std::string::npos : tok.find('/', s1 + 1);
                    const std::string sv = tok.substr(0, s1);
                    const std::string svt = (s1 == std::string::npos)
                                                ? std::string()
                                                : tok.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
                    const std::string svn = (s2 == std::string::npos) ? std::string() : tok.substr(s2 + 1);
                    int iv = 0, ivt = 0, ivn = 0;
                    if (!leerIndiceObj(sv, iv) || (!svt.empty() && !leerIndiceObj(svt, ivt)) ||
                        (!svn.empty() && !leerIndiceObj(svn, ivn))) {
                        caraValida = false;
                        break;
                    }
                    r.v = resolverIndiceObj(iv, static_cast<int>(pos.size()));
                    if (!svt.empty()) r.vt = resolverIndiceObj(ivt, static_cast<int>(uvs.size()));
                    if (!svn.empty()) r.vn = resolverIndiceObj(ivn, static_cast<int>(norms.size()));
                    if (r.v >= 0 && r.v < static_cast<int>(pos.size())) cara.push_back(r);
                }
                if (!caraValida) continue;  // cara mal formada: se descarta
                for (std::size_t k = 1; k + 1 < cara.size(); ++k) {
                    const Ref refs[3] = {cara[0], cara[k], cara[k + 1]};
                    TriObj t;
                    for (int i = 0; i < 3; ++i) {
                        t.p[i] = pos[static_cast<std::size_t>(refs[i].v)];
                        t.uv[i] = (refs[i].vt >= 0 && refs[i].vt < static_cast<int>(uvs.size()))
                                      ? uvs[static_cast<std::size_t>(refs[i].vt)]
                                      : glm::vec2(0.0f);
                    }
                    const glm::vec3 faceN = glm::cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
                    const float fl = glm::length(faceN);
                    const glm::vec3 fallbackN = (fl > 1e-6f) ? (faceN / fl) : glm::vec3(0.0f, 1.0f, 0.0f);
                    for (int i = 0; i < 3; ++i) {
                        t.n[i] = (refs[i].vn >= 0 && refs[i].vn < static_cast<int>(norms.size()))
                                     ? norms[static_cast<std::size_t>(refs[i].vn)]
                                     : fallbackN;
                    }
                    t.material = matActual;
                    m.tris.push_back(t);
                }
            }
        }
    }
    auto [posIt, _] = cache.emplace(ruta, std::move(m));
    return posIt->second.tris.empty() ? nullptr : &posIt->second;
}

std::string extensionMinuscula(const std::string& ruta) {
    std::string ext = fs::path(ruta).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

#ifdef FUNSHI_CLI_RENDER_ASSIMP
// Carga con Assimp a la misma malla de triangulos que el OBJ: posiciones,
// normales, uv del canal 0 y nombre del material de cada malla. Las
// transformaciones de los nodos se aplican a los vertices (PreTransformVertices).
const MallaObjCpu* cargarConAssimp(const std::string& ruta,
                                   std::unordered_map<std::string, MallaObjCpu>& cache) {
    auto it = cache.find(ruta);
    if (it != cache.end()) return it->second.tris.empty() ? nullptr : &it->second;

    MallaObjCpu m;
    Assimp::Importer importador;
    const aiScene* escena = importador.ReadFile(
        ruta, aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_PreTransformVertices);
    if (escena && escena->mRootNode && !(escena->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        for (unsigned int mi = 0; mi < escena->mNumMeshes; ++mi) {
            const aiMesh* malla = escena->mMeshes[mi];
            if (!malla || !malla->HasPositions()) continue;
            std::string material;
            if (malla->mMaterialIndex < escena->mNumMaterials) {
                aiString nombre;
                if (escena->mMaterials[malla->mMaterialIndex]->Get(AI_MATKEY_NAME, nombre) == AI_SUCCESS)
                    material = nombre.C_Str();
            }
            for (unsigned int fi = 0; fi < malla->mNumFaces; ++fi) {
                const aiFace& cara = malla->mFaces[fi];
                if (cara.mNumIndices != 3) continue;
                TriObj t;
                bool valida = true;
                for (int i = 0; i < 3; ++i) {
                    const unsigned int idx = cara.mIndices[i];
                    if (idx >= malla->mNumVertices) {
                        valida = false;
                        break;
                    }
                    const aiVector3D& p = malla->mVertices[idx];
                    t.p[i] = {p.x, p.y, p.z};
                    if (malla->HasNormals()) {
                        const aiVector3D& n = malla->mNormals[idx];
                        t.n[i] = {n.x, n.y, n.z};
                    } else {
                        t.n[i] = {0.0f, 1.0f, 0.0f};
                    }
                    if (malla->HasTextureCoords(0)) {
                        const aiVector3D& uv = malla->mTextureCoords[0][idx];
                        t.uv[i] = {uv.x, uv.y};
                    } else {
                        t.uv[i] = glm::vec2(0.0f);
                    }
                }
                if (!valida) continue;
                t.material = material;
                m.tris.push_back(t);
            }
        }
    }
    auto [posIt, _] = cache.emplace(ruta, std::move(m));
    return posIt->second.tris.empty() ? nullptr : &posIt->second;
}
#endif

// Malla de un componente Model: OBJ con el lector propio, el resto con Assimp.
// Si no se puede dibujar, la ruta queda en `omitidos` (una sola vez).
const MallaObjCpu* cargarMalla(const std::string& ruta,
                               std::unordered_map<std::string, MallaObjCpu>& cache,
                               std::vector<std::string>& omitidos) {
    if (ruta.empty()) return nullptr;
    const MallaObjCpu* malla = nullptr;
    if (extensionMinuscula(ruta) == ".obj") {
        malla = cargarObj(ruta, cache);
    } else {
#ifdef FUNSHI_CLI_RENDER_ASSIMP
        malla = cargarConAssimp(ruta, cache);
#else
        cache.emplace(ruta, MallaObjCpu{});
#endif
    }
    if (!malla && std::find(omitidos.begin(), omitidos.end(), ruta) == omitidos.end())
        omitidos.push_back(ruta);
    return malla;
}

struct LuzCpu {
    int tipo = 0;  // 0 dir, 1 point
    glm::vec3 posODir{0.0f, -1.0f, 0.0f};
    glm::vec3 diffuse{1.0f};
    glm::vec3 ambient{0.2f};
    float kC = 1.0f, kL = 0.05f, kQ = 0.01f;
};

struct VertClip {
    glm::vec4 clip;
    glm::vec3 world;
    glm::vec3 norm;
    glm::vec2 uv;
};

VertClip lerparVert(const VertClip& a, const VertClip& b, float t) {
    return {
        a.clip + (b.clip - a.clip) * t,
        a.world + (b.world - a.world) * t,
        a.norm + (b.norm - a.norm) * t,
        a.uv + (b.uv - a.uv) * t,
    };
}

// Clip contra el plano cercano z + w >= 0 en clip-space OpenGL.
int clipNearPlane(const VertClip in[3], VertClip out[4]) {
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = in[i].clip.z + in[i].clip.w;
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        const bool inI = d[i] >= 0.0f;
        const bool inJ = d[j] >= 0.0f;
        if (inI) out[count++] = in[i];
        if (inI != inJ) {
            const float denom = d[i] - d[j];
            const float t = (std::fabs(denom) > 1e-6f) ? (d[i] / denom) : 0.0f;
            out[count++] = lerparVert(in[i], in[j], t);
        }
    }
    return count;
}

glm::vec3 muestrearCubemap(const TexturaCpu3D* caras[6], const glm::vec3& dir) {
    const float ax = std::fabs(dir.x), ay = std::fabs(dir.y), az = std::fabs(dir.z);
    int c = 0;
    float u = 0.0f, v = 0.0f, ma = 1.0f;
    if (ax >= ay && ax >= az) {
        ma = ax;
        if (dir.x > 0.0f) { c = 0; u = -dir.z; v = -dir.y; }
        else              { c = 1; u =  dir.z; v = -dir.y; }
    } else if (ay >= ax && ay >= az) {
        ma = ay;
        if (dir.y > 0.0f) { c = 2; u =  dir.x; v =  dir.z; }
        else              { c = 3; u =  dir.x; v = -dir.z; }
    } else {
        ma = az;
        if (dir.z > 0.0f) { c = 4; u =  dir.x; v = -dir.y; }
        else              { c = 5; u = -dir.x; v = -dir.y; }
    }
    if (!caras[c]) return {0.4f, 0.58f, 0.80f};
    const float tu = std::clamp(0.5f * (u / std::max(ma, 1e-5f) + 1.0f), 0.0f, 1.0f);
    const float tv = std::clamp(0.5f * (v / std::max(ma, 1e-5f) + 1.0f), 0.0f, 1.0f);
    return muestrearRepeat(*caras[c], tu, tv);
}

// Fuente bitmap minimalista 5x7 para caracteres ASCII basicos en el overlay HUD.
const std::array<std::uint8_t, 7>& glifo5x7(char c) {
    static const std::array<std::uint8_t, 7> kEspacio = {0, 0, 0, 0, 0, 0, 0};
    static const std::unordered_map<char, std::array<std::uint8_t, 7>> kMapa = {
        {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}}, {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
        {'2', {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}}, {'3', {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}},
        {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}}, {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
        {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}}, {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
        {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}}, {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
        {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}}, {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
        {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}}, {'D', {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
        {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}}, {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
        {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}}, {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
        {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}}, {'J', {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}},
        {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}}, {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
        {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}}, {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
        {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}}, {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
        {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}}, {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
        {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}}, {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
        {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}}, {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
        {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}}, {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
        {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}}, {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
        {':', {0x00,0x04,0x04,0x00,0x04,0x04,0x00}}, {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
        {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}}, {'|', {0x04,0x04,0x04,0x04,0x04,0x04,0x04}},
        {'$', {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}}, {'/', {0x01,0x01,0x02,0x04,0x08,0x10,0x10}},
        {'[', {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}}, {']', {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}},
        {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}}, {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
        {'_', {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}}, {'%', {0x19,0x19,0x02,0x04,0x08,0x13,0x13}},
    };
    const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const auto it = kMapa.find(up);
    return (it != kMapa.end()) ? it->second : kEspacio;
}

void mezclarPixel(std::vector<float>& fb, int W, int H, int x, int y,
                  float r, float g, float b, float a) {
    if (x < 0 || x >= W || y < 0 || y >= H || a <= 0.001f) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(W) +
                             static_cast<std::size_t>(x)) * 3;
    const float inv = 1.0f - a;
    fb[idx + 0] = fb[idx + 0] * inv + r * a;
    fb[idx + 1] = fb[idx + 1] * inv + g * a;
    fb[idx + 2] = fb[idx + 2] * inv + b * a;
}

void dibujarRectHud(std::vector<float>& fb, int W, int H, int x0, int y0, int rw, int rh,
                    const ColorUI& c) {
    const int ax = std::max(0, x0), bx = std::min(W, x0 + rw);
    const int ay = std::max(0, y0), by = std::min(H, y0 + rh);
    for (int y = ay; y < by; ++y) {
        for (int x = ax; x < bx; ++x) {
            mezclarPixel(fb, W, H, x, y, c.r, c.g, c.b, c.a);
        }
    }
}

void dibujarTextoHud(std::vector<float>& fb, int W, int H, int x0, int y0,
                     const std::string& texto, int escala, const ColorUI& c) {
    const int sc = std::max(1, escala);
    int cx = x0;
    for (char ch : texto) {
        const auto& g = glifo5x7(ch);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((g[static_cast<std::size_t>(row)] & (1u << (4 - col))) != 0) {
                    dibujarRectHud(fb, W, H, cx + col * sc, y0 + row * sc, sc, sc, c);
                }
            }
        }
        cx += 6 * sc;
    }
}

void dibujarHudEnFb(SceneRegistry& registro, std::vector<float>& fb, int W, int H,
                    std::unordered_map<std::string, TexturaCpu3D>& texCache,
                    int& widgetsDibujados) {
    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) return;
    // Escala proporcional respecto a resolucion de referencia 1280x720.
    const float sx = static_cast<float>(W) / 1280.0f;
    const float sy = static_cast<float>(H) / 720.0f;

    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj || !obj->estaActivoEnJerarquia()) continue;
        struct EntradaLienzo {
            const LienzoUI* lienzo = nullptr;
            bool enPixelesPantalla = false;
        };
        std::vector<EntradaLienzo> lienzos;
        if (auto* ig = obj->getComponent<InterfazGrafica>()) {
            if (ig->estaActiva()) {
                for (CapaInterfaz* capa : ig->capasActivasOrdenadas()) {
                    if (capa && capa->tipo == TipoCapaInterfaz::Nativa) {
                        lienzos.push_back({&capa->lienzoNativo, false});
                    }
                }
            }
        }
        if (auto* canvas = obj->getComponent<Canvas>()) {
            RecolectorCanvas::construir(*obj, static_cast<float>(W), static_cast<float>(H),
                                        canvas->lienzo());
            lienzos.push_back({&canvas->lienzo(), true});
        }
        for (const EntradaLienzo& ent : lienzos)
        for (const WidgetUI& w : ent.lienzo->widgets()) {
            if (!w.visible) continue;
            const float esx = ent.enPixelesPantalla ? 1.0f : sx;
            const float esy = ent.enPixelesPantalla ? 1.0f : sy;
            float ax = 0.0f, ay = 0.0f;
            switch (w.ancla) {
                case AnclaUI::ArribaIzquierda:  ax = 0.0f; ay = 0.0f; break;
                case AnclaUI::ArribaCentro:     ax = 0.5f; ay = 0.0f; break;
                case AnclaUI::ArribaDerecha:    ax = 1.0f; ay = 0.0f; break;
                case AnclaUI::MedioIzquierda:   ax = 0.0f; ay = 0.5f; break;
                case AnclaUI::Centro:           ax = 0.5f; ay = 0.5f; break;
                case AnclaUI::MedioDerecha:     ax = 1.0f; ay = 0.5f; break;
                case AnclaUI::AbajoIzquierda:   ax = 0.0f; ay = 1.0f; break;
                case AnclaUI::AbajoCentro:      ax = 0.5f; ay = 1.0f; break;
                case AnclaUI::AbajoDerecha:     ax = 1.0f; ay = 1.0f; break;
            }
            const float rw = w.tamano.x * esx;
            const float rh = w.tamano.y * esy;
            const float cx = ax * static_cast<float>(W) + w.desplazamiento.x * esx;
            const float cy = ay * static_cast<float>(H) + w.desplazamiento.y * esy;
            const int x0 = static_cast<int>(std::lround(cx - rw * ax));
            const int y0 = static_cast<int>(std::lround(cy - rh * ay));
            const int iw = std::max(1, static_cast<int>(std::lround(rw)));
            const int ih = std::max(1, static_cast<int>(std::lround(rh)));

            if (w.tipo == TipoWidgetUI::Panel || w.tipo == TipoWidgetUI::Boton) {
                dibujarRectHud(fb, W, H, x0, y0, iw, ih, w.color);
            } else if (w.tipo == TipoWidgetUI::Imagen) {
                const TexturaCpu3D* img = cargarTex(w.rutaTextura, texCache);
                if (img) {
                    const int ax0 = std::max(0, x0), bx0 = std::min(W, x0 + iw);
                    const int ay0 = std::max(0, y0), by0 = std::min(H, y0 + ih);
                    for (int py = ay0; py < by0; ++py) {
                        const float tv = static_cast<float>(py - y0) / static_cast<float>(std::max(1, ih));
                        const int ty = std::clamp(static_cast<int>(tv * static_cast<float>(img->h)), 0, img->h - 1);
                        for (int px = ax0; px < bx0; ++px) {
                            const float tu = static_cast<float>(px - x0) / static_cast<float>(std::max(1, iw));
                            const int tx = std::clamp(static_cast<int>(tu * static_cast<float>(img->w)), 0, img->w - 1);
                            const std::uint8_t* sp = &img->rgba[(static_cast<std::size_t>(ty) * static_cast<std::size_t>(img->w) +
                                                                 static_cast<std::size_t>(tx)) * 4];
                            mezclarPixel(fb, W, H, px, py,
                                         (sp[0] / 255.0f) * w.color.r,
                                         (sp[1] / 255.0f) * w.color.g,
                                         (sp[2] / 255.0f) * w.color.b,
                                         (sp[3] / 255.0f) * w.color.a);
                        }
                    }
                } else {
                    dibujarRectHud(fb, W, H, x0, y0, iw, ih, w.color);
                }
            }
            if (!w.texto.empty() &&
                (w.tipo == TipoWidgetUI::Etiqueta || w.tipo == TipoWidgetUI::Boton)) {
                const int sc = std::max(1, static_cast<int>(std::lround((w.tamanoTexto * esy) / 9.0f)));
                const int tw = static_cast<int>(w.texto.size()) * 6 * sc;
                const int th = 7 * sc;
                const int tx = (w.alineacionTexto == AlineacionTextoUI::Centro) ? (x0 + (iw - tw) / 2)
                               : (w.alineacionTexto == AlineacionTextoUI::Derecha ? (x0 + iw - tw - 4) : (x0 + 4));
                const int ty = y0 + std::max(0, (ih - th) / 2);
                dibujarTextoHud(fb, W, H, tx, ty, w.texto, sc, w.colorTexto);
            }
            ++widgetsDibujados;
        }
    }
}

}  // namespace

bool escenaTieneContenido3D(SceneRegistry& registro) {
    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) return false;
    int modelos = 0;
    int sprites = 0;
    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj || !obj->estaActivoEnJerarquia()) continue;
        if (obj->getComponent<Model>()) ++modelos;
        if (obj->getComponent<SpriteRenderer>()) ++sprites;
    }
    return modelos > 0 && modelos >= sprites;
}

bool renderizarEscena3DPng(SceneRegistry& registro, const OpcionesRender3D& op,
                           const fs::path& destino, ResumenRender3D& resumen, std::string& error) {
    resumen = ResumenRender3D{};
    const int W = std::clamp(op.width, 64, 1920);
    const int H = std::clamp(op.height, 64, 1080);
    const float aspect = static_cast<float>(W) / static_cast<float>(H);

    // 1. Resolver camara (libre, por id, MainCamera o primera CameraComponent)
    glm::mat4 viewMat(1.0f);
    glm::mat4 projMat(1.0f);
    glm::mat4 projVmMat(1.0f);
    glm::vec3 camPos(op.camPos[0], op.camPos[1], op.camPos[2]);
    glm::vec3 camFwd(0.0f, 0.0f, -1.0f);
    float fov = op.fov;

    if (op.usarCamaraLibre) {
        const glm::vec3 target(op.lookAt[0], op.lookAt[1], op.lookAt[2]);
        glm::vec3 up(op.up[0], op.up[1], op.up[2]);
        camFwd = target - camPos;
        if (glm::length(camFwd) < 1e-4f) camFwd = glm::vec3(0.0f, 0.0f, -1.0f);
        else camFwd = glm::normalize(camFwd);
        if (std::fabs(glm::dot(camFwd, glm::normalize(up))) > 0.98f) up = glm::vec3(0.0f, 0.0f, -1.0f);
        viewMat = glm::lookAt(camPos, target, up);
        projMat = glm::perspective(glm::radians(fov), aspect, op.nearPlane, op.farPlane);
        projVmMat = glm::perspective(glm::radians(60.0f), aspect, 0.005f, 30.0f);
    } else {
        CameraComponent* cam = nullptr;
        GameObject* camObj = nullptr;
        auto* objs = registro.getGameObjects();
        if (objs && !objs->isEmpty()) {
            for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
                GameObject* o = p->getElement();
                if (!o || !o->estaActivoEnJerarquia()) continue;
                CameraComponent* c = o->getComponent<CameraComponent>();
                if (!c) continue;
                if (op.cameraId >= 0) {
                    if (o->getId() == op.cameraId) { cam = c; camObj = o; break; }
                } else {
                    if (!cam) { cam = c; camObj = o; }
                    if (o->getTag() == "MainCamera") { cam = c; camObj = o; break; }
                }
            }
        }
        if (cam && camObj) {
            cam->setUp(camObj);
            cam->sincronizarConTransform();
            float vArr[16], pArr[16], pVmArr[16];
            cam->getViewMatrix(vArr);
            cam->getProjectionMatrix(pArr, aspect);
            cam->getViewmodelProjectionMatrix(pVmArr, aspect);
            viewMat = glm::make_mat4(vArr);
            projMat = glm::make_mat4(pArr);
            projVmMat = glm::make_mat4(pVmArr);
            const glm::mat4 invV = glm::inverse(viewMat);
            camPos = glm::vec3(invV[3]);
            camFwd = glm::normalize(-glm::vec3(invV[2]));
            fov = cam->getFov();
        } else {
            viewMat = glm::lookAt(camPos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            projMat = glm::perspective(glm::radians(fov), aspect, op.nearPlane, op.farPlane);
            projVmMat = glm::perspective(glm::radians(60.0f), aspect, 0.005f, 30.0f);
            camFwd = glm::normalize(-camPos);
        }
    }
    resumen.camPos[0] = camPos.x; resumen.camPos[1] = camPos.y; resumen.camPos[2] = camPos.z;
    resumen.camForward[0] = camFwd.x; resumen.camForward[1] = camFwd.y; resumen.camForward[2] = camFwd.z;
    resumen.fov = fov;

    // 2. Recolectar luces y Skybox
    std::vector<LuzCpu> luces;
    Skybox* skybox = nullptr;
    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* o = p->getElement();
            if (!o || !o->estaActivoEnJerarquia()) continue;
            if (!skybox) {
                Skybox* sb = o->getComponent<Skybox>();
                if (sb && sb->getVisible()) skybox = sb;
            }
            if (Light* l = o->getComponent<Light>()) {
                LuzCpu lc;
                Transform* gt = o->getGlobalTransform();
                float mArr[16];
                if (gt) buildMatrixFromTransform(gt, mArr);
                else {
                    glm::mat4 id(1.0f);
                    std::memcpy(mArr, glm::value_ptr(id), sizeof(mArr));
                }
                const glm::mat4 lm = glm::make_mat4(mArr);
                if (l->getType() == LightType::DIRECTIONAL) {
                    lc.tipo = 0;
                    glm::vec3 d = glm::mat3(lm) * glm::vec3(0.0f, -1.0f, 0.0f);
                    if (glm::length(d) < 1e-4f) d = glm::vec3(-0.4f, -0.8f, -0.4f);
                    lc.posODir = glm::normalize(d);
                } else {
                    lc.tipo = 1;
                    lc.posODir = glm::vec3(lm[3]);
                }
                const float* dCol = l->getDiffuse();
                const float* aCol = l->getAmbient();
                lc.diffuse = {dCol[0], dCol[1], dCol[2]};
                lc.ambient = {aCol[0], aCol[1], aCol[2]};
                lc.kC = l->getConstant();
                lc.kL = l->getLinear();
                lc.kQ = l->getQuadratic();
                luces.push_back(lc);
            }
        }
    }
    if (luces.empty()) {
        LuzCpu def;
        def.tipo = 0;
        def.posODir = glm::normalize(glm::vec3(-0.45f, -0.78f, -0.42f));
        def.diffuse = {0.95f, 0.92f, 0.86f};
        def.ambient = {0.28f, 0.28f, 0.28f};
        luces.push_back(def);
    }

    // 3. Preparar framebuffer RGB + Z-buffer + fondo Skybox / cielo degradado
    std::unordered_map<std::string, TexturaCpu3D> texCache;
    std::unordered_map<std::string, MallaObjCpu> objCache;

    const TexturaCpu3D* carasSky[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    bool tieneCubemap = false;
    bool fogEnabled = false;
    glm::vec3 fogColor(0.82f, 0.75f, 0.62f);
    float fogStart = 24.0f, fogEnd = 90.0f;

    if (skybox) {
        carasSky[0] = cargarTex(skybox->getCaraMasX(), texCache);
        carasSky[1] = cargarTex(skybox->getCaraMenosX(), texCache);
        carasSky[2] = cargarTex(skybox->getCaraMasY(), texCache);
        carasSky[3] = cargarTex(skybox->getCaraMenosY(), texCache);
        carasSky[4] = cargarTex(skybox->getCaraMasZ(), texCache);
        carasSky[5] = cargarTex(skybox->getCaraMenosZ(), texCache);
        tieneCubemap = carasSky[0] && carasSky[1] && carasSky[2] && carasSky[3] && carasSky[4] && carasSky[5];
        fogEnabled = skybox->getFogEnabled();
        const float* fc = skybox->getFogColor();
        fogColor = {fc[0], fc[1], fc[2]};
        fogStart = skybox->getFogStart();
        fogEnd = skybox->getFogEnd();
    }
    resumen.usoSkybox = tieneCubemap;
    resumen.usoNiebla = fogEnabled;

    std::vector<float> fb(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 3, 0.0f);
    std::vector<float> zbuf(static_cast<std::size_t>(W) * static_cast<std::size_t>(H),
                            std::numeric_limits<float>::infinity());

    const glm::mat4 invVP = glm::inverse(projMat * viewMat);
    for (int y = 0; y < H; ++y) {
        const float ndcY = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(H);
        for (int x = 0; x < W; ++x) {
            const float ndcX = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(W) - 1.0f;
            glm::vec4 farP = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
            glm::vec3 dir = glm::normalize(glm::vec3(farP) / std::max(std::fabs(farP.w), 1e-5f) - camPos);
            glm::vec3 col;
            if (tieneCubemap) {
                col = muestrearCubemap(carasSky, dir);
            } else {
                const float t = std::clamp(dir.y * 0.5f + 0.5f, 0.0f, 1.0f);
                const glm::vec3 hor(0.84f, 0.78f, 0.66f);
                const glm::vec3 top(op.fondo[0], op.fondo[1], op.fondo[2]);
                col = glm::mix(hor, top, std::pow(t, 0.7f));
            }
            const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(W) +
                                     static_cast<std::size_t>(x)) * 3;
            fb[idx + 0] = col.r;
            fb[idx + 1] = col.g;
            fb[idx + 2] = col.b;
        }
    }

    // 4. Rasterizar mallas activas por Capas de Dibujado (0 = Mundo, 1 = PrimerPlano, 2 = Overlay3D).
    // Las capas 1 y 2 limpian el Z-buffer y usan projVmMat (nearPrimerPlano + fovPrimerPlano).
    const glm::mat4 vpMundo = projMat * viewMat;
    const glm::mat4 vpVm = projVmMat * viewMat;
    std::vector<GameObject*> objetosMundo;
    std::vector<GameObject*> objetosPrimerPlano;
    std::vector<GameObject*> objetosOverlay3D;
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            Model* modelComp = obj->getComponent<Model>();
            if (!modelComp || modelComp->getPath().empty()) continue;
            const std::uint8_t capa = modelComp->capaDibujo();
            if (capa == 1u) objetosPrimerPlano.push_back(obj);
            else if (capa >= 2u) objetosOverlay3D.push_back(obj);
            else objetosMundo.push_back(obj);
        }
    }

    auto rasterizarLista = [&](const std::vector<GameObject*>& listaObjs, const glm::mat4& vpMat) {
        for (GameObject* obj : listaObjs) {
            Model* modelComp = obj->getComponent<Model>();
            if (!modelComp || modelComp->getPath().empty()) continue;

            // Skinning CPU para mallas esqueleticas cuando el objeto tiene AnimadorEsqueletico.
            MallaObjCpu mallaSkinnedTmp;
            const MallaObjCpu* malla = nullptr;
            if (op.evaluarAnimaciones) {
                AnimadorEsqueletico* anim = obj->getComponent<AnimadorEsqueletico>();
                const Mesh* meshMotor = modelComp->getMesh();
                if (anim && meshMotor && meshMotor->hasSkinning() && meshMotor->esqueleto &&
                    !meshMotor->indices.empty()) {
                    if (!anim->tienePoseValida()) {
                        anim->evaluar(*meshMotor->esqueleto, 0.0f);
                    }
                    const auto& huesos = anim->matricesHuesos();
                    if (!huesos.empty()) {
                        const std::size_t nVerts = meshMotor->vertices.size();
                        std::vector<glm::vec3> posSk(nVerts);
                        std::vector<glm::vec3> normSk(nVerts, glm::vec3(0.0f, 1.0f, 0.0f));
                        const bool tieneNorms = meshMotor->hasNormals();
                        const bool tieneUvs = meshMotor->hasUvs();
                        for (std::size_t vi = 0; vi < nVerts; ++vi) {
                            const vec3& vp = meshMotor->vertices[vi];
                            const glm::vec4 p0(vp.x, vp.y, vp.z, 1.0f);
                            const glm::vec3 n0 = tieneNorms
                                ? glm::vec3(meshMotor->normals[vi].x, meshMotor->normals[vi].y, meshMotor->normals[vi].z)
                                : glm::vec3(0.0f, 1.0f, 0.0f);
                            glm::vec4 pAcc(0.0f);
                            glm::vec3 nAcc(0.0f);
                            float pesoTotal = 0.0f;
                            for (int bi = 0; bi < kMaxInfluenciasVertice; ++bi) {
                                const float w = meshMotor->boneWeights[vi][static_cast<std::size_t>(bi)];
                                const int idH = meshMotor->boneIds[vi][static_cast<std::size_t>(bi)];
                                if (w > 1e-5f && idH >= 0 && static_cast<std::size_t>(idH) < huesos.size()) {
                                    pAcc += (huesos[static_cast<std::size_t>(idH)] * p0) * w;
                                    nAcc += (glm::mat3(huesos[static_cast<std::size_t>(idH)]) * n0) * w;
                                    pesoTotal += w;
                                }
                            }
                            if (pesoTotal > 1e-4f) {
                                posSk[vi] = glm::vec3(pAcc) / pesoTotal;
                                normSk[vi] = (glm::length(nAcc) > 1e-5f) ? glm::normalize(nAcc) : n0;
                            } else {
                                posSk[vi] = glm::vec3(p0);
                                normSk[vi] = n0;
                            }
                        }
                        const auto& idx = meshMotor->indices;
                        mallaSkinnedTmp.tris.reserve(idx.size() / 3);
                        auto emitirRango = [&](unsigned int inicio, unsigned int cantidad, const std::string& matNombre) {
                            const unsigned int fin = std::min(static_cast<unsigned int>(idx.size()), inicio + cantidad);
                            for (unsigned int k = inicio; k + 2 < fin; k += 3) {
                                const unsigned int i0 = idx[k], i1 = idx[k + 1], i2 = idx[k + 2];
                                if (i0 >= nVerts || i1 >= nVerts || i2 >= nVerts) continue;
                                TriObj t;
                                t.p[0] = posSk[i0]; t.p[1] = posSk[i1]; t.p[2] = posSk[i2];
                                t.n[0] = normSk[i0]; t.n[1] = normSk[i1]; t.n[2] = normSk[i2];
                                if (tieneUvs) {
                                    t.uv[0] = {meshMotor->uvs[i0].x, meshMotor->uvs[i0].y};
                                    t.uv[1] = {meshMotor->uvs[i1].x, meshMotor->uvs[i1].y};
                                    t.uv[2] = {meshMotor->uvs[i2].x, meshMotor->uvs[i2].y};
                                } else {
                                    t.uv[0] = t.uv[1] = t.uv[2] = glm::vec2(0.0f);
                                }
                                t.material = matNombre;
                                mallaSkinnedTmp.tris.push_back(std::move(t));
                            }
                        };
                        if (!meshMotor->subMallas.empty()) {
                            for (const SubMalla& sm : meshMotor->subMallas) {
                                emitirRango(sm.indiceInicio, sm.indiceCantidad, sm.nombreMaterial);
                            }
                        } else {
                            emitirRango(0u, static_cast<unsigned int>(idx.size()), std::string());
                        }
                        if (!mallaSkinnedTmp.tris.empty()) malla = &mallaSkinnedTmp;
                    }
                }
            }
            if (!malla) {
                malla = cargarMalla(modelComp->getPath(), objCache, resumen.modelosOmitidos);
            }
            if (!malla) continue;

            Transform* gt = obj->getGlobalTransform();
            if (!gt) continue;
            float mArr[16];
            buildMatrixFromTransform(gt, mArr);
            const glm::mat4 modelMat = glm::make_mat4(mArr);
            const glm::mat4 mvp = vpMat * modelMat;
            glm::mat3 normMat(1.0f);
            const float det = glm::determinant(glm::mat3(modelMat));
            if (std::fabs(det) > 1e-7f) {
                normMat = glm::transpose(glm::inverse(glm::mat3(modelMat)));
            }

            Materiales* matsReg = obj->getComponent<Materiales>();
            Material* matBaseObj = obj->getComponent<Material>();
            Color* colBaseObj = obj->getComponent<Color>();
            const float zBiasPrio = static_cast<float>(modelComp->prioridadRender()) * 1.5e-4f;

            ++resumen.objetosDibujados;

            for (const TriObj& tri : malla->tris) {
                glm::vec3 matAmb(0.25f), matDiff(0.85f), matEmis(0.0f);
                glm::vec2 uvScale(1.0f, 1.0f), uvOffset(0.0f, 0.0f);
                const TexturaCpu3D* diffTex = nullptr;

                const Material* matUso = (matsReg && !tri.material.empty()) ? matsReg->materialDe(tri.material) : nullptr;
                if (!matUso) matUso = matBaseObj;
                if (matUso) {
                    const float* a = matUso->getAmbient();
                    const float* d = matUso->getDiffuse();
                    const float* e = matUso->getEmission();
                    matAmb = {a[0], a[1], a[2]};
                    matDiff = {d[0], d[1], d[2]};
                    matEmis = {e[0], e[1], e[2]};
                    const float* uvs = matUso->getUvScale();
                    const float* uvo = matUso->getUvOffset();
                    uvScale = {uvs[0], uvs[1]};
                    uvOffset = {uvo[0], uvo[1]};
                    if (matUso->hasDiffuseMap()) diffTex = cargarTex(matUso->getDiffuseMapPath(), texCache);
                } else if (colBaseObj) {
                    const float* c = colBaseObj->getColor();
                    matDiff = {c[0], c[1], c[2]};
                }

                VertClip vc[3];
                for (int i = 0; i < 3; ++i) {
                    const glm::vec4 wp = modelMat * glm::vec4(tri.p[i], 1.0f);
                    vc[i].world = glm::vec3(wp);
                    vc[i].clip = mvp * glm::vec4(tri.p[i], 1.0f);
                    const glm::vec3 wn = normMat * tri.n[i];
                    vc[i].norm = (glm::length(wn) > 1e-5f) ? glm::normalize(wn) : glm::vec3(0.0f, 1.0f, 0.0f);
                    vc[i].uv = tri.uv[i] * uvScale + uvOffset;
                }

                VertClip clipped[4];
                const int nClip = clipNearPlane(vc, clipped);
                if (nClip < 3) continue;

                for (int k = 1; k + 1 < nClip; ++k) {
                    const VertClip v[3] = {clipped[0], clipped[k], clipped[k + 1]};
                    glm::vec3 scr[3];
                    float invW[3];
                    for (int i = 0; i < 3; ++i) {
                        invW[i] = 1.0f / std::max(v[i].clip.w, 1e-5f);
                        const float nx = v[i].clip.x * invW[i];
                        const float ny = v[i].clip.y * invW[i];
                        const float nz = v[i].clip.z * invW[i];
                        scr[i] = {
                            (nx * 0.5f + 0.5f) * static_cast<float>(W),
                            (0.5f - ny * 0.5f) * static_cast<float>(H),
                            nz * 0.5f + 0.5f,
                        };
                    }

                    const float area = (scr[1].x - scr[0].x) * (scr[2].y - scr[0].y) -
                                       (scr[1].y - scr[0].y) * (scr[2].x - scr[0].x);
                    if (std::fabs(area) < 0.25f) continue;
                    // Back-face culling (CW en pantalla corresponde a CCW en mundo con Y invertida).
                    if (area > 0.0f) continue;
                    const float invArea = 1.0f / area;

                    const int minX = std::max(0, static_cast<int>(std::floor(std::min({scr[0].x, scr[1].x, scr[2].x}))));
                    const int maxX = std::min(W - 1, static_cast<int>(std::ceil(std::max({scr[0].x, scr[1].x, scr[2].x}))));
                    const int minY = std::max(0, static_cast<int>(std::floor(std::min({scr[0].y, scr[1].y, scr[2].y}))));
                    const int maxY = std::min(H - 1, static_cast<int>(std::ceil(std::max({scr[0].y, scr[1].y, scr[2].y}))));
                    if (minX > maxX || minY > maxY) continue;

                    // Iluminacion por triangulo (constante + normal interpolada para velocidad y nitidez)
                    const glm::vec3 centroW = (v[0].world + v[1].world + v[2].world) * (1.0f / 3.0f);
                    glm::vec3 nTri = v[0].norm + v[1].norm + v[2].norm;
                    nTri = (glm::length(nTri) > 1e-5f) ? glm::normalize(nTri) : glm::vec3(0.0f, 1.0f, 0.0f);

                    glm::vec3 luzTotal = glm::vec3(0.22f) * matAmb;
                    for (const LuzCpu& l : luces) {
                        luzTotal += l.ambient * matAmb;
                        glm::vec3 L;
                        float atten = 1.0f;
                        if (l.tipo == 0) {
                            L = -l.posODir;
                        } else {
                            const glm::vec3 toL = l.posODir - centroW;
                            const float dist = glm::length(toL);
                            if (dist < 1e-4f) continue;
                            L = toL / dist;
                            atten = 1.0f / std::max(1e-4f, l.kC + l.kL * dist + l.kQ * dist * dist);
                        }
                        const float ndotl = std::max(0.0f, glm::dot(nTri, L));
                        luzTotal += (ndotl * atten) * l.diffuse;
                    }

                    const float distCam = glm::length(centroW - camPos);
                    const float fogF = fogEnabled
                                           ? std::clamp((distCam - fogStart) / std::max(0.01f, fogEnd - fogStart), 0.0f, 1.0f)
                                           : 0.0f;

                    ++resumen.triangulosDibujados;

                    for (int y = minY; y <= maxY; ++y) {
                        const float py = static_cast<float>(y) + 0.5f;
                        for (int x = minX; x <= maxX; ++x) {
                            const float px = static_cast<float>(x) + 0.5f;
                            const float w0 = ((scr[1].x - px) * (scr[2].y - py) - (scr[1].y - py) * (scr[2].x - px)) * invArea;
                            const float w1 = ((scr[2].x - px) * (scr[0].y - py) - (scr[2].y - py) * (scr[0].x - px)) * invArea;
                            const float w2 = 1.0f - w0 - w1;
                            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;

                            const float zRaw = w0 * scr[0].z + w1 * scr[1].z + w2 * scr[2].z;
                            if (zRaw < 0.0f || zRaw > 1.0f) continue;
                            const float z = std::clamp(zRaw - zBiasPrio, 0.0f, 1.0f);
                            const std::size_t pIdx = static_cast<std::size_t>(y) * static_cast<std::size_t>(W) +
                                                     static_cast<std::size_t>(x);
                            if (z >= zbuf[pIdx]) continue;
                            zbuf[pIdx] = z;

                            glm::vec3 baseDiff = matDiff;
                            if (diffTex) {
                                const float denom = w0 * invW[0] + w1 * invW[1] + w2 * invW[2];
                                const float invD = (denom > 1e-7f) ? (1.0f / denom) : 1.0f;
                                const float uu = (w0 * v[0].uv.x * invW[0] + w1 * v[1].uv.x * invW[1] + w2 * v[2].uv.x * invW[2]) * invD;
                                const float vv = (w0 * v[0].uv.y * invW[0] + w1 * v[1].uv.y * invW[1] + w2 * v[2].uv.y * invW[2]) * invD;
                                baseDiff *= muestrearRepeat(*diffTex, uu, vv);
                            }

                            glm::vec3 col = baseDiff * luzTotal + matEmis;
                            if (fogF > 0.0f) col = glm::mix(col, fogColor, fogF);

                            fb[pIdx * 3 + 0] = col.r;
                            fb[pIdx * 3 + 1] = col.g;
                            fb[pIdx * 3 + 2] = col.b;
                        }
                    }
                }
            }
        }
    };

    rasterizarLista(objetosMundo, vpMundo);

    // 4a. Particulas activas (billboards con Z-test de mundo, alpha blending sin escribir Z)
    if (op.particulas && !op.particulas->particulas().empty()) {
        const glm::mat4 invView = glm::inverse(viewMat);
        const glm::vec3 camRight = glm::normalize(glm::vec3(invView[0]));
        const glm::vec3 camUp = glm::normalize(glm::vec3(invView[1]));
        for (const Particula& pt : op.particulas->particulas()) {
            if (!pt.viva() || pt.tamano <= 1e-4f) continue;
            const glm::vec3 centro(pt.posicion[0], pt.posicion[1], pt.posicion[2]);
            const glm::vec4 clipC = vpMundo * glm::vec4(centro, 1.0f);
            if (clipC.w <= 1e-4f || (clipC.z + clipC.w) < 0.0f) continue;
            const float invW = 1.0f / clipC.w;
            const float zCenter = (clipC.z * invW) * 0.5f + 0.5f;
            if (zCenter < 0.0f || zCenter > 1.0f) continue;
            const float sxC = (clipC.x * invW * 0.5f + 0.5f) * static_cast<float>(W);
            const float syC = (0.5f - clipC.y * invW * 0.5f) * static_cast<float>(H);
            const glm::vec4 clipR = vpMundo * glm::vec4(centro + camRight * (pt.tamano * 0.5f), 1.0f);
            const glm::vec4 clipU = vpMundo * glm::vec4(centro + camUp * (pt.tamano * 0.5f), 1.0f);
            const float rx = std::fabs((clipR.x / std::max(clipR.w, 1e-4f) * 0.5f + 0.5f) * static_cast<float>(W) - sxC);
            const float ry = std::fabs((0.5f - clipU.y / std::max(clipU.w, 1e-4f) * 0.5f) * static_cast<float>(H) - syC);
            const float radPx = std::clamp(std::max(rx, ry), 1.0f, static_cast<float>(std::min(W, H)) * 0.25f);
            const int x0 = std::max(0, static_cast<int>(std::floor(sxC - radPx)));
            const int x1 = std::min(W - 1, static_cast<int>(std::ceil(sxC + radPx)));
            const int y0 = std::max(0, static_cast<int>(std::floor(syC - radPx)));
            const int y1 = std::min(H - 1, static_cast<int>(std::ceil(syC + radPx)));
            if (x0 > x1 || y0 > y1) continue;
            const std::string& texOverride = op.particulas->texturaOverride(pt.idTexturaOverride);
            const PerfilParticula* perfilPt = op.particulas->perfil(pt.indicePerfil);
            const std::string& texRuta = !texOverride.empty()
                                             ? texOverride
                                             : (perfilPt ? perfilPt->textura : std::string());
            const TexturaCpu3D* texPt = texRuta.empty() ? nullptr : cargarTex(texRuta, texCache);
            bool algunPixel = false;
            for (int py = y0; py <= y1; ++py) {
                const float dy = (static_cast<float>(py) + 0.5f - syC) / radPx;
                for (int px = x0; px <= x1; ++px) {
                    const float dx = (static_cast<float>(px) + 0.5f - sxC) / radPx;
                    const float r2 = dx * dx + dy * dy;
                    if (!texPt && r2 > 1.0f) continue;
                    const std::size_t pIdx = static_cast<std::size_t>(py) * static_cast<std::size_t>(W) +
                                             static_cast<std::size_t>(px);
                    if (zCenter >= zbuf[pIdx]) continue;
                    float cr = pt.color[0], cg = pt.color[1], cb = pt.color[2], ca = pt.color[3];
                    if (texPt) {
                        const float tu = std::clamp(dx * 0.5f + 0.5f, 0.0f, 1.0f);
                        const float tv = std::clamp(dy * 0.5f + 0.5f, 0.0f, 1.0f);
                        const int tx = std::clamp(static_cast<int>(tu * static_cast<float>(texPt->w)), 0, texPt->w - 1);
                        const int ty = std::clamp(static_cast<int>(tv * static_cast<float>(texPt->h)), 0, texPt->h - 1);
                        const std::uint8_t* sp = &texPt->rgba[(static_cast<std::size_t>(ty) * static_cast<std::size_t>(texPt->w) +
                                                               static_cast<std::size_t>(tx)) * 4];
                        cr *= (sp[0] / 255.0f);
                        cg *= (sp[1] / 255.0f);
                        cb *= (sp[2] / 255.0f);
                        ca *= (sp[3] / 255.0f);
                    } else {
                        ca *= std::max(0.0f, 1.0f - r2);
                    }
                    if (ca > 0.01f) {
                        mezclarPixel(fb, W, H, px, py, cr, cg, cb, std::clamp(ca, 0.0f, 1.0f));
                        algunPixel = true;
                    }
                }
            }
            if (algunPixel) ++resumen.particulasDibujadas;
        }
    }

    if (!objetosPrimerPlano.empty()) {
        std::fill(zbuf.begin(), zbuf.end(), std::numeric_limits<float>::infinity());
        rasterizarLista(objetosPrimerPlano, vpVm);
    }
    if (!objetosOverlay3D.empty()) {
        std::fill(zbuf.begin(), zbuf.end(), std::numeric_limits<float>::infinity());
        rasterizarLista(objetosOverlay3D, vpVm);
    }

    // 4b. Overlay opcional de colliders 3D en wireframe (showColliders=true)
    if (op.mostrarColliders && objs && !objs->isEmpty()) {
        auto dibujarLinea3D = [&](const glm::vec3& aW, const glm::vec3& bW, const glm::vec3& col) {
            glm::vec4 ca = vpMundo * glm::vec4(aW, 1.0f);
            glm::vec4 cb = vpMundo * glm::vec4(bW, 1.0f);
            const float da = ca.z + ca.w;
            const float db = cb.z + cb.w;
            if (da < 0.0f && db < 0.0f) return;
            if (da < 0.0f) {
                const float t = da / std::min(-1e-5f, da - db);
                ca = ca + (cb - ca) * t;
            } else if (db < 0.0f) {
                const float t = db / std::min(-1e-5f, db - da);
                cb = cb + (ca - cb) * t;
            }
            const float invWa = 1.0f / std::max(ca.w, 1e-5f);
            const float invWb = 1.0f / std::max(cb.w, 1e-5f);
            const float x0 = (ca.x * invWa * 0.5f + 0.5f) * static_cast<float>(W);
            const float y0 = (0.5f - ca.y * invWa * 0.5f) * static_cast<float>(H);
            const float x1 = (cb.x * invWb * 0.5f + 0.5f) * static_cast<float>(W);
            const float y1 = (0.5f - cb.y * invWb * 0.5f) * static_cast<float>(H);
            const int pasos = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)))));
            if (pasos > (W + H) * 4) return;
            for (int i = 0; i <= pasos; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(pasos);
                const int px = static_cast<int>(std::lround(x0 + (x1 - x0) * t));
                const int py = static_cast<int>(std::lround(y0 + (y1 - y0) * t));
                mezclarPixel(fb, W, H, px, py, col.r, col.g, col.b, 0.90f);
            }
        };

        auto dibujarCajaLocal = [&](const glm::mat4& m, const glm::vec3& cen,
                                    const glm::vec3& half, const glm::vec3& col) {
            glm::vec3 v[8];
            for (int i = 0; i < 8; ++i) {
                const glm::vec3 loc(cen.x + ((i & 1) ? half.x : -half.x),
                                    cen.y + ((i & 2) ? half.y : -half.y),
                                    cen.z + ((i & 4) ? half.z : -half.z));
                v[i] = glm::vec3(m * glm::vec4(loc, 1.0f));
            }
            static constexpr int kAristas[12][2] = {
                {0, 1}, {2, 3}, {4, 5}, {6, 7},
                {0, 2}, {1, 3}, {4, 6}, {5, 7},
                {0, 4}, {1, 5}, {2, 6}, {3, 7},
            };
            for (const auto& e : kAristas) dibujarLinea3D(v[e[0]], v[e[1]], col);
        };

        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            Collider* col = obj->getComponent<Collider>();
            if (!col) continue;

            Transform cg = col->getGlobalTransform();
            float cArr[16];
            buildMatrixFromTransform(&cg, cArr);
            const glm::mat4 cMat = glm::make_mat4(cArr);

            RigidBody* rb = obj->getComponent<RigidBody>();
            // Verde = estatico con RigidBody, Cian = dinamico, Naranja = sin RigidBody.
            const glm::vec3 wireCol = !rb
                ? glm::vec3(1.0f, 0.55f, 0.12f)
                : (rb->masa() > 0.0f ? glm::vec3(0.12f, 0.88f, 1.0f) : glm::vec3(0.15f, 1.0f, 0.25f));

            if (auto* cube = dynamic_cast<CubeCollider*>(col)) {
                const float* he = cube->getHalfExtents();
                dibujarCajaLocal(cMat, glm::vec3(0.0f), glm::vec3(he[0], he[1], he[2]), wireCol);
                ++resumen.collidersDibujados;
            } else if (auto* cap = dynamic_cast<CapsuleCollider*>(col)) {
                float media[3] = {cap->getRadio(), cap->getRadio(), cap->getRadio()};
                cap->mediaCaja(media);
                dibujarCajaLocal(cMat, glm::vec3(0.0f), glm::vec3(media[0], media[1], media[2]), wireCol);
                ++resumen.collidersDibujados;
            } else if (auto* sph = dynamic_cast<EsfereCollider*>(col)) {
                const float r = std::fabs(sph->getRadio());
                dibujarCajaLocal(cMat, glm::vec3(0.0f), glm::vec3(r, r, r), wireCol);
                ++resumen.collidersDibujados;
            } else if (auto* mallaCol = dynamic_cast<MallaCollider*>(col)) {
                vec3 bmin{0.0f, 0.0f, 0.0f}, bmax{0.0f, 0.0f, 0.0f};
                auto* mod = obj->getComponent<Model>();
                if (mod && mod->getBoundingBox(bmin, bmax)) {
                    const glm::vec3 cen((bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f, (bmin.z + bmax.z) * 0.5f);
                    const glm::vec3 half((bmax.x - bmin.x) * 0.5f, (bmax.y - bmin.y) * 0.5f, (bmax.z - bmin.z) * 0.5f);
                    dibujarCajaLocal(cMat, cen, half, mallaCol->esConcava() ? glm::vec3(0.75f, 1.0f, 0.20f) : wireCol);
                } else {
                    const float r = std::fabs(mallaCol->getRadio());
                    dibujarCajaLocal(cMat, glm::vec3(0.0f), glm::vec3(r, r, r), wireCol);
                }
                ++resumen.collidersDibujados;
            }
        }
    }

    // 5. Overlay opcional de UIComponent (HUD nativo)
    if (op.dibujarHud) {
        dibujarHudEnFb(registro, fb, W, H, texCache, resumen.widgetsHudDibujados);
    }

    // 6. Convertir a RGBA8 y guardar PNG
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 4);
    for (int i = 0; i < W * H; ++i) {
        rgba[static_cast<std::size_t>(i) * 4 + 0] = static_cast<std::uint8_t>(std::lround(std::clamp(fb[static_cast<std::size_t>(i) * 3 + 0], 0.0f, 1.0f) * 255.0f));
        rgba[static_cast<std::size_t>(i) * 4 + 1] = static_cast<std::uint8_t>(std::lround(std::clamp(fb[static_cast<std::size_t>(i) * 3 + 1], 0.0f, 1.0f) * 255.0f));
        rgba[static_cast<std::size_t>(i) * 4 + 2] = static_cast<std::uint8_t>(std::lround(std::clamp(fb[static_cast<std::size_t>(i) * 3 + 2], 0.0f, 1.0f) * 255.0f));
        rgba[static_cast<std::size_t>(i) * 4 + 3] = 255;
    }

    return recursos::guardarPngRgba(destino, W, H, rgba.data(), error);
}

}  // namespace funshi
