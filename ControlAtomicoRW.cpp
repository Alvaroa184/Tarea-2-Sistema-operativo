#include "ControlAtomicoRW.h"

#include <thread>

namespace {
thread_local ContadoresFallos fallos_hebra;
}

void ControlAtomicoRW::reiniciar_fallos_hebra() {
    fallos_hebra = ContadoresFallos{};
}

ContadoresFallos ControlAtomicoRW::obtener_fallos_hebra() {
    return fallos_hebra;
}

void ControlAtomicoRW::entrar_lectura() {
    std::uint64_t esperado = estado.load();

    while (true) {
        if ((esperado & BIT_ESC_ACTIVA) != 0) {
            fallos_hebra.recurso_ocupado++;
            std::this_thread::yield();
            esperado = estado.load();
            continue;
        }

        if ((esperado & MASK_ESC_ESP) != 0) {
            fallos_hebra.escritoras_esperando++;
            std::this_thread::yield();
            esperado = estado.load();
            continue;
        }

        if (estado.compare_exchange_weak(esperado, esperado + UNO_LECTORA)) {
            return;
        }

        fallos_hebra.cas_fallido++;
    }
}

void ControlAtomicoRW::salir_lectura() {
    estado.fetch_sub(UNO_LECTORA);
}

void ControlAtomicoRW::entrar_escritura() {
    estado.fetch_add(UNO_ESC_ESP);

    std::uint64_t esperado = estado.load();

    while (true) {
        if ((esperado & BIT_ESC_ACTIVA) != 0 || (esperado & MASK_LECTORAS) != 0) {
            fallos_hebra.recurso_ocupado++;
            std::this_thread::yield();
            esperado = estado.load();
            continue;
        }

        std::uint64_t nuevo = (esperado - UNO_ESC_ESP) | BIT_ESC_ACTIVA;
        if (estado.compare_exchange_weak(esperado, nuevo)) {
            return;
        }

        fallos_hebra.cas_fallido++;
    }
}

void ControlAtomicoRW::salir_escritura() {
    estado.fetch_sub(BIT_ESC_ACTIVA);
}
