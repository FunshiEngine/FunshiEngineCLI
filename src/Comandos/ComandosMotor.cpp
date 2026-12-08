/*
    FunshiEngineCLI - CLI de automación del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.

    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosMotor.h"

#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <Configuracion/UbicacionMotor.h>

#include <filesystem>
#include <system_error>

#include "Nucleo/Registro.h"
#include "Proyectos/LanzarMotor.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace fs = std::filesystem;

ResultadoComando motorLanzar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"project", true, nlohmann::json::value_t::string},
        {"executable", false, nlohmann::json::value_t::string},
        {"dryRun", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    std::string nombre = argumentos["project"].get<std::string>();
    ProjectManager::Proyecto proyecto;
    if (!resolverProyectoPorNombreODirectorio(nombre, proyecto, error)) {
        registrarErrorOperacional("invalid_project", error);
        return ResultadoComando::fallo("invalid_project", error, codigosSalida::kProyectoInvalido);
    }

    std::string ejecutable = argumentos.value("executable", std::string());
    std::string origen = "args";
    if (ejecutable.empty()) {
        UbicacionMotor::Datos motor;
        if (UbicacionMotor::leer(UbicacionMotor::archivoPorDefecto(), motor)) ejecutable = motor.ejecutable;
        origen = "engine";
    }
    std::error_code ec;
    if (ejecutable.empty() || !fs::is_regular_file(fs::path(ejecutable), ec)) {
        const std::string mensaje =
            ejecutable.empty()
                ? "No se sabe donde esta el editor: abrilo una vez (anota su ubicacion) o pasa executable="
                : "No existe el ejecutable del editor: " + ejecutable;
        registrarErrorOperacional("engine_not_found", mensaje);
        return ResultadoComando::fallo("engine_not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
    }

    PedidoLanzamiento pedido;
    pedido.ejecutable = fs::absolute(fs::path(ejecutable), ec).string();
    pedido.argumentos = {"--proyecto", nombre};
    pedido.raizDatos = ProjectPaths::directorioBase();
    nlohmann::json resultado = {{"project", nombre},
                                {"executable", pedido.ejecutable},
                                {"executableOrigin", origen},
                                {"arguments", pedido.argumentos},
                                {"dataRoot", pedido.raizDatos}};
    if (argumentos.value("dryRun", false)) {
        resultado["launched"] = false;
        return ResultadoComando::exito(std::move(resultado));
    }
    long long pid = 0;
    if (!lanzarDesacoplado(pedido, pid, error)) {
        registrarErrorOperacional("launch_failed", error);
        return ResultadoComando::fallo("launch_failed", error, codigosSalida::kFalloGeneral);
    }
    registrarEvento("Editor lanzado", nombre + " (pid " + std::to_string(pid) + ")");
    resultado["launched"] = true;
    resultado["pid"] = pid;
    return ResultadoComando::exito(std::move(resultado));
}

}  // namespace funshi
