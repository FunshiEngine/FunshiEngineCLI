/*
 * Copyright 2024 FunshiEngine
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// LlmConfig: ubicación, carga/guardado y rutas efectivas. Validación y
// (de)serialización JSON en LlmConfig_Json.cpp.
#include "Agente/LLM/Config/LlmConfig.h"
#include "Agente/LLM/Local/LlamaBinarios.h"
#include "Proyectos/CarpetaDatos.h"

#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>

namespace funshi::agente::llm {

namespace {

constexpr const char* kArchivoConfig = "llm-config.json";

// Carpeta de configuración por usuario cuando no hay una `.agentes/` en el
// directorio actual ni en sus padres. Usa FUNSHI_HOME/config cuando existe
// raiz del ecosistema para compartir configuracion con FunshiEngineAI.
std::filesystem::path directorioConfigGlobal() {
    const std::string funshiHome = funshi::directorioFunshiHome();
    if (!funshiHome.empty()) {
        return std::filesystem::path(funshiHome) / "config";
    }
#ifdef _WIN32
    if (const char* appData = std::getenv("LOCALAPPDATA"); appData && *appData) {
        return std::filesystem::path(appData) / "FunshiEngine" / "config";
    }
    if (const char* appData = std::getenv("APPDATA"); appData && *appData) {
        return std::filesystem::path(appData) / "FunshiEngine" / "config";
    }
    if (const char* perfil = std::getenv("USERPROFILE"); perfil && *perfil) {
        return std::filesystem::path(perfil) / ".agentes";
    }
#endif
    const char* home = std::getenv("HOME");
    return std::filesystem::path(home && *home ? home : ".") / ".agentes";
}

// Cache de la última lectura: evita leer y parsear el JSON en cada llamada.
struct CacheConfig {
    std::filesystem::path ruta;
    std::filesystem::file_time_type modificado{};
    std::uintmax_t tamano = 0;
    LlmConfig config;
    bool valida = false;
};
std::mutex& mutexConfig() {
    static auto* m = new std::mutex;  // nunca se destruye: hay hilos en segundo plano
    return *m;
}
CacheConfig& cacheConfig() {
    static auto* c = new CacheConfig;
    return *c;
}

}  // namespace

std::filesystem::path LlmConfig::configPath() {
    // 1. Override explícito (tests, instalaciones portables).
    if (const char* dir = std::getenv("FUNSHI_CONFIG_DIR"); dir && *dir) {
        return std::filesystem::path(dir) / kArchivoConfig;
    }
    // 2. `.agentes/llm-config.json` en el directorio actual o en sus padres:
    //    funciona igual se abra la CLI desde la raíz del repo o desde build/.
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::current_path(ec);
    if (!ec) {
        for (int nivel = 0; nivel < 32 && !dir.empty(); ++nivel) {
            const auto candidato = dir / ".agentes" / kArchivoConfig;
            if (std::filesystem::is_regular_file(candidato, ec)) return candidato;
            const auto padre = dir.parent_path();
            if (padre == dir) break;
            dir = padre;
        }
    }
    // 3. Configuración global por usuario.
    return directorioConfigGlobal() / kArchivoConfig;
}

std::filesystem::path LlmConfig::directorioBaseConfig() {
    // Las rutas relativas de la config se resuelven respecto de la carpeta que
    // contiene `.agentes/` (no del cwd), para que no cambien de significado.
    const auto dirConfig = configPath().parent_path();
    if (dirConfig.filename() == ".agentes") return dirConfig.parent_path();
    return dirConfig;
}

namespace {

std::string quitarComentariosJsonc(const std::string& in) {
    std::string out; out.reserve(in.size());
    bool str=false, esc=false, line=false, block=false;
    for (size_t i=0;i<in.size();++i) {
        char c=in[i], n=i+1<in.size()?in[i+1]:0;
        if (line) { if (c=='\n'){line=false; out.push_back(c);} continue; }
        if (block) { if (c=='*'&&n=='/'){block=false;++i;} continue; }
        if (str) { out.push_back(c); if (esc) esc=false; else if (c=='\\') esc=true; else if (c=='"') str=false; continue; }
        if (c=='/'&&n=='/') { line=true; ++i; continue; }
        if (c=='/'&&n=='*') { block=true; ++i; continue; }
        if (c=='"') str=true; out.push_back(c);
    }
    return out;
}

std::optional<nlohmann::json> leerJsonFlexible(const std::filesystem::path& p) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return std::nullopt;
    std::ifstream f(p); if (!f.is_open()) return std::nullopt;
    std::string contenido((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    try { return nlohmann::json::parse(contenido); } catch (...) {}
    try { return nlohmann::json::parse(quitarComentariosJsonc(contenido)); } catch (...) {}
    return std::nullopt;
}

void aplicarConfigCompat(LlmConfig& cfg, const nlohmann::json& j, bool soloFaltantes) {
    auto setStr = [&](const char* k, std::string& dst) {
        if (j.contains(k) && j[k].is_string() && (!soloFaltantes || dst.empty())) dst = j[k].get<std::string>();
    };
    setStr("provider", cfg.provider);
    if (j.contains("model") && j["model"].is_string() && (!soloFaltantes || cfg.modelName.empty() || cfg.modelName == "phi-4-mini")) {
        std::string err; if (!cfg.aplicarModelRef(j["model"].get<std::string>(), err)) cfg.modelName = j["model"].get<std::string>();
    }
    setStr("modelName", cfg.modelName);
    if (j.contains("baseURL") && j["baseURL"].is_string() && (!soloFaltantes || cfg.remoteBaseUrl.empty())) cfg.remoteBaseUrl = j["baseURL"].get<std::string>();
    if (j.contains("remoteBaseUrl") && j["remoteBaseUrl"].is_string() && (!soloFaltantes || cfg.remoteBaseUrl.empty())) cfg.remoteBaseUrl = j["remoteBaseUrl"].get<std::string>();
    if (j.contains("apiKey") && j["apiKey"].is_string() && (!soloFaltantes || cfg.apiKey.empty())) cfg.apiKey = j["apiKey"].get<std::string>();
    auto aplicarKey = [&](const std::string& prov, const std::string& key){
        if (prov=="google") { if (!soloFaltantes || cfg.googleApiKey.empty()) cfg.googleApiKey=key; }
        else if (prov=="nvidia") { if (!soloFaltantes || cfg.nvidiaApiKey.empty()) cfg.nvidiaApiKey=key; }
        else { if (!soloFaltantes || cfg.apiKey.empty()) cfg.apiKey=key; }
    };
    const std::string prov = cfg.providerEfectivo();
    if (j.contains("providers") && j["providers"].is_object()) {
        auto it = j["providers"].find(prov);
        if (it != j["providers"].end() && it->is_object()) {
            const auto& p = *it;
            if (p.contains("options") && p["options"].is_object()) {
                const auto& o = p["options"];
                if (o.contains("apiKey") && o["apiKey"].is_string()) aplicarKey(prov, o["apiKey"].get<std::string>());
                if (o.contains("baseURL") && o["baseURL"].is_string() && (!soloFaltantes || cfg.remoteBaseUrl.empty())) cfg.remoteBaseUrl = o["baseURL"].get<std::string>();
            }
            if (p.contains("apiKey") && p["apiKey"].is_string()) aplicarKey(prov, p["apiKey"].get<std::string>());
            // providers.<prov>.models: si hay modelo configurado, conservar; si no, tomar el primero/default.
            if (p.contains("models") && p["models"].is_object() && (cfg.modelName.empty() || cfg.modelName == "phi-4-mini")) {
                for (auto m = p["models"].begin(); m != p["models"].end(); ++m) { cfg.modelName = m.key(); break; }
            }
        }
    }
}

}  // namespace

LlmConfig LlmConfig::load() {
    const auto path = configPath();
    std::error_code ec;
    LlmConfig cfg = defaults();
    if (std::filesystem::is_regular_file(path, ec)) {
        const auto modificado = std::filesystem::last_write_time(path, ec);
        const auto tamano = std::filesystem::file_size(path, ec);
        bool desdeCache = false;
        {
            std::lock_guard<std::mutex> lock(mutexConfig());
            const CacheConfig& c = cacheConfig();
            if (c.valida && c.ruta == path && c.modificado == modificado && c.tamano == tamano) {
                cfg = c.config; desdeCache = true;
            }
        }
        if (!desdeCache) {
            try { std::ifstream f(path); nlohmann::json j = nlohmann::json::parse(f); cfg = fromJson(j); }
            catch (...) { cfg = defaults(); }
            std::lock_guard<std::mutex> lock(mutexConfig());
            cacheConfig() = CacheConfig{path, modificado, tamano, cfg, true};
        }
    }
    const std::vector<std::filesystem::path> candidatos = {
        directorioBaseConfig() / "opencode.json",
        directorioBaseConfig() / "opencode.jsonc",
        std::filesystem::current_path() / "opencode.json",
        std::filesystem::current_path() / "opencode.jsonc",
    };
    const bool tieneConfigNativa = std::filesystem::is_regular_file(path, ec);
    for (const auto& c : candidatos) if (auto j = leerJsonFlexible(c)) aplicarConfigCompat(cfg, *j, tieneConfigNativa);
    return cfg;
}

void LlmConfig::save() const {
    const auto path = configPath();
    std::filesystem::create_directories(path.parent_path());
    // Escritura atómica: varios hilos (TUI, descargas) pueden guardar.
    auto temporal = path;
    temporal += ".tmp";
    {
        std::ofstream f(temporal, std::ios::trunc);
        if (!f) throw std::runtime_error("No se pudo escribir " + temporal.string());
        f << toJson().dump(2);
        if (!f) throw std::runtime_error("No se pudo escribir " + temporal.string());
    }
    std::error_code ec;
    std::filesystem::rename(temporal, path, ec);
    if (ec) {
        std::filesystem::remove(temporal, ec);
        throw std::runtime_error("No se pudo guardar " + path.string());
    }
    std::lock_guard<std::mutex> lock(mutexConfig());
    cacheConfig().valida = false;
}

LlmConfig LlmConfig::defaults() {
    LlmConfig cfg;
    cfg.modelCatalog = {
        {"phi-4-mini", "Phi-4-mini-instruct (Q4_K_M) · por defecto",
         "unsloth/Phi-4-mini-instruct-GGUF", "Phi-4-mini-instruct-Q4_K_M.gguf", 2.4,
         "Modelo por defecto: rápido y bueno en español para docs."},
        {"qwen3-4b", "Qwen3-4B-instruct (Q4_K_M)",
         "unsloth/Qwen3-4B-Instruct-2507-GGUF", "Qwen3-4B-Instruct-2507-Q4_K_M.gguf", 2.6,
         "Alternativa multilingüe compacta."},
        {"llama-3.2-3b", "Llama-3.2-3B-instruct (Q4_K_M)",
         "unsloth/Llama-3.2-3B-Instruct-GGUF", "Llama-3.2-3B-Instruct-Q4_K_M.gguf", 2.0,
         "El más liviano del catálogo."}
    };
    cfg.apiPresets = {
        {"google", "Google Gemini (OpenAI compatible)",
         "https://generativelanguage.googleapis.com/v1beta/openai/", "", ""},
        {"nvidia", "NVIDIA NIM (OpenAI compatible)",
         "https://integrate.api.nvidia.com/v1", "", ""},
    };
    return cfg;
}

namespace {
std::filesystem::path resolverRutaConfig(const std::string& valor,
                                         const std::filesystem::path& defecto) {
    if (valor.empty()) return defecto;
    std::filesystem::path p(valor);
    if (p.is_absolute()) return p;
    return LlmConfig::directorioBaseConfig() / p;
}
}  // namespace

std::filesystem::path LlmConfig::localInferenceDirEfectivo() const {
    if (!localInferenceDir.empty()) {
        return resolverRutaConfig(localInferenceDir, {});
    }
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (!home) home = std::getenv("USERPROFILE");
#endif
    return std::filesystem::path(home ? home : ".") / ".agentes" / "local-inference";
}

std::filesystem::path LlmConfig::modelsDirEfectivo() const {
    if (!modelsDir.empty() && modelsDir != "models/texto") {
        return resolverRutaConfig(modelsDir, {});
    }
    // Si ya existe la carpeta legacy con modelos descargados, se respeta.
    const auto legacy = localInferenceDirEfectivo() / "models";
    std::error_code ec;
    if (std::filesystem::is_directory(legacy, ec) && !std::filesystem::is_empty(legacy, ec)) {
        return legacy;
    }
    // Compartida con FunshiEngineAI: <FUNSHI_HOME>/models/texto.
    const std::string funshiHome = funshi::directorioFunshiHome();
    if (!funshiHome.empty()) {
        return std::filesystem::path(funshiHome) / "models" / "texto";
    }
    return legacy;
}

std::filesystem::path LlmConfig::hfCacheDirEfectivo() const {
    if (!hfCacheDir.empty()) {
        return resolverRutaConfig(hfCacheDir, {});
    }
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (!home) home = std::getenv("USERPROFILE");
#endif
    return std::filesystem::path(home ? home : ".") / ".agentes" / "hf-cache";
}

std::filesystem::path LlmConfig::llamaRepoDirEfectivo() const {
    if (!llamaRepoDir.empty()) {
        return resolverRutaConfig(llamaRepoDir, {});
    }
    return localInferenceDirEfectivo() / "llama.cpp";
}

std::filesystem::path LlmConfig::llamaServerPathEfectivo() const {
    if (!llamaServerPath.empty()) {
        return resolverRutaConfig(llamaServerPath, {});
    }
    // Binario oficial administrado (descargado en <localInferenceDir>/llama-bin).
    const std::filesystem::path instalado = rutaLlamaServerInstalado(localInferenceDirEfectivo());
    if (!instalado.empty()) return instalado;
    return localInferenceDirEfectivo() / "llama-bin";
}

std::filesystem::path LlmConfig::documentosDirEfectivo() const {
    if (!documentosDir.empty()) return resolverRutaConfig(documentosDir, {});
    return configPath().parent_path() / "documentos";
}

std::filesystem::path LlmConfig::projectsDataDirEfectivo() const {
    namespace fs = std::filesystem;
    if (projectsDataDir.empty()) return {};
    fs::path p(projectsDataDir);
    if (!p.is_absolute()) p = directorioBaseConfig() / p;
    p = p.lexically_normal();
    if (!p.has_filename()) p = p.parent_path();  // ruta terminada en separador
    std::error_code ec;
    if (fs::is_directory(p / "Proyects", ec)) return p;
    // Apunta a la carpeta de proyectos en sí: la raíz es la de arriba.
    if (p.filename() == "Proyects") return p.parent_path();
    // Apunta a otra carpeta junto a Proyects/ (típico: "Projects"). Solo se
    // corrige si esa carpeta no tiene proyectos propios, para no ocultarlos.
    const fs::path padre = p.parent_path();
    if (fs::is_directory(padre / "Proyects", ec)) {
        const bool vacia = !fs::exists(p, ec) || (fs::is_directory(p, ec) && fs::is_empty(p, ec));
        if (vacia) return padre;
    }
    return p;
}

void LlmConfig::aplicarRutasEntorno() const {
    // Orden: esta configuracion > FUNSHI_DATA_DIR del usuario > la carpeta que
    // anoto el editor > junto al ejecutable (ver Proyectos/CarpetaDatos.h).
    // Una ruta de otro sistema se pasa tal cual para que se descarte con aviso.
    std::string config;
    if (!projectsDataDir.empty())
        config = esRutaDeOtroSistema(projectsDataDir) ? projectsDataDir
                                                      : projectsDataDirEfectivo().string();
    aplicarCarpetaDatos(config);
}

int LlmConfig::effectiveMaxTokens() const {
    if (power == "low") return 256;
    if (power == "high") return std::max(maxTokens, 4096);
    if (power == "xhigh") return std::max(maxTokens, 8192);
    return maxTokens;
}

std::string LlmConfig::providerEfectivo() const {
    if (!provider.empty()) return provider;
    if (isLocalhostUrl()) return "local";
    const std::string url = remoteBaseUrlEfectiva();
    if (url.find("generativelanguage.googleapis.com") != std::string::npos) return "google";
    if (url.find("integrate.api.nvidia.com") != std::string::npos) return "nvidia";
    if (!remoteBaseUrl.empty()) return "custom";
    return "";
}

namespace {

std::string leerClaveDeCredentialsCompartido(const std::string& prov, const std::string& baseUrl) {
    const std::string funshiHome = funshi::directorioFunshiHome();
    if (funshiHome.empty()) return {};
    const std::filesystem::path archivo = std::filesystem::path(funshiHome) / "config" / "credentials.json";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(archivo, ec)) return {};
    std::ifstream in(archivo, std::ios::binary);
    if (!in) return {};
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("keys") || !j["keys"].is_object()) return {};
    const auto& keys = j["keys"];

    auto resolver = [](const std::string& raw) -> std::string {
        return LlmConfig::resolverValorConfig(raw);
    };
    if (!prov.empty() && keys.contains(prov) && keys[prov].is_string()) {
        const std::string v = resolver(keys[prov].get<std::string>());
        if (!v.empty()) return v;
    }
    // Respaldo para servidores propios guardados por host:puerto ("custom:<host>").
    if (!baseUrl.empty()) {
        const std::size_t esquema = baseUrl.find("://");
        if (esquema != std::string::npos) {
            const std::size_t inicio = esquema + 3;
            const std::size_t fin = baseUrl.find('/', inicio);
            const std::string host = baseUrl.substr(inicio, fin == std::string::npos ? std::string::npos : fin - inicio);
            const std::string customId = "custom:" + host;
            if (keys.contains(customId) && keys[customId].is_string()) {
                const std::string v = resolver(keys[customId].get<std::string>());
                if (!v.empty()) return v;
            }
        }
    }
    return {};
}

}  // namespace

std::string LlmConfig::apiKeyEfectiva() const {
    const std::string prov = providerEfectivo();
    auto res = [](const std::string& v){ return LlmConfig::resolverValorConfig(v); };
    if (prov == "google" && !googleApiKey.empty()) return res(googleApiKey);
    if (prov == "nvidia" && !nvidiaApiKey.empty()) return res(nvidiaApiKey);
    if (prov == "local" && apiKey.empty()) return "local";
    const std::string localKey = res(apiKey);
    if (!localKey.empty()) return localKey;
    return leerClaveDeCredentialsCompartido(prov, remoteBaseUrlEfectiva());
}

std::string LlmConfig::remoteBaseUrlEfectiva() const {
    return resolverValorConfig(remoteBaseUrl);
}

std::string LlmConfig::varianteEfectiva() const {
    if (thinking.empty() || thinking == "off") return {};
    return thinking;
}

std::string LlmConfig::modelRefEfectivo() const {
    const std::string prov = providerEfectivo();
    if (prov.empty() || modelName.empty()) return {};
    std::string ref = prov + "/" + modelName;
    const std::string var = varianteEfectiva();
    if (!var.empty()) ref += "#" + var;
    return ref;
}

bool LlmConfig::aplicarModelRef(const std::string& ref, std::string& error) {
    if (ref.empty()) { modelRef.clear(); return true; }
    const auto hash = ref.find('#');
    const std::string base = hash == std::string::npos ? ref : ref.substr(0, hash);
    const std::string var = hash == std::string::npos ? std::string() : ref.substr(hash + 1);
    const auto slash = base.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= base.size()) {
        error = "modelRef debe tener formato provider/model o provider/model#variant";
        return false;
    }
    const std::string prov = base.substr(0, slash);
    const std::string model = base.substr(slash + 1);
    if (prov.find('/') != std::string::npos || prov.find('#') != std::string::npos ||
        model.find('#') != std::string::npos) {
        error = "modelRef inválido";
        return false;
    }
    static const std::vector<std::string> variantesOk = {"", "off", "low", "medium", "high", "xhigh"};
    if (std::find(variantesOk.begin(), variantesOk.end(), var) == variantesOk.end()) {
        error = "variante de modelRef debe ser low, medium, high, xhigh u off";
        return false;
    }
    provider = prov;
    modelName = model;
    if (!var.empty()) thinking = var;
    modelRef = ref;
    // Ajustar URL por defecto para providers conocidos.
    if (prov == "google" && remoteBaseUrl.empty()) remoteBaseUrl = "https://generativelanguage.googleapis.com/v1beta/openai/";
    if (prov == "nvidia" && remoteBaseUrl.empty()) remoteBaseUrl = "https://integrate.api.nvidia.com/v1";
    if ((prov == "google" || prov == "nvidia" || prov == "openai" || prov == "custom") && !remoteBaseUrl.empty()) {
        mode = LlmMode::REMOTE;
    }
    return true;
}

bool LlmConfig::isLocalhostUrl() const {
    const std::string url = remoteBaseUrlEfectiva();
    if (url.empty()) return false;
    try {
        std::string host;
        size_t proto = remoteBaseUrl.find("://");
        size_t start = (proto == std::string::npos) ? 0 : proto + 3;
        size_t end = url.find(':', start);
        if (end == std::string::npos) end = url.find('/', start);
        if (end == std::string::npos) end = url.size();
        host = url.substr(start, end - start);
        std::transform(host.begin(), host.end(), host.begin(),
                       [](unsigned char c){ return std::tolower(c); });
        return host == "localhost" || host == "127.0.0.1" || host == "::1" ||
               (host.size() >= 10 && host.compare(host.size() - 10, 10, ".localhost") == 0);
    } catch (...) {
        return false;
    }
}

}  // namespace funshi::agente::llm
