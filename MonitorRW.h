
#pragma once

#include "ControlRW.h"
#include "Traza.h"

#include <mutex>
#include <condition_variable>
#include <vector>
#include <unordered_map>

enum class Politica {
    Lectores,
    Escritores,
    Fifo
};

class MonitorRW : public ControlRW {
public:
    explicit MonitorRW(Politica p, bool activar_traza = true);

    void entrar_lectura() override;
    void salir_lectura() override;

    void entrar_escritura() override;
    void salir_escritura() override;

    std::vector<AnotacionTraza> obtener_traza();

private:
    Politica politica;

    std::mutex m;
    std::condition_variable cv;

    int lectoras_activas = 0;
    int lectoras_pendientes = 0;
    int escritoras_pendientes = 0;

    bool escritora_activa = false;

    long siguiente_turno = 0;
    long turno_actual = 0;

    bool traza_activa;

    std::vector<AnotacionTraza> traza;
    std::unordered_map<int, long> turnos;

    bool puede_leer(long turno) const;
    bool puede_escribir(long turno) const;

    void registrar(Tipo tipo, Accion accion, long turno);

    long solicitar_turno();
    long recuperar_turno();
};
