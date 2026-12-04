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
#ifndef FUNSHI_COMANDOS_DATOS_H
#define FUNSHI_COMANDOS_DATOS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// Carpetas de datos (FunshiEngine-DATA) de la CLI y del editor. Las rutas de
// los argumentos son relativas a la raiz elegida (root=cli|engine) y nunca
// pueden salir de ella.

// data.paths: las dos raices, de donde sale la de la CLI y si coinciden.
ResultadoComando datosRutas(const nlohmann::json& argumentos);

// data.list root=cli|engine path=<relativa> depth=1..5: archivos y carpetas
// con tipo, tamano y fecha (hasta 2000 entradas; no entra en enlaces).
ResultadoComando datosListar(const nlohmann::json& argumentos);

// data.copy from=cli|engine to=cli|engine path=<relativa> dest=<relativa>
// overwrite=false: copia un archivo o una carpeta entre (o dentro de) las
// carpetas de datos. No pisa nada sin overwrite (que reemplaza archivos y no
// borra los que sobran) ni copia una carpeta dentro de si misma.
ResultadoComando datosCopiar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_DATOS_H
