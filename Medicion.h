#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>

struct RelojEjecucion {
    std::chrono::steady_clock::time_point pared_inicio{};
    std::chrono::steady_clock::time_point pared_fin{};
    struct timespec cpu_inicio{0, 0};
    struct timespec cpu_fin{0, 0};

    void iniciar() {
        pared_inicio = std::chrono::steady_clock::now();
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_inicio);
    }

    void detener() {
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_fin);
        pared_fin = std::chrono::steady_clock::now();
    }

    double tiempo_pared_ms() const {
        auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            pared_fin - pared_inicio
        ).count();
        return static_cast<double>(ns) / 1e6;
    }

    double tiempo_cpu_ms() const {
        double sec = static_cast<double>(cpu_fin.tv_sec - cpu_inicio.tv_sec);
        double nsec = static_cast<double>(cpu_fin.tv_nsec - cpu_inicio.tv_nsec);
        return (sec * 1e3) + (nsec / 1e6);
    }
};

struct EstadisticasEspera {
    std::uint64_t suma_ns = 0;
    std::uint64_t max_ns = 0;
    std::uint64_t operaciones = 0;

    void registrar_ns(std::uint64_t ns) {
        suma_ns += ns;
        if (ns > max_ns) {
            max_ns = ns;
        }
        operaciones++;
    }

    void combinar(const EstadisticasEspera& otra) {
        suma_ns += otra.suma_ns;
        if (otra.max_ns > max_ns) {
            max_ns = otra.max_ns;
        }
        operaciones += otra.operaciones;
    }

    double promedio_us() const {
        if (operaciones == 0) {
            return 0.0;
        }
        return static_cast<double>(suma_ns) / (static_cast<double>(operaciones) * 1e3);
    }

    double maximo_us() const {
        return static_cast<double>(max_ns) / 1e3;
    }
};

template <typename Fn>
inline void medir_espera(EstadisticasEspera& est, Fn&& fn) {
    auto t0 = std::chrono::steady_clock::now();
    fn();
    auto t1 = std::chrono::steady_clock::now();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
    est.registrar_ns(ns > 0 ? static_cast<std::uint64_t>(ns) : 0ULL);
}
