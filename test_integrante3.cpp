#include "ControlAtomicoRW.h"
#include "Medicion.h"
#include "MonitorRW.h"
#include "Traza.h"
#include "Verificador.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

namespace {

struct Registro {
    long version = 0;
    long doble_version = 0;
};

void probar_control_atomico(int L, int E, int K, int dur_lec_us, int dur_esc_us, bool esperar_evidencia) {
    ControlAtomicoRW control;
    Registro reg;

    std::atomic<long> inconsistencias{0};
    std::atomic<long> colisiones_exclusivas{0};
    std::atomic<int> diag_lectoras{0};
    std::atomic<int> diag_escritoras{0};
    std::atomic<int> max_lectoras{0};

    std::vector<ContadoresFallos> fallos_lectoras(L);
    std::vector<ContadoresFallos> fallos_escritoras(E);
    std::vector<EstadisticasEspera> esperas_lectoras(L);
    std::vector<EstadisticasEspera> esperas_escritoras(E);

    RelojEjecucion reloj;
    reloj.iniciar();

    std::vector<std::thread> hebras;
    hebras.reserve(static_cast<std::size_t>(L + E));

    for (int i = 0; i < L; ++i) {
        hebras.emplace_back([&, i] {
            ControlAtomicoRW::reiniciar_fallos_hebra();
            for (int k = 0; k < K; ++k) {
                medir_espera(esperas_lectoras[i], [&] {
                    control.entrar_lectura();
                });

                int lec = diag_lectoras.fetch_add(1) + 1;
                if (diag_escritoras.load() != 0) {
                    colisiones_exclusivas.fetch_add(1);
                }
                int prev_max = max_lectoras.load();
                while (lec > prev_max && !max_lectoras.compare_exchange_weak(prev_max, lec)) {}

                long v = reg.version;
                long dv = reg.doble_version;
                if (dv != 2 * v) {
                    inconsistencias.fetch_add(1);
                }
                if (dur_lec_us > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(dur_lec_us));
                }

                diag_lectoras.fetch_sub(1);
                control.salir_lectura();
            }
            fallos_lectoras[i] = ControlAtomicoRW::obtener_fallos_hebra();
        });
    }

    for (int i = 0; i < E; ++i) {
        hebras.emplace_back([&, i] {
            ControlAtomicoRW::reiniciar_fallos_hebra();
            for (int k = 0; k < K; ++k) {
                medir_espera(esperas_escritoras[i], [&] {
                    control.entrar_escritura();
                });

                int esc = diag_escritoras.fetch_add(1) + 1;
                if (esc != 1 || diag_lectoras.load() != 0) {
                    colisiones_exclusivas.fetch_add(1);
                }

                reg.version++;
                reg.doble_version = 2 * reg.version;
                if (dur_esc_us > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(dur_esc_us));
                }

                diag_escritoras.fetch_sub(1);
                control.salir_escritura();
            }
            fallos_escritoras[i] = ControlAtomicoRW::obtener_fallos_hebra();
        });
    }

    for (auto& h : hebras) {
        h.join();
    }
    reloj.detener();

    assert(reg.version == static_cast<long>(E) * K);
    assert(reg.doble_version == 2L * E * K);
    assert(inconsistencias.load() == 0);
    assert(colisiones_exclusivas.load() == 0);

    ContadoresFallos total_fallos;
    EstadisticasEspera total_esp_lec;
    EstadisticasEspera total_esp_esc;
    for (int i = 0; i < L; ++i) {
        total_fallos += fallos_lectoras[i];
        total_esp_lec.combinar(esperas_lectoras[i]);
    }
    for (int i = 0; i < E; ++i) {
        total_fallos += fallos_escritoras[i];
        total_esp_esc.combinar(esperas_escritoras[i]);
    }

    assert(total_esp_lec.operaciones == static_cast<std::uint64_t>(L) * K);
    assert(total_esp_esc.operaciones == static_cast<std::uint64_t>(E) * K);
    assert(reloj.tiempo_pared_ms() >= 0.0);
    assert(reloj.tiempo_cpu_ms() >= 0.0);

    if (esperar_evidencia) {
        assert(max_lectoras.load() > 1);
        assert(total_fallos.escritoras_esperando > 0);
        assert(total_fallos.recurso_ocupado > 0);
    }

    std::cout << "[atomic L=" << L << " E=" << E << " K=" << K << "] ok"
              << " max_lec=" << max_lectoras.load()
              << " esp_esc=" << total_fallos.escritoras_esperando
              << " ocupado=" << total_fallos.recurso_ocupado
              << " cas_fail=" << total_fallos.cas_fallido
              << " pared_ms=" << reloj.tiempo_pared_ms()
              << " cpu_ms=" << reloj.tiempo_cpu_ms() << "\n";
}

void probar_monitor_y_verificador(Politica pol, int L, int E, int K, int dur_lec_us, int dur_esc_us) {
    MonitorRW monitor(pol, true);
    Registro reg;
    std::atomic<long> inconsistencias{0};
    std::vector<std::thread> hebras;
    hebras.reserve(static_cast<std::size_t>(L + E));

    for (int i = 0; i < L; ++i) {
        hebras.emplace_back([&, i] {
            id_hebra = i;
            for (int k = 0; k < K; ++k) {
                monitor.entrar_lectura();
                long v = reg.version;
                long dv = reg.doble_version;
                if (dv != 2 * v) {
                    inconsistencias.fetch_add(1);
                }
                if (dur_lec_us > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(dur_lec_us));
                }
                monitor.salir_lectura();
            }
        });
    }

    for (int i = 0; i < E; ++i) {
        hebras.emplace_back([&, i] {
            id_hebra = L + i;
            for (int k = 0; k < K; ++k) {
                monitor.entrar_escritura();
                reg.version++;
                reg.doble_version = 2 * reg.version;
                if (dur_esc_us > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(dur_esc_us));
                }
                monitor.salir_escritura();
            }
        });
    }

    for (auto& h : hebras) {
        h.join();
    }

    assert(inconsistencias.load() == 0);
    assert(reg.version == static_cast<long>(E) * K);

    auto traza = monitor.obtener_traza();
    auto res = verificar_traza(traza, pol);
    if (!res.ok) {
        std::cerr << "Fallo verificador en pol=" << static_cast<int>(pol)
                  << " idx=" << res.indice_violacion
                  << " regla=" << res.regla_incumplida << "\n";
    }
    assert(res.ok);
    assert(res.evidencia > 0);
    std::cout << "[monitor pol=" << static_cast<int>(pol) << "] ok evidencia=" << res.evidencia << "\n";
}

void probar_trazas_invalidas() {
    // 1. Todas: lectora entra con escritora activa
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Escritora, Accion::Pide, -1},
            {0, Tipo::Escritora, Accion::Entra, -1},
            {1, Tipo::Lectora, Accion::Pide, -1},
            {1, Tipo::Lectora, Accion::Entra, -1},
            {1, Tipo::Lectora, Accion::Sale, -1},
            {0, Tipo::Escritora, Accion::Sale, -1},
        };
        auto r = verificar_traza(t, Politica::Escritores);
        assert(!r.ok && r.indice_violacion == 3);
    }

    // 2. Todas: escritora entra con lectora activa
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Lectora, Accion::Pide, -1},
            {0, Tipo::Lectora, Accion::Entra, -1},
            {1, Tipo::Escritora, Accion::Pide, -1},
            {1, Tipo::Escritora, Accion::Entra, -1},
            {1, Tipo::Escritora, Accion::Sale, -1},
            {0, Tipo::Lectora, Accion::Sale, -1},
        };
        auto r = verificar_traza(t, Politica::Escritores);
        assert(!r.ok && r.indice_violacion == 3);
    }

    // 3. Lectores: escritora entra con lectoras pendientes
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Escritora, Accion::Pide, -1},
            {0, Tipo::Escritora, Accion::Entra, -1},
            {1, Tipo::Lectora, Accion::Pide, -1},
            {2, Tipo::Escritora, Accion::Pide, -1},
            {0, Tipo::Escritora, Accion::Sale, -1},
            {2, Tipo::Escritora, Accion::Entra, -1},
            {2, Tipo::Escritora, Accion::Sale, -1},
            {1, Tipo::Lectora, Accion::Entra, -1},
            {1, Tipo::Lectora, Accion::Sale, -1},
        };
        auto r = verificar_traza(t, Politica::Lectores);
        assert(!r.ok && r.indice_violacion == 5);
    }

    // 4. Lectores: lectora pide sin escritora activa, siguiente anotacion no es su Entra
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Lectora, Accion::Pide, -1},
            {1, Tipo::Escritora, Accion::Pide, -1},
            {0, Tipo::Lectora, Accion::Entra, -1},
            {0, Tipo::Lectora, Accion::Sale, -1},
            {1, Tipo::Escritora, Accion::Entra, -1},
            {1, Tipo::Escritora, Accion::Sale, -1},
        };
        auto r = verificar_traza(t, Politica::Lectores);
        assert(!r.ok && r.indice_violacion == 1);
    }

    // 5. Escritores: lectora entra con escritoras pendientes
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Lectora, Accion::Pide, -1},
            {0, Tipo::Lectora, Accion::Entra, -1},
            {1, Tipo::Escritora, Accion::Pide, -1},
            {2, Tipo::Lectora, Accion::Pide, -1},
            {2, Tipo::Lectora, Accion::Entra, -1},
            {0, Tipo::Lectora, Accion::Sale, -1},
            {2, Tipo::Lectora, Accion::Sale, -1},
            {1, Tipo::Escritora, Accion::Entra, -1},
            {1, Tipo::Escritora, Accion::Sale, -1},
        };
        auto r = verificar_traza(t, Politica::Escritores);
        assert(!r.ok && r.indice_violacion == 4);
    }

    // 6. FIFO: turno fuera de orden
    {
        std::vector<AnotacionTraza> t = {
            {0, Tipo::Lectora, Accion::Pide, 0},
            {1, Tipo::Lectora, Accion::Pide, 1},
            {1, Tipo::Lectora, Accion::Entra, 1},
            {0, Tipo::Lectora, Accion::Entra, 0},
            {0, Tipo::Lectora, Accion::Sale, 0},
            {1, Tipo::Lectora, Accion::Sale, 1},
        };
        auto r = verificar_traza(t, Politica::Fifo);
        assert(!r.ok && r.indice_violacion == 2);
    }

    std::cout << "[trazas invalidas] ok\n";
}

void probar_medicion() {
    EstadisticasEspera a;
    a.registrar_ns(1000);
    a.registrar_ns(3000);

    EstadisticasEspera b;
    b.registrar_ns(5000);

    a.combinar(b);
    assert(a.operaciones == 3);
    assert(a.suma_ns == 9000);
    assert(a.max_ns == 5000);
    assert(a.promedio_us() == 3.0);
    assert(a.maximo_us() == 5.0);

    RelojEjecucion r;
    r.iniciar();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    r.detener();
    assert(r.tiempo_pared_ms() >= 4.0);
    assert(r.tiempo_cpu_ms() >= 0.0);

    std::cout << "[medicion] ok\n";
}

} // namespace

int main() {
    probar_medicion();
    probar_trazas_invalidas();

    probar_monitor_y_verificador(Politica::Lectores, 6, 2, 30, 200, 300);
    probar_monitor_y_verificador(Politica::Escritores, 4, 4, 30, 300, 200);
    probar_monitor_y_verificador(Politica::Fifo, 6, 2, 30, 200, 200);

    probar_control_atomico(4, 4, 40, 200, 200, true);
    probar_control_atomico(8, 8, 500, 0, 0, false);

    std::cout << "TODAS LAS PRUEBAS PASARON\n";
    return 0;
}
