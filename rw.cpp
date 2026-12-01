#include <atomic>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "ControlAtomicoRW.h"
#include "ControlRW.h"
#include "Medicion.h"
#include "MonitorRW.h"
#include "Traza.h"
#include "Verificador.h"

struct Registro {
    long version = 0;
    long doble_version = 0;
};

static bool parsear_long(const std::string& s, long& out) {
    try {
        size_t pos = 0;
        long val = std::stol(s, &pos);
        if (pos != s.size()) return false;
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

int main(int argc, char* argv[]) {
    if (argc < 8 || argc > 9) {
        std::cerr << "Uso: " << argv[0]
                  << " <modo> <politica> <L> <E> <K> <dur_lec_us> <dur_esc_us> [notraza]\n";
        return 1;
    }

    std::string modo = argv[1];
    std::string pol_str = argv[2];
    long L = 0, E = 0, K = 0, dur_lec_us = 0, dur_esc_us = 0;
    bool usar_traza = true;

    if (!parsear_long(argv[3], L) || !parsear_long(argv[4], E) ||
        !parsear_long(argv[5], K) || !parsear_long(argv[6], dur_lec_us) ||
        !parsear_long(argv[7], dur_esc_us)) {
        std::cerr << "Error: los parametros numericos deben ser enteros validos.\n";
        return 1;
    }

    if (argc == 9) {
        if (std::string(argv[8]) == "notraza") {
            usar_traza = false;
        } else {
            std::cerr << "Error: parametro opcional invalido (solo se admite 'notraza').\n";
            return 1;
        }
    }

    if (modo != "cond" && modo != "atomic") {
        std::cerr << "Error: modo debe ser 'cond' o 'atomic'.\n";
        return 1;
    }

    Politica politica;
    if (pol_str == "lectores") {
        politica = Politica::Lectores;
    } else if (pol_str == "escritores") {
        politica = Politica::Escritores;
    } else if (pol_str == "fifo") {
        politica = Politica::Fifo;
    } else {
        std::cerr << "Error: politica debe ser 'lectores', 'escritores' o 'fifo'.\n";
        return 1;
    }

    if (modo == "atomic" && politica != Politica::Escritores) {
        std::cerr << "Error: el modo 'atomic' solo implementa la politica 'escritores'.\n";
        return 1;
    }

    if (L < 1 || E < 1 || (L + E) > 1000 || K < 1 || dur_lec_us < 0 || dur_esc_us < 0) {
        std::cerr << "Error: rangos invalidos (L>=1, E>=1, L+E<=1000, K>=1, dur>=0).\n";
        return 1;
    }

    const long MAX_L = std::numeric_limits<long>::max();
    if (E > MAX_L / 2 || (2 * E) > MAX_L / K || (L + E) > MAX_L / K) {
        std::cerr << "Error: overflow en 2*E*K o (L+E)*K para tipo long.\n";
        return 1;
    }

    std::unique_ptr<ControlRW> control;
    MonitorRW* monitor_ptr = nullptr;

    if (modo == "cond") {
        auto m = std::make_unique<MonitorRW>(politica, usar_traza);
        monitor_ptr = m.get();
        control = std::move(m);
    } else {
        control = std::make_unique<ControlAtomicoRW>();
    }

    Registro reg;
    std::atomic<long> lectoras_activas_diag{0};
    std::atomic<long> escritoras_activas_diag{0};
    std::atomic<long> max_lectoras_diag{0};
    std::atomic<long> inconsistencias{0};
    std::atomic<long> violaciones_exclusion{0};

    std::vector<EstadisticasEspera> est_lec(L);
    std::vector<EstadisticasEspera> est_esc(E);
    std::vector<ContadoresFallos> fallos_lec(L);
    std::vector<ContadoresFallos> fallos_esc(E);

    RelojEjecucion reloj;
    reloj.iniciar();

    std::vector<std::thread> hebras;
    hebras.reserve(L + E);

    try {
        for (long i = 0; i < L; ++i) {
            hebras.emplace_back([&, i]() {
                id_hebra = static_cast<int>(i);
                if (modo == "atomic") {
                    ControlAtomicoRW::reiniciar_fallos_hebra();
                }

                for (long op = 0; op < K; ++op) {
                    medir_espera(est_lec[i], [&]() {
                        control->entrar_lectura();
                    });

                    long act = lectoras_activas_diag.fetch_add(1, std::memory_order_relaxed) + 1;
                    if (escritoras_activas_diag.load(std::memory_order_relaxed) > 0) {
                        violaciones_exclusion.fetch_add(1, std::memory_order_relaxed);
                    }
                    long prev_max = max_lectoras_diag.load(std::memory_order_relaxed);
                    while (act > prev_max &&
                           !max_lectoras_diag.compare_exchange_weak(prev_max, act, std::memory_order_relaxed)) {
                    }

                    long v = reg.version;
                    long dv = reg.doble_version;
                    if (dv != 2 * v) {
                        inconsistencias.fetch_add(1, std::memory_order_relaxed);
                    }
                    if (dur_lec_us > 0) {
                        std::this_thread::sleep_for(std::chrono::microseconds(dur_lec_us));
                    }

                    lectoras_activas_diag.fetch_sub(1, std::memory_order_relaxed);
                    control->salir_lectura();
                }

                if (modo == "atomic") {
                    fallos_lec[i] = ControlAtomicoRW::obtener_fallos_hebra();
                }
            });
        }

        for (long i = 0; i < E; ++i) {
            hebras.emplace_back([&, i]() {
                id_hebra = static_cast<int>(L + i);
                if (modo == "atomic") {
                    ControlAtomicoRW::reiniciar_fallos_hebra();
                }

                for (long op = 0; op < K; ++op) {
                    medir_espera(est_esc[i], [&]() {
                        control->entrar_escritura();
                    });

                    long esc_act = escritoras_activas_diag.fetch_add(1, std::memory_order_relaxed) + 1;
                    if (esc_act > 1 || lectoras_activas_diag.load(std::memory_order_relaxed) > 0) {
                        violaciones_exclusion.fetch_add(1, std::memory_order_relaxed);
                    }

                    reg.version++;
                    reg.doble_version = 2 * reg.version;
                    if (dur_esc_us > 0) {
                        std::this_thread::sleep_for(std::chrono::microseconds(dur_esc_us));
                    }

                    escritoras_activas_diag.fetch_sub(1, std::memory_order_relaxed);
                    control->salir_escritura();
                }

                if (modo == "atomic") {
                    fallos_esc[i] = ControlAtomicoRW::obtener_fallos_hebra();
                }
            });
        }
    } catch (const std::system_error& e) {
        std::cerr << "Error al crear hebras: " << e.what() << "\n";
        for (auto& h : hebras) {
            if (h.joinable()) h.join();
        }
        return 1;
    }

    for (auto& h : hebras) {
        h.join();
    }

    reloj.detener();

    EstadisticasEspera total_lec, total_esc;
    for (const auto& e : est_lec) total_lec.combinar(e);
    for (const auto& e : est_esc) total_esc.combinar(e);

    bool correcto = (reg.version == E * K) &&
                    (reg.doble_version == 2 * E * K) &&
                    (inconsistencias.load() == 0) &&
                    (violaciones_exclusion.load() == 0);

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "modo=" << modo
              << " politica=" << pol_str
              << " L=" << L << " E=" << E << " K=" << K
              << " ops_totales=" << (L + E) * K << "\n";
    std::cout << "version=" << reg.version
              << " doble_version=" << reg.doble_version
              << " inconsistencias=" << inconsistencias.load()
              << " violaciones_exclusion=" << violaciones_exclusion.load()
              << " max_lectoras_simultaneas=" << max_lectoras_diag.load() << "\n";
    std::cout << "tiempo_pared_ms=" << reloj.tiempo_pared_ms()
              << " tiempo_cpu_ms=" << reloj.tiempo_cpu_ms() << "\n";
    std::cout << "espera_lec_prom_us=" << total_lec.promedio_us()
              << " espera_lec_max_us=" << total_lec.maximo_us()
              << " espera_esc_prom_us=" << total_esc.promedio_us()
              << " espera_esc_max_us=" << total_esc.maximo_us() << "\n";
    std::cout << "correcto=" << (correcto ? "SI" : "NO") << "\n";

    if (modo == "cond" && usar_traza && monitor_ptr != nullptr) {
        auto traza = monitor_ptr->obtener_traza();
        ResultadoVerificacion res = verificar_traza(traza, politica);
        std::cout << "politica_ok=" << (res.ok ? "SI" : "NO")
                  << " evidencia=" << res.evidencia << "\n";
        if (!res.ok) {
            std::cout << "violacion_traza_idx=" << res.indice_violacion
                      << " regla=\"" << res.regla_incumplida << "\"\n";
        }
    }

    if (modo == "atomic") {
        ContadoresFallos total_fallos;
        for (const auto& f : fallos_lec) total_fallos += f;
        for (const auto& f : fallos_esc) total_fallos += f;
        std::cout << "fallos_recurso_ocupado=" << total_fallos.recurso_ocupado
                  << " fallos_escritoras_esperando=" << total_fallos.escritoras_esperando
                  << " fallos_cas_fallido=" << total_fallos.cas_fallido << "\n";
    }

    return correcto ? 0 : 1;
}
