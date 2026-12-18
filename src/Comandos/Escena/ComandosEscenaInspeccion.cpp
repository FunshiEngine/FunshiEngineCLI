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
#include <Objetos/Componentes/Colliders/CubeCollider.h>
#include <Objetos/Componentes/Colliders/EsfereCollider.h>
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
#include <cmath>
#include <fstream>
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
            if (!model && !cubeCol && !sphereCol && filtroId < 0) continue;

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
            glm::vec3 mMin(0.0f), mMax(0.0f);
            if (model) {
                const std::string ruta = model->getPath();
                item["modelPath"] = EditorConfig::relativizarRuta(ruta);
                vec3 lmn, lmx;
                glm::vec3 locMin(-0.5f), locMax(0.5f);
                if (model->getBoundingBox(lmn, lmx)) {
                    locMin = {lmn.x, lmn.y, lmn.z};
                    locMax = {lmx.x, lmx.y, lmx.z};
                } else {
                    leerBoundsObjDirecto(ruta, locMin, locMax, cacheObj);
                }
                transformarAabb(mat, locMin, locMax, mMin, mMax);
                item["meshBounds"] = aabb3dJson(mMin, mMax);
                tieneMesh = true;
            }

            bool tieneCol = false;
            glm::vec3 cMin(0.0f), cMax(0.0f);
            if (cubeCol) {
                const float* he = cubeCol->getHalfExtents();
                Transform cg = cubeCol->getGlobalTransform();
                const glm::vec3 cen(cg.getTranslatef()[0], cg.getTranslatef()[1], cg.getTranslatef()[2]);
                const glm::vec3 half(std::fabs(he[0]), std::fabs(he[1]), std::fabs(he[2]));
                cMin = cen - half;
                cMax = cen + half;
                item["colliderType"] = "CubeCollider";
                item["colliderBounds"] = aabb3dJson(cMin, cMax);
                tieneCol = true;
            } else if (sphereCol) {
                const float rad = std::fabs(sphereCol->getRadio());
                Transform cg = sphereCol->getGlobalTransform();
                const glm::vec3 cen(cg.getTranslatef()[0], cg.getTranslatef()[1], cg.getTranslatef()[2]);
                cMin = cen - glm::vec3(rad);
                cMax = cen + glm::vec3(rad);
                item["colliderType"] = "EsfereCollider";
                item["colliderBounds"] = aabb3dJson(cMin, cMax);
                tieneCol = true;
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

}  // namespace funshi
