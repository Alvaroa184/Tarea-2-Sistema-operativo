
#include "MonitorRW.h"

thread_local int id_hebra = -1;

MonitorRW::MonitorRW(Politica p, bool activar_traza)
    : politica(p), traza_activa(activar_traza) {}

void MonitorRW::registrar(
    Tipo tipo, Accion accion, long turno
) {
    if (traza_activa) {
        traza.push_back({
            id_hebra, tipo, accion, turno
        });
    }
}

long MonitorRW::solicitar_turno() {
    if (politica != Politica::Fifo)
        return -1;

    long turno = siguiente_turno++;

    if (traza_activa)
        turnos[id_hebra] = turno;

    return turno;
}

long MonitorRW::recuperar_turno() {
    if (politica != Politica::Fifo || !traza_activa)
        return -1;

    long turno = turnos.at(id_hebra);
    turnos.erase(id_hebra);

    return turno;
}

bool MonitorRW::puede_leer(long turno) const {
    if (escritora_activa)
        return false;

    switch (politica) {
        case Politica::Lectores:
            return true;

        case Politica::Escritores:
            return escritoras_pendientes == 0;

        case Politica::Fifo:
            return turno == turno_actual;
    }

    return false;
}

bool MonitorRW::puede_escribir(long turno) const {
    if (escritora_activa || lectoras_activas > 0)
        return false;

    switch (politica) {
        case Politica::Lectores:
            return lectoras_pendientes == 0;

        case Politica::Escritores:
            return true;

        case Politica::Fifo:
            return turno == turno_actual;
    }

    return false;
}

void MonitorRW::entrar_lectura() {
    std::unique_lock<std::mutex> lock(m);

    long turno = solicitar_turno();

    lectoras_pendientes++;

    registrar(Tipo::Lectora, Accion::Pide, turno);

    cv.wait(lock, [&] {
        return puede_leer(turno);
    });

    lectoras_pendientes--;
    lectoras_activas++;

    if (politica == Politica::Fifo)
        turno_actual++;

    registrar(Tipo::Lectora, Accion::Entra, turno);

    cv.notify_all();
}

void MonitorRW::salir_lectura() {
    std::unique_lock<std::mutex> lock(m);

    lectoras_activas--;

    registrar(
        Tipo::Lectora,
        Accion::Sale,
        recuperar_turno()
    );

    cv.notify_all();
}

void MonitorRW::entrar_escritura() {
    std::unique_lock<std::mutex> lock(m);

    long turno = solicitar_turno();

    escritoras_pendientes++;

    registrar(Tipo::Escritora, Accion::Pide, turno);

    cv.wait(lock, [&] {
        return puede_escribir(turno);
    });

    escritoras_pendientes--;
    escritora_activa = true;

    if (politica == Politica::Fifo)
        turno_actual++;

    registrar(Tipo::Escritora, Accion::Entra, turno);
}

void MonitorRW::salir_escritura() {
    std::unique_lock<std::mutex> lock(m);

    escritora_activa = false;

    registrar(
        Tipo::Escritora,
        Accion::Sale,
        recuperar_turno()
    );

    cv.notify_all();
}

std::vector<AnotacionTraza> MonitorRW::obtener_traza() {
    std::unique_lock<std::mutex> lock(m);
    return traza;
}
