/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Medición de viewport efectivo y bounds/densidad de sprites en la escena.
#include "Comandos/Escena/ComandosEscenaInspeccion.h"

#include <Configuracion/ConfigPersistence.h>
#include <Configuracion/DimensionProyecto.h>
#include <Configuracion/EditorConfig.h>
#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Colliders/CapsuleCollider.h>
#include <Objetos/Componentes/Colliders/Collider.h>
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/Colliders/EsfereCollider.h>
#include <Objetos/Componentes/Colliders/MallaCollider.h>
#include <Objetos/Componentes/Efectos/AnimadorEsqueletico.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Assets/Mallas/Mesh.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Scenes/Indice/IndiceEscenas.h>
#include <Matematicas/StructVec3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stb_image/stb_image.h>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Comandos/Escena/ComandosEscenaRender3D.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <unordered_map>
#include <vector>

namespace funshi {

namespace {

constexpr double kPi = 3.14159265358979323846;

double r3(double v) { return std::round(v * 1000.0) / 1000.0; }

bool leerTamanoImagen(const std::string& ruta, int& w, int& h,
                      std::unordered_map<std::string, std::pair<int, int>>& cache) {
    if (ruta.empty()) return false;
    auto it = cache.find(ruta);
    if (it != cache.end()) {
        w = it->second.first;
        h = it->second.second;
        return w > 0 && h > 0;
    }
    std::ifstream in(ruta, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
    int comp = 0;
    w = 0;
    h = 0;
    if (!bytes.empty()) {
        stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp);
    }
    cache[ruta] = {w, h};
    return w > 0 && h > 0;
}

GameObject* buscarCamaraActiva(SceneRegistry& registro, int camaraId) {
    if (camaraId > 0) {
        if (GameObject* porId = findObjectById(&registro, camaraId)) {
            if (porId->getComponent<CameraComponent>()) return porId;
        }
    }
    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) return nullptr;
    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* o = p->getElement();
        if (o && o->estaActivoEnJerarquia() && o->getComponent<CameraComponent>()) return o;
    }
    return nullptr;
}

}  // namespace

ViewportEscena calcularViewportEscena(SceneRegistry& registro, const std::string& proyecto,
                                      int widthPx, int heightPx, int camaraId, float orthoSize) {
    ViewportEscena vp;
    vp.widthPx = std::max(1, widthPx);
    vp.heightPx = std::max(1, heightPx);
    const ConfigPersistence::Proyecto cfg = ConfigPersistence::cargarProyecto(proyecto);
    vp.dimension = dimensionProyectoAEntero(cfg.dimension);

    int camaraConfigurada = cfg.camaraActivaId;
    {
        const EscenaResuelta esc = resolverEscenaProyecto(proyecto, AmbitoEscenaCLI::actual());
        const std::string escId =
            esc.encontrada ? esc.id : std::string(IndiceEscenas::kIdPrincipal);
        const std::string abierta = cfg.escenaAbierta.empty()
                                        ? std::string(IndiceEscenas::kIdPrincipal)
                                        : cfg.escenaAbierta;
        if (escId != abierta) {
            const auto it = cfg.escenas.find(escId);
            camaraConfigurada = (it != cfg.escenas.end()) ? it->second.camaraActivaId : -1;
        }
    }

    float ortho = 5.0f;
    float cx = 0.0f;
    float cy = 0.0f;
    if (GameObject* camObj = buscarCamaraActiva(registro, camaraId > 0 ? camaraId : camaraConfigurada)) {
        vp.cameraId = camObj->getId();
        vp.cameraName = camObj->inputName;
        if (auto* cam = camObj->getComponent<CameraComponent>()) {
            if (cam->getOrthoSize() > 0.001f) ortho = cam->getOrthoSize();
        }
        if (Transform* t = camObj->getGlobalTransform()) {
            cx = t->getTranslatef()[0];
            cy = t->getTranslatef()[1];
        }
    }

    if (orthoSize > 0.0f) ortho = orthoSize;
    const float aspect = static_cast<float>(vp.widthPx) / static_cast<float>(vp.heightPx);
    const float halfH = ortho;
    const float halfW = ortho * aspect;
    vp.orthoSize = ortho;
    vp.centerX = cx;
    vp.centerY = cy;
    vp.minX = cx - halfW;
    vp.maxX = cx + halfW;
    vp.minY = cy - halfH;
    vp.maxY = cy + halfH;
    vp.pixelsPerUnitX = static_cast<float>(vp.widthPx) / (2.0f * halfW);
    vp.pixelsPerUnitY = static_cast<float>(vp.heightPx) / (2.0f * halfH);
    return vp;
}

nlohmann::json viewportAJson(const ViewportEscena& vp) {
    return {
        {"dimension", vp.dimension},
        {"resolution", {vp.widthPx, vp.heightPx}},
        {"orthoSize", r3(vp.orthoSize)},
        {"center", {r3(vp.centerX), r3(vp.centerY)}},
        {"minX", r3(vp.minX)},
        {"maxX", r3(vp.maxX)},
        {"minY", r3(vp.minY)},
        {"maxY", r3(vp.maxY)},
        {"worldWidth", r3(vp.maxX - vp.minX)},
        {"worldHeight", r3(vp.maxY - vp.minY)},
        {"pixelsPerUnit", r3(vp.pixelsPerUnitY)},
        {"worldUnitsPerPixel", r3(1.0 / static_cast<double>(vp.pixelsPerUnitY))},
        {"cameraId", vp.cameraId},
        {"cameraName", vp.cameraName},
    };
}

nlohmann::json medirBoundsEscena(SceneRegistry& registro, const ViewportEscena& vp,
                                 int filtroId, bool incluirInactivos, bool soloAlertas,
                                 bool estricto) {
    nlohmann::json lista = nlohmann::json::array();
    int totalAlertas = 0;
    std::unordered_map<std::string, std::pair<int, int>> cacheTex;

    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) {
        return {{"count", 0}, {"warningCount", 0}, {"objects", lista}};
    }

    for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj) continue;
        if (filtroId >= 0 && obj->getId() != filtroId) continue;

        auto* sprite = obj->getComponent<SpriteRenderer>();
        if (!sprite && filtroId < 0) continue;

        const bool activoJerarquia = obj->estaActivoEnJerarquia();
        if (!incluirInactivos && !activoJerarquia && filtroId < 0) continue;

        Transform* globalT = obj->getGlobalTransform();
        if (!globalT) continue;

        const float px = globalT->getTranslatef()[0];
        const float py = globalT->getTranslatef()[1];
        const float pz = globalT->getTranslatef()[2];
        const float sx = globalT->getScalef()[0];
        const float sy = globalT->getScalef()[1];
        const float tamW = sprite ? sprite->getTamano()[0] : 1.0f;
        const float tamH = sprite ? sprite->getTamano()[1] : 1.0f;
        const float effW = std::fabs(sx * tamW);
        const float effH = std::fabs(sy * tamH);

        // AABB considerando rotación en Z.
        const float angDeg = globalT->getRotatef()[0];
        const float az = globalT->getRotatef()[3];
        const double rad = (std::fabs(az) > 0.5f) ? (angDeg * (az >= 0.0f ? 1.0 : -1.0) * kPi / 180.0) : 0.0;
        const float c = static_cast<float>(std::fabs(std::cos(rad)));
        const float s = static_cast<float>(std::fabs(std::sin(rad)));
        const float aabbHalfW = 0.5f * (effW * c + effH * s);
        const float aabbHalfH = 0.5f * (effW * s + effH * c);
        const float minX = px - aabbHalfW;
        const float maxX = px + aabbHalfW;
        const float minY = py - aabbHalfH;
        const float maxY = py + aabbHalfH;

        const float screenW = effW * vp.pixelsPerUnitX;
        const float screenH = effH * vp.pixelsPerUnitY;

        nlohmann::json warnings = nlohmann::json::array();
        if (activoJerarquia && (effW <= 1e-5f || effH <= 1e-5f)) {
            warnings.push_back("zero_scale");
        }
        if (activoJerarquia && effW > 1e-5f && effH > 1e-5f) {
            if (maxX < vp.minX || minX > vp.maxX || maxY < vp.minY || minY > vp.maxY) {
                warnings.push_back("out_of_viewport");
            }
        }

        int texW = 0, texH = 0;
        std::string rutaRel;
        const bool filtroCercano = sprite && sprite->getFiltroCercano();
        if (sprite && !sprite->getRutaTextura().empty()) {
            rutaRel = EditorConfig::relativizarRuta(sprite->getRutaTextura());
            if (leerTamanoImagen(sprite->getRutaTextura(), texW, texH, cacheTex)) {
                const float* uv = sprite->getUvRect();
                const float uvW = std::fabs(uv[2] - uv[0]);
                const float uvH = std::fabs(uv[3] - uv[1]);
                const bool esSubRect = (uvW > 1e-4f && uvH > 1e-4f) &&
                                       (uvW < 0.999f || uvH < 0.999f);
                const float effTexW = (esSubRect && !estricto) ? static_cast<float>(texW) * uvW
                                                               : static_cast<float>(texW);
                const float effTexH = (esSubRect && !estricto) ? static_cast<float>(texH) * uvH
                                                               : static_cast<float>(texH);
                if (activoJerarquia && !filtroCercano &&
                    (screenW > effTexW * 2.0f || screenH > effTexH * 2.0f)) {
                    warnings.push_back("blurry_upscale");
                }
                if (activoJerarquia && effW > 1e-5f && effH > 1e-5f && effTexW > 1e-3f && effTexH > 1e-3f) {
                    const float aspectTex = effTexW / effTexH;
                    const float aspectWorld = effW / effH;
                    const float ratio = std::max(aspectTex / aspectWorld, aspectWorld / aspectTex);
                    if (ratio > 2.2f) warnings.push_back("aspect_distortion");
                }
            }
        }

        if (!warnings.empty()) ++totalAlertas;
        if (soloAlertas && warnings.empty()) continue;

        nlohmann::json item = {
            {"id", obj->getId()},
            {"name", std::string(obj->inputName)},
            {"active", obj->getState()},
            {"activeInHierarchy", activoJerarquia},
            {"worldPosition", {r3(px), r3(py), r3(pz)}},
            {"globalScale", {r3(sx), r3(sy)}},
            {"spriteSize", {r3(tamW), r3(tamH)}},
            {"effectiveSize", {r3(effW), r3(effH)}},
            {"aabb", {r3(minX), r3(minY), r3(maxX), r3(maxY)}},
            {"z", r3(pz)},
            {"screenPixels", {r3(screenW), r3(screenH)}},
            {"filter", filtroCercano ? "nearest" : "linear"},
            {"warnings", warnings},
        };
        if (!rutaRel.empty()) {
            item["texture"] = rutaRel;
            if (texW > 0 && texH > 0) {
                item["textureSize"] = {texW, texH};
                if (screenW > 0.01f && screenH > 0.01f) {
                    item["texelToPixelRatio"] = {r3(static_cast<double>(texW) / screenW),
                                                 r3(static_cast<double>(texH) / screenH)};
                }
            }
        }
        lista.push_back(std::move(item));
    }

    return {{"count", static_cast<int>(lista.size())},
            {"warningCount", totalAlertas},
            {"objects", std::move(lista)}};
}

ResultadoComando escenaViewport(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"width", false, nlohmann::json::value_t::number_unsigned},
                            {"height", false, nlohmann::json::value_t::number_unsigned}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int w = std::clamp(static_cast<int>(argumentos.value("width", 1280u)), 64, 4096);
    const int h = std::clamp(static_cast<int>(argumentos.value("height", 720u)), 64, 4096);
    ContextoEscena contexto(proyecto);
    const ViewportEscena vp = calcularViewportEscena(contexto.registro(), proyecto, w, h);
    nlohmann::json out = viewportAJson(vp);
    out["project"] = proyecto;
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando escenaBounds(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    // En proyectos 3D, scene.bounds es un alias de scene.bounds3d: el bounds
    // 2D (viewport, sprites) devolvería count 0 en una escena de modelos.
    {
        ContextoEscena contexto3d(proyecto);
        if (escenaTieneContenido3D(contexto3d.registro())) {
            return escenaBounds3D(argumentosIn);
        }
    }

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", false, nlohmann::json::value_t::number_unsigned},
                            {"width", false, nlohmann::json::value_t::number_unsigned},
                            {"height", false, nlohmann::json::value_t::number_unsigned},
                            {"onlyWarnings", false, nlohmann::json::value_t::boolean},
                            {"includeInactive", false, nlohmann::json::value_t::boolean},
                            {"strict", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int filtroId = argumentos.contains("id") ? static_cast<int>(argumentos["id"].get<unsigned>()) : -1;
    const int w = std::clamp(static_cast<int>(argumentos.value("width", 1280u)), 64, 4096);
    const int h = std::clamp(static_cast<int>(argumentos.value("height", 720u)), 64, 4096);
    const bool soloAlertas = argumentos.value("onlyWarnings", false);
    const bool incluirInactivos = argumentos.value("includeInactive", false);
    const bool estricto = argumentos.value("strict", false);

    ContextoEscena contexto(proyecto);
    if (filtroId >= 0 && !findObjectById(&contexto.registro(), filtroId)) {
        registrarErrorOperacional("not_found", "Objeto no encontrado: " + std::to_string(filtroId));
        return ResultadoComando::fallo("not_found", "Objeto no encontrado", codigosSalida::kRecursoNoEncontrado);
    }

    const ViewportEscena vp = calcularViewportEscena(contexto.registro(), proyecto, w, h);
    nlohmann::json out = medirBoundsEscena(contexto.registro(), vp, filtroId, incluirInactivos, soloAlertas, estricto);
    out["project"] = proyecto;
    out["viewport"] = viewportAJson(vp);
    return ResultadoComando::exito(std::move(out));
}

namespace {

bool leerBoundsObjDirecto(const std::string& rutaAbs, glm::vec3& outMin, glm::vec3& outMax,
                          std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>>& cache) {
    if (rutaAbs.empty()) return false;
    auto it = cache.find(rutaAbs);
    if (it != cache.end()) {
        outMin = it->second.first;
        outMax = it->second.second;
        return true;
    }
    std::ifstream in(rutaAbs);
    if (!in.is_open()) return false;
    glm::vec3 mn(1e9f), mx(-1e9f);
    bool alguno = false;
    std::string linea;
    while (std::getline(in, linea)) {
        if (linea.size() > 2 && linea[0] == 'v' && linea[1] == ' ') {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (std::sscanf(linea.c_str() + 2, "%f %f %f", &x, &y, &z) == 3) {
                mn.x = std::min(mn.x, x); mn.y = std::min(mn.y, y); mn.z = std::min(mn.z, z);
                mx.x = std::max(mx.x, x); mx.y = std::max(mx.y, y); mx.z = std::max(mx.z, z);
                alguno = true;
            }
        }
    }
    if (!alguno) return false;
    cache[rutaAbs] = {mn, mx};
    outMin = mn;
    outMax = mx;
    return true;
}

glm::mat4 matrizDesdeGlobal(Transform* t) {
    glm::mat4 m(1.0f);
    if (!t) return m;
    const float* p = t->getTranslatef();
    const float* r = t->getRotatef();
    const float* s = t->getScalef();
    m = glm::translate(m, glm::vec3(p[0], p[1], p[2]));
    const float axisLen = std::sqrt(r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    if (std::fabs(r[0]) > 1e-5f && axisLen > 1e-5f) {
        // Transform guarda el angulo en radianes (o grados segun setter; en
        // getGlobalTransform/Render3D se trata en radianes en scripts y grados
        // en editor; si |ang| > 2*pi asumimos grados).
        const float rad = (std::fabs(r[0]) > 6.30f) ? glm::radians(r[0]) : r[0];
        m = glm::rotate(m, rad, glm::vec3(r[1] / axisLen, r[2] / axisLen, r[3] / axisLen));
    }
    m = glm::scale(m, glm::vec3(s[0], s[1], s[2]));
    return m;
}

void transformarAabb(const glm::mat4& m, const glm::vec3& lmin, const glm::vec3& lmax,
                     glm::vec3& wmin, glm::vec3& wmax) {
    wmin = glm::vec3(1e9f);
    wmax = glm::vec3(-1e9f);
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                const glm::vec4 c = m * glm::vec4(ix ? lmax.x : lmin.x,
                                                  iy ? lmax.y : lmin.y,
                                                  iz ? lmax.z : lmin.z, 1.0f);
                wmin.x = std::min(wmin.x, c.x); wmin.y = std::min(wmin.y, c.y); wmin.z = std::min(wmin.z, c.z);
                wmax.x = std::max(wmax.x, c.x); wmax.y = std::max(wmax.y, c.y); wmax.z = std::max(wmax.z, c.z);
            }
        }
    }
}

nlohmann::json aabb3dJson(const glm::vec3& mn, const glm::vec3& mx) {
    const glm::vec3 sz = mx - mn;
    const glm::vec3 ct = (mn + mx) * 0.5f;
    return {
        {"min", {r3(mn.x), r3(mn.y), r3(mn.z)}},
        {"max", {r3(mx.x), r3(mx.y), r3(mx.z)}},
        {"size", {r3(sz.x), r3(sz.y), r3(sz.z)}},
        {"center", {r3(ct.x), r3(ct.y), r3(ct.z)}},
    };
}

bool desciendeDeNombre(GameObject* obj, const std::string& nombrePadre) {
    Entity* cur = obj ? obj->getParentEntity() : nullptr;
    while (cur) {
        if (auto* go = dynamic_cast<GameObject*>(cur)) {
            if (nombrePadre == go->inputName) return true;
        }
        cur = cur->getParentEntity();
    }
    return false;
}

}  // namespace

ResultadoComando escenaBounds3D(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", false, nlohmann::json::value_t::number_unsigned},
                            {"parentName", false, nlohmann::json::value_t::string},
                            {"tag", false, nlohmann::json::value_t::string},
                            {"namePrefix", false, nlohmann::json::value_t::string},
                            {"includeInactive", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int filtroId = argumentos.contains("id") ? static_cast<int>(argumentos["id"].get<unsigned>()) : -1;
    const std::string filtroPadre = argumentos.value("parentName", std::string{});
    const std::string filtroTag = argumentos.value("tag", std::string{});
    const std::string filtroPrefijo = argumentos.value("namePrefix", std::string{});
    const bool incluirInactivos = argumentos.value("includeInactive", !filtroPadre.empty() || filtroId >= 0);

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();
    if (filtroId >= 0 && !findObjectById(&registro, filtroId)) {
        registrarErrorOperacional("not_found", "Objeto no encontrado: " + std::to_string(filtroId));
        return ResultadoComando::fallo("not_found", "Objeto no encontrado", codigosSalida::kRecursoNoEncontrado);
    }

    std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>> cacheObj;
    nlohmann::json lista = nlohmann::json::array();
    int totalDesajustes = 0;

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            if (filtroId >= 0 && obj->getId() != filtroId) continue;
            const std::string nombre = obj->inputName;
            if (!filtroPadre.empty() && nombre != filtroPadre && !desciendeDeNombre(obj, filtroPadre)) continue;
            if (!filtroTag.empty() && obj->getTag() != filtroTag) continue;
            if (!filtroPrefijo.empty() && nombre.rfind(filtroPrefijo, 0) != 0) continue;
            if (!incluirInactivos && !obj->estaActivoEnJerarquia()) continue;

            auto* model = obj->getComponent<Model>();
            auto* cubeCol = obj->getComponent<CubeCollider>();
            auto* sphereCol = obj->getComponent<EsfereCollider>();
            auto* meshCol = obj->getComponent<MallaCollider>();
            if (!model && !cubeCol && !sphereCol && !meshCol && filtroId < 0) continue;

            Transform* globalT = obj->getGlobalTransform();
            if (!globalT) continue;
            const glm::mat4 mat = matrizDesdeGlobal(globalT);

            nlohmann::json item = {
                {"id", obj->getId()},
                {"name", nombre},
                {"tag", obj->getTag()},
                {"active", obj->estaActivoEnJerarquia()},
                {"position", {r3(globalT->getTranslatef()[0]), r3(globalT->getTranslatef()[1]), r3(globalT->getTranslatef()[2])}},
                {"scale", {r3(globalT->getScalef()[0]), r3(globalT->getScalef()[1]), r3(globalT->getScalef()[2])}},
            };
            if (auto* padreGo = dynamic_cast<GameObject*>(obj->getParentEntity())) {
                item["parentName"] = std::string(padreGo->inputName);
            }

            bool tieneMesh = false;
            glm::vec3 locMinMalla(-0.5f), locMaxMalla(0.5f);
            glm::vec3 mMin(0.0f), mMax(0.0f);
            if (model) {
                const std::string ruta = model->getPath();
                item["modelPath"] = EditorConfig::relativizarRuta(ruta);
                vec3 lmn, lmx;
                if (model->getBoundingBox(lmn, lmx)) {
                    locMinMalla = {lmn.x, lmn.y, lmn.z};
                    locMaxMalla = {lmx.x, lmx.y, lmx.z};
                } else {
                    leerBoundsObjDirecto(ruta, locMinMalla, locMaxMalla, cacheObj);
                }
                transformarAabb(mat, locMinMalla, locMaxMalla, mMin, mMax);
                item["meshBounds"] = aabb3dJson(mMin, mMax);
                tieneMesh = true;
            }

            bool tieneCol = false;
            glm::vec3 cMin(0.0f), cMax(0.0f);
            if (cubeCol) {
                const float* he = cubeCol->getHalfExtents();
                Transform cg = cubeCol->getGlobalTransform();
                const glm::mat4 cMat = matrizDesdeGlobal(&cg);
                const glm::vec3 locHe(std::fabs(he[0]), std::fabs(he[1]), std::fabs(he[2]));
                transformarAabb(cMat, -locHe, locHe, cMin, cMax);
                item["colliderType"] = "CubeCollider";
                item["colliderBounds"] = aabb3dJson(cMin, cMax);
                tieneCol = true;
            } else if (sphereCol) {
                Transform cg = sphereCol->getGlobalTransform();
                const float* sc = cg.getScalef();
                const float maxSc = std::max({std::fabs(sc[0]), std::fabs(sc[1]), std::fabs(sc[2])});
                const float rad = std::fabs(sphereCol->getRadio()) * (maxSc > 1e-5f ? maxSc : 1.0f);
                const glm::vec3 cen(cg.getTranslatef()[0], cg.getTranslatef()[1], cg.getTranslatef()[2]);
                cMin = cen - glm::vec3(rad);
                cMax = cen + glm::vec3(rad);
                item["colliderType"] = "EsfereCollider";
                item["colliderBounds"] = aabb3dJson(cMin, cMax);
                tieneCol = true;
            } else if (meshCol) {
                item["colliderType"] = "MallaCollider";
                item["concave"] = meshCol->esConcava();
                if (tieneMesh) {
                    Transform cg = meshCol->getGlobalTransform();
                    const glm::mat4 cMat = matrizDesdeGlobal(&cg);
                    transformarAabb(cMat, locMinMalla, locMaxMalla, cMin, cMax);
                    item["colliderBounds"] = aabb3dJson(cMin, cMax);
                    tieneCol = true;
                }
            }

            if (tieneMesh && tieneCol) {
                const glm::vec3 dMin = glm::abs(mMin - cMin);
                const glm::vec3 dMax = glm::abs(mMax - cMax);
                const float maxDiff = std::max({dMin.x, dMin.y, dMin.z, dMax.x, dMax.y, dMax.z});
                const bool desajuste = maxDiff > 0.05f;
                item["colliderDrift"] = r3(maxDiff);
                item["colliderMismatch"] = desajuste;
                if (desajuste) ++totalDesajustes;
            }

            lista.push_back(std::move(item));
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"count", static_cast<int>(lista.size())},
        {"mismatchCount", totalDesajustes},
        {"objects", std::move(lista)},
    });
}

ResultadoComando escenaFisicaAuditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"includeInactive", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const bool incluirInactivos = argumentos.value("includeInactive", false);
    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();

    std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>> cacheObj;
    nlohmann::json issues = nlohmann::json::array();
    int auditados = 0;

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            if (!incluirInactivos && !obj->estaActivoEnJerarquia()) continue;

            Collider* col = obj->getComponent<Collider>();
            if (!col) continue;
            ++auditados;

            RigidBody* rb = obj->getComponent<RigidBody>();
            const std::string nombre = obj->inputName;
            if (!rb) {
                issues.push_back({
                    {"id", obj->getId()},
                    {"name", nombre},
                    {"code", "collider_without_rigidbody"},
                    {"severity", "warning"},
                    {"message", "Tiene Collider pero no RigidBody: Bullet no lo simula ni lo detecta en raycast"},
                });
            }

            if (auto* cube = dynamic_cast<CubeCollider*>(col)) {
                if (auto* model = obj->getComponent<Model>()) {
                    vec3 lmn, lmx;
                    glm::vec3 locMin(-0.5f), locMax(0.5f);
                    bool tieneBbox = false;
                    if (model->getBoundingBox(lmn, lmx)) {
                        locMin = {lmn.x, lmn.y, lmn.z};
                        locMax = {lmx.x, lmx.y, lmx.z};
                        tieneBbox = true;
                    } else if (leerBoundsObjDirecto(model->getPath(), locMin, locMax, cacheObj)) {
                        tieneBbox = true;
                    }
                    if (tieneBbox) {
                        const glm::vec3 meshSize = locMax - locMin;
                        const float* he = cube->getHalfExtents();
                        const glm::vec3 colSize(std::fabs(he[0]) * 2.0f,
                                                std::fabs(he[1]) * 2.0f,
                                                std::fabs(he[2]) * 2.0f);
                        const glm::vec3 diff = glm::abs(meshSize - colSize);
                        const float maxDiff = std::max({diff.x, diff.y, diff.z});
                        float maxRatio = 1.0f;
                        for (int k = 0; k < 3; ++k) {
                            const float ms = std::max(0.05f, meshSize[k]);
                            const float cs = std::max(0.05f, colSize[k]);
                            maxRatio = std::max(maxRatio, std::max(ms / cs, cs / ms));
                        }
                        // BUG-2 fix: en personajes con skinning / AnimadorEsqueletico el AABB
                        // local mide la envergadura en T-pose (brazos extendidos ~1.1m) mientras
                        // un collider tactico de torso/capsula mide ~0.6-0.75m en X/Z.
                        const Mesh* mallaPtr = model->getMesh();
                        const bool esEsqueletico =
                            (obj->getComponent<AnimadorEsqueletico>() != nullptr) ||
                            (mallaPtr != nullptr && mallaPtr->hasSkinning());
                        bool desajustado = (maxDiff > 0.25f && maxRatio > 1.45f);
                        if (esEsqueletico) {
                            const float msY = std::max(0.05f, meshSize.y);
                            const float csY = std::max(0.05f, colSize.y);
                            const float ratioY = std::max(msY / csY, csY / msY);
                            const float msX = std::max(0.05f, meshSize.x);
                            const float msZ = std::max(0.05f, meshSize.z);
                            const float rx = colSize.x / msX;
                            const float rz = colSize.z / msZ;
                            const bool alturaMal = (diff.y > 0.30f && ratioY > 1.60f);
                            const bool anchoMal = (rx < 0.35f || rx > 1.60f || rz < 0.35f || rz > 1.60f);
                            desajustado = alturaMal || anchoMal;
                        }
                        if (desajustado) {
                            issues.push_back({
                                {"id", obj->getId()},
                                {"name", nombre},
                                {"code", "cube_collider_size_mismatch"},
                                {"severity", "warning"},
                                {"meshLocalSize", {r3(meshSize.x), r3(meshSize.y), r3(meshSize.z)}},
                                {"colliderLocalSize", {r3(colSize.x), r3(colSize.y), r3(colSize.z)}},
                                {"ratio", r3(maxRatio)},
                                {"message", "CubeCollider difiere notablemente de la malla local (revisar radius/halfExtents)"},
                            });
                        }
                    }
                }
            } else if (auto* mallaCol = dynamic_cast<MallaCollider*>(col)) {
                if (!mallaCol->esConcava() && rb && rb->masa() <= 0.0f) {
                    if (auto* model = obj->getComponent<Model>()) {
                        if (model->getVertices().size() > 64) {
                            issues.push_back({
                                {"id", obj->getId()},
                                {"name", nombre},
                                {"code", "convex_mesh_collider_static"},
                                {"severity", "info"},
                                {"vertexCount", static_cast<int>(model->getVertices().size())},
                                {"message", "MallaCollider estatico en modo convexo; activar concave=true si la geometria tiene huecos o escalones"},
                            });
                        }
                    }
                }
            }
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"auditedObjects", auditados},
        {"issueCount", static_cast<int>(issues.size())},
        {"issues", std::move(issues)},
    });
}

ResultadoComando escenaSolapamientoAuditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"includeInactive", false, nlohmann::json::value_t::boolean},
                            {"onlyUnresolved", false, nlohmann::json::value_t::boolean},
                            {"coplanarTolerance", false, nlohmann::json::value_t::number_float},
                            {"minOverlapArea", false, nlohmann::json::value_t::number_float},
                            {"maxPairs", false, nlohmann::json::value_t::number_integer}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const bool incluirInactivos = argumentos.value("includeInactive", false);
    const bool soloSinResolver = argumentos.value("onlyUnresolved", false);
    const float tol = std::clamp(argumentos.value("coplanarTolerance", 0.035f), 0.001f, 0.5f);
    const float minArea = std::clamp(argumentos.value("minOverlapArea", 0.02f), 0.0001f, 100.0f);
    const int maxPares = std::clamp(argumentos.value("maxPairs", 150), 1, 2000);

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();

    struct EntradaModelo {
        int id = 0;
        std::string nombre;
        std::string tag;
        std::string rutaModelo;
        std::uint8_t capa = 0;
        int prioridad = 0;
        glm::vec3 mn{0.0f};
        glm::vec3 mx{0.0f};
        float volumen = 0.0f;
    };

    std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>> cacheObj;
    std::vector<EntradaModelo> modelos;

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            if (!incluirInactivos && !obj->estaActivoEnJerarquia()) continue;
            Model* model = obj->getComponent<Model>();
            if (!model || model->getPath().empty()) continue;
            Transform* gt = obj->getGlobalTransform();
            if (!gt) continue;

            const glm::mat4 mat = matrizDesdeGlobal(gt);

            vec3 lmn{}, lmx{};
            glm::vec3 locMin(-0.5f), locMax(0.5f);
            if (model->getBoundingBox(lmn, lmx)) {
                locMin = {lmn.x, lmn.y, lmn.z};
                locMax = {lmx.x, lmx.y, lmx.z};
            } else {
                leerBoundsObjDirecto(model->getPath(), locMin, locMax, cacheObj);
            }

            EntradaModelo em;
            em.id = obj->getId();
            em.nombre = obj->inputName;
            em.tag = obj->getTag();
            em.rutaModelo = EditorConfig::relativizarRuta(model->getPath());
            em.capa = model->capaDibujo();
            em.prioridad = static_cast<int>(model->prioridadRender());
            transformarAabb(mat, locMin, locMax, em.mn, em.mx);
            const glm::vec3 sz = glm::max(em.mx - em.mn, glm::vec3(0.0f));
            em.volumen = sz.x * sz.y * sz.z;
            modelos.push_back(std::move(em));
        }
    }

    struct ParSolapado {
        int iA = 0, iB = 0;
        std::string tipo;
        std::string eje;
        glm::vec3 tamSolape{0.0f};
        float ratio = 0.0f;
        bool resuelto = false;
    };

    std::vector<ParSolapado> pares;
    static const char* const kEjes[3] = {"X", "Y", "Z"};

    for (std::size_t i = 0; i < modelos.size(); ++i) {
        const auto& a = modelos[i];
        for (std::size_t j = i + 1; j < modelos.size(); ++j) {
            const auto& b = modelos[j];
            if (a.capa != b.capa) continue;

            const float ov[3] = {
                std::min(a.mx.x, b.mx.x) - std::max(a.mn.x, b.mn.x),
                std::min(a.mx.y, b.mx.y) - std::max(a.mn.y, b.mn.y),
                std::min(a.mx.z, b.mx.z) - std::max(a.mn.z, b.mn.z),
            };
            if (ov[0] <= -tol || ov[1] <= -tol || ov[2] <= -tol) continue;

            // Detectar caras coplanares (misma cara min-min o max-max dentro de tol,
            // excluyendo contactos normales minA == maxB donde los objetos solo apoyan).
            int ejeCoplanar = -1;
            float mejorAreaCoplanar = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const bool mismaMin = std::fabs(a.mn[k] - b.mn[k]) <= tol;
                const bool mismaMax = std::fabs(a.mx[k] - b.mx[k]) <= tol;
                const bool ambosPlanos =
                    ((a.mx[k] - a.mn[k]) <= tol * 2.0f || (b.mx[k] - b.mn[k]) <= tol * 2.0f) &&
                    ov[k] >= -tol;
                if (!(mismaMin || mismaMax || ambosPlanos)) continue;
                const int o1 = (k + 1) % 3;
                const int o2 = (k + 2) % 3;
                if (ov[o1] > 0.04f && ov[o2] > 0.04f) {
                    const float area = ov[o1] * ov[o2];
                    if (area >= minArea && area > mejorAreaCoplanar) {
                        mejorAreaCoplanar = area;
                        ejeCoplanar = k;
                    }
                }
            }

            std::string tipo;
            std::string eje;
            float ratio = 0.0f;
            if (ejeCoplanar >= 0) {
                tipo = "coplanar_zfighting";
                eje = kEjes[ejeCoplanar];
                const int o1 = (ejeCoplanar + 1) % 3;
                const int o2 = (ejeCoplanar + 2) % 3;
                const float areaA = std::max(1e-4f, (a.mx[o1] - a.mn[o1]) * (a.mx[o2] - a.mn[o2]));
                const float areaB = std::max(1e-4f, (b.mx[o1] - b.mn[o1]) * (b.mx[o2] - b.mn[o2]));
                ratio = std::clamp(mejorAreaCoplanar / std::min(areaA, areaB), 0.0f, 1.0f);
            } else if (ov[0] > tol && ov[1] > tol && ov[2] > tol) {
                const float interVol = ov[0] * ov[1] * ov[2];
                const float minVol = std::min(a.volumen, b.volumen);
                if (minVol > 1e-4f) {
                    ratio = std::clamp(interVol / minVol, 0.0f, 1.0f);
                    if (ratio >= 0.12f) {
                        tipo = "volume_overlap";
                        eje = "XYZ";
                    }
                }
            }

            if (tipo.empty()) continue;
            const bool resuelto = (a.prioridad != b.prioridad);
            if (soloSinResolver && resuelto) continue;

            ParSolapado ps;
            ps.iA = static_cast<int>(i);
            ps.iB = static_cast<int>(j);
            ps.tipo = std::move(tipo);
            ps.eje = std::move(eje);
            ps.tamSolape = {std::max(0.0f, ov[0]), std::max(0.0f, ov[1]), std::max(0.0f, ov[2])};
            ps.ratio = ratio;
            ps.resuelto = resuelto;
            pares.push_back(std::move(ps));
        }
    }

    std::sort(pares.begin(), pares.end(), [](const ParSolapado& x, const ParSolapado& y) {
        if (x.resuelto != y.resuelto) return !x.resuelto;
        if (x.tipo != y.tipo) return x.tipo == "coplanar_zfighting";
        return x.ratio > y.ratio;
    });

    int sinResolver = 0;
    int coplanares = 0;
    for (const auto& p : pares) {
        if (!p.resuelto) ++sinResolver;
        if (p.tipo == "coplanar_zfighting") ++coplanares;
    }

    nlohmann::json lista = nlohmann::json::array();
    const int limite = std::min<int>(static_cast<int>(pares.size()), maxPares);
    for (int k = 0; k < limite; ++k) {
        const auto& ps = pares[static_cast<std::size_t>(k)];
        const auto& a = modelos[static_cast<std::size_t>(ps.iA)];
        const auto& b = modelos[static_cast<std::size_t>(ps.iB)];
        nlohmann::json item = {
            {"kind", ps.tipo},
            {"axis", ps.eje},
            {"severity", ps.resuelto ? "info" : (ps.tipo == "coplanar_zfighting" ? "warning" : "info")},
            {"idA", a.id},
            {"nameA", a.nombre},
            {"renderPriorityA", a.prioridad},
            {"idB", b.id},
            {"nameB", b.nombre},
            {"renderPriorityB", b.prioridad},
            {"overlapSize", {r3(ps.tamSolape.x), r3(ps.tamSolape.y), r3(ps.tamSolape.z)}},
            {"overlapRatio", r3(ps.ratio)},
            {"resolvedByPriority", ps.resuelto},
        };
        if (ps.resuelto) {
            item["winnerId"] = (a.prioridad > b.prioridad) ? a.id : b.id;
            item["winnerName"] = (a.prioridad > b.prioridad) ? a.nombre : b.nombre;
        }
        lista.push_back(std::move(item));
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"auditedModels", static_cast<int>(modelos.size())},
        {"overlapCount", static_cast<int>(pares.size())},
        {"coplanarCount", coplanares},
        {"unresolvedCount", sinResolver},
        {"truncated", static_cast<int>(pares.size()) > limite},
        {"overlaps", std::move(lista)},
    });
}

// ---------------------------------------------------------------------------
// scene.level.audit (C-4)
// ---------------------------------------------------------------------------
ResultadoComando escenaNivelAuditar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"includeInactive", false, nlohmann::json::value_t::boolean},
                            {"floorY", false, nlohmann::json::value_t::number_float},
                            {"maxFloatingGap", false, nlohmann::json::value_t::number_float},
                            {"doorClearance", false, nlohmann::json::value_t::number_float},
                            {"checkOverlaps", false, nlohmann::json::value_t::boolean},
                            {"maxIssues", false, nlohmann::json::value_t::number_integer}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const bool incluirInactivos = argumentos.value("includeInactive", false);
    const float pisoY = static_cast<float>(argumentos.value("floorY", 0.0));
    const float maxGapFlotante =
        std::clamp(static_cast<float>(argumentos.value("maxFloatingGap", 0.25)), 0.01f, 20.0f);
    const float margenPuerta =
        std::clamp(static_cast<float>(argumentos.value("doorClearance", 0.6)), 0.05f, 5.0f);
    const bool revisarSolapes = argumentos.value("checkOverlaps", true);
    const int maxIssues = std::clamp(argumentos.value("maxIssues", 250), 1, 5000);

    auto aMin = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };

    std::set<std::string> tagsPersonaje = {
        "player", "jugador", "enemy", "enemigo", "npc", "spawn", "animal", "aliado"
    };
    if (argumentos.contains("characterTags") && argumentos["characterTags"].is_array()) {
        tagsPersonaje.clear();
        for (const auto& t : argumentos["characterTags"]) {
            if (t.is_string()) tagsPersonaje.insert(aMin(t.get<std::string>()));
        }
    }

    std::set<std::string> tagsPuerta = {"puerta", "door"};
    if (argumentos.contains("doorTags") && argumentos["doorTags"].is_array()) {
        tagsPuerta.clear();
        for (const auto& t : argumentos["doorTags"]) {
            if (t.is_string()) tagsPuerta.insert(aMin(t.get<std::string>()));
        }
    }

    static const std::set<std::string> kTagsAereosExcluidos = {
        "flotante", "floating", "volador", "pajaro", "mosca", "aereo", "techo",
        "roof", "lampara", "luz", "cartel", "vista", "viewmodel", "cielo", "skybox",
        "camera", "camara", "trigger", "zona", "audio"
    };

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();

    struct InfoObjNivel {
        GameObject* ptr = nullptr;
        int id = 0;
        std::string nombre;
        std::string nombreMin;
        std::string tag;
        std::string tagMin;
        glm::vec3 pos{0.0f};
        bool tieneMesh = false;
        glm::vec3 mMin{0.0f}, mMax{0.0f};
        std::uint8_t capa = 0;
        int prioridad = 0;
        float volMesh = 0.0f;
        bool tieneCol = false;
        bool colEsEstatico = false;
        bool colEsTrigger = false;
        glm::vec3 cMin{0.0f}, cMax{0.0f};
        glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
        bool tieneBounds = false;
        bool esPersonaje = false;
        bool esPuerta = false;
        bool excluirFlotante = false;
    };

    std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>> cacheObj;
    std::vector<InfoObjNivel> objetos;

    auto sonParientes = [](const GameObject* a, const GameObject* b) -> bool {
        if (!a || !b) return false;
        if (a == b) return true;
        for (const Entity* p = a->getParentEntity(); p != nullptr; p = p->getParentEntity()) {
            if (p == b) return true;
        }
        for (const Entity* p = b->getParentEntity(); p != nullptr; p = p->getParentEntity()) {
            if (p == a) return true;
        }
        return false;
    };

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || obj == registro.getRoot()) continue;
            if (!incluirInactivos && !obj->estaActivoEnJerarquia()) continue;
            Transform* gt = obj->getGlobalTransform();
            if (!gt) continue;

            InfoObjNivel info;
            info.ptr = obj;
            info.id = obj->getId();
            info.nombre = obj->inputName;
            info.nombreMin = aMin(info.nombre);
            info.tag = obj->getTag();
            info.tagMin = aMin(info.tag);
            info.pos = {gt->getTranslatef()[0], gt->getTranslatef()[1], gt->getTranslatef()[2]};

            const glm::mat4 mat = matrizDesdeGlobal(gt);
            glm::vec3 locMinMalla(-0.5f), locMaxMalla(0.5f);

            if (auto* model = obj->getComponent<Model>()) {
                if (!model->getPath().empty()) {
                    vec3 lmn{}, lmx{};
                    if (model->getBoundingBox(lmn, lmx)) {
                        locMinMalla = {lmn.x, lmn.y, lmn.z};
                        locMaxMalla = {lmx.x, lmx.y, lmx.z};
                    } else {
                        leerBoundsObjDirecto(model->getPath(), locMinMalla, locMaxMalla, cacheObj);
                    }
                    transformarAabb(mat, locMinMalla, locMaxMalla, info.mMin, info.mMax);
                    const glm::vec3 sz = glm::max(info.mMax - info.mMin, glm::vec3(0.0f));
                    info.volMesh = sz.x * sz.y * sz.z;
                    info.capa = model->capaDibujo();
                    info.prioridad = static_cast<int>(model->prioridadRender());
                    info.tieneMesh = true;
                }
            }

            if (Collider* col = obj->getComponent<Collider>()) {
                RigidBody* rb = obj->getComponent<RigidBody>();
                info.colEsTrigger = (rb != nullptr && rb->esSensor());
                info.colEsEstatico = (!rb || rb->masa() <= 0.0f);
                if (auto* cube = dynamic_cast<CubeCollider*>(col)) {
                    const float* he = cube->getHalfExtents();
                    Transform cg = cube->getGlobalTransform();
                    const glm::mat4 cMat = matrizDesdeGlobal(&cg);
                    const glm::vec3 locHe(std::fabs(he[0]), std::fabs(he[1]), std::fabs(he[2]));
                    transformarAabb(cMat, -locHe, locHe, info.cMin, info.cMax);
                    info.tieneCol = true;
                } else if (auto* sph = dynamic_cast<EsfereCollider*>(col)) {
                    Transform cg = sph->getGlobalTransform();
                    const float* sc = cg.getScalef();
                    const float maxSc = std::max({std::fabs(sc[0]), std::fabs(sc[1]), std::fabs(sc[2])});
                    const float rad = std::fabs(sph->getRadio()) * (maxSc > 1e-5f ? maxSc : 1.0f);
                    const glm::vec3 cen(cg.getTranslatef()[0], cg.getTranslatef()[1], cg.getTranslatef()[2]);
                    info.cMin = cen - glm::vec3(rad);
                    info.cMax = cen + glm::vec3(rad);
                    info.tieneCol = true;
                } else if (auto* cap = dynamic_cast<CapsuleCollider*>(col)) {
                    Transform cg = cap->getGlobalTransform();
                    const float* sc = cg.getScalef();
                    const float r = std::fabs(cap->getRadio()) *
                                    std::max({std::fabs(sc[0]), std::fabs(sc[2]), 1e-3f});
                    const float hh = (std::fabs(cap->getAltura()) * 0.5f + std::fabs(cap->getRadio())) *
                                     std::max(std::fabs(sc[1]), 1e-3f);
                    const glm::vec3 cen(cg.getTranslatef()[0], cg.getTranslatef()[1], cg.getTranslatef()[2]);
                    info.cMin = cen - glm::vec3(r, hh, r);
                    info.cMax = cen + glm::vec3(r, hh, r);
                    info.tieneCol = true;
                } else if (dynamic_cast<MallaCollider*>(col) && info.tieneMesh) {
                    info.cMin = info.mMin;
                    info.cMax = info.mMax;
                    info.tieneCol = true;
                }
            }

            if (info.tieneMesh && info.tieneCol) {
                info.boundsMin = glm::min(info.mMin, info.cMin);
                info.boundsMax = glm::max(info.mMax, info.cMax);
                info.tieneBounds = true;
            } else if (info.tieneMesh) {
                info.boundsMin = info.mMin;
                info.boundsMax = info.mMax;
                info.tieneBounds = true;
            } else if (info.tieneCol) {
                info.boundsMin = info.cMin;
                info.boundsMax = info.cMax;
                info.tieneBounds = true;
            }

            info.esPersonaje =
                (tagsPersonaje.count(info.tagMin) > 0) ||
                (obj->getComponent<AnimadorEsqueletico>() != nullptr) ||
                info.nombreMin.rfind("jugador", 0) == 0 ||
                info.nombreMin.rfind("player", 0) == 0 ||
                info.nombreMin.rfind("enemigo", 0) == 0 ||
                info.nombreMin.rfind("enemy", 0) == 0 ||
                info.nombreMin.rfind("spawn", 0) == 0;

            info.esPuerta =
                (tagsPuerta.count(info.tagMin) > 0) ||
                (info.nombreMin.find("puerta") != std::string::npos) ||
                (info.nombreMin.find("door") != std::string::npos);

            info.excluirFlotante =
                (kTagsAereosExcluidos.count(info.tagMin) > 0) ||
                (info.capa != 0) ||
                info.colEsTrigger ||
                (obj->getComponent<CameraComponent>() != nullptr) ||
                (info.nombreMin.find("techo") != std::string::npos) ||
                (info.nombreMin.find("roof") != std::string::npos) ||
                (info.nombreMin.find("lampara") != std::string::npos) ||
                (info.nombreMin.find("pajaro") != std::string::npos) ||
                (info.nombreMin.find("mosca") != std::string::npos) ||
                (info.nombreMin.find("viewmodel") != std::string::npos) ||
                (info.nombreMin.find("cielo") != std::string::npos);

            objetos.push_back(std::move(info));
        }
    }

    nlohmann::json issues = nlohmann::json::array();
    int totalIssues = 0;
    int errCount = 0;
    int warnCount = 0;
    int cntInside = 0, cntDoor = 0, cntOverlap = 0, cntFloating = 0;

    auto agregarIssue = [&](const std::string& tipo, const std::string& sev,
                            nlohmann::json detalle) {
        ++totalIssues;
        if (sev == "error") ++errCount;
        else ++warnCount;
        if (tipo == "inside_collider") ++cntInside;
        else if (tipo == "blocked_door") ++cntDoor;
        else if (tipo == "overlap") ++cntOverlap;
        else if (tipo == "floating_object") ++cntFloating;
        if (static_cast<int>(issues.size()) < maxIssues) {
            detalle["type"] = tipo;
            detalle["severity"] = sev;
            issues.push_back(std::move(detalle));
        }
    };

    // 1. Personajes y puntos dentro de un collider estatico solido.
    auto revisarPuntoContraColliders = [&](const std::string& etiquetaObj, int idObj,
                                           const GameObject* ptrObj,
                                           const glm::vec3& mnP, const glm::vec3& mxP) {
        for (const auto& colObj : objetos) {
            if (!colObj.tieneCol || !colObj.colEsEstatico || colObj.colEsTrigger) continue;
            if (colObj.esPersonaje || colObj.esPuerta) continue;
            if (ptrObj && sonParientes(ptrObj, colObj.ptr)) continue;
            // Excluir suelos sobre los que el personaje simplemente esta apoyado.
            if (colObj.cMax.y <= mnP.y + 0.12f) continue;

            const float ox = std::min(mxP.x, colObj.cMax.x) - std::max(mnP.x, colObj.cMin.x);
            const float oy = std::min(mxP.y, colObj.cMax.y) - std::max(mnP.y, colObj.cMin.y);
            const float oz = std::min(mxP.z, colObj.cMax.z) - std::max(mnP.z, colObj.cMin.z);
            if (ox > 0.06f && oy > 0.10f && oz > 0.06f) {
                nlohmann::json d = {
                    {"name", etiquetaObj},
                    {"colliderId", colObj.id},
                    {"colliderName", colObj.nombre},
                    {"penetration", {r3(ox), r3(oy), r3(oz)}},
                    {"message", etiquetaObj + " penetra el collider estatico '" + colObj.nombre + "'"},
                };
                if (idObj >= 0) d["id"] = idObj;
                agregarIssue("inside_collider", "error", std::move(d));
            }
        }
    };

    for (const auto& o : objetos) {
        if (!o.esPersonaje) continue;
        glm::vec3 mnP, mxP;
        if (o.tieneCol) {
            mnP = o.cMin;
            mxP = o.cMax;
        } else if (o.tieneMesh) {
            mnP = o.mMin;
            mxP = o.mMax;
        } else {
            mnP = o.pos + glm::vec3(-0.22f, 0.05f, -0.22f);
            mxP = o.pos + glm::vec3(0.22f, 1.65f, 0.22f);
        }
        revisarPuntoContraColliders(o.nombre, o.id, o.ptr, mnP, mxP);
    }

    if (argumentos.contains("points") && argumentos["points"].is_array()) {
        int idxPt = 0;
        for (const auto& pt : argumentos["points"]) {
            if (!pt.is_object() || !pt.contains("position") ||
                !pt["position"].is_array() || pt["position"].size() < 3) continue;
            const std::string nomPt = pt.value("name", "point_" + std::to_string(idxPt));
            const float radPt = std::max(0.05f, static_cast<float>(pt.value("radius", 0.22)));
            const glm::vec3 p(static_cast<float>(pt["position"][0].get<double>()),
                              static_cast<float>(pt["position"][1].get<double>()),
                              static_cast<float>(pt["position"][2].get<double>()));
            revisarPuntoContraColliders(nomPt, -1, nullptr,
                                        p - glm::vec3(radPt), p + glm::vec3(radPt));
            ++idxPt;
        }
    }

    // 2. Puertas tapadas por colliders estaticos en el centro del vano.
    for (const auto& d : objetos) {
        if (!d.esPuerta || !d.tieneBounds) continue;
        const glm::vec3 sz = d.boundsMax - d.boundsMin;
        const glm::vec3 cen = (d.boundsMin + d.boundsMax) * 0.5f;
        // Expandir en el eje horizontal mas delgado (direccion de paso) y encoger
        // ligeramente en ancho/alto para no confundir con marcos o paredes laterales.
        glm::vec3 zonaMin = d.boundsMin;
        glm::vec3 zonaMax = d.boundsMax;
        if (sz.x < sz.z) {
            zonaMin.x = cen.x - sz.x * 0.5f - margenPuerta;
            zonaMax.x = cen.x + sz.x * 0.5f + margenPuerta;
            zonaMin.z += sz.z * 0.20f;
            zonaMax.z -= sz.z * 0.20f;
        } else {
            zonaMin.z = cen.z - sz.z * 0.5f - margenPuerta;
            zonaMax.z = cen.z + sz.z * 0.5f + margenPuerta;
            zonaMin.x += sz.x * 0.20f;
            zonaMax.x -= sz.x * 0.20f;
        }
        zonaMin.y += 0.15f;
        zonaMax.y -= 0.10f;
        if (zonaMin.x >= zonaMax.x || zonaMin.y >= zonaMax.y || zonaMin.z >= zonaMax.z) continue;

        for (const auto& ob : objetos) {
            if (!ob.tieneCol || !ob.colEsEstatico || ob.colEsTrigger) continue;
            if (ob.esPuerta || ob.esPersonaje || sonParientes(d.ptr, ob.ptr)) continue;
            if (ob.cMax.y <= d.boundsMin.y + 0.12f) continue;  // suelo bajo la puerta
            const float ox = std::min(zonaMax.x, ob.cMax.x) - std::max(zonaMin.x, ob.cMin.x);
            const float oy = std::min(zonaMax.y, ob.cMax.y) - std::max(zonaMin.y, ob.cMin.y);
            const float oz = std::min(zonaMax.z, ob.cMax.z) - std::max(zonaMin.z, ob.cMin.z);
            if (ox > 0.08f && oy > 0.20f && oz > 0.08f) {
                agregarIssue("blocked_door", "warning", {
                    {"doorId", d.id},
                    {"doorName", d.nombre},
                    {"blockerId", ob.id},
                    {"blockerName", ob.nombre},
                    {"overlapSize", {r3(ox), r3(oy), r3(oz)}},
                    {"message", "La puerta '" + d.nombre + "' esta bloqueada por '" + ob.nombre + "'"},
                });
            }
        }
    }

    // 3. Objetos encimados / Z-fighting sin desempate por renderPriority.
    if (revisarSolapes) {
        constexpr float kTol = 0.035f;
        constexpr float kMinArea = 0.02f;
        for (std::size_t i = 0; i < objetos.size(); ++i) {
            const auto& a = objetos[i];
            if (!a.tieneMesh) continue;
            for (std::size_t j = i + 1; j < objetos.size(); ++j) {
                const auto& b = objetos[j];
                if (!b.tieneMesh || a.capa != b.capa || a.prioridad != b.prioridad) continue;
                if (sonParientes(a.ptr, b.ptr)) continue;
                const float ov[3] = {
                    std::min(a.mMax.x, b.mMax.x) - std::max(a.mMin.x, b.mMin.x),
                    std::min(a.mMax.y, b.mMax.y) - std::max(a.mMin.y, b.mMin.y),
                    std::min(a.mMax.z, b.mMax.z) - std::max(a.mMin.z, b.mMin.z),
                };
                if (ov[0] <= -kTol || ov[1] <= -kTol || ov[2] <= -kTol) continue;
                bool coplanar = false;
                for (int k = 0; k < 3; ++k) {
                    const bool mismaMin = std::fabs(a.mMin[k] - b.mMin[k]) <= kTol;
                    const bool mismaMax = std::fabs(a.mMax[k] - b.mMax[k]) <= kTol;
                    const int o1 = (k + 1) % 3;
                    const int o2 = (k + 2) % 3;
                    if ((mismaMin || mismaMax) && ov[o1] > 0.04f && ov[o2] > 0.04f &&
                        ov[o1] * ov[o2] >= kMinArea) {
                        coplanar = true;
                        break;
                    }
                }
                bool volGrave = false;
                if (!coplanar && ov[0] > kTol && ov[1] > kTol && ov[2] > kTol) {
                    const float minVol = std::min(a.volMesh, b.volMesh);
                    if (minVol > 1e-4f && (ov[0] * ov[1] * ov[2]) / minVol >= 0.25f) {
                        volGrave = true;
                    }
                }
                if (coplanar || volGrave) {
                    agregarIssue("overlap", "warning", {
                        {"idA", a.id},
                        {"nameA", a.nombre},
                        {"idB", b.id},
                        {"nameB", b.nombre},
                        {"kind", coplanar ? "coplanar_zfighting" : "volume_overlap"},
                        {"overlapSize", {r3(std::max(0.0f, ov[0])),
                                         r3(std::max(0.0f, ov[1])),
                                         r3(std::max(0.0f, ov[2]))}},
                        {"message", "Solapamiento sin prioridad entre '" + a.nombre +
                                        "' y '" + b.nombre + "'"},
                    });
                }
            }
        }
    }

    // 4. Objetos flotando en el aire (sin apoyo ni contacto estructural).
    for (std::size_t i = 0; i < objetos.size(); ++i) {
        const auto& o = objetos[i];
        if (!o.tieneBounds || o.excluirFlotante) continue;
        if (o.boundsMin.y <= pisoY + maxGapFlotante) continue;

        bool apoyado = false;
        float menorBrecha = o.boundsMin.y - pisoY;
        for (std::size_t j = 0; j < objetos.size(); ++j) {
            if (i == j) continue;
            const auto& sup = objetos[j];
            if (!sup.tieneBounds || sup.colEsTrigger) continue;
            if (sonParientes(o.ptr, sup.ptr)) continue;

            // Apoyo inferior dentro de maxGapFlotante.
            const bool solapaXZ =
                (o.boundsMax.x >= sup.boundsMin.x - 0.08f) &&
                (o.boundsMin.x <= sup.boundsMax.x + 0.08f) &&
                (o.boundsMax.z >= sup.boundsMin.z - 0.08f) &&
                (o.boundsMin.z <= sup.boundsMax.z + 0.08f);
            if (solapaXZ) {
                if (sup.boundsMax.y >= o.boundsMin.y - maxGapFlotante &&
                    sup.boundsMin.y <= o.boundsMin.y + 0.15f) {
                    apoyado = true;
                    break;
                }
                if (sup.boundsMax.y < o.boundsMin.y) {
                    menorBrecha = std::min(menorBrecha, o.boundsMin.y - sup.boundsMax.y);
                }
            }
            // Contacto lateral o superior (objetos colgados de pared/techo).
            const bool toca3D =
                (o.boundsMax.x >= sup.boundsMin.x - 0.05f) &&
                (o.boundsMin.x <= sup.boundsMax.x + 0.05f) &&
                (o.boundsMax.y >= sup.boundsMin.y - 0.05f) &&
                (o.boundsMin.y <= sup.boundsMax.y + 0.05f) &&
                (o.boundsMax.z >= sup.boundsMin.z - 0.05f) &&
                (o.boundsMin.z <= sup.boundsMax.z + 0.05f);
            if (toca3D) {
                apoyado = true;
                break;
            }
        }
        if (!apoyado) {
            agregarIssue("floating_object", "warning", {
                {"id", o.id},
                {"name", o.nombre},
                {"bottomY", r3(o.boundsMin.y)},
                {"gapToSupport", r3(menorBrecha)},
                {"message", "El objeto '" + o.nombre + "' flota a " +
                                std::to_string(r3(menorBrecha)) + " m sobre el apoyo mas cercano"},
            });
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"sceneId", contexto.idEscena()},
        {"auditedObjects", static_cast<int>(objetos.size())},
        {"valid", errCount == 0},
        {"errorCount", errCount},
        {"warningCount", warnCount},
        {"issueCount", totalIssues},
        {"summary", {
            {"insideCollider", cntInside},
            {"blockedDoor", cntDoor},
            {"overlap", cntOverlap},
            {"floatingObject", cntFloating},
        }},
        {"truncated", totalIssues > static_cast<int>(issues.size())},
        {"issues", std::move(issues)},
    });
}

// ---------------------------------------------------------------------------
// scene.collider.autofit
// ---------------------------------------------------------------------------
ResultadoComando escenaColliderAutofit(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"id", false, nlohmann::json::value_t::number_unsigned},
                            {"parentName", false, nlohmann::json::value_t::string},
                            {"tag", false, nlohmann::json::value_t::string},
                            {"namePrefix", false, nlohmann::json::value_t::string},
                            {"includeInactive", false, nlohmann::json::value_t::boolean},
                            {"addIfMissing", false, nlohmann::json::value_t::boolean},
                            {"replaceCollider", false, nlohmann::json::value_t::boolean},
                            {"addStaticRigidBody", false, nlohmann::json::value_t::boolean},
                            {"padding", false, nlohmann::json::value_t::number_float},
                            {"dryRun", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int filtroId = argumentos.contains("id") ? static_cast<int>(argumentos["id"].get<unsigned>()) : -1;
    const std::string filtroPadre = argumentos.value("parentName", std::string());
    const std::string filtroTag = argumentos.value("tag", std::string());
    const std::string filtroPrefijo = argumentos.value("namePrefix", std::string());
    const bool incluirInactivos = argumentos.value("includeInactive", false);
    const bool agregarSiFalta = argumentos.value("addIfMissing", false);
    const bool reemplazarOtro = argumentos.value("replaceCollider", false);
    const bool agregarRbEstatico = argumentos.value("addStaticRigidBody", false);
    const float padding = std::max(0.0f, static_cast<float>(argumentos.value("padding", 0.0)));
    const bool dryRun = argumentos.value("dryRun", false);

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();
    if (filtroId >= 0 && !findObjectById(&registro, filtroId)) {
        registrarErrorOperacional("not_found", "Objeto no encontrado: " + std::to_string(filtroId));
        return ResultadoComando::fallo("not_found", "Objeto no encontrado", codigosSalida::kRecursoNoEncontrado);
    }

    std::unordered_map<std::string, std::pair<glm::vec3, glm::vec3>> cacheObj;
    nlohmann::json lista = nlohmann::json::array();
    int ajustados = 0;
    int agregados = 0;
    int reemplazados = 0;
    int omitidos = 0;
    bool huboCambios = false;

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            if (filtroId >= 0 && obj->getId() != filtroId) continue;
            const std::string nombre = obj->inputName;
            if (!filtroPadre.empty() && nombre != filtroPadre && !desciendeDeNombre(obj, filtroPadre)) continue;
            if (!filtroTag.empty() && obj->getTag() != filtroTag) continue;
            if (!filtroPrefijo.empty() && nombre.rfind(filtroPrefijo, 0) != 0) continue;
            if (!incluirInactivos && !obj->estaActivoEnJerarquia()) continue;

            Model* model = obj->getComponent<Model>();
            if (!model) {
                if (filtroId >= 0) {
                    ++omitidos;
                    lista.push_back({{"id", obj->getId()}, {"name", nombre}, {"status", "skipped_no_model"}});
                }
                continue;
            }

            Transform* transform = obj->getComponent<Transform>();
            if (!transform) {
                ++omitidos;
                lista.push_back({{"id", obj->getId()}, {"name", nombre}, {"status", "skipped_no_transform"}});
                continue;
            }

            glm::vec3 locMin(0.0f), locMax(0.0f);
            vec3 lmn, lmx;
            bool tieneBounds = false;
            if (model->getBoundingBox(lmn, lmx)) {
                locMin = {lmn.x, lmn.y, lmn.z};
                locMax = {lmx.x, lmx.y, lmx.z};
                tieneBounds = true;
            } else {
                tieneBounds = leerBoundsObjDirecto(model->getPath(), locMin, locMax, cacheObj);
            }
            if (!tieneBounds) {
                ++omitidos;
                lista.push_back({{"id", obj->getId()}, {"name", nombre}, {"status", "skipped_no_bounds"}});
                continue;
            }

            const glm::vec3 he = glm::max(glm::vec3(0.005f), (locMax - locMin) * 0.5f + glm::vec3(padding));
            const glm::vec3 off = (locMin + locMax) * 0.5f;

            Collider* colExistente = obj->getComponent<Collider>();
            CubeCollider* cubeCol = dynamic_cast<CubeCollider*>(colExistente);
            std::string accion = "fitted";

            if (!colExistente) {
                if (!agregarSiFalta) {
                    ++omitidos;
                    lista.push_back({{"id", obj->getId()}, {"name", nombre}, {"status", "skipped_no_collider"}});
                    continue;
                }
                accion = "added";
                ++agregados;
                if (!dryRun) {
                    auto nuevo = std::make_unique<CubeCollider>(he.x, he.y, he.z, transform, obj);
                    nuevo->getTransform()->setTranslatef(off.x, off.y, off.z);
                    cubeCol = nuevo.get();
                    obj->addComponent(std::move(nuevo));
                    huboCambios = true;
                }
            } else if (!cubeCol) {
                if (!reemplazarOtro) {
                    ++omitidos;
                    lista.push_back({
                        {"id", obj->getId()},
                        {"name", nombre},
                        {"status", "skipped_non_cube_collider"},
                        {"colliderType", tipoComponenteNombre(colExistente)},
                    });
                    continue;
                }
                accion = "replaced";
                ++reemplazados;
                if (!dryRun) {
                    RigidBody* rb = obj->getComponent<RigidBody>();
                    if (rb) {
                        contexto.fisica().removeRigidBody(rb);
                        rb->detachCollider();
                    }
                    obj->deleteComponent(colExistente);
                    auto nuevo = std::make_unique<CubeCollider>(he.x, he.y, he.z, transform, obj);
                    nuevo->getTransform()->setTranslatef(off.x, off.y, off.z);
                    cubeCol = nuevo.get();
                    obj->addComponent(std::move(nuevo));
                    if (rb) {
                        rb->setCollider(cubeCol);
                        contexto.fisica().addRigidBody(rb);
                    }
                    huboCambios = true;
                }
            } else {
                if (!dryRun) {
                    cubeCol->setHalfExtents(he.x, he.y, he.z);
                    cubeCol->getTransform()->setTranslatef(off.x, off.y, off.z);
                    huboCambios = true;
                }
            }

            bool rbAgregado = false;
            if (!dryRun && cubeCol) {
                RigidBody* rb = obj->getComponent<RigidBody>();
                if (!rb && agregarRbEstatico) {
                    auto nuevoRb = std::make_unique<RigidBody>(cubeCol, 0.0f);
                    nuevoRb->fijarUsoGravedad(false);
                    RigidBody* pRb = nuevoRb.get();
                    obj->addComponent(std::move(nuevoRb));
                    contexto.fisica().addRigidBody(pRb);
                    rbAgregado = true;
                    huboCambios = true;
                } else if (rb) {
                    rb->syncGameObjectToPhysics(true);
                }
                obj->setDirty(true);
            }

            ++ajustados;
            nlohmann::json item = {
                {"id", obj->getId()},
                {"name", nombre},
                {"status", accion},
                {"halfExtents", {r3(he.x), r3(he.y), r3(he.z)}},
                {"offset", {r3(off.x), r3(off.y), r3(off.z)}},
            };
            if (rbAgregado) item["addedRigidBody"] = true;
            lista.push_back(std::move(item));
        }
    }

    if (!dryRun && huboCambios) {
        guardarEscena(contexto, proyecto);
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"dryRun", dryRun},
        {"fittedCount", ajustados},
        {"addedCount", agregados},
        {"replacedCount", reemplazados},
        {"skippedCount", omitidos},
        {"objects", std::move(lista)},
    });
}

}  // namespace funshi
