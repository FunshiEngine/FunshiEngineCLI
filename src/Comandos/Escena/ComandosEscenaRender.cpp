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
#include <Audio/AudioEngine.h>
#include <Audio/IAudioBackend.h>
#include <Audio/IMusicaBackend.h>
#include <Behaviour/AvisosEscenaScript.h>
#include <Behaviour/DatosPartida.h>
#include <Behaviour/IScriptBehaviour.h>
#include <Behaviour/Reflection/BehaviourReflection.h>
#include <Behaviour/ScriptGameObject.h>
#include <Behaviour/ScriptRuntime.h>
#include <Configuracion/ProjectPaths.h>
#include <Hilos/TareasScript.h>
#include <Input/InputScripts.h>
#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Colliders/Collider.h>
#include <Objetos/Componentes/Efectos/EmisorParticulas.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfazGrafica.h>
#include <Objetos/Componentes/Juego2D/Animador2D.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Objetos/Componentes/RigidBody/RigidBody.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Particulas/SistemaParticulas.h>
#include <Scenes/Indice/IndiceEscenas.h>
#include <Scenes/Juego/RecolectorCanvas.h>
#include <UI/EntradaUI.h>
#include <UI/SistemaUI.h>
#include <stb_image/stb_image.h>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include <Configuracion/EditorConfig.h>
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include <funshi_assets/ImagenesAsset.h>
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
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

template <class T, class = void>
struct TienePunterosEntradaUI : std::false_type {};

template <class T>
struct TienePunterosEntradaUI<T, std::void_t<decltype(std::declval<T&>().punteros)>> : std::true_type {};

template <class T>
void agregarPunteroEntradaUI(T& entrada, int id, float x, float y, bool pulsado, bool clic) {
    if constexpr (TienePunterosEntradaUI<T>::value) {
        using Elem = typename decltype(entrada.punteros)::value_type;
        Elem p{};
        p.id = id;
        p.posicion = {x, y};
        p.pulsado = pulsado;
        p.clic = clic;
        entrada.punteros.push_back(p);
    } else {
        (void)entrada;
        (void)id;
        (void)x;
        (void)y;
        (void)pulsado;
        (void)clic;
    }
}

// Backend de audio headless para scene.simulate: no requiere hardware pero
// implementa IAudioBackend e IMusicaBackend para que GestorMusica reporte
// fielmente musicPlaying y activeMusic (incluyendo fundidos y bucle).
class BackendAudioSimulado final : public IAudioBackend, public IMusicaBackend {
public:
    bool iniciar() override { return true; }
    void cerrar() override { pistas_.clear(); }
    int reproducirArchivo(const std::string&, float, bool,
                          const float* = nullptr) override {
        return ++sigSfx_;
    }
    void detener(int) override {}
    void detenerTodo() override {}
    void setVolumenMaestro(float) override {}
    void despachar(float) override {}
    void setPosicionSonido(int, float, float, float) override {}
    void setListenerPosition(float, float, float) override {}

    IMusicaBackend* backendMusica() override { return this; }

    int abrirPista(const std::string& ruta) override {
        if (ruta.empty()) return 0;
        const int id = ++sigPista_;
        pistas_[id] = Pista{ruta, 0.0f, false, false};
        return id;
    }
    void cerrarPista(int id) override { pistas_.erase(id); }
    bool reproducirPista(int id, float volumen) override {
        auto it = pistas_.find(id);
        if (it == pistas_.end()) return false;
        it->second.sonando = true;
        it->second.volumen = volumen;
        return true;
    }
    void detenerPista(int id) override {
        auto it = pistas_.find(id);
        if (it != pistas_.end()) it->second.sonando = false;
    }
    void volumenPista(int id, float volumen) override {
        auto it = pistas_.find(id);
        if (it != pistas_.end()) it->second.volumen = volumen;
    }
    void fijarBuclePista(int id, bool bucle) override {
        auto it = pistas_.find(id);
        if (it != pistas_.end()) it->second.bucle = bucle;
    }
    void volumenBus(float) override {}
    void silenciarBus(bool) override {}
    EstadoPista estadoPista(int id) override {
        auto it = pistas_.find(id);
        if (it == pistas_.end() || !it->second.sonando) return EstadoPista::Detenida;
        return EstadoPista::Reproduciendo;
    }
    float posicionPista(int) override { return 0.0f; }
    float duracionPista(int) override { return 120.0f; }

private:
    struct Pista {
        std::string ruta;
        float volumen = 0.0f;
        bool sonando = false;
        bool bucle = false;
    };
    int sigSfx_ = 0;
    int sigPista_ = 0;
    std::unordered_map<int, Pista> pistas_;
};

template <class T, class = void>
struct TieneMusicaActualAudio : std::false_type {};

template <class T>
struct TieneMusicaActualAudio<T, std::void_t<decltype(std::declval<const T&>().musicaActual())>>
    : std::true_type {};

template <class T>
std::string obtenerMusicaActualAudio(const T& audio) {
    if constexpr (TieneMusicaActualAudio<T>::value) {
        return audio.musicaActual();
    } else {
        (void)audio;
        return std::string();
    }
}

template <class T, class = void>
struct TieneFalloRuntimeComp : std::false_type {};

template <class T>
struct TieneFalloRuntimeComp<T, std::void_t<decltype(std::declval<const T&>().falloRuntime)>>
    : std::true_type {};

template <class T>
bool extraerFalloRuntimeComp(const T& comp, std::string& callback, std::string& error) {
    if constexpr (TieneFalloRuntimeComp<T>::value) {
        if (!comp.falloRuntime) return false;
        callback = comp.callbackFallido;
        error = comp.errorRuntime;
        return true;
    } else {
        (void)comp;
        (void)callback;
        (void)error;
        return false;
    }
}

struct TransicionEscenaSim {
    int frame = 0;
    std::string from;
    std::string fromId;
    std::string to;
    std::string toId;
    std::string type;
};

struct GuardSaveSimulacion {
    bool restaurarEnv = false;
    bool habiaEnv = false;
    std::string valorPrevio;
    fs::path dirTemporal;

    GuardSaveSimulacion(const std::string& proyecto, const std::string& saveDirExplicito,
                        bool aislar) {
        ProjectPaths::fijarNombreJuegoActual(proyecto);
        if (const char* prev = std::getenv("FUNSHI_SAVE_DIR")) {
            habiaEnv = true;
            valorPrevio = prev;
        }
        std::string objetivo;
        if (!saveDirExplicito.empty()) {
            objetivo = saveDirExplicito;
        } else if (aislar) {
            static std::atomic<std::uint64_t> seq{1};
            std::error_code ec;
            dirTemporal = fs::temp_directory_path(ec) /
                          ("funshi_sim_save_" + std::to_string(seq.fetch_add(1)));
            fs::create_directories(dirTemporal, ec);
            objetivo = dirTemporal.u8string();
        }
        if (!objetivo.empty()) {
            restaurarEnv = true;
#ifdef _WIN32
            _putenv_s("FUNSHI_SAVE_DIR", objetivo.c_str());
#else
            setenv("FUNSHI_SAVE_DIR", objetivo.c_str(), 1);
#endif
        }
    }

    ~GuardSaveSimulacion() {
        ProjectPaths::fijarNombreJuegoActual("");
        if (restaurarEnv) {
#ifdef _WIN32
            _putenv_s("FUNSHI_SAVE_DIR", habiaEnv ? valorPrevio.c_str() : "");
#else
            if (habiaEnv) setenv("FUNSHI_SAVE_DIR", valorPrevio.c_str(), 1);
            else unsetenv("FUNSHI_SAVE_DIR");
#endif
        }
        if (!dirTemporal.empty()) {
            std::error_code ec;
            fs::remove_all(dirTemporal, ec);
        }
    }

    GuardSaveSimulacion(const GuardSaveSimulacion&) = delete;
    GuardSaveSimulacion& operator=(const GuardSaveSimulacion&) = delete;
};

struct PersistenteUnicoSim {
    std::string clave;
    GameObject* objeto = nullptr;
    std::string escenaOrigenId;
    int idOriginal = -1;
    std::string nombreOriginal;
    bool reemplazarCopiasPorNombre = false;
};

struct SimuladorEscenasHeadless {
    std::string proyecto;
    IndiceEscenas::Indice indice;
    SceneRegistry* registroActual = nullptr;
    EditorController* editorActual = nullptr;
    std::string actualId;
    std::string actualNombre;
    int actualIndice = -1;
    std::string pendienteId;
    bool recargarPendiente = false;
    std::vector<std::string> transiciones;
    std::vector<TransicionEscenaSim> historial;
    std::vector<GameObject*> objetosALlevar;
    std::vector<GameObject*> objetosPersistentes;
    std::vector<PersistenteUnicoSim> persistentesUnicos;

    void actualizarActual(const std::string& id) {
        actualId = id;
        actualNombre.clear();
        actualIndice = -1;
        for (std::size_t i = 0; i < indice.escenas.size(); ++i) {
            if (indice.escenas[i].id == id) {
                actualNombre = indice.escenas[i].nombre;
                actualIndice = static_cast<int>(i);
                break;
            }
        }
    }

    const IndiceEscenas::Entrada* buscar(const char* nombreOId) const {
        if (!nombreOId || !*nombreOId) return nullptr;
        const std::string clave(nombreOId);
        if (const auto* e = IndiceEscenas::buscarPorId(indice, clave)) return e;
        return IndiceEscenas::buscarPorNombre(indice, clave);
    }

    bool llevarObjeto(GameObject* obj) {
        if (!registroActual || !obj || obj == registroActual->getRoot() ||
            !registroActual->contains(obj))
            return false;
        if (std::find(objetosALlevar.begin(), objetosALlevar.end(), obj) ==
            objetosALlevar.end()) {
            objetosALlevar.push_back(obj);
        }
        return true;
    }

    bool mantenerObjeto(GameObject* obj, bool mantener) {
        if (!registroActual || !obj || obj == registroActual->getRoot() ||
            !registroActual->contains(obj))
            return false;
        auto it = std::find(objetosPersistentes.begin(), objetosPersistentes.end(), obj);
        if (mantener) {
            if (it == objetosPersistentes.end()) objetosPersistentes.push_back(obj);
        } else if (it != objetosPersistentes.end()) {
            objetosPersistentes.erase(it);
        }
        return true;
    }

    bool esPersistente(const GameObject* obj) const {
        return obj &&
               std::find(objetosPersistentes.begin(), objetosPersistentes.end(), obj) !=
                   objetosPersistentes.end();
    }

    bool mantenerUnico(GameObject* obj, const char* clave, bool reemplazarPorNombre) {
        if (!registroActual || !obj || obj == registroActual->getRoot() ||
            !registroActual->contains(obj) || !clave || !*clave)
            return false;
        persistentesUnicos.erase(
            std::remove_if(persistentesUnicos.begin(), persistentesUnicos.end(),
                           [this](const PersistenteUnicoSim& u) {
                               return !u.objeto || !registroActual->contains(u.objeto);
                           }),
            persistentesUnicos.end());
        for (PersistenteUnicoSim& u : persistentesUnicos) {
            if (u.clave == clave) {
                if (u.objeto == obj) {
                    mantenerObjeto(obj, true);
                    if (reemplazarPorNombre) {
                        u.reemplazarCopiasPorNombre = true;
                        if (u.nombreOriginal.empty()) u.nombreOriginal = obj->getName();
                    }
                    return true;
                }
                obj->setState(false);
                if (const auto* srv = MotorScript::tablaServicios()) {
                    srv->destruirObjeto(obj);
                }
                return false;
            }
        }
        if (!mantenerObjeto(obj, true)) return false;
        PersistenteUnicoSim reg;
        reg.clave = clave;
        reg.objeto = obj;
        reg.escenaOrigenId = actualId;
        reg.idOriginal = obj->getId();
        reg.nombreOriginal = obj->getName();
        reg.reemplazarCopiasPorNombre = reemplazarPorNombre;
        persistentesUnicos.push_back(std::move(reg));
        return true;
    }
};

struct EstadoWidgetSim {
    bool encontrado = false;
    bool visible = false;
    std::string texto;
};

TextoUI* textoDeElementoSim(GameObject& elemento, int profundidad = 0) {
    if (auto* t = elemento.getComponent<TextoUI>()) return t;
    if (profundidad > 8) return nullptr;
    for (Entity* e : elemento.getChildEntities()) {
        if (auto* hijo = dynamic_cast<GameObject*>(e)) {
            if (TextoUI* t = textoDeElementoSim(*hijo, profundidad + 1)) return t;
        }
    }
    return nullptr;
}

EstadoWidgetSim consultarWidgetEnEscena(SceneRegistry& reg, const std::string& widgetId) {
    EstadoWidgetSim res;
    auto* objs = reg.getGameObjects();
    if (!objs || objs->isEmpty() || widgetId.empty()) return res;

    // 1. Buscar en jerarquias Canvas (RecolectorCanvas::elementoPorNombre visita inactivos).
    EstadoWidgetSim respaldoInactivo;
    for (auto* p = objs->first(); p != nullptr;
         p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj || !obj->getComponent<Canvas>()) continue;
        GameObject* elem = RecolectorCanvas::elementoPorNombre(*obj, widgetId.c_str());
        if (!elem) continue;
        EstadoWidgetSim cand;
        cand.encontrado = true;
        cand.visible = elem->estaActivoEnJerarquia();
        if (TextoUI* t = textoDeElementoSim(*elem)) cand.texto = t->datos().texto;
        if (cand.visible) return cand;
        if (!respaldoInactivo.encontrado) respaldoInactivo = std::move(cand);
    }
    if (respaldoInactivo.encontrado) return respaldoInactivo;

    // 2. Respaldo en capas nativas de InterfazGrafica.
    for (auto* p = objs->first(); p != nullptr;
         p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj) continue;
        auto* ig = obj->getComponent<InterfazGrafica>();
        if (!ig) continue;
        const bool objActivo = obj->estaActivoEnJerarquia() && ig->estaActiva();
        for (const CapaInterfaz& capa : ig->capas()) {
            if (capa.tipo != TipoCapaInterfaz::Nativa) continue;
            for (const WidgetUI& w : capa.lienzoNativo.widgets()) {
                if (w.id != widgetId) continue;
                EstadoWidgetSim cand;
                cand.encontrado = true;
                cand.visible = objActivo && capa.activa && w.visible;
                cand.texto = w.texto;
                if (cand.visible) return cand;
                if (!respaldoInactivo.encontrado) respaldoInactivo = std::move(cand);
            }
        }
    }
    return respaldoInactivo;
}

void recolectarObjetosSubarbolSim(GameObject* nodo, std::unordered_set<GameObject*>& out) {
    if (!nodo) return;
    out.insert(nodo);
    for (Entity* e : nodo->getChildEntities()) {
        if (auto* hijo = dynamic_cast<GameObject*>(e)) {
            recolectarObjetosSubarbolSim(hijo, out);
        }
    }
}

bool esDescendienteDeAlgunoSim(const GameObject* candidato,
                               const std::vector<GameObject*>& raices) {
    const Entity* padre = candidato ? candidato->getParentEntity() : nullptr;
    while (padre) {
        for (const GameObject* r : raices) {
            if (padre == r) return true;
        }
        padre = padre->getParentEntity();
    }
    return false;
}

nlohmann::json datosPartidaAJson() {
    nlohmann::json out = nlohmann::json::object();
    DatosPartida& dp = DatosPartida::global();
    for (const std::string& clave : dp.claves()) {
        switch (dp.tipo(clave)) {
            case DatosPartida::Tipo::Numero:
                out[clave] = dp.numero(clave);
                break;
            case DatosPartida::Tipo::Texto:
                out[clave] = dp.texto(clave);
                break;
            case DatosPartida::Tipo::Logico:
                out[clave] = dp.logico(clave);
                break;
            case DatosPartida::Tipo::Json: {
                const nlohmann::json parsed = nlohmann::json::parse(dp.json(clave), nullptr, false);
                out[clave] = parsed.is_discarded() ? nlohmann::json(dp.json(clave)) : parsed;
                break;
            }
            default:
                break;
        }
    }
    return out;
}

struct PunteroWidgetSim {
    std::string widget;
    int pointerId = 1;
    bool esFlanco = false;
};

void actualizarUiSimulada(SceneRegistry& registro, float rw, float rh,
                          const std::vector<PunteroWidgetSim>& punteros) {
    auto* objs = registro.getGameObjects();
    if (!objs || objs->isEmpty()) return;

    auto construirEntrada = [&](LienzoUI& lienzo) -> EntradaUI {
        EntradaUI entrada;
        const auto& widgets = lienzo.widgets();
        const auto& rects = lienzo.layout(rw, rh);
        const std::size_t n = (std::min)(widgets.size(), rects.size());
        bool primarioFijado = false;
        for (const PunteroWidgetSim& pw : punteros) {
            if (pw.widget.empty()) continue;
            for (std::size_t i = 0; i < n; ++i) {
                const WidgetUI& w = widgets[i];
                if (!w.visible || w.id != pw.widget) continue;
                const RectUI& r = rects[i];
                const float cx = r.x + r.ancho * 0.5f;
                const float cy = r.y + r.alto * 0.5f;
                if (!primarioFijado) {
                    entrada.posicion = {cx, cy};
                    entrada.botonIzquierdo = true;
                    entrada.clicIzquierdo = pw.esFlanco;
                    primarioFijado = true;
                }
                agregarPunteroEntradaUI(entrada, pw.pointerId, cx, cy, true, pw.esFlanco);
                break;
            }
        }
        return entrada;
    };

    for (auto* p = objs->first(); p != nullptr;
         p = (p != objs->last()) ? objs->next(p) : nullptr) {
        GameObject* obj = p->getElement();
        if (!obj || !obj->estaActivoEnJerarquia()) continue;
        if (auto* canvas = obj->getComponent<Canvas>()) {
            RecolectorCanvas::construir(*obj, rw, rh, canvas->lienzo());
            const EntradaUI entrada = construirEntrada(canvas->lienzo());
            canvas->sistema().actualizar(canvas->lienzo(), entrada);
        }
        if (auto* ig = obj->getComponent<InterfazGrafica>()) {
            if (ig->estaActiva()) {
                for (CapaInterfaz* capa : ig->capasActivasOrdenadas()) {
                    if (capa && capa->tipo == TipoCapaInterfaz::Nativa) {
                        const EntradaUI entrada = construirEntrada(capa->lienzoNativo);
                        capa->sistemaNativo.actualizar(capa->lienzoNativo, entrada);
                    }
                }
            }
        }
    }
}

}  // namespace

bool renderizarEscena2DPng(SceneRegistry& registro, const ViewportEscena& vp,
                           const fs::path& destino, const float fondoRgba[4],
                           int& spritesDibujados, std::string& error,
                           bool dibujarHud) {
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

    // Overlay HUD nativo (InterfazGrafica / Canvas) cuando dibujarHud=true.
    if (dibujarHud && objs && !objs->isEmpty()) {
        struct HudLienzo {
            float z = 0.0f;
            LienzoUI* lienzo = nullptr;
        };
        std::vector<HudLienzo> hudLienzos;
        for (auto* p = objs->first(); p != nullptr; p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            if (auto* ig = obj->getComponent<InterfazGrafica>()) {
                if (ig->estaActiva()) {
                    for (CapaInterfaz* capa : ig->capasActivasOrdenadas()) {
                        if (capa && capa->tipo == TipoCapaInterfaz::Nativa) {
                            hudLienzos.push_back({ig->getZ() + capa->zLocal, &capa->lienzoNativo});
                        }
                    }
                }
            }
            if (auto* canvas = obj->getComponent<Canvas>()) {
                RecolectorCanvas::construir(*obj, static_cast<float>(W), static_cast<float>(H),
                                            canvas->lienzo());
                hudLienzos.push_back({static_cast<float>(canvas->datos().orden), &canvas->lienzo()});
            }
        }
        std::stable_sort(hudLienzos.begin(), hudLienzos.end(),
                         [](const HudLienzo& a, const HudLienzo& b) { return a.z < b.z; });
        for (const HudLienzo& item : hudLienzos) {
            const auto& widgets = item.lienzo->widgets();
            const auto& rects = item.lienzo->layout(static_cast<float>(W), static_cast<float>(H));
            const std::size_t n = std::min(widgets.size(), rects.size());
            for (std::size_t i = 0; i < n; ++i) {
                const WidgetUI& w = widgets[i];
                if (!w.visible) continue;
                const RectUI& r = rects[i];
                const int rx0 = std::max(0, static_cast<int>(std::floor(r.x)));
                const int ry0 = std::max(0, static_cast<int>(std::floor(r.y)));
                const int rx1 = std::min(W - 1, static_cast<int>(std::ceil(r.x + r.ancho)) - 1);
                const int ry1 = std::min(H - 1, static_cast<int>(std::ceil(r.y + r.alto)) - 1);
                if (rx1 < rx0 || ry1 < ry0) continue;
                const ColorUI col = (w.tipo == TipoWidgetUI::Etiqueta && w.color.a <= 0.01f)
                                        ? ColorUI{w.colorTexto.r, w.colorTexto.g, w.colorTexto.b,
                                                  std::min(0.85f, w.colorTexto.a)}
                                        : w.color;
                const float a = std::clamp(col.a, 0.0f, 1.0f);
                if (a <= 0.001f) continue;
                const float invA = 1.0f - a;
                for (int py = ry0; py <= ry1; ++py) {
                    for (int px = rx0; px <= rx1; ++px) {
                        float* dst = &fb[(static_cast<std::size_t>(py) * static_cast<std::size_t>(W) +
                                          static_cast<std::size_t>(px)) * 4];
                        dst[0] = col.r * a + dst[0] * invA;
                        dst[1] = col.g * a + dst[1] * invA;
                        dst[2] = col.b * a + dst[2] * invA;
                        dst[3] = 1.0f;
                    }
                }
            }
        }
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
                            {"renderHud", false, nlohmann::json::value_t::boolean},
                            {"showColliders", false, nlohmann::json::value_t::boolean}},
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
        op.mostrarColliders = argumentos.value("showColliders", false);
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
            {"collidersDrawn", res.collidersDibujados},
            {"skybox", res.usoSkybox},
            {"fog", res.usoNiebla},
            {"skippedModels", res.modelosOmitidos},
            {"camera", {
                {"pos", {res.camPos[0], res.camPos[1], res.camPos[2]}},
                {"forward", {res.camForward[0], res.camForward[1], res.camForward[2]}},
                {"fov", res.fov},
            }},
        });
    }

    const ViewportEscena vp = calcularViewportEscena(contexto.registro(), proyecto, w, h, camaraElegida, orthoPedido);
    int dibujados = 0;
    const bool dibujarHud2d = argumentos.value("renderHud", false);
    if (!renderizarEscena2DPng(contexto.registro(), vp, salida, fondo, dibujados, error, dibujarHud2d)) {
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
                            {"inputs", false, nlohmann::json::value_t::array},
                            {"inputsTimeline", false, nlohmann::json::value_t::array},
                            {"includeUI", false, nlohmann::json::value_t::boolean},
                            {"renderHud", false, nlohmann::json::value_t::boolean},
                            {"advanceAnimators", false, nlohmann::json::value_t::boolean},
                            {"stepPhysics", false, nlohmann::json::value_t::boolean},
                            {"runScripts", false, nlohmann::json::value_t::boolean},
                            {"expect", false, nlohmann::json::value_t::object},
                            {"inspect", false, nlohmann::json::value_t::array},
                            {"captureFrames", false, nlohmann::json::value_t::array},
                            {"initialTransforms", false, nlohmann::json::value_t::array},
                            {"flags", false, nlohmann::json::value_t::object},
                            {"renderOutput", false, nlohmann::json::value_t::string},
                            {"renderWidth", false, nlohmann::json::value_t::number_unsigned},
                            {"renderHeight", false, nlohmann::json::value_t::number_unsigned},
                            {"saveDir", false, nlohmann::json::value_t::string},
                            {"isolateSaveDir", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const int frames = std::clamp(static_cast<int>(argumentos.value("frames", 60u)), 1, 600);
    const float dt = std::clamp(static_cast<float>(argumentos.value("dt", 1.0 / 60.0)), 0.001f, 0.1f);

    // flags: interruptores de la simulacion. includeUI/renderHud deciden si el
    // PNG incluye el HUD; stepComponents/advanceAnimators permiten avanzar
    // animadores y componentes; runScripts controla la compilacion/ejecucion
    // de scripts; saveState guarda la escena al terminar (opt-in).
    nlohmann::json flags = argumentos.value("flags", nlohmann::json::object());
    const auto flagBooleana = [&](const char* nombre, bool porDefecto) -> bool {
        if (argumentos.contains(nombre) && argumentos[nombre].is_boolean())
            return argumentos[nombre].get<bool>();
        if (flags.contains(nombre) && flags[nombre].is_boolean())
            return flags[nombre].get<bool>();
        return porDefecto;
    };
    const bool includeUI = flagBooleana("includeUI", flagBooleana("renderHud", true));
    const bool stepComponents = flagBooleana("stepComponents", flagBooleana("advanceAnimators", true));
    const bool stepPhysics = flagBooleana("stepPhysics", true);
    const bool runScripts = flagBooleana("runScripts", true);
    const bool saveState = flagBooleana("saveState", false);
    int totalContactosFisicos = 0;

    // inputsTimeline / inputs: eventos por frame. Cada entrada acepta
    // {frame, press?, release?, keys?}, {frame, key, action:"down"|"up"|"pressed"}
    // o {frame, action:"NombreAccion", state:"down"|"up"|"pressed", x?, y?}.
    struct EventoAccionTimeline {
        std::string nombre;
        bool activa = true;
        float x = 1.0f;
        float y = 0.0f;
    };
    struct EventoHoldWidget {
        std::string widget;
        int desdeFrame = 0;
        int hastaFrame = 0;
        int pointerId = 0;
        bool tieneHasta = false;
    };
    struct EventoWidgetPuntero {
        std::string widget;
        int pointerId = 0;
    };
    struct EventoTouchVirtual {
        std::string id;
        float valor = 0.0f;
    };
    struct EventoTimeline {
        int frame = 0;
        std::vector<int> press;
        std::vector<int> release;
        std::vector<int> pressMouse;
        std::vector<int> releaseMouse;
        bool tieneMouseDelta = false;
        float mouseDx = 0.0f;
        float mouseDy = 0.0f;
        std::vector<EventoAccionTimeline> acciones;
        std::vector<EventoWidgetPuntero> clickWidgets;
        std::vector<EventoHoldWidget> holdWidgets;
        std::vector<EventoWidgetPuntero> releaseWidgets;
        std::vector<EventoTouchVirtual> touchVirtual;
    };
    std::vector<EventoTimeline> timeline;
    int totalHoldsDeclarados = 0;
    const auto botonMouseDe = [](const nlohmann::json& v, int& outBtn) -> bool {
        if (v.is_number_integer()) {
            const int b = v.get<int>();
            if (b >= 0 && b < 8) {
                outBtn = b;
                return true;
            }
            return false;
        }
        if (v.is_string()) {
            std::string s = v.get<std::string>();
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (s == "left" || s == "lmb" || s == "0") { outBtn = 0; return true; }
            if (s == "right" || s == "rmb" || s == "1") { outBtn = 1; return true; }
            if (s == "middle" || s == "mmb" || s == "2") { outBtn = 2; return true; }
        }
        return false;
    };
    const auto botonesMouseDe = [&](const nlohmann::json& lista, std::vector<int>& dst) -> bool {
        if (lista.is_array()) {
            for (const auto& elem : lista) {
                int b = -1;
                if (!botonMouseDe(elem, b)) return false;
                dst.push_back(b);
            }
            return true;
        }
        int b = -1;
        if (!botonMouseDe(lista, b)) return false;
        dst.push_back(b);
        return true;
    };
    const auto codigosDe = [&](const nlohmann::json& lista, std::vector<int>& codigos) -> bool {
        if (!lista.is_array()) return false;
        for (const auto& k : lista) {
            if (!k.is_string()) return false;
            const int code = InputScripts::codigoDe(k.get<std::string>());
            if (code < 0) return false;
            codigos.push_back(code);
        }
        return true;
    };
    const nlohmann::json* listaTimeline = nullptr;
    if (argumentos.contains("inputsTimeline")) listaTimeline = &argumentos["inputsTimeline"];
    else if (argumentos.contains("inputs")) listaTimeline = &argumentos["inputs"];
    if (listaTimeline) {
        if (!listaTimeline->is_array()) {
            const std::string mensaje = "inputsTimeline/inputs tiene que ser una lista de eventos por frame";
            registrarErrorUso("invalid_request", mensaje);
            return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
        }
        for (const auto& entrada : *listaTimeline) {
            if (!entrada.is_object() || !entrada.contains("frame") ||
                !entrada["frame"].is_number_integer()) {
                const std::string mensaje =
                    "Cada entrada de inputs necesita frame (entero) y press/release/keys o key/action";
                registrarErrorUso("invalid_request", mensaje);
                return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
            }
            EventoTimeline evento;
            evento.frame = entrada["frame"].get<int>();
            if (evento.frame < 0) evento.frame = 0;
            if (evento.frame >= frames) continue;
            bool valido = true;
            if (entrada.contains("press")) valido = valido && codigosDe(entrada["press"], evento.press);
            if (entrada.contains("keys")) valido = valido && codigosDe(entrada["keys"], evento.press);
            if (entrada.contains("release")) valido = valido && codigosDe(entrada["release"], evento.release);
            if (entrada.contains("pressMouse")) {
                valido = valido && botonesMouseDe(entrada["pressMouse"], evento.pressMouse);
            }
            if (entrada.contains("releaseMouse")) {
                valido = valido && botonesMouseDe(entrada["releaseMouse"], evento.releaseMouse);
            }
            if (entrada.contains("mouseButton")) {
                int btn = -1;
                const std::string act = entrada.value("action", std::string("down"));
                if (!botonMouseDe(entrada["mouseButton"], btn)) {
                    valido = false;
                } else if (act == "up" || act == "release") {
                    evento.releaseMouse.push_back(btn);
                } else if (act == "down" || act == "press" || act == "pressed") {
                    evento.pressMouse.push_back(btn);
                    if (act == "pressed" && evento.frame + 1 < frames) {
                        EventoTimeline soltar;
                        soltar.frame = evento.frame + 1;
                        soltar.releaseMouse.push_back(btn);
                        timeline.push_back(std::move(soltar));
                    }
                } else {
                    valido = false;
                }
            }
            if (entrada.contains("mouseDelta")) {
                const auto& md = entrada["mouseDelta"];
                if (md.is_array() && md.size() == 2 && md[0].is_number() && md[1].is_number()) {
                    evento.tieneMouseDelta = true;
                    evento.mouseDx += static_cast<float>(md[0].get<double>());
                    evento.mouseDy += static_cast<float>(md[1].get<double>());
                } else if (md.is_object() && md.value("x", 0.0) == md.value("x", 0.0)) {
                    evento.tieneMouseDelta = true;
                    evento.mouseDx += static_cast<float>(md.value("x", 0.0));
                    evento.mouseDy += static_cast<float>(md.value("y", 0.0));
                } else {
                    valido = false;
                }
            }
            if (entrada.contains("key")) {
                if (!entrada["key"].is_string()) {
                    valido = false;
                } else {
                    const int code = InputScripts::codigoDe(entrada["key"].get<std::string>());
                    const std::string act = entrada.value("action", std::string("down"));
                    if (code < 0) {
                        valido = false;
                    } else if (act == "up" || act == "release") {
                        evento.release.push_back(code);
                    } else if (act == "down" || act == "press" || act == "pressed") {
                        evento.press.push_back(code);
                        if (act == "pressed" && evento.frame + 1 < frames) {
                            EventoTimeline soltar;
                            soltar.frame = evento.frame + 1;
                            soltar.release.push_back(code);
                            timeline.push_back(std::move(soltar));
                        }
                    } else {
                        valido = false;
                    }
                }
            } else if (entrada.contains("action") && entrada["action"].is_string()) {
                const std::string nombreAccion = entrada["action"].get<std::string>();
                const std::string estado = entrada.value("state", std::string("down"));
                const float vx = entrada.value("x", 1.0f);
                const float vy = entrada.value("y", 0.0f);
                if (nombreAccion.empty()) {
                    valido = false;
                } else if (estado == "up" || estado == "release") {
                    evento.acciones.push_back({nombreAccion, false, 0.0f, 0.0f});
                } else if (estado == "down" || estado == "press" || estado == "pressed") {
                    evento.acciones.push_back({nombreAccion, true, vx, vy});
                    if (estado == "pressed" && evento.frame + 1 < frames) {
                        EventoTimeline soltar;
                        soltar.frame = evento.frame + 1;
                        soltar.acciones.push_back({nombreAccion, false, 0.0f, 0.0f});
                        timeline.push_back(std::move(soltar));
                    }
                } else {
                    valido = false;
                }
            }
            int pointerIdEntrada = 0;
            if (entrada.contains("pointerId")) {
                if (!entrada["pointerId"].is_number_integer()) {
                    valido = false;
                } else {
                    pointerIdEntrada = entrada["pointerId"].get<int>();
                }
            }
            if (entrada.contains("clickWidget")) {
                if (!entrada["clickWidget"].is_string() || entrada["clickWidget"].get<std::string>().empty()) {
                    valido = false;
                } else {
                    evento.clickWidgets.push_back(
                        {entrada["clickWidget"].get<std::string>(), pointerIdEntrada});
                }
            }
            if (entrada.contains("holdWidget")) {
                if (!entrada["holdWidget"].is_string() || entrada["holdWidget"].get<std::string>().empty()) {
                    valido = false;
                } else {
                    const bool tieneHasta = entrada.contains("untilFrame") &&
                                            entrada["untilFrame"].is_number_integer();
                    int hasta = tieneHasta ? entrada["untilFrame"].get<int>() : (frames - 1);
                    if (hasta < evento.frame) hasta = evento.frame;
                    evento.holdWidgets.push_back({entrada["holdWidget"].get<std::string>(),
                                                  evento.frame, hasta, pointerIdEntrada,
                                                  tieneHasta});
                    ++totalHoldsDeclarados;
                }
            }
            if (entrada.contains("releaseWidget")) {
                if (!entrada["releaseWidget"].is_string() ||
                    entrada["releaseWidget"].get<std::string>().empty()) {
                    valido = false;
                } else {
                    evento.releaseWidgets.push_back(
                        {entrada["releaseWidget"].get<std::string>(), pointerIdEntrada});
                }
            }
            if (entrada.contains("touchVirtual")) {
                if (!entrada["touchVirtual"].is_object()) {
                    valido = false;
                } else {
                    const int hasta = entrada.contains("untilFrame") && entrada["untilFrame"].is_number_integer()
                                          ? entrada["untilFrame"].get<int>()
                                          : -1;
                    EventoTimeline soltarTouch;
                    soltarTouch.frame = hasta + 1;
                    for (auto it = entrada["touchVirtual"].begin(); it != entrada["touchVirtual"].end(); ++it) {
                        if (!it.value().is_number()) {
                            valido = false;
                            break;
                        }
                        evento.touchVirtual.push_back({it.key(), static_cast<float>(it.value().get<double>())});
                        if (hasta >= evento.frame && soltarTouch.frame < frames) {
                            soltarTouch.touchVirtual.push_back({it.key(), 0.0f});
                        }
                    }
                    if (!soltarTouch.touchVirtual.empty()) timeline.push_back(std::move(soltarTouch));
                }
            }
            if (!valido) {
                const std::string mensaje =
                    "inputsTimeline/inputs: teclas o action invalidos";
                registrarErrorUso("invalid_request", mensaje);
                return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
            }
            timeline.push_back(std::move(evento));
        }
        std::stable_sort(timeline.begin(), timeline.end(),
                         [](const EventoTimeline& a, const EventoTimeline& b) {
                             return a.frame < b.frame;
                         });
    }

    const int rw = std::clamp(static_cast<int>(argumentos.value("renderWidth", 640u)), 64, 1920);
    const int rh = std::clamp(static_cast<int>(argumentos.value("renderHeight", 360u)), 64, 1080);

    struct PedidoCapturaFrame {
        int frame = 0;
        fs::path output;
    };
    std::vector<PedidoCapturaFrame> pedidosCaptura;
    if (argumentos.contains("captureFrames")) {
        for (const auto& item : argumentos["captureFrames"]) {
            int fCap = -1;
            fs::path outPath;
            if (item.is_number_integer()) {
                fCap = item.get<int>();
                outPath = fs::path(ProjectPaths::directorioMemory(proyecto)) /
                          ("sim_frame_" + std::to_string(fCap) + ".png");
            } else if (item.is_object() && item.contains("frame") &&
                       item["frame"].is_number_integer()) {
                fCap = item["frame"].get<int>();
                if (item.contains("output") && item["output"].is_string() &&
                    !item["output"].get<std::string>().empty()) {
                    outPath = fs::path(item["output"].get<std::string>());
                    if (outPath.is_relative()) {
                        outPath = fs::path(ProjectPaths::directorioProyecto(proyecto)) / outPath;
                    }
                } else {
                    outPath = fs::path(ProjectPaths::directorioMemory(proyecto)) /
                              ("sim_frame_" + std::to_string(fCap) + ".png");
                }
            } else {
                const std::string msg =
                    "captureFrames debe contener enteros de frame u objetos {frame, output?}";
                registrarErrorUso("invalid_request", msg);
                return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
            }
            if (fCap >= 0 && fCap < frames) {
                pedidosCaptura.push_back({fCap, std::move(outPath)});
            }
        }
    }

    const std::string saveDirExplicito = argumentos.value("saveDir", std::string());
    const bool aislarSave = flagBooleana("isolateSaveDir", true);
    GuardSaveSimulacion guardSave(proyecto, saveDirExplicito, aislarSave);

    auto contexto = std::make_unique<ContextoEscena>(proyecto);
    AudioEngine audioHeadless(std::make_unique<BackendAudioSimulado>());
    InputScripts input;
    {
        const std::string rutaAcciones =
            EditorConfig::directorioMemory(proyecto) + "/" +
            MapaAccionesJuego::kNombreArchivoPorDefecto;
        input.mapaAcciones().cargarDesdeArchivo(rutaAcciones, true);
    }

    DatosPartida::global().quitarOyentesDe(nullptr);
    AvisosEscenaScript::global().quitarDe(nullptr);
    DatosPartida::global().limpiar();
    SimuladorEscenasHeadless simEscenas;
    simEscenas.proyecto = proyecto;
    simEscenas.registroActual = &contexto->registro();
    simEscenas.editorActual = &contexto->editor();
    {
        std::string errIdx;
        if (!IndiceEscenas::leer(ProjectPaths::rutaIndiceEscenas(proyecto), simEscenas.indice, errIdx)) {
            simEscenas.indice = IndiceEscenas::porDefecto();
        }
        simEscenas.actualizarActual(contexto->idEscena());
    }

    MotorScript::ServiciosEscenasScript servEscenas{};
    servEscenas.contexto = &simEscenas;
    servEscenas.solicitar = [](void* ctx, const char* nombre) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        if (!s || !s->pendienteId.empty() || s->recargarPendiente) return false;
        const auto* e = s->buscar(nombre);
        if (!e) return false;
        s->pendienteId = e->id;
        return true;
    };
    servEscenas.actual = [](void* ctx) -> const char* {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s ? s->actualNombre.c_str() : "";
    };
    servEscenas.cantidad = [](void* ctx) -> int {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s ? static_cast<int>(s->indice.escenas.size()) : 0;
    };
    servEscenas.nombre = [](void* ctx, int idx) -> const char* {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        if (!s || idx < 0 || idx >= static_cast<int>(s->indice.escenas.size())) return "";
        return s->indice.escenas[static_cast<std::size_t>(idx)].nombre.c_str();
    };
    servEscenas.solicitarIndice = [](void* ctx, int idx) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        if (!s || !s->pendienteId.empty() || s->recargarPendiente) return false;
        if (idx < 0 || idx >= static_cast<int>(s->indice.escenas.size())) return false;
        s->pendienteId = s->indice.escenas[static_cast<std::size_t>(idx)].id;
        return true;
    };
    servEscenas.recargar = [](void* ctx) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        if (!s || !s->pendienteId.empty() || s->recargarPendiente) return false;
        s->recargarPendiente = true;
        return true;
    };
    servEscenas.actualId = [](void* ctx) -> const char* {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s ? s->actualId.c_str() : "";
    };
    servEscenas.actualIndice = [](void* ctx) -> int {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s ? s->actualIndice : -1;
    };
    servEscenas.existe = [](void* ctx, const char* nombre) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->buscar(nombre) != nullptr;
    };
    servEscenas.llevarObjeto = [](void* ctx, void* objeto) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->llevarObjeto(static_cast<GameObject*>(objeto));
    };
    servEscenas.mantenerObjeto = [](void* ctx, void* objeto, bool mantener) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->mantenerObjeto(static_cast<GameObject*>(objeto), mantener);
    };
    servEscenas.esPersistente = [](void* ctx, const void* objeto) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->esPersistente(static_cast<const GameObject*>(objeto));
    };
    servEscenas.mantenerUnico = [](void* ctx, void* objeto, const char* clave) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->mantenerUnico(static_cast<GameObject*>(objeto), clave, false);
    };
    servEscenas.mantenerUnicoOpciones = [](void* ctx, void* objeto, const char* clave,
                                           bool reemplazarCopiasPorNombre) -> bool {
        auto* s = static_cast<SimuladorEscenasHeadless*>(ctx);
        return s && s->mantenerUnico(static_cast<GameObject*>(objeto), clave,
                                     reemplazarCopiasPorNombre);
    };

    SistemaParticulas sistemaParticulas;
    MotorScript::inyectarServiciosScript(&audioHeadless, &contexto->registro(), &input,
                                         &contexto->fisica(), &contexto->editor(),
                                         nullptr, &sistemaParticulas);
    MotorScript::inyectarEscenasScript(&servEscenas);

    struct InstanciaScript {
        GameObject* owner = nullptr;
        Script* componente = nullptr;
        ComportamientoCargado comp;
        bool arrancado = false;
        bool activoEnPlay = false;
        bool errorRuntimeReportado = false;
    };
    std::vector<InstanciaScript> activos;
    nlohmann::json erroresCarga = nlohmann::json::array();
    nlohmann::json erroresRuntime = nlohmann::json::array();

    auto registrarFalloRuntime = [&](int frameActual, InstanciaScript& inst, const char* callback,
                                     const std::string& detalle) {
        inst.errorRuntimeReportado = true;
        erroresRuntime.push_back({
            {"frame", frameActual},
            {"id", inst.owner ? inst.owner->getId() : -1},
            {"script", inst.componente ? inst.componente->getPath() : inst.comp.fuente},
            {"callback", callback ? callback : ""},
            {"error", detalle},
        });
    };

    auto invocarCallbackSeguro = [&](int frameActual, InstanciaScript& inst, const char* callback,
                                     auto&& fn) {
        try {
            fn();
        } catch (const std::exception& ex) {
            registrarFalloRuntime(frameActual, inst, callback, ex.what());
            return;
        } catch (...) {
            registrarFalloRuntime(frameActual, inst, callback, "Excepcion desconocida en script");
            return;
        }
        if (!inst.errorRuntimeReportado) {
            std::string cbFallido;
            std::string errMsg;
            if (extraerFalloRuntimeComp(inst.comp, cbFallido, errMsg)) {
                registrarFalloRuntime(frameActual, inst,
                                      cbFallido.empty() ? callback : cbFallido.c_str(),
                                      errMsg.empty() ? "Error en ejecucion del script" : errMsg);
            }
        }
    };

    auto yaCargado = [&](const GameObject* obj, const Script* sc) -> bool {
        for (const auto& inst : activos) {
            if (inst.owner == obj && inst.componente == sc) return true;
        }
        return false;
    };

    auto cargarScriptsEscena = [&](SceneRegistry& reg) {
        auto* objsLocal = reg.getGameObjects();
        if (!runScripts || !objsLocal || objsLocal->isEmpty()) return;
        for (auto* p = objsLocal->first(); p != nullptr;
             p = (p != objsLocal->last()) ? objsLocal->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj || !obj->estaActivoEnJerarquia()) continue;
            auto* comps = obj->getComponents();
            if (!comps || comps->isEmpty()) continue;
            for (auto* cp = comps->first(); cp != nullptr;
                 cp = (cp != comps->last()) ? comps->next(cp) : nullptr) {
                auto* sc = dynamic_cast<Script*>(cp->getElement());
                if (!sc || sc->getPath().empty() || yaCargado(obj, sc)) continue;
                InstanciaScript inst;
                inst.owner = obj;
                inst.componente = sc;
                const std::string clase = sc->getNameClass().empty()
                                              ? AssetPath::basename(sc->getPath())
                                              : sc->getNameClass();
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
    };

    auto iniciarScriptsPendientes = [&](SceneRegistry& reg, int frameActual) {
        for (std::size_t i = 0; i < activos.size(); ++i) {
            auto& inst = activos[i];
            if (inst.arrancado || !inst.owner || !reg.contains(inst.owner) ||
                !inst.owner->estaActivoEnJerarquia()) {
                continue;
            }
            inst.arrancado = true;
            invocarCallbackSeguro(frameActual, inst, "onStart", [&]() {
                ScriptRuntime::llamarInicio(inst.comp, inst.owner);
            });
            if (!inst.errorRuntimeReportado && inst.owner && reg.contains(inst.owner) &&
                inst.owner->estaActivoEnJerarquia()) {
                inst.activoEnPlay = true;
                invocarCallbackSeguro(frameActual, inst, "onEnable", [&]() {
                    ScriptRuntime::llamarActivar(inst.comp, inst.owner);
                });
            }
        }
    };

    auto purgarScriptsDestruidos = [&](SceneRegistry& reg, int frameActual) {
        std::vector<InstanciaScript> vivos;
        vivos.reserve(activos.size());
        for (auto& inst : activos) {
            if (!inst.owner || !reg.contains(inst.owner)) {
                if (inst.activoEnPlay) {
                    inst.activoEnPlay = false;
                    invocarCallbackSeguro(frameActual, inst, "onDisable", [&]() {
                        ScriptRuntime::llamarDesactivar(inst.comp, nullptr);
                    });
                }
                ScriptRuntime::descargar(inst.comp, nullptr);
            } else {
                vivos.push_back(std::move(inst));
            }
        }
        activos = std::move(vivos);
    };

    auto sincronizarScriptsActivos = [&](SceneRegistry& reg, int frameActual) {
        purgarScriptsDestruidos(reg, frameActual);
        cargarScriptsEscena(reg);
        iniciarScriptsPendientes(reg, frameActual);
        for (std::size_t i = 0; i < activos.size(); ++i) {
            auto& inst = activos[i];
            if (!inst.arrancado || !inst.owner || !reg.contains(inst.owner)) continue;
            const bool activoAhora = inst.owner->estaActivoEnJerarquia();
            if (activoAhora == inst.activoEnPlay) continue;
            inst.activoEnPlay = activoAhora;
            if (activoAhora) {
                invocarCallbackSeguro(frameActual, inst, "onEnable", [&]() {
                    ScriptRuntime::llamarActivar(inst.comp, inst.owner);
                });
            } else {
                invocarCallbackSeguro(frameActual, inst, "onDisable", [&]() {
                    ScriptRuntime::llamarDesactivar(inst.comp, inst.owner);
                });
            }
        }
    };

    auto detenerYDescargarScripts = [&](int frameActual, bool finPartida,
                                        const std::unordered_set<GameObject*>& conservar) {
        std::vector<InstanciaScript> retenidos;
        for (auto& inst : activos) {
            if (!finPartida && inst.owner && conservar.count(inst.owner) > 0) {
                retenidos.push_back(std::move(inst));
                continue;
            }
            if (inst.activoEnPlay) {
                inst.activoEnPlay = false;
                invocarCallbackSeguro(frameActual, inst, "onDisable", [&]() {
                    ScriptRuntime::llamarDesactivar(inst.comp, inst.owner);
                });
            }
            invocarCallbackSeguro(frameActual, inst, "onStop", [&]() {
                ScriptRuntime::llamarDetener(inst.comp, inst.owner);
            });
            ScriptRuntime::descargar(inst.comp, inst.owner);
        }
        activos = std::move(retenidos);
        if (finPartida) {
            ScriptRuntime::tareas().detenerTodo();
        }
    };

    cargarScriptsEscena(contexto->registro());

    std::size_t tareasDespachadas = 0;
    std::size_t tareasCompletadas = 0;
    std::size_t tareasPrevias = ScriptRuntime::tareas().activas();
    auto registrarMetricasTareas = [&](float dtPaso) {
        const std::size_t antes = ScriptRuntime::tareas().activas();
        if (antes > tareasPrevias) tareasDespachadas += (antes - tareasPrevias);
        ScriptRuntime::tareas().procesar(dtPaso);
        const std::size_t despues = ScriptRuntime::tareas().activas();
        if (antes > despues) tareasCompletadas += (antes - despues);
        tareasPrevias = despues;
    };

    std::vector<std::string> consolaLineas;
    nlohmann::json capturasJson = nlohmann::json::array();

    struct HoldActivoSim {
        std::string widget;
        int pointerId = 1;
        int frameInicio = 0;
        int hastaFrame = 0;
        bool tieneHasta = false;
    };
    std::vector<HoldActivoSim> holdsActivos;
    int siguientePointerIdAuto = 100;

    auto renderizarCaptura = [&](SceneRegistry& regCap, const fs::path& destino) -> bool {
        std::string errRender;
        std::error_code ecCap;
        if (destino.has_parent_path()) fs::create_directories(destino.parent_path(), ecCap);
        if (escenaTieneContenido3D(regCap)) {
            OpcionesRender3D op3d;
            op3d.width = rw;
            op3d.height = rh;
            op3d.dibujarHud = includeUI;
            op3d.particulas = &sistemaParticulas;
            ResumenRender3D res3d;
            return renderizarEscena3DPng(regCap, op3d, destino, res3d, errRender);
        }
        const ViewportEscena vpCap = calcularViewportEscena(regCap, proyecto, rw, rh);
        const float fondoCap[4] = {0.06f, 0.06f, 0.09f, 1.0f};
        int dibujadosCap = 0;
        return renderizarEscena2DPng(regCap, vpCap, destino, fondoCap, dibujadosCap, errRender,
                                     includeUI);
    };

    auto prepararFisicaSim = [&](SceneRegistry& reg) {
        if (!stepPhysics) return;
        auto* lista = reg.getGameObjects();
        if (!lista || lista->isEmpty()) return;
        for (auto* p = lista->first(); p != nullptr;
             p = (p != lista->last()) ? lista->next(p) : nullptr) {
            GameObject* o = p->getElement();
            if (!o) continue;
            if (RigidBody* rb = o->getComponent<RigidBody>()) {
                rb->setDuenoActivo(o->estaActivoEnJerarquia());
                rb->syncGameObjectToPhysics(true);
            }
        }
    };

    // MEJORA-7: overrides efimeros en memoria (position/rotation/scale/active)
    // aplicados antes de simular y restaurados al terminar si saveState=false.
    struct RespaldoTransformInicial {
        GameObject* obj = nullptr;
        bool tieneTransform = false;
        float pos[3] = {0.0f, 0.0f, 0.0f};
        float rot[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float esc[3] = {1.0f, 1.0f, 1.0f};
        bool activo = true;
    };
    std::vector<RespaldoTransformInicial> respaldosIniciales;
    int initialTransformsAplicados = 0;
    if (argumentos.contains("initialTransforms") && argumentos["initialTransforms"].is_array()) {
        SceneRegistry& regIni = contexto->registro();
        for (const auto& item : argumentos["initialTransforms"]) {
            if (!item.is_object()) continue;
            GameObject* target = nullptr;
            if (item.contains("id") && item["id"].is_number_integer()) {
                target = findObjectById(&regIni, item["id"].get<int>());
            } else if (item.contains("name") && item["name"].is_string()) {
                const std::string nom = item["name"].get<std::string>();
                auto* objsAll = regIni.getGameObjects();
                if (objsAll && !objsAll->isEmpty()) {
                    for (auto* p = objsAll->first(); p != nullptr;
                         p = (p != objsAll->last()) ? objsAll->next(p) : nullptr) {
                        GameObject* o = p->getElement();
                        if (o && nom == o->inputName) {
                            target = o;
                            break;
                        }
                    }
                }
            }
            if (!target) continue;
            RespaldoTransformInicial resp;
            resp.obj = target;
            resp.activo = target->getState();
            if (Transform* tr = target->getComponent<Transform>()) {
                resp.tieneTransform = true;
                std::copy(tr->getTranslatef(), tr->getTranslatef() + 3, resp.pos);
                std::copy(tr->getRotatef(), tr->getRotatef() + 4, resp.rot);
                std::copy(tr->getScalef(), tr->getScalef() + 3, resp.esc);
                if (item.contains("position") && item["position"].is_array() &&
                    item["position"].size() >= 3) {
                    tr->setTranslatef(static_cast<float>(item["position"][0].get<double>()),
                                      static_cast<float>(item["position"][1].get<double>()),
                                      static_cast<float>(item["position"][2].get<double>()));
                }
                if (item.contains("rotation") && item["rotation"].is_array() &&
                    item["rotation"].size() >= 4) {
                    tr->setRotatef(static_cast<float>(item["rotation"][0].get<double>()),
                                   static_cast<float>(item["rotation"][1].get<double>()),
                                   static_cast<float>(item["rotation"][2].get<double>()),
                                   static_cast<float>(item["rotation"][3].get<double>()));
                }
                if (item.contains("scale") && item["scale"].is_array() &&
                    item["scale"].size() >= 3) {
                    tr->setScalef(static_cast<float>(item["scale"][0].get<double>()),
                                  static_cast<float>(item["scale"][1].get<double>()),
                                  static_cast<float>(item["scale"][2].get<double>()));
                }
            }
            if (item.contains("active") && item["active"].is_boolean()) {
                target->setState(item["active"].get<bool>());
            }
            respaldosIniciales.push_back(resp);
            ++initialTransformsAplicados;
        }
    }

    int framesEjecutados = 0;
    bool cierreSolicitado = false;
    float escalaTiempoFinal = 1.0f;
    MotorScript::reiniciarEstadoRuntimeV32();
    {
        CapturaCoutGuard captura;
        prepararFisicaSim(contexto->registro());
        iniciarScriptsPendientes(contexto->registro(), 0);
        MotorScript::procesarPeticionesObjetos();
        AvisosEscenaScript::global().emitir(
            {AvisosEscenaScript::Aviso::CargarEscena, simEscenas.actualNombre, ""});
        MotorScript::procesarPeticionesObjetos();
        sincronizarScriptsActivos(contexto->registro(), 0);
        MotorScript::procesarPeticionesObjetos();
        const std::size_t trasInicio = ScriptRuntime::tareas().activas();
        if (trasInicio > tareasPrevias) {
            tareasDespachadas += (trasInicio - tareasPrevias);
            tareasPrevias = trasInicio;
        }

        if (argumentos.contains("keys")) {
            for (const auto& k : argumentos["keys"]) {
                if (!k.is_string()) continue;
                const int code = InputScripts::codigoDe(k.get<std::string>());
                if (code >= 0) input.onKey(code, 1);
            }
        }

        for (int f = 0; f < frames; ++f) {
            ++framesEjecutados;
            MotorScript::fijarDeltaTimeSinEscala(dt);
            const float dtEsc = dt * MotorScript::obtenerEscalaTiempo();
            std::vector<EventoWidgetPuntero> clicksFrame;
            for (const EventoTimeline& evento : timeline) {
                if (evento.frame != f) continue;
                for (int code : evento.release) input.onKey(code, 0);
                for (int code : evento.press) input.onKey(code, 1);
                for (int btn : evento.releaseMouse) input.onMouseButton(btn, 0);
                for (int btn : evento.pressMouse) input.onMouseButton(btn, 1);
                if (evento.tieneMouseDelta) input.inyectarDeltaMouse(evento.mouseDx, evento.mouseDy);
                for (const EventoAccionTimeline& act : evento.acciones) {
                    input.inyectarAccionSimulada(act.nombre, act.activa, act.x, act.y);
                }
                for (const EventoWidgetPuntero& w : evento.clickWidgets) clicksFrame.push_back(w);
                for (const EventoHoldWidget& h : evento.holdWidgets) {
                    const int pid = h.pointerId > 0 ? h.pointerId : siguientePointerIdAuto++;
                    auto it = std::find_if(holdsActivos.begin(), holdsActivos.end(),
                                           [&](const HoldActivoSim& cur) {
                                               return cur.widget == h.widget && cur.pointerId == pid;
                                           });
                    if (it != holdsActivos.end()) {
                        it->hastaFrame = h.hastaFrame;
                        it->tieneHasta = h.tieneHasta;
                    } else {
                        holdsActivos.push_back({h.widget, pid, f, h.hastaFrame, h.tieneHasta});
                    }
                }
                for (const EventoWidgetPuntero& rel : evento.releaseWidgets) {
                    holdsActivos.erase(
                        std::remove_if(holdsActivos.begin(), holdsActivos.end(),
                                       [&](const HoldActivoSim& cur) {
                                           if (cur.widget != rel.widget) return false;
                                           return rel.pointerId <= 0 || cur.pointerId == rel.pointerId;
                                       }),
                        holdsActivos.end());
                }
                for (const EventoTouchVirtual& tv : evento.touchVirtual) {
                    input.inyectarTactilVirtual(tv.id, tv.valor);
                }
            }
            holdsActivos.erase(
                std::remove_if(holdsActivos.begin(), holdsActivos.end(),
                               [&](const HoldActivoSim& cur) {
                                   return cur.tieneHasta && f > cur.hastaFrame;
                               }),
                holdsActivos.end());

            std::vector<PunteroWidgetSim> punterosFrame;
            punterosFrame.reserve(clicksFrame.size() + holdsActivos.size());
            for (const EventoWidgetPuntero& cw : clicksFrame) {
                const int pid = cw.pointerId > 0 ? cw.pointerId : siguientePointerIdAuto++;
                punterosFrame.push_back({cw.widget, pid, true});
            }
            for (const HoldActivoSim& h : holdsActivos) {
                punterosFrame.push_back({h.widget, h.pointerId, h.frameInicio == f});
            }
            actualizarUiSimulada(contexto->registro(), static_cast<float>(rw),
                                 static_cast<float>(rh), punterosFrame);

            sincronizarScriptsActivos(contexto->registro(), f);
            for (std::size_t i = 0; i < activos.size(); ++i) {
                auto& inst = activos[i];
                if (inst.arrancado && inst.owner && contexto->registro().contains(inst.owner) &&
                    inst.owner->estaActivoEnJerarquia()) {
                    invocarCallbackSeguro(f, inst, "onUpdate", [&]() {
                        ScriptRuntime::llamarActualizar(inst.comp, inst.owner, dtEsc);
                    });
                }
            }
            MotorScript::procesarPeticionesObjetos();
            purgarScriptsDestruidos(contexto->registro(), f);
            registrarMetricasTareas(dtEsc);
            audioHeadless.actualizarMusica(dt);

            // Paridad fisica Bullet con GameSceneUpdate: avanzar stepSimulation,
            // sincronizar RigidBody -> Transform y notificar onCollision* a scripts.
            if (stepPhysics && dtEsc > 0.0f) {
                auto* objsFis = contexto->registro().getGameObjects();
                if (objsFis && !objsFis->isEmpty()) {
                    for (auto* p = objsFis->first(); p != nullptr;
                         p = (p != objsFis->last()) ? objsFis->next(p) : nullptr) {
                        GameObject* o = p->getElement();
                        if (!o) continue;
                        if (RigidBody* rb = o->getComponent<RigidBody>()) {
                            rb->setDuenoActivo(o->estaActivoEnJerarquia());
                        }
                    }
                }
                contexto->fisica().stepSimulation(dtEsc);
                if (objsFis && !objsFis->isEmpty()) {
                    for (auto* p = objsFis->first(); p != nullptr;
                         p = (p != objsFis->last()) ? objsFis->next(p) : nullptr) {
                        GameObject* o = p->getElement();
                        if (!o || !o->estaActivoEnJerarquia()) continue;
                        if (RigidBody* rb = o->getComponent<RigidBody>()) {
                            rb->syncPhysicsToGameObject();
                        }
                    }
                }
                const auto eventosContacto = contexto->fisica().tomarEventosContacto();
                totalContactosFisicos += static_cast<int>(eventosContacto.size());
                auto notificarPar = [&](Collider* propio, Collider* otro, TipoContacto tipo) {
                    if (!propio || !otro) return;
                    GameObject* owner = propio->getOwner();
                    if (!owner || !contexto->registro().contains(owner) ||
                        !owner->estaActivoEnJerarquia()) return;
                    GameObject* otroOwner = otro->getOwner();
                    if (otroOwner && !otroOwner->estaActivoEnJerarquia()) return;
                    for (std::size_t i = 0; i < activos.size(); ++i) {
                        auto& inst = activos[i];
                        if (inst.arrancado && inst.owner == owner) {
                            invocarCallbackSeguro(f, inst, "onCollision", [&]() {
                                ScriptRuntime::llamarContacto(inst.comp, owner, propio, otro, tipo);
                            });
                        }
                    }
                };
                for (const EventoContacto& ev : eventosContacto) {
                    notificarPar(ev.colliderA, ev.colliderB, ev.tipo);
                    notificarPar(ev.colliderB, ev.colliderA, ev.tipo);
                }
            }

            // Componentes con estado propio (Animador2D, AnimadorEsqueletico, particulas, etc.).
            if (stepComponents && dtEsc > 0.0f) {
                sistemaParticulas.actualizar(dtEsc);
            }
            auto* objs = contexto->registro().getGameObjects();
            if (stepComponents && dtEsc > 0.0f && objs && !objs->isEmpty()) {
                for (auto* p = objs->first(); p != nullptr;
                     p = (p != objs->last()) ? objs->next(p) : nullptr) {
                    GameObject* obj = p->getElement();
                    if (!obj || !obj->estaActivoEnJerarquia()) continue;
                    if (auto* emisor = obj->getComponent<EmisorParticulas>()) {
                        if (Transform* gt = obj->getGlobalTransform()) {
                            emisor->emitir(sistemaParticulas, gt->getTranslatef(), dtEsc, 1.0f,
                                           gt->getRotatef());
                        }
                    }
                    auto* comps = obj->getComponents();
                    if (!comps || comps->isEmpty()) continue;
                    for (auto* cp = comps->first(); cp != nullptr;
                         cp = (cp != comps->last()) ? comps->next(cp) : nullptr) {
                        Component* componente = cp->getElement();
                        if (!componente || dynamic_cast<Script*>(componente)) continue;
                        componente->onUpdate(*obj, dtEsc);
                        if (dynamic_cast<Animador2D*>(componente))
                            sincronizarAnimador2D(obj);
                    }
                }
            }
            if (MotorScript::cierreJuegoSolicitado()) {
                cierreSolicitado = true;
                break;
            }

            // Aplicar transicion de escena solicitada por scripts durante el frame.
            if (!simEscenas.pendienteId.empty() || simEscenas.recargarPendiente) {
                const bool esRecarga = simEscenas.recargarPendiente;
                const std::string origenId = simEscenas.actualId;
                const std::string origenNombre = simEscenas.actualNombre;
                const std::string destinoId = esRecarga ? simEscenas.actualId : simEscenas.pendienteId;
                const auto* entradaDest = IndiceEscenas::buscarPorId(simEscenas.indice, destinoId);
                const std::string destinoNombre = entradaDest ? entradaDest->nombre : destinoId;
                simEscenas.pendienteId.clear();
                simEscenas.recargarPendiente = false;

                AvisosEscenaScript::global().emitir(
                    {AvisosEscenaScript::Aviso::DescargarEscena, origenNombre, destinoNombre});
                MotorScript::procesarPeticionesObjetos();

                // Recolectar y extraer subarboles persistentes/unicos/llevados antes de
                // detener scripts y destruir el registro saliente.
                std::vector<GameObject*> candidatos;
                auto agregarCandidato = [&](GameObject* obj) {
                    if (!obj || obj == contexto->registro().getRoot() ||
                        !contexto->registro().contains(obj))
                        return;
                    if (std::find(candidatos.begin(), candidatos.end(), obj) == candidatos.end()) {
                        candidatos.push_back(obj);
                    }
                };
                for (GameObject* o : simEscenas.objetosPersistentes) agregarCandidato(o);
                for (GameObject* o : simEscenas.objetosALlevar) agregarCandidato(o);
                std::vector<GameObject*> raicesTransferir;
                for (GameObject* c : candidatos) {
                    if (!esDescendienteDeAlgunoSim(c, candidatos)) {
                        raicesTransferir.push_back(c);
                    }
                }
                std::unordered_set<GameObject*> conservados;
                for (GameObject* r : raicesTransferir) {
                    recolectarObjetosSubarbolSim(r, conservados);
                }
                std::vector<GameObject*> persistentesConservados;
                for (GameObject* o : simEscenas.objetosPersistentes) {
                    if (conservados.count(o) > 0) persistentesConservados.push_back(o);
                }
                std::vector<PersistenteUnicoSim> unicosConservados;
                for (const PersistenteUnicoSim& u : simEscenas.persistentesUnicos) {
                    if (conservados.count(u.objeto) > 0) unicosConservados.push_back(u);
                }
                simEscenas.objetosALlevar.clear();
                simEscenas.objetosPersistentes.clear();
                simEscenas.persistentesUnicos.clear();

                std::vector<std::vector<std::unique_ptr<GameObject>>> transferidos;
                transferidos.reserve(raicesTransferir.size());
                for (GameObject* r : raicesTransferir) {
                    auto sub = contexto->registro().takeSubtree(r);
                    if (!sub.empty()) transferidos.push_back(std::move(sub));
                }

                detenerYDescargarScripts(f, /*finPartida=*/false, conservados);
                tareasPrevias = ScriptRuntime::tareas().activas();
                // Destruir el ContextoEscena saliente antes de crear el nuevo:
                // ~RaizAssets() restaura la raiz previa y, si corriera despues de
                // construir el nuevo ContextoEscena, vaciaria EditorConfig::raizAssets.
                simEscenas.registroActual = nullptr;
                simEscenas.editorActual = nullptr;
                contexto.reset();
                contexto = std::make_unique<ContextoEscena>(proyecto, destinoId);
                simEscenas.registroActual = &contexto->registro();
                simEscenas.editorActual = &contexto->editor();
                simEscenas.actualizarActual(contexto->idEscena());
                simEscenas.transiciones.push_back(simEscenas.actualNombre);
                simEscenas.historial.push_back({f, origenNombre, origenId, simEscenas.actualNombre,
                                                simEscenas.actualId, esRecarga ? "reload" : "load"});

                // Descartar copias de disco de objetos mantenerUnico antes de restaurar
                // persistentes y antes de compilar/iniciar scripts de duplicados.
                for (const PersistenteUnicoSim& u : unicosConservados) {
                    if (u.reemplazarCopiasPorNombre && !u.nombreOriginal.empty()) {
                        std::vector<GameObject*> aBorrar;
                        if (auto* lista = contexto->registro().getGameObjects();
                            lista && !lista->isEmpty()) {
                            for (auto* p = lista->first(); p != nullptr;
                                 p = (p != lista->last()) ? lista->next(p) : nullptr) {
                                GameObject* cand = p->getElement();
                                if (cand && cand != contexto->registro().getRoot() &&
                                    cand->getName() == u.nombreOriginal) {
                                    aBorrar.push_back(cand);
                                }
                            }
                        }
                        for (GameObject* cand : aBorrar) {
                            if (contexto->registro().contains(cand)) {
                                contexto->editor().deleteGameObject(cand);
                            }
                        }
                        continue;
                    }
                    if (u.escenaOrigenId != destinoId || u.idOriginal <= 0) continue;
                    GameObject* dup = contexto->registro().getObjectByID(u.idOriginal);
                    if (dup && dup != contexto->registro().getRoot()) {
                        contexto->editor().deleteGameObject(dup);
                    }
                }

                for (auto& sub : transferidos) {
                    contexto->registro().restoreSubtree(std::move(sub),
                                                        contexto->registro().getRoot());
                }
                for (GameObject* p : persistentesConservados) {
                    if (p && contexto->registro().contains(p)) {
                        simEscenas.objetosPersistentes.push_back(p);
                    }
                }
                for (const PersistenteUnicoSim& u : unicosConservados) {
                    if (u.objeto && contexto->registro().contains(u.objeto)) {
                        simEscenas.persistentesUnicos.push_back(u);
                    }
                }

                MotorScript::inyectarServiciosScript(&audioHeadless, &contexto->registro(), &input,
                                                     &contexto->fisica(), &contexto->editor());
                prepararFisicaSim(contexto->registro());
                cargarScriptsEscena(contexto->registro());
                iniciarScriptsPendientes(contexto->registro(), f);
                MotorScript::procesarPeticionesObjetos();
                AvisosEscenaScript::global().emitir(
                    {AvisosEscenaScript::Aviso::CargarEscena, simEscenas.actualNombre, origenNombre});
                MotorScript::procesarPeticionesObjetos();
                sincronizarScriptsActivos(contexto->registro(), f);
                MotorScript::procesarPeticionesObjetos();
                actualizarUiSimulada(contexto->registro(), static_cast<float>(rw),
                                     static_cast<float>(rh), {});
                holdsActivos.clear();
            }

            for (const PedidoCapturaFrame& cap : pedidosCaptura) {
                if (cap.frame != f) continue;
                const bool okCap = renderizarCaptura(contexto->registro(), cap.output);
                capturasJson.push_back({
                    {"frame", f},
                    {"sceneId", simEscenas.actualId},
                    {"sceneName", simEscenas.actualNombre},
                    {"output", AssetPath::normalize(cap.output.string())},
                    {"ok", okCap},
                });
            }

            input.avanzarFrame();
        }

        std::istringstream iss(captura.buffer.str());
        for (std::string linea; std::getline(iss, linea);) {
            if (!linea.empty()) consolaLineas.push_back(std::move(linea));
        }
    }

    SceneRegistry& registro = contexto->registro();
    const ViewportEscena vp = calcularViewportEscena(registro, proyecto, rw, rh);
    const nlohmann::json bounds = medirBoundsEscena(registro, vp, -1, false, true);

    // Sincronizar valores SerializeField vivos antes de inspeccionar/detener.
    for (auto& inst : activos) {
        if (inst.componente && !inst.comp.campos.empty()) {
            const auto vivos = ScriptRuntime::extraer(inst.comp);
            if (!vivos.empty()) inst.componente->obtenerValores() = vivos;
        }
    }

    nlohmann::json inspeccionados = nlohmann::json::array();
    if (argumentos.contains("inspect") && argumentos["inspect"].is_array()) {
        for (const auto& target : argumentos["inspect"]) {
            GameObject* obj = nullptr;
            if (target.is_number_integer()) {
                obj = findObjectById(&registro, target.get<int>());
            } else if (target.is_string()) {
                const std::string nombreBuscado = target.get<std::string>();
                auto* objsAll = registro.getGameObjects();
                if (objsAll && !objsAll->isEmpty()) {
                    for (auto* p = objsAll->first(); p != nullptr;
                         p = (p != objsAll->last()) ? objsAll->next(p) : nullptr) {
                        GameObject* o = p->getElement();
                        if (o && nombreBuscado == o->inputName) {
                            obj = o;
                            break;
                        }
                    }
                }
            }
            if (obj) {
                inspeccionados.push_back(gameObjectJson(obj));
            } else {
                inspeccionados.push_back({{"query", target}, {"found", false}});
            }
        }
    }

    const nlohmann::json mapaPartida = datosPartidaAJson();
    const std::size_t tareasPendientes = ScriptRuntime::tareas().activas();
    const int scriptsCargadosFinal = static_cast<int>(activos.size());

    std::string renderSalida;
    if (argumentos.contains("renderOutput") && !argumentos["renderOutput"].get<std::string>().empty()) {
        fs::path destino(argumentos["renderOutput"].get<std::string>());
        if (destino.is_relative()) destino = fs::path(ProjectPaths::directorioProyecto(proyecto)) / destino;
        std::string errRender;
        if (escenaTieneContenido3D(registro)) {
            OpcionesRender3D op3d;
            op3d.width = rw;
            op3d.height = rh;
            op3d.dibujarHud = includeUI;
            op3d.particulas = &sistemaParticulas;
            ResumenRender3D res3d;
            if (renderizarEscena3DPng(registro, op3d, destino, res3d, errRender)) {
                renderSalida = AssetPath::normalize(destino.string());
            }
        } else {
            const float fondo[4] = {0.06f, 0.06f, 0.09f, 1.0f};
            int dibujados = 0;
            if (renderizarEscena2DPng(registro, vp, destino, fondo, dibujados, errRender, includeUI)) {
                renderSalida = AssetPath::normalize(destino.string());
            }
        }
    }

    // Capturar estado final de widgets solicitados en expect ANTES de detener/limpiar.
    std::unordered_map<std::string, EstadoWidgetSim> widgetsFinales;
    if (argumentos.contains("expect") && argumentos["expect"].is_object()) {
        const auto& expPre = argumentos["expect"];
        for (const char* campo : {"widgetText", "widgetVisible"}) {
            if (expPre.contains(campo) && expPre[campo].is_object()) {
                for (auto it = expPre[campo].begin(); it != expPre[campo].end(); ++it) {
                    if (widgetsFinales.find(it.key()) == widgetsFinales.end()) {
                        widgetsFinales[it.key()] = consultarWidgetEnEscena(registro, it.key());
                    }
                }
            }
        }
    }

    audioHeadless.esperarPilaVacia();
    const std::string musicaActiva = obtenerMusicaActualAudio(audioHeadless);
    const bool musicaSonando = audioHeadless.musicaSonando();

    escalaTiempoFinal = MotorScript::obtenerEscalaTiempo();
    cierreSolicitado = cierreSolicitado || MotorScript::cierreJuegoSolicitado();
    MotorScript::esperarGuardadosUsuarioPendientes();
    {
        CapturaCoutGuard capturaStop;
        detenerYDescargarScripts(framesEjecutados, /*finPartida=*/true, {});
    }
    audioHeadless.detenerMusica(0.0f);
    audioHeadless.esperarPilaVacia();
    MotorScript::inyectarEscenasScript(nullptr);
    MotorScript::inyectarServiciosScript(nullptr, nullptr, nullptr);
    MotorScript::reiniciarEstadoRuntimeV32();
    DatosPartida::global().quitarOyentesDe(nullptr);
    AvisosEscenaScript::global().quitarDe(nullptr);
    DatosPartida::global().limpiar();

    if (saveState) {
        guardarEscena(*contexto, proyecto);
    } else if (!respaldosIniciales.empty()) {
        // Restaurar overrides efimeros en memoria (crucial en batch session:true)
        for (const auto& resp : respaldosIniciales) {
            if (!resp.obj || !contexto->registro().contains(resp.obj)) continue;
            resp.obj->setState(resp.activo);
            if (resp.tieneTransform) {
                if (Transform* tr = resp.obj->getComponent<Transform>()) {
                    tr->setTranslatef(resp.pos[0], resp.pos[1], resp.pos[2]);
                    tr->setRotatef(resp.rot[0], resp.rot[1], resp.rot[2], resp.rot[3]);
                    tr->setScalef(resp.esc[0], resp.esc[1], resp.esc[2]);
                }
            }
        }
    }

    // Estado de los animadores al terminar.
    nlohmann::json animadores = nlohmann::json::array();
    auto* objs = registro.getGameObjects();
    if (objs && !objs->isEmpty()) {
        for (auto* p = objs->first(); p != nullptr;
             p = (p != objs->last()) ? objs->next(p) : nullptr) {
            GameObject* obj = p->getElement();
            if (!obj) continue;
            if (auto* anim = obj->getComponent<Animador2D>()) {
                animadores.push_back({{"id", obj->getId()},
                                      {"name", obj->inputName},
                                      {"frame", anim->getFrameActual()},
                                      {"totalFrames", anim->getTotalFrames()},
                                      {"playing", anim->getReproduciendo()}});
            }
        }
    }

    // Evaluacion opcional de aserciones `expect`.
    nlohmann::json expectativas;
    if (argumentos.contains("expect") && argumentos["expect"].is_object()) {
        const auto& exp = argumentos["expect"];
        int totalExp = 0;
        nlohmann::json fallosExp = nlohmann::json::array();

        if (exp.contains("noLoadErrors") && exp["noLoadErrors"].is_boolean() &&
            exp["noLoadErrors"].get<bool>()) {
            ++totalExp;
            if (!erroresCarga.empty()) {
                fallosExp.push_back("Se esperaban 0 errores de carga, hubo " +
                                    std::to_string(erroresCarga.size()));
            }
        }
        if (exp.contains("minScriptsLoaded") && exp["minScriptsLoaded"].is_number_integer()) {
            ++totalExp;
            const int minS = exp["minScriptsLoaded"].get<int>();
            if (scriptsCargadosFinal < minS) {
                fallosExp.push_back("scriptsLoaded (" + std::to_string(scriptsCargadosFinal) +
                                    ") < " + std::to_string(minS));
            }
        }
        if (exp.contains("maxWarnings") && exp["maxWarnings"].is_number_integer()) {
            ++totalExp;
            const int maxW = exp["maxWarnings"].get<int>();
            const int actualW = bounds.value("warningCount", 0);
            if (actualW > maxW) {
                fallosExp.push_back("warningCount (" + std::to_string(actualW) +
                                    ") > " + std::to_string(maxW));
            }
        }
        if (exp.contains("consoleContains")) {
            std::string todoConsola;
            for (const auto& l : consolaLineas) {
                todoConsola += l;
                todoConsola.push_back('\n');
            }
            const auto revisarTexto = [&](const std::string& buscado) {
                ++totalExp;
                if (todoConsola.find(buscado) == std::string::npos) {
                    fallosExp.push_back("consoleOutput no contiene '" + buscado + "'");
                }
            };
            if (exp["consoleContains"].is_string()) {
                revisarTexto(exp["consoleContains"].get<std::string>());
            } else if (exp["consoleContains"].is_array()) {
                for (const auto& it : exp["consoleContains"]) {
                    if (it.is_string()) revisarTexto(it.get<std::string>());
                }
            }
        }
        if (exp.contains("animatorFrames") && exp["animatorFrames"].is_object()) {
            for (auto it = exp["animatorFrames"].begin(); it != exp["animatorFrames"].end(); ++it) {
                ++totalExp;
                const std::string clave = it.key();
                const int esperado = it.value().is_number_integer() ? it.value().get<int>() : -1;
                bool encontrado = false;
                for (const auto& a : animadores) {
                    if (a.value("name", "") == clave || std::to_string(a.value("id", -1)) == clave) {
                        encontrado = true;
                        const int actualF = a.value("frame", -1);
                        if (actualF != esperado) {
                            fallosExp.push_back("animador '" + clave + "' en frame " +
                                                std::to_string(actualF) + ", esperado " +
                                                std::to_string(esperado));
                        }
                        break;
                    }
                }
                if (!encontrado) {
                    fallosExp.push_back("no se encontro animador '" + clave + "'");
                }
            }
        }
        if (exp.contains("activeScene") && exp["activeScene"].is_string()) {
            ++totalExp;
            const std::string esperado = exp["activeScene"].get<std::string>();
            if (simEscenas.actualNombre != esperado && simEscenas.actualId != esperado) {
                fallosExp.push_back("activeScene actual '" + simEscenas.actualNombre + "' (" +
                                    simEscenas.actualId + "), esperado '" + esperado + "'");
            }
        }
        if (exp.contains("musicPlaying") && exp["musicPlaying"].is_boolean()) {
            ++totalExp;
            const bool esperado = exp["musicPlaying"].get<bool>();
            if (musicaSonando != esperado) {
                fallosExp.push_back(std::string("musicPlaying=") +
                                    (musicaSonando ? "true" : "false") + ", esperado " +
                                    (esperado ? "true" : "false"));
            }
        }
        if (exp.contains("activeMusic") && exp["activeMusic"].is_string()) {
            ++totalExp;
            const std::string esperado = AssetPath::normalize(exp["activeMusic"].get<std::string>());
            const std::string actualNorm = AssetPath::normalize(musicaActiva);
            const bool coincide =
                actualNorm == esperado ||
                (!esperado.empty() && actualNorm.size() >= esperado.size() &&
                 actualNorm.compare(actualNorm.size() - esperado.size(), esperado.size(),
                                    esperado) == 0);
            if (!coincide) {
                fallosExp.push_back("activeMusic actual '" + actualNorm + "', esperado '" +
                                    esperado + "'");
            }
        }
        if (exp.contains("noRuntimeErrors") && exp["noRuntimeErrors"].is_boolean() &&
            exp["noRuntimeErrors"].get<bool>()) {
            ++totalExp;
            if (!erroresRuntime.empty()) {
                fallosExp.push_back("Se esperaban 0 errores de runtime, hubo " +
                                    std::to_string(erroresRuntime.size()));
            }
        }
        if (exp.contains("partida") && exp["partida"].is_object()) {
            for (auto it = exp["partida"].begin(); it != exp["partida"].end(); ++it) {
                ++totalExp;
                const std::string& clave = it.key();
                const auto& esperado = it.value();
                if (esperado.is_null()) {
                    if (mapaPartida.contains(clave)) {
                        fallosExp.push_back("partida['" + clave + "'] existe, se esperaba ausente");
                    }
                    continue;
                }
                if (!mapaPartida.contains(clave)) {
                    fallosExp.push_back("partida['" + clave + "'] no existe, esperado " +
                                        esperado.dump());
                    continue;
                }
                const auto& actual = mapaPartida[clave];
                bool igual = false;
                if (esperado.is_number() && actual.is_number()) {
                    igual = std::abs(actual.get<double>() - esperado.get<double>()) <= 1e-4;
                } else {
                    igual = (actual == esperado);
                }
                if (!igual) {
                    fallosExp.push_back("partida['" + clave + "']=" + actual.dump() +
                                        ", esperado " + esperado.dump());
                }
            }
        }
        if (exp.contains("widgetText") && exp["widgetText"].is_object()) {
            for (auto it = exp["widgetText"].begin(); it != exp["widgetText"].end(); ++it) {
                ++totalExp;
                const std::string& wid = it.key();
                const std::string esperado = it.value().is_string() ? it.value().get<std::string>() : "";
                const auto fit = widgetsFinales.find(wid);
                if (fit == widgetsFinales.end() || !fit->second.encontrado) {
                    fallosExp.push_back("widget '" + wid + "' no encontrado");
                } else if (fit->second.texto != esperado) {
                    fallosExp.push_back("widgetText['" + wid + "']='" + fit->second.texto +
                                        "', esperado '" + esperado + "'");
                }
            }
        }
        if (exp.contains("widgetVisible") && exp["widgetVisible"].is_object()) {
            for (auto it = exp["widgetVisible"].begin(); it != exp["widgetVisible"].end(); ++it) {
                ++totalExp;
                const std::string& wid = it.key();
                const bool esperado = it.value().is_boolean() && it.value().get<bool>();
                const auto fit = widgetsFinales.find(wid);
                if (fit == widgetsFinales.end() || !fit->second.encontrado) {
                    fallosExp.push_back("widget '" + wid + "' no encontrado");
                } else if (fit->second.visible != esperado) {
                    fallosExp.push_back("widgetVisible['" + wid + "']=" +
                                        std::string(fit->second.visible ? "true" : "false") +
                                        ", esperado " + (esperado ? "true" : "false"));
                }
            }
        }
        expectativas = {
            {"passed", fallosExp.empty()},
            {"total", totalExp},
            {"failures", std::move(fallosExp)},
        };
    }

    nlohmann::json historialEscenasJson = nlohmann::json::array();
    for (const auto& t : simEscenas.historial) {
        historialEscenasJson.push_back({
            {"frame", t.frame},
            {"from", t.from},
            {"fromId", t.fromId},
            {"to", t.to},
            {"toId", t.toId},
            {"type", t.type},
        });
    }

    nlohmann::json out = {
        {"project", proyecto},
        {"activeScene", {{"id", simEscenas.actualId}, {"name", simEscenas.actualNombre}}},
        {"sceneTransitions", simEscenas.transiciones},
        {"sceneHistory", std::move(historialEscenasJson)},
        {"activeMusic", musicaActiva},
        {"musicPlaying", musicaSonando},
        {"partida", mapaPartida},
        {"tasks", {{"dispatched", tareasDespachadas},
                   {"completed", tareasCompletadas},
                   {"pending", tareasPendientes}}},
        {"framesRun", framesEjecutados},
        {"dt", dt},
        {"timeScale", escalaTiempoFinal},
        {"quitRequested", cierreSolicitado},
        {"scriptsLoaded", scriptsCargadosFinal},
        {"scriptsFailed", static_cast<int>(erroresCarga.size())},
        {"errors", std::move(erroresCarga)},
        {"scriptErrors", std::move(erroresRuntime)},
        {"consoleOutput", std::move(consolaLineas)},
        {"animators", std::move(animadores)},
        {"includeUI", includeUI},
        {"stepComponents", stepComponents},
        {"stepPhysics", stepPhysics},
        {"physicsContactEvents", totalContactosFisicos},
        {"runScripts", runScripts},
        {"savedState", saveState},
        {"timelineEvents", static_cast<int>(timeline.size() + totalHoldsDeclarados)},
        {"warningCount", bounds["warningCount"]},
        {"warnings", bounds["objects"]},
    };
    if (argumentos.contains("inspect")) out["inspected"] = std::move(inspeccionados);
    if (argumentos.contains("captureFrames")) out["captures"] = std::move(capturasJson);
    if (argumentos.contains("initialTransforms")) {
        out["initialTransformsApplied"] = initialTransformsAplicados;
    }
    if (!expectativas.is_null()) out["expectations"] = std::move(expectativas);
    if (!renderSalida.empty()) out["renderOutput"] = renderSalida;
    return ResultadoComando::exito(std::move(out));
}

}  // namespace funshi
