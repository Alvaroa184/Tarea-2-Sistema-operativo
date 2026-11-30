#pragma once

#include "ControlRW.h"

#include <atomic>
#include <cstdint>

struct ContadoresFallos {
    std::uint64_t recurso_ocupado = 0;
    std::uint64_t escritoras_esperando = 0;
    std::uint64_t cas_fallido = 0;

    ContadoresFallos& operator+=(const ContadoresFallos& otro) {
        recurso_ocupado += otro.recurso_ocupado;
        escritoras_esperando += otro.escritoras_esperando;
        cas_fallido += otro.cas_fallido;
        return *this;
    }
};

class ControlAtomicoRW : public ControlRW {
public:
    ControlAtomicoRW() = default;

    void entrar_lectura() override;
    void salir_lectura() override;

    void entrar_escritura() override;
    void salir_escritura() override;

    static void reiniciar_fallos_hebra();
    static ContadoresFallos obtener_fallos_hebra();

private:
    /*
     * Palabra de estado empaquetada (64 bits):
     * - Bits  0..15 (16 bits): lectoras_activas     [0 .. 65535]
     * - Bit      16 ( 1 bit ): escritora_activa     [0 .. 1]
     * - Bits 17..32 (16 bits): escritoras_esperando [0 .. 65535]
     * - Bits 33..63 (31 bits): sin uso (0)
     *
     * Con L + E <= 1000 (R1), tanto lectoras_activas como escritoras_esperando
     * están acotadas por 1000 << 65535, por lo que ningún campo se desborda.
     */
    static constexpr std::uint64_t MASK_LECTORAS = 0xFFFFULL;
    static constexpr std::uint64_t UNO_LECTORA = 1ULL;
    static constexpr std::uint64_t BIT_ESC_ACTIVA = 1ULL << 16;
    static constexpr std::uint64_t MASK_ESC_ESP = 0xFFFFULL << 17;
    static constexpr std::uint64_t UNO_ESC_ESP = 1ULL << 17;

    std::atomic<std::uint64_t> estado{0};

    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
};
