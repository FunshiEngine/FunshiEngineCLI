/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Renderizado 2D por software (headless a PNG) y simulación de scripts por frames.
#include "Comandos/Escena/ComandosEscenaCamara.h"
#include "Comandos/Escena/ComandosEscenaInspeccion.h"
#include "Comandos/Escena/ComandosEscenaRender3D.h"

#include <Assets/AssetPath.h>
#include <Behaviour/IScriptBehaviour.h>
#include <Behaviour/Reflection/BehaviourReflection.h>
#include <Behaviour/ScriptGameObject.h>
#include <Behaviour/ScriptRuntime.h>
#include <Configuracion/ProjectPaths.h>
#include <Input/InputScripts.h>
#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <stb_image/stb_image.h>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include <funshi_assets/ImagenesAsset.h>
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct TexturaCpu {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

const TexturaCpu* cargarTexturaCpu(const std::string& ruta,
                                   std::unordered_map<std::string, TexturaCpu>& cache) {
    if (ruta.empty()) return nullptr;
    auto it = cache.find(ruta);
    if (it != cache.end()) return it->second.rgba.empty() ? nullptr : &it->second;

    TexturaCpu tex;
    std::ifstream in(ruta, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
    if (!bytes.empty()) {
        int w = 0, h = 0, ch = 0;
        unsigned char* data = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &ch, 4);
        if (data) {
            tex.width = w;
            tex.height = h;
            tex.rgba.assign(data, data + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
            stbi_image_free(data);
        }
    }
    auto [pos, _] = cache.emplace(ruta, std::move(tex));
    return pos->second.rgba.empty() ? nullptr : &pos->second;
}

void muestrearTextura(const TexturaCpu& tex, float u, float v, bool cercano, float outRgba[4]) {
    const float uc = std::clamp(u, 0.0f, 1.0f);
    const float vc = std::clamp(v, 0.0f, 1.0f);
    const auto leer = [&](int x, int y, float dst[4]) {
        const int cx = std::clamp(x, 0, tex.width - 1);
        const int cy = std::clamp(y, 0, tex.height - 1);
        const std::uint8_t* p = &tex.rgba[(static_cast<std::size_t>(cy) * static_cast<std::size_t>(tex.width) +
                                           static_cast<std::size_t>(cx)) * 4];
        dst[0] = p[0] / 255.0f;
        dst[1] = p[1] / 255.0f;
        dst[2] = p[2] / 255.0f;
        dst[3] = p[3] / 255.0f;
    };
    if (cercano) {
        const int tx = static_cast<int>(std::floor(uc * static_cast<float>(tex.width)));
        const int ty = static_cast<int>(std::floor(vc * static_cast<float>(tex.height)));
        leer(tx, ty, outRgba);
        return;
    }
    const float fx = uc * static_cast<float>(tex.width) - 0.5f;
    const float fy = vc * static_cast<float>(tex.height) - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    float c00[4], c10[4], c01[4], c11[4];
    leer(x0, y0, c00);
    leer(x0 + 1, y0, c10);
    leer(x0, y0 + 1, c01);
    leer(x0 + 1, y0 + 1, c11);
    for (int i = 0; i < 4; ++i) {
        const float top = c00[i] + (c10[i] - c00[i]) * tx;
        const float bot = c01[i] + (c11[i] - c01[i]) * tx;
        outRgba[i] = top + (bot - top) * ty;
    }
}

struct CapturaCoutGuard {
    std::ostringstream buffer;
    std::streambuf* previo = nullptr;
    CapturaCoutGuard() : previo(std::cout.rdbuf(buffer.rdbuf())) {}
    ~CapturaCoutGuard() {
        if (previo) std::cout.rdbuf(previo);
    }
};

}  // namespace

bool renderizarEscena2DPng(SceneRegistry& registro, const ViewportEscena& vp,
                           const fs::path& destino, const float fondoRgba[4],
                           int& spritesDibujados, std::string& error) {
    spritesDibujados = 0;
    const int W = vp.widthPx;
    const int H = vp.heightPx;
    std::vector<float> fb(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 4, 0.0f);
    for (int i = 0; i < W * H; ++i) {
        fb[static_cast<std::size_t>(i) * 4 + 0] = fondoRgba[0];
        fb[static_cast<std::size_t>(i) * 4 + 1] = fondoRgba[1];
        fb[static_cast<std::size_t>(i) * 4 + 2] = fondoRgba[2];
        fb[static_cast<std::size_t>(i) * 4 + 3] = 1.0f;
    }

    struct EntradaSprite {
        SpriteRenderer* sprite = nullptr;
        float px = 0, py = 0, pz = 0;
        float effW = 1, effH = 1;
        float cosA = 1, sinA = 0;
    };
    std::vector<EntradaSprite> entradas;

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            auto* sp = obj->getComponent<SpriteRenderer>();
            if (!sp) continue;
            Transform* t = obj->getGlobalTransform();
            if (!t) continue;
            const float effW = t->getScalef()[0] * sp->getTamano()[0];
            const float effH = t->getScalef()[1] * sp->getTamano()[1];
            if (std::fabs(effW) <= 1e-5f || std::fabs(effH) <= 1e-5f) continue;

            const float angDeg = t->getRotatef()[0];
            const float az = t->getRotatef()[3];
            const double rad = (std::fabs(az) > 0.5f) ? (angDeg * (az >= 0.0f ? 1.0 : -1.0) * kPi / 180.0) : 0.0;
            EntradaSprite e;
            e.sprite = sp;
            e.px = t->getTranslatef()[0];
            e.py = t->getTranslatef()[1];
            e.pz = t->getTranslatef()[2];
            e.effW = effW;
            e.effH = effH;
            e.cosA = static_cast<float>(std::cos(rad));
            e.sinA = static_cast<float>(std::sin(rad));
            entradas.push_back(e);
        }
    }

    std::stable_sort(entradas.begin(), entradas.end(),
                     [](const EntradaSprite& a, const EntradaSprite& b) { return a.pz < b.pz; });

    std::unordered_map<std::string, TexturaCpu> cacheTex;
    const float worldW = vp.maxX - vp.minX;
    const float worldH = vp.maxY - vp.minY;

    for (const EntradaSprite& e : entradas) {
        const float absW = std::fabs(e.effW);
        const float absH = std::fabs(e.effH);
        const float halfW = 0.5f * (absW * std::fabs(e.cosA) + absH * std::fabs(e.sinA));
        const float halfH = 0.5f * (absW * std::fabs(e.sinA) + absH * std::fabs(e.cosA));
        if (e.px + halfW < vp.minX || e.px - halfW > vp.maxX ||
            e.py + halfH < vp.minY || e.py - halfH > vp.maxY) {
            continue;
        }

        const int x0 = std::max(0, static_cast<int>(std::floor(((e.px - halfW) - vp.minX) / worldW * W)));
        const int x1 = std::min(W - 1, static_cast<int>(std::ceil(((e.px + halfW) - vp.minX) / worldW * W)));
        const int y0 = std::max(0, static_cast<int>(std::floor((vp.maxY - (e.py + halfH)) / worldH * H)));
        const int y1 = std::min(H - 1, static_cast<int>(std::ceil((vp.maxY - (e.py - halfH)) / worldH * H)));

        const TexturaCpu* tex = cargarTexturaCpu(e.sprite->getRutaTextura(), cacheTex);
        const float* tint = e.sprite->getTint();
        const float* uv = e.sprite->getUvRect();
        const float u0 = e.sprite->getFlipX() ? uv[2] : uv[0];
        const float u1 = e.sprite->getFlipX() ? uv[0] : uv[2];
        const float v0 = uv[1];
        const float v1 = uv[3];
        const bool cercano = e.sprite->getFiltroCercano();

        for (int py = y0; py <= y1; ++py) {
            const float wy = vp.maxY - ((static_cast<float>(py) + 0.5f) / static_cast<float>(H)) * worldH;
            const float dy = wy - e.py;
            for (int px = x0; px <= x1; ++px) {
                const float wx = vp.minX + ((static_cast<float>(px) + 0.5f) / static_cast<float>(W)) * worldW;
                const float dx = wx - e.px;
                // Rotación inversa para llevar al espacio local del quad [-0.5, 0.5]^2.
                const float lx = (dx * e.cosA + dy * e.sinA) / e.effW;
                const float ly = (-dx * e.sinA + dy * e.cosA) / e.effH;
                if (lx < -0.5f || lx > 0.5f || ly < -0.5f || ly > 0.5f) continue;

                float rgba[4] = {tint[0], tint[1], tint[2], tint[3]};
                if (tex) {
                    const float au = lx + 0.5f;
                    const float av = ly + 0.5f;  // igual que Primitivas2D::quad (v=0 abajo, v=1 arriba)
                    const float su = u0 + (u1 - u0) * au;
                    const float sv = v0 + (v1 - v0) * av;
                    float sample[4];
                    muestrearTextura(*tex, su, sv, cercano, sample);
                    for (int k = 0; k < 4; ++k) rgba[k] *= sample[k];
                }
                if (rgba[3] <= 0.0001f) continue;

                const float a = std::clamp(rgba[3], 0.0f, 1.0f);
                const float invA = 1.0f - a;
                float* dst = &fb[(static_cast<std::size_t>(py) * static_cast<std::size_t>(W) +
                                  static_cast<std::size_t>(px)) * 4];
                dst[0] = rgba[0] * a + dst[0] * invA;
                dst[1] = rgba[1] * a + dst[1] * invA;
                dst[2] = rgba[2] * a + dst[2] * invA;
                dst[3] = 1.0f;
            }
        }
        ++spritesDibujados;
    }

    std::vector<std::uint8_t> pixeles(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 4);
    for (std::size_t i = 0; i < pixeles.size(); ++i) {
        pixeles[i] = static_cast<std::uint8_t>(std::lround(std::clamp(fb[i], 0.0f, 1.0f) * 255.0f));
    }
    return recursos::guardarPngRgba(destino, W, H, pixeles.data(), error);
}

ResultadoComando escenaRender(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"output", false, nlohmann::json::value_t::string},
                            {"mode", false, nlohmann::json::value_t::string},
                            {"width", false, nlohmann::json::value_t::number_unsigned},
                            {"height", false, nlohmann::json::value_t::number_unsigned},
                            {"fov", false, nlohmann::json::value_t::number_float},
                            {"cameraId", false, nlohmann::json::value_t::number_integer},
                            {"orthoSize", false, nlohmann::json::value_t::number_float},
                            {"renderHud", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int w = std::clamp(static_cast<int>(argumentos.value("width", 640u)), 64, 1920);
    const int h = std::clamp(static_cast<int>(argumentos.value("height", 360u)), 64, 1080);
    float fondo[4] = {0.06f, 0.06f, 0.09f, 1.0f};
    if (argumentos.contains("background")) {
        recursos::ColorRgba c;
        if (!recursos::colorDesdeJson(argumentos["background"], c)) {
            registrarErrorUso("invalid_request", "background inválido");
            return ResultadoComando::fallo("invalid_request", "background debe ser [r,g,b,a] o nombre de color",
                                           codigosSalida::kErrorUso);
        }
        fondo[0] = c.r; fondo[1] = c.g; fondo[2] = c.b; fondo[3] = c.a;
    }

    fs::path salida = argumentos.contains("output") && !argumentos["output"].get<std::string>().empty()
                          ? fs::path(argumentos["output"].get<std::string>())
                          : (fs::path(ProjectPaths::directorioMemory(proyecto)) / "render_preview.png");
    if (salida.is_relative()) {
        salida = fs::path(ProjectPaths::directorioProyecto(proyecto)) / salida;
    }

    ContextoEscena contexto(proyecto);
    // camera=<id>|editor elige la camara; orthoSize la acerca o aleja sin
    // tocar la escena guardada (el render no guarda).
    int camaraElegida = argumentos.value("cameraId", -1);
    if (argumentos.contains("camera")) {
        std::string codigo;
        if (!camaraParaRender(contexto.registro(), proyecto, argumentos, camaraElegida, codigo, error)) {
            registrarErrorOperacional(codigo, error);
            return ResultadoComando::fallo(codigo, error, codigo == "invalid_request"
                                                              ? codigosSalida::kErrorUso
                                                              : codigosSalida::kRecursoNoEncontrado);
        }
    }
    const float orthoPedido = static_cast<float>(argumentos.value("orthoSize", 0.0));
    if (argumentos.contains("orthoSize") && orthoPedido <= 0.0f) {
        registrarErrorUso("invalid_request", "orthoSize tiene que ser mayor que 0");
        return ResultadoComando::fallo("invalid_request", "orthoSize tiene que ser mayor que 0",
                                       codigosSalida::kErrorUso);
    }
    if (orthoPedido > 0.0f && camaraElegida <= 0) {
        // Sin camera, orthoSize va a la camara activa del proyecto.
        std::string codigo;
        camaraParaRender(contexto.registro(), proyecto, {{"camera", "editor"}}, camaraElegida, codigo, error);
    }
    if (orthoPedido > 0.0f && camaraElegida > 0) {
        if (GameObject* o = findObjectById(&contexto.registro(), camaraElegida))
            if (auto* cam = o->getComponent<CameraComponent>()) cam->setOrthoSize(orthoPedido);
    }
    const std::string modo = argumentos.value("mode", std::string("auto"));
    const bool tieneCamLibre = argumentos.contains("cameraPos") && argumentos["cameraPos"].is_array() &&
                               argumentos["cameraPos"].size() >= 3;
    const bool es3D = (modo == "3d") ||
                      (modo != "2d" && (tieneCamLibre || escenaTieneContenido3D(contexto.registro())));

    if (es3D) {
        OpcionesRender3D op;
        op.width = w;
        op.height = h;
        op.fov = static_cast<float>(argumentos.value("fov", 70.0));
        op.cameraId = camaraElegida;
        op.dibujarHud = argumentos.value("renderHud", !tieneCamLibre);
        op.fondo[0] = fondo[0]; op.fondo[1] = fondo[1]; op.fondo[2] = fondo[2];
        if (tieneCamLibre) {
            op.usarCamaraLibre = true;
            for (int i = 0; i < 3; ++i) op.camPos[i] = static_cast<float>(argumentos["cameraPos"][i].get<double>());
            if (argumentos.contains("lookAt") && argumentos["lookAt"].is_array() && argumentos["lookAt"].size() >= 3) {
                for (int i = 0; i < 3; ++i) op.lookAt[i] = static_cast<float>(argumentos["lookAt"][i].get<double>());
            }
            if (argumentos.contains("up") && argumentos["up"].is_array() && argumentos["up"].size() >= 3) {
                for (int i = 0; i < 3; ++i) op.up[i] = static_cast<float>(argumentos["up"][i].get<double>());
            }
        }
        ResumenRender3D res;
        if (!renderizarEscena3DPng(contexto.registro(), op, salida, res, error)) {
            registrarErrorOperacional("render_failed", error);
            return ResultadoComando::fallo("render_failed", error, codigosSalida::kFalloEscritura);
        }
        return ResultadoComando::exito({
            {"project", proyecto},
            {"mode", "3d"},
            {"output", AssetPath::normalize(salida.string())},
            {"width", w},
            {"height", h},
            {"objectsDrawn", res.objetosDibujados},
            {"trianglesDrawn", res.triangulosDibujados},
            {"hudWidgetsDrawn", res.widgetsHudDibujados},
            {"skybox", res.usoSkybox},
            {"fog", res.usoNiebla},
            {"camera", {
                {"pos", {res.camPos[0], res.camPos[1], res.camPos[2]}},
                {"forward", {res.camForward[0], res.camForward[1], res.camForward[2]}},
                {"fov", res.fov},
            }},
        });
    }

    const ViewportEscena vp = calcularViewportEscena(contexto.registro(), proyecto, w, h, camaraElegida, orthoPedido);
    int dibujados = 0;
    if (!renderizarEscena2DPng(contexto.registro(), vp, salida, fondo, dibujados, error)) {
        registrarErrorOperacional("render_failed", error);
        return ResultadoComando::fallo("render_failed", error, codigosSalida::kFalloEscritura);
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"mode", "2d"},
        {"output", AssetPath::normalize(salida.string())},
        {"width", w},
        {"height", h},
        {"spritesDrawn", dibujados},
        {"viewport", viewportAJson(vp)},
    });
}

ResultadoComando escenaRender3D(const nlohmann::json& argumentosIn) {
    nlohmann::json args = argumentosIn;
    args["mode"] = "3d";
    return escenaRender(args);
}

ResultadoComando escenaSimular(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"frames", false, nlohmann::json::value_t::number_unsigned},
                            {"dt", false, nlohmann::json::value_t::number_float},
                            {"keys", false, nlohmann::json::value_t::array},
                            {"renderOutput", false, nlohmann::json::value_t::string},
                            {"renderWidth", false, nlohmann::json::value_t::number_unsigned},
                            {"renderHeight", false, nlohmann::json::value_t::number_unsigned}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int frames = std::clamp(static_cast<int>(argumentos.value("frames", 60u)), 1, 600);
    const float dt = std::clamp(static_cast<float>(argumentos.value("dt", 1.0 / 60.0)), 0.001f, 0.1f);

    ContextoEscena contexto(proyecto);
    SceneRegistry& registro = contexto.registro();
    InputScripts input;
    MotorScript::inyectarServiciosScript(nullptr, &registro, &input);

    struct InstanciaScript {
        GameObject* owner = nullptr;
        ComportamientoCargado comp;
    };
    std::vector<InstanciaScript> activos;
    nlohmann::json erroresCarga = nlohmann::json::array();

    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            auto* comps = obj->getComponents();
            if (!comps || comps->isEmpty()) continue;
            for (auto* cp = comps->first(); cp != nullptr; cp = (cp != comps->last()) ? comps->next(cp) : nullptr) {
                auto* sc = dynamic_cast<Script*>(cp->getElement());
                if (!sc || sc->getPath().empty()) continue;
                InstanciaScript inst;
                inst.owner = obj;
                const std::string clase = sc->getNameClass().empty() ? AssetPath::basename(sc->getPath()) : sc->getNameClass();
                std::string errComp;
                if (ScriptRuntime::compilarYCargar(sc->getPath(), clase, inst.comp, errComp)) {
                    if (inst.comp.lenguaje == "cpp" && inst.comp.instancia) {
                        static_cast<IScriptBehaviour*>(inst.comp.instancia)->servicios =
                            MotorScript::tablaServicios();
                    }
                    if (!inst.comp.campos.empty() && !sc->obtenerValores().empty()) {
                        const auto iniciales = ScriptRuntime::extraer(inst.comp);
                        const auto alineados = ReflejoScripts::alinearValores(
                            sc->obtenerValores(), inst.comp.campos, iniciales);
                        ScriptRuntime::inyectar(inst.comp, alineados);
                    }
                    activos.push_back(std::move(inst));
                } else {
                    erroresCarga.push_back({{"id", obj->getId()}, {"script", sc->getPath()}, {"error", errComp}});
                }
            }
        }
    }

    std::vector<std::string> consolaLineas;
    {
        CapturaCoutGuard captura;
        for (auto& inst : activos) ScriptRuntime::llamarInicio(inst.comp, inst.owner);
        MotorScript::procesarPeticionesObjetos();

        if (argumentos.contains("keys")) {
            for (const auto& k : argumentos["keys"]) {
                if (!k.is_string()) continue;
                const int code = InputScripts::codigoDe(k.get<std::string>());
                if (code >= 0) input.onKey(code, 1);
            }
        }

        for (int f = 0; f < frames; ++f) {
            for (auto& inst : activos) {
                if (inst.owner && inst.owner->estaActivoEnJerarquia()) {
                    ScriptRuntime::llamarActualizar(inst.comp, inst.owner, dt);
                }
            }
            MotorScript::procesarPeticionesObjetos();
            input.avanzarFrame();
        }

        std::istringstream iss(captura.buffer.str());
        for (std::string linea; std::getline(iss, linea);) {
            if (!linea.empty()) consolaLineas.push_back(std::move(linea));
        }
    }

    const int rw = std::clamp(static_cast<int>(argumentos.value("renderWidth", 640u)), 64, 1920);
    const int rh = std::clamp(static_cast<int>(argumentos.value("renderHeight", 360u)), 64, 1080);
    const ViewportEscena vp = calcularViewportEscena(registro, proyecto, rw, rh);
    const nlohmann::json bounds = medirBoundsEscena(registro, vp, -1, false, true);

    std::string renderSalida;
    if (argumentos.contains("renderOutput") && !argumentos["renderOutput"].get<std::string>().empty()) {
        fs::path destino(argumentos["renderOutput"].get<std::string>());
        if (destino.is_relative()) destino = fs::path(ProjectPaths::directorioProyecto(proyecto)) / destino;
        std::string errRender;
        if (escenaTieneContenido3D(registro)) {
            OpcionesRender3D op3d;
            op3d.width = rw;
            op3d.height = rh;
            op3d.dibujarHud = true;
            ResumenRender3D res3d;
            if (renderizarEscena3DPng(registro, op3d, destino, res3d, errRender)) {
                renderSalida = AssetPath::normalize(destino.string());
            }
        } else {
            const float fondo[4] = {0.06f, 0.06f, 0.09f, 1.0f};
            int dibujados = 0;
            if (renderizarEscena2DPng(registro, vp, destino, fondo, dibujados, errRender)) {
                renderSalida = AssetPath::normalize(destino.string());
            }
        }
    }

    {
        CapturaCoutGuard capturaStop;
        for (auto& inst : activos) {
            ScriptRuntime::llamarDetener(inst.comp, inst.owner);
            ScriptRuntime::descargar(inst.comp, inst.owner);
        }
    }
    MotorScript::inyectarServiciosScript(nullptr, nullptr, nullptr);

    nlohmann::json out = {
        {"project", proyecto},
        {"framesRun", frames},
        {"dt", dt},
        {"scriptsLoaded", static_cast<int>(activos.size())},
        {"scriptsFailed", static_cast<int>(erroresCarga.size())},
        {"errors", std::move(erroresCarga)},
        {"consoleOutput", std::move(consolaLineas)},
        {"warningCount", bounds["warningCount"]},
        {"warnings", bounds["objects"]},
    };
    if (!renderSalida.empty()) out["renderOutput"] = renderSalida;
    return ResultadoComando::exito(std::move(out));
}

}  // namespace funshi
