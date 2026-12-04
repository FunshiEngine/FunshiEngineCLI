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
// Lanza un ejecutable desacoplado de la CLI (el editor del motor).
#ifndef FUNSHI_PROYECTOS_LANZAR_MOTOR_H
#define FUNSHI_PROYECTOS_LANZAR_MOTOR_H

#include <string>
#include <vector>

namespace funshi {

struct PedidoLanzamiento {
    std::string ejecutable;
    std::vector<std::string> argumentos;  // sin el ejecutable
    std::string raizDatos;                // FUNSHI_DATA_DIR del proceso hijo
};

// Arranca el proceso en su propia sesion (no muere con la CLI ni con la
// terminal), en la carpeta del ejecutable y sin heredar la entrada/salida.
// `pid` recibe el del proceso nuevo. false con el motivo si no arranco.
bool lanzarDesacoplado(const PedidoLanzamiento& pedido, long long& pid, std::string& error);

}  // namespace funshi

#endif  // FUNSHI_PROYECTOS_LANZAR_MOTOR_H
