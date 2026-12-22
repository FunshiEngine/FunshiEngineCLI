/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Utilidades y grupos de prueba de cli-tests (ver CliTests.cpp).
#pragma once

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pruebas_cli {

namespace fs = std::filesystem;

// Contadores globales de comprobaciones (definidos en PruebasCliComun.cpp).
extern int total;
extern int fallos;

}  // namespace pruebas_cli

#define CHECK(cond, msg) do { ++::pruebas_cli::total; if (!(cond)) { ++::pruebas_cli::fallos; std::cout << "FALLO: " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; } } while (0)

namespace pruebas_cli {

// --- Ejecución del binario ---------------------------------------------------
int codigoSalidaSistema(int rc);
std::string ejecutarSistema(const std::string& cmd);
std::string leerArchivo(const fs::path& ruta);
nlohmann::json leerJson(const fs::path& ruta);
bool esRespuestaOk(const nlohmann::json& j);
std::string codigoError(const nlohmann::json& j);
nlohmann::json solicitudJson(const std::string& comando,
                             nlohmann::json args = nlohmann::json::object());
int ejecutarPeticion(const fs::path& bin, const fs::path& peticion, const fs::path& salida);
nlohmann::json ejecutarSolicitudJson(const fs::path& bin, const fs::path& tmp,
                                     const std::string& nombre,
                                     const nlohmann::json& solicitud, int& rc);
nlohmann::json ejecutarAislado(const fs::path& bin, const fs::path& trabajo,
                               const fs::path& tmp, const std::string& nombre,
                               const nlohmann::json& solicitud, int& rc);
// Igual que ejecutarAislado pero inserta argumentos extra antes de
// --request-file (por ejemplo --project o --data-dir).
nlohmann::json ejecutarAisladoConArgumentos(const fs::path& bin, const fs::path& trabajo,
                                            const fs::path& tmp, const std::string& nombre,
                                            const std::vector<std::string>& argumentos,
                                            const nlohmann::json& solicitud, int& rc);
void fijarVariable(const char* nombre, const std::string& valor);
fs::path rutaBinarioCLI(const char* argv0);

// Directorio de trabajo aislado: cada solicitud corre en un proceso nuevo
// con cwd = `trabajo`, igual que la CLI real.
struct EntornoAislado {
    fs::path bin;
    fs::path trabajo;
    fs::path tmp;
    nlohmann::json ejecutar(const std::string& nombre, const nlohmann::json& solicitud,
                            int& rc) const {
        return ejecutarAislado(bin, trabajo, tmp, nombre, solicitud, rc);
    }
    nlohmann::json ejecutarCon(const std::string& nombre,
                               const std::vector<std::string>& argumentos,
                               const nlohmann::json& solicitud, int& rc) const {
        return ejecutarAisladoConArgumentos(bin, trabajo, tmp, nombre, argumentos, solicitud, rc);
    }
};

// --- Grupos de prueba ---------------------------------------------------------
// PruebasCliBasicas.cpp
void probarComandosBasicos(const fs::path& bin, const fs::path& tmp);
void probarRecorridoProyecto(const fs::path& bin, const fs::path& tmp);
// PruebasCliAisladas.cpp
void probarConfiguracion(const EntornoAislado& env);
void probarCoercionArgs(const EntornoAislado& env);
void probarEscenaYArchivos(const EntornoAislado& env);
void probarAgente(const EntornoAislado& env);
// PruebasCliBorrado.cpp
void probarBorrado(const EntornoAislado& env);
// PruebasCliDiagnosticos.cpp
void probarDiagnosticos(const EntornoAislado& env);
// PruebasCliAssets.cpp
void probarAssets(const EntornoAislado& env);
// PruebasCliLotes.cpp
void probarLotes(const EntornoAislado& env);
// PruebasCliInspeccion.cpp
void probarInspeccionYRender(const EntornoAislado& env);
// PruebasCli3D.cpp
void probarHerramientas3D(const EntornoAislado& env);
// PruebasCliMallas.cpp
void probarMallas(const EntornoAislado& env);
// PruebasCliCarpetaDatos.cpp
void probarCarpetaDatos(const fs::path& bin, const fs::path& tmp);
// PruebasCliEscenaMotor.cpp
void probarEscenaMotor(const EntornoAislado& env);
// PruebasCliTilemap.cpp
void probarTilemaps(const EntornoAislado& env);
// PruebasCliDatos.cpp
void probarComandosDatos(const fs::path& bin, const fs::path& tmp);
// PruebasCliProductividad.cpp
void probarProductividadYAndroid(const EntornoAislado& env);
// PruebasCliMultiEscenaCanvas.cpp
void probarMultiEscenaCanvasYSimulacion(const EntornoAislado& env);
// PruebasCliControlEditor.cpp
void probarControlEditor(const EntornoAislado& env);

}  // namespace pruebas_cli
