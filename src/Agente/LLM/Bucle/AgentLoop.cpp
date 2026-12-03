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

// AgentLoop: bucle modelo → herramientas → modelo. El saneado de tool calls
// está en ToolCallSanitizer.cpp y el modo prompt en PromptToolParser.cpp.
#include "Agente/LLM/Bucle/AgentLoop.h"
#include "Util/LogCrash.h"
#include "Agente/LLM/Cliente/LlmGateway.h"
#include "Agente/LLM/Bucle/SeparadorPensamiento.h"
#include "Agente/LLM/Bucle/PlanTrabajo.h"
#include <chrono>
#include <cstdio>
#include <thread>
#include <sstream>
#include <algorithm>
#include <map>
#include <regex>
#include <vector>

namespace funshi::agente::llm {

namespace {

std::string segundos(long ms) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f s", static_cast<double>(ms) / 1000.0);
    return buf;
}

// "ronda 2 · 3.4 s (1.er token 1.2 s) · 840 → 56 tokens"
std::string resumenLlamada(int ronda, const EstadisticasLlamada& e) {
    std::string s = "ronda " + std::to_string(ronda);
    if (e.msTotal >= 0) s += " · " + segundos(e.msTotal);
    if (e.msPrimerToken >= 0) s += " (1.er token " + segundos(e.msPrimerToken) + ")";
    if (e.tokensEntrada >= 0 && e.tokensSalida >= 0) {
        s += " · " + std::to_string(e.tokensEntrada) + " → " + std::to_string(e.tokensSalida) + " tokens";
    }
    return s;
}

// Mensaje automático que pide seguir trabajando (no lo escribió el usuario).
std::string avisoContinuar(const std::string& motivo) {
    return "[Aviso automático, no lo escribió el usuario] " + motivo;
}

}  // namespace

std::string AgentLoop::motivoParaSeguir(const std::string& respuesta) const {
    std::string texto = respuesta;
    const auto ini = texto.find_first_not_of(" \t\r\n");
    if (ini == std::string::npos) {
        return "Tu respuesta llegó vacía. Si falta algo del pedido, sigue con la herramienta que corresponda; "
               "si ya terminaste, responde al usuario qué hiciste.";
    }
    if (detalle::pareceLlamadaRota(texto)) {
        return "Escribiste una llamada a herramienta que no se pudo leer (el JSON está mal formado: revisa comillas "
               "y llaves). Escríbela de nuevo bien formada.";
    }
    if (detalle::pidePermisoParaSeguir(texto)) {
        return "No pidas permiso para seguir: el pedido del usuario ya incluye todo eso. Continúa con lo que falta "
               "usando las herramientas y, al terminar todo, responde con lo que hiciste.";
    }
    const auto fin = texto.find_last_not_of(" \t\r\n");
    const bool pregunta = texto[fin] == '?';
    if (plan_ && plan_->pendientes() > 0 && !pregunta) {
        return "El plan todavía tiene pasos sin hacer:\n" + plan_->texto() + plan_->estadoCorto() +
               "\nSigue con el siguiente paso usando las herramientas. Si un paso ya está hecho, márcalo con "
               "plan_trabajo; si no se puede hacer, explícalo al usuario.";
    }
    if (!pregunta && detalle::dejaTrabajoPendiente(texto)) {
        return "Dijiste que falta algo: lo que falta lo haces tú con las herramientas, el usuario no lo va a hacer "
               "(por ejemplo, el código de un script lo escribes con project.src.create y lo compilas con "
               "script.compile). Si algo falló, lee el error y corrige los argumentos. Si de verdad no se puede, "
               "explica por qué.";
    }
    if (detalle::pareceAnuncio(texto)) {
        return "Dijiste lo que ibas a hacer pero no llamaste ninguna herramienta. Hazlo ahora con la "
               "herramienta (en esta misma respuesta); si ya terminaste, responde con lo que hiciste.";
    }
    return {};
}

AgentLoop::AgentLoop(std::shared_ptr<LlmGateway> gateway,
                     std::shared_ptr<ToolRegistry> registry,
                     bool nativeToolCalls,
                     long toolTimeoutMs)
    : gateway_(std::move(gateway)), registry_(std::move(registry)),
      nativeToolCalls_(nativeToolCalls), toolTimeoutMs_(toolTimeoutMs) {}

AgentAnswer AgentLoop::run(std::vector<ChatMessage>& messages,
                           std::function<void(const AgentEvent&)> onEvent,
                           const std::string& contextoTurno, const std::string& trasPedido) {
    AgentAnswer answer;
    // El prompt de sistema se renueva en cada turno: así un cambio de
    // instrucciones o de herramientas llega también a historiales viejos.
    if (!messages.empty() && messages.front().role == "system") {
        messages.front().content = buildSystemPrompt();
    } else {
        messages.insert(messages.begin(), ChatMessage::system(buildSystemPrompt()));
    }

    // Contexto del turno: se antepone al pedido y se quita al terminar.
    // npos = no hay nada que restaurar (sin contexto del turno).
    std::size_t indicePedido = std::string::npos;
    std::string pedidoOriginal;
    // El pedido del turno, con o sin contexto (para las aclaraciones EnPedido).
    const std::size_t indicePedidoTurno =
        !messages.empty() && messages.back().role == "user" ? messages.size() - 1 : std::string::npos;
    if ((!contextoTurno.empty() || !trasPedido.empty()) && !messages.empty() && messages.back().role == "user") {
        indicePedido = messages.size() - 1;
        pedidoOriginal = messages.back().content;
        messages.back().content = contextoTurno + (contextoTurno.empty() ? "" : "\n") + encabezadoPedido_ + "\n" +
                                  pedidoOriginal + (trasPedido.empty() ? "" : "\n" + trasPedido);
    }
    struct Restaurar {
        std::vector<ChatMessage>& m;
        std::size_t i;
        const std::string& original;
        ~Restaurar() { if (i < m.size()) m[i].content = original; }
    } restaurar{messages, indicePedido, pedidoOriginal};
    // La documentación que acompañó a las aclaraciones vale solo en el turno.
    recortesTurno_.clear();
    struct RecortarDocumentacion {
        std::vector<ChatMessage>& m;
        std::vector<std::pair<std::size_t, std::size_t>>& r;
        ~RecortarDocumentacion() {
            for (const auto& [i, largo] : r) {
                if (i < m.size() && m[i].content.size() > largo) m[i].content.resize(largo);
            }
            r.clear();
        }
    } recortar{messages, recortesTurno_};

    onEventActual_ = onEvent;
    const auto emitir = [&](const AgentEvent& e) {
        if (onEvent) onEvent(e);
    };
    if (cancel_) {
        if (auto* gw = dynamic_cast<OpenAiCompatibleGateway*>(gateway_.get())) gw->setCancelFlag(cancel_);
    }

    // Corta el turno si un mismo comando falla 3 veces: los modelos chicos
    // tienden a repetir la misma llamada mal formada hasta agotar rondas. Se
    // cuenta por comando (el de ejecutar_comando, no la herramienta), así los
    // errores de comandos distintos no se suman.
    std::map<std::string, int> fallos;
    std::string motivoCorte;
    const auto registrarFallo = [&](const std::string& nombre, const ToolResult& r) {
        if (r.ok()) return;
        if (++fallos[nombre] >= 3 && motivoCorte.empty()) {
            motivoCorte = "\n[Se detuvo: " + nombre + " falló 3 veces en este pedido. Último error: " +
                          r.render() + "]";
        }
    };

    // Continuidad: avisos para seguir, reintentos y llamadas repetidas.
    int avisos = 0;
    int avisosSeguidos = 0;  // sin ninguna herramienta en medio
    int reintentos = 0;
    bool terminado = false;  // el modelo cerró el turno con su respuesta
    struct Ejecutada {
        int veces = 0;
        std::size_t okPrevias = 0;  // llamadas correctas antes de la última vez
        std::string resultado;
    };
    std::map<std::string, Ejecutada> ejecutadas;
    std::size_t llamadasOk = 0;
    int repetidas = 0;
    // Herramientas que salieron bien desde la última marca del plan: marcar
    // un paso sin haber hecho nada es el modelo dándolo por hecho.
    std::size_t okDesdeMarca = 0;
    // Tras una marca rechazada, plan_trabajo queda fuera hasta que otra
    // herramienta salga bien: el modelo tiene que hacer el paso.
    bool planEnPausa = false;
    // Ejecuta una llamada salvo que repita una que ya salió bien sin nada en
    // medio, que repita por tercera vez, o que vuelva a crear lo mismo.
    const auto ejecutar = [&](const std::string& nombre, const nlohmann::json& args, const std::string& callId) {
        avisosSeguidos = 0;
        const std::string comando = detalle::comandoEfectivo(nombre, args);
        if (!motivoCorte.empty()) {
            // El pedido ya se detuvo: el resto de las llamadas de la ronda no corre.
            return ToolResult::error("No ejecutada: el pedido se detuvo antes." );
        }
        const std::string firma = detalle::firmaLlamada(nombre, args);
        auto it = ejecutadas.find(firma);
        // plan_trabajo y lanzar_subagentes llevan su propio control de repeticiones.
        const bool vigilada = nombre != "plan_trabajo" && nombre != "lanzar_subagentes";
        if (vigilada && it != ejecutadas.end() &&
            (it->second.okPrevias + 1 == llamadasOk || it->second.veces >= 2 || detalle::esCreacion(comando))) {
            ++repetidas;
            std::string previo = it->second.resultado;
            if (previo.size() > 300) previo = previo.substr(0, 300) + "…";
            if (repetidas >= 3 && motivoCorte.empty()) {
                motivoCorte = "\n[Se detuvo: repetía llamadas que ya había hecho (" + comando + ").]";
            }
            std::string nota = "No la ejecuté: ya hiciste exactamente esta llamada en este pedido y salió bien. "
                               "Resultado de entonces: " + previo + "\nSigue con el paso siguiente";
            nota += plan_ && !plan_->vacio() ? " del plan." : ", o responde al usuario si ya terminaste.";
            return ToolResult::ok(nota);
        }
        const bool marca = nombre == "plan_trabajo" && args.is_object() && args.contains("hecho");
        if (nombre == "plan_trabajo" && planEnPausa) {
            ToolResult r = ToolResult::error("plan_trabajo no está disponible hasta que hagas el paso: llama ahora a "
                                             "una herramienta del motor (crear objetos, escribir el script, compilar...). " +
                                             plan_->estadoCorto());
            registrarFallo(comando, r);
            return r;
        }
        if (marca && plan_ && !plan_->vacio() && okDesdeMarca == 0) {
            planEnPausa = true;
            return ToolResult::ok("No marqué el paso: desde tu última marca ninguna herramienta salió bien, así que "
                                  "todavía no está hecho. Hazlo ahora con las herramientas del motor; plan_trabajo "
                                  "vuelve a estar disponible después.\n" +
                                  plan_->texto() + plan_->estadoCorto());
        }
        ToolResult r = executeTool(nombre, args, callId);
        registrarFallo(comando, r);
        if (r.ok() && nombre != "plan_trabajo") {
            ++okDesdeMarca;
            planEnPausa = false;
        }
        if (r.ok() && marca) okDesdeMarca = 0;
        if (r.ok()) {
            Ejecutada& e = ejecutadas[firma];
            ++e.veces;
            e.okPrevias = llamadasOk;
            e.resultado = r.render();
            ++llamadasOk;
        }
        return r;
    };
    // Estado del plan al final de los resultados: el modelo ve en qué va.
    const auto conEstadoDelPlan = [&](const std::string& texto) {
        if (!plan_ || plan_->vacio()) return texto;
        return texto + (texto.empty() || texto.back() == '\n' ? "" : "\n") + plan_->estadoCorto();
    };

    // Respuesta sin herramientas: cierra el turno, salvo que el modelo se
    // haya quedado a mitad de camino (vacía, anuncio, plan pendiente); en ese
    // caso recibe un aviso y sigue. Devuelve true si el turno terminó.
    const auto cerrarOSeguir = [&](const std::string& texto) {
        const bool conTexto = texto.find_first_not_of(" \t\r\n") != std::string::npos;
        if (conTexto) {
            if (!answer.text.empty() && answer.text.back() != '\n') answer.text += "\n";
            answer.text += texto;
            messages.push_back(ChatMessage::assistant(texto));
        }
        const std::string motivo = motivoParaSeguir(texto);
        if (!motivo.empty() && avisos < kMaxAvisosContinuar && avisosSeguidos < 2 && !(cancel_ && cancel_->load())) {
            ++avisos;
            ++avisosSeguidos;
            messages.push_back(ChatMessage::user(avisoContinuar(motivo)));
            emitir(AgentEvent::estado("aviso para seguir (" + std::to_string(avisos) + "): " +
                                      motivo.substr(0, motivo.find('\n'))));
            return false;
        }
        if (hayAclaraciones()) return false;  // una ronda más para atenderlas
        terminado = true;
        return true;
    };

    for (int iteration = 0; iteration < maxIterations; ++iteration) {
        if (!motivoCorte.empty()) {
            answer.text += motivoCorte;
            messages.push_back(ChatMessage::assistant(motivoCorte));
            emitir(AgentEvent::estado(motivoCorte.substr(1)));
            break;
        }
        if (cancel_ && cancel_->load()) {
            answer.text += "\n[Cancelado]";
            emitir(AgentEvent::estado("Cancelado por el usuario"));
            break;
        }
        incorporarAclaraciones(messages, indicePedidoTurno, pedidoOriginal, answer, emitir);
        detalle::compactarResultados(messages, 4);
        std::string accumulatedText;
        std::vector<SanitizedToolCall> pendingNativeCalls;
        // Llamadas nativas que no se pudieron leer: (herramienta, motivo).
        std::vector<std::pair<std::string, std::string>> llamadasInvalidas;
        const std::string idRonda = "ronda-" + std::to_string(iteration + 1);
        emitir(AgentEvent::estado("ronda " + std::to_string(iteration + 1) + " · esperando al modelo (" +
                                      std::to_string(messages.size()) + " mensajes)",
                                  idRonda));

        // Texto y razonamiento: el razonamiento (del proveedor o entre
        // <think>) se muestra pero no entra al historial ni a la respuesta.
        SeparadorPensamiento separador;
        const auto entregar = [&](const SeparadorPensamiento::Partes& p) {
            if (!p.pensamiento.empty()) emitir(AgentEvent{AgentEvent::Type::Pensamiento, p.pensamiento});
            if (!p.texto.empty()) {
                accumulatedText += p.texto;
                emitir(AgentEvent{AgentEvent::Type::Text, p.texto});
            }
        };
        auto onChunk = [&](const LlmChunk& chunk) {
            if (chunk.type == LlmChunk::Type::Text) {
                entregar(separador.agregar(chunk.delta));
            } else if (chunk.type == LlmChunk::Type::Reasoning) {
                emitir(AgentEvent{AgentEvent::Type::Pensamiento, chunk.delta});
            } else if (chunk.type == LlmChunk::Type::ToolCall) {
                auto sanitized = ToolCallSanitizer::args(chunk.toolCallName, chunk.toolCallArgsJson);
                if (sanitized.ok()) {
                    pendingNativeCalls.push_back(sanitized);
                } else {
                    llamadasInvalidas.push_back({chunk.toolCallName, sanitized.errorReason});
                    emitir(AgentEvent::estado("Llamada a herramienta inválida: " + sanitized.errorReason));
                }
            }
        };

        auto specs = registry_->specs();
        if (planEnPausa) {
            specs.erase(std::remove_if(specs.begin(), specs.end(), [](const ToolSpec& t) { return t.name == "plan_trabajo"; }),
                        specs.end());
        }
        const auto* specsPtr = nativeToolCalls_ ? &specs : nullptr;
        try {
            gateway_->chatStream(messages, specsPtr, onChunk);
            entregar(separador.terminar());
            emitir(AgentEvent::estado(resumenLlamada(iteration + 1, gateway_->ultimaLlamada()), idRonda));
        } catch (const LlmException& e) {
            entregar(separador.terminar());
            emitir(AgentEvent::estado(resumenLlamada(iteration + 1, gateway_->ultimaLlamada()), idRonda));
            if (e.retryable() && reintentos < kMaxReintentos && !(cancel_ && cancel_->load())) {
                // La ronda se repite: lo que llegó a medias no entra al historial.
                ++reintentos;
                emitir(AgentEvent::estado("Error del modelo: " + e.message() + " · reintento " +
                                          std::to_string(reintentos) + " de " + std::to_string(kMaxReintentos)));
                if (esperaReintentoMs_ > 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(esperaReintentoMs_ * reintentos));
                }
                --iteration;
                continue;
            }
            if (e.retryable()) {
                std::string msg = "\n[Error reintentable: " + e.message() + "]";
                accumulatedText += msg;
                emitir(AgentEvent::estado("Error del modelo: " + e.message()));
            } else {
                answer.text += accumulatedText.empty() ? ("Error: " + e.message()) : accumulatedText;
                messages.push_back(ChatMessage::assistant(answer.text));
                emitir(AgentEvent::estado("Error del modelo: " + e.message()));
                return answer;
            }
        }

        if (nativeToolCalls_ && pendingNativeCalls.empty() && !llamadasInvalidas.empty()) {
            // Una llamada mal formada vuelve al modelo para que la corrija; no
            // cierra el turno. Tres del mismo nombre cortan (registrarFallo).
            if (accumulatedText.find_first_not_of(" \t\r\n") != std::string::npos) {
                messages.push_back(ChatMessage::assistant(accumulatedText));
            }
            std::string aviso;
            for (const auto& [nombre, motivo] : llamadasInvalidas) {
                aviso += "Tu llamada a " + (nombre.empty() ? std::string("una herramienta") : nombre) +
                         " no se pudo leer: " + motivo + ". ";
                registrarFallo(nombre.empty() ? "llamada_invalida" : nombre, ToolResult::error(motivo));
            }
            aviso += "Vuelve a llamarla con los argumentos como un objeto JSON ({\"clave\": valor, ...}).";
            messages.push_back(ChatMessage::user(avisoContinuar(aviso)));
            continue;
        }

        if (nativeToolCalls_ && !pendingNativeCalls.empty()) {
            nlohmann::json toolCallsJson = nlohmann::json::array();
            for (const auto& tc : pendingNativeCalls) {
                std::string callId = tc.callId.empty() ? tc.name : tc.callId;
                toolCallsJson.push_back({
                    {"id", callId},
                    {"type", "function"},
                    {"function", {
                        {"name", tc.name},
                        {"arguments", tc.args.dump()}
                    }}
                });
            }
            messages.push_back(ChatMessage::assistantWithTools(accumulatedText, toolCallsJson));

            for (const auto& tc : pendingNativeCalls) {
                std::string callId = tc.callId.empty() ? tc.name : tc.callId;
                emitir(AgentEvent{AgentEvent::Type::ToolStart, "", callId, tc.name, tc.args.dump()});
                ToolResult result = ejecutar(tc.name, tc.args, callId);
                answer.toolCalls.push_back({callId, tc.name, tc.args.dump(), result.ok(), result.render(), {}});
                emitir(AgentEvent{AgentEvent::Type::ToolEnd, "", callId, tc.name, "", result.ok(), result.render()});
                messages.push_back(ChatMessage::tool(callId, result.render(), tc.name));
            }
            messages.back().content = conEstadoDelPlan(messages.back().content);
            continue;
        }

        // Sin tools nativas, o con ellas pero sin ninguna llamada nativa: los
        // modelos chicos a veces escriben la llamada como JSON en el texto
        // aunque el servidor admita tools; se lee igual que en modo prompt.
        if (!nativeToolCalls_ || pendingNativeCalls.empty()) {
            PromptToolParser promptParser;
            std::string visible = promptParser.feed(accumulatedText);
            visible += promptParser.flush();
            auto blocks = promptParser.drain();
            {
                // Varias llamadas en un mismo bloque, una por línea: se separan.
                std::vector<std::string> separados;
                for (auto& b : blocks) {
                    auto partes = PromptToolParser::llamadasSinCerco(b);
                    if (partes.size() > 1) {
                        for (auto& p : partes) separados.push_back(std::move(p));
                    } else {
                        separados.push_back(std::move(b));
                    }
                }
                blocks = std::move(separados);
            }
            if (blocks.empty()) {
                // Llamada escrita sin cerco: se acepta solo si nombra una herramienta real.
                for (auto& b : PromptToolParser::llamadasSinCerco(accumulatedText)) {
                    const auto s = ToolCallSanitizer::block(b);
                    if (!s.ok() || !existeHerramienta(s.name)) continue;
                    // La llamada no es texto para el usuario.
                    const auto pos = visible.find(b);
                    if (pos != std::string::npos) visible.erase(pos, b.size());
                    blocks.push_back(std::move(b));
                }
                if (!blocks.empty()) {
                    // Llaves sueltas que quedan de una llamada con una de más.
                    std::string limpio;
                    for (std::size_t i = 0; i < visible.size(); ++i) {
                        if (visible[i] == '}' && (limpio.empty() || limpio.back() == '\n' || limpio.back() == '}')) continue;
                        limpio += visible[i];
                    }
                    const auto fin = limpio.find_last_not_of(" \t\r\n");
                    visible = fin == std::string::npos ? std::string() : limpio.substr(0, fin + 1);
                }
            }
            if (blocks.empty()) {
                // Bloques ```json con la llamada (a veces sin la última llave):
                // el sanitizador los repara.
                std::size_t pos = 0;
                while ((pos = accumulatedText.find("```json", pos)) != std::string::npos) {
                    const std::size_t ini = pos + 7;
                    std::size_t fin = accumulatedText.find("```", ini);
                    if (fin == std::string::npos) fin = accumulatedText.size();
                    const std::string cuerpo = accumulatedText.substr(ini, fin - ini);
                    const auto s = ToolCallSanitizer::block(cuerpo);
                    if (s.ok() && existeHerramienta(s.name)) {
                        blocks.push_back(cuerpo);
                        const auto enVisible = visible.find(cuerpo);
                        if (enVisible != std::string::npos) visible.erase(enVisible, cuerpo.size());
                    }
                    pos = fin == accumulatedText.size() ? fin : fin + 3;
                }
            }
            if (blocks.empty()) {
                auto inferida = detalle::inferirLlamadaSinNombre(accumulatedText, *registry_);
                if (!inferida.empty()) {
                    blocks.push_back(std::move(inferida));
                    visible.clear();  // el JSON era la llamada, no texto para el usuario
                }
            }

            if (!blocks.empty()) {
                std::string toolResultsText;
                messages.push_back(ChatMessage::assistant(accumulatedText));
                bool toolCalled = false;
                std::string respuestaFinal;  // de una herramienta inventada para responder
                for (const auto& block : blocks) {
                    auto sanitized = ToolCallSanitizer::block(block);
                    if (sanitized.ok() && !existeHerramienta(sanitized.name)) {
                        const std::string r = detalle::respuestaDisfrazada(sanitized.name, sanitized.args);
                        if (!r.empty()) {
                            respuestaFinal = r;
                            continue;
                        }
                    }
                    if (!sanitized.ok()) {
                        toolResultsText += "[Error: tu bloque tool_call no se pudo leer: " + sanitized.errorReason +
                                           ". Escríbelo de nuevo como {\"tool\":\"nombre\",\"arguments\":{...}}]\n";
                        registrarFallo("llamada_invalida", ToolResult::error(sanitized.errorReason));
                        emitir(AgentEvent::estado("Llamada a herramienta inválida: " + sanitized.errorReason));
                        continue;
                    }
                    toolCalled = true;
                    std::string callId = sanitized.callId.empty() ? sanitized.name : sanitized.callId;
                    emitir(AgentEvent{AgentEvent::Type::ToolStart, "", callId, sanitized.name, sanitized.args.dump()});
                    ToolResult result = ejecutar(sanitized.name, sanitized.args, callId);
                    answer.toolCalls.push_back({callId, sanitized.name, sanitized.args.dump(), result.ok(), result.render(), {}});
                    emitir(AgentEvent{AgentEvent::Type::ToolEnd, "", callId, sanitized.name, "", result.ok(), result.render()});
                    toolResultsText += std::string(kResultadoDe) + sanitized.name + ":\n" + result.render() + "\n\n";
                }
                if (!respuestaFinal.empty()) {
                    // El modelo dio por terminado el turno con esa "herramienta".
                    answer.text += sinMarcasDeSalida(respuestaFinal);
                    messages.push_back(ChatMessage::assistant(respuestaFinal));
                    terminado = true;
                    break;
                }
                if (!visible.empty()) {
                    answer.text += visible;
                }
                if (toolCalled || !toolResultsText.empty()) {
                    // Sin tools nativas el resultado vuelve como mensaje de rol
                    // user: se marca como salida automática de las llamadas del
                    // propio asistente, para que no lo atribuya al usuario.
                    messages.push_back(ChatMessage::user(resultadosParaModelo(conEstadoDelPlan(toolResultsText))));
                    continue;
                }
            }

            const std::string finalText =
                detalle::sinLineasRepetidas(sinMarcasDeSalida(visible.empty() ? accumulatedText : visible));
            if (cerrarOSeguir(finalText)) break;
            continue;
        }

        if (cerrarOSeguir(detalle::sinLineasRepetidas(accumulatedText))) break;
    }

    if (!terminado && motivoCorte.empty() && !(cancel_ && cancel_->load())) {
        // Se acabaron las rondas con trabajo en curso: queda dicho dónde quedó.
        std::string nota = "\n[Me detuve al llegar al máximo de " + std::to_string(maxIterations) + " rondas.";
        if (plan_ && plan_->pendientes() > 0) nota += " Falta del plan:\n" + plan_->texto();
        nota += " Pídeme que siga para continuar.]";
        answer.text += nota;
        messages.push_back(ChatMessage::assistant(nota.substr(1)));
        emitir(AgentEvent::estado("máximo de rondas alcanzado"));
    } else if (!motivoCorte.empty() && answer.text.find(motivoCorte) == std::string::npos) {
        answer.text += motivoCorte;
        messages.push_back(ChatMessage::assistant(motivoCorte.substr(1)));
        emitir(AgentEvent::estado(motivoCorte.substr(1)));
    }

    return answer;
}

std::string AgentLoop::formatToolResult(const ToolResult& result) const { return result.render(); }

} // namespace funshi::agente::llm
