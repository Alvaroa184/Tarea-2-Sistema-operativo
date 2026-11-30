#include "Verificador.h"

namespace {

ResultadoVerificacion fallo(long indice, long evidencia, const std::string& regla) {
    return ResultadoVerificacion{false, evidencia, indice, regla};
}

} // namespace

ResultadoVerificacion verificar_traza(
    const std::vector<AnotacionTraza>& traza,
    Politica politica
) {
    long lectoras_activas = 0;
    long escritoras_activas = 0;
    long lectoras_pendientes = 0;
    long escritoras_pendientes = 0;
    long ingresos = 0;
    long evidencia = 0;

    bool esperando_entra_inmediato = false;
    int hebra_entra_inmediato = -1;

    for (std::size_t idx = 0; idx < traza.size(); ++idx) {
        const auto& a = traza[idx];
        long i = static_cast<long>(idx);

        if (esperando_entra_inmediato) {
            if (a.tipo != Tipo::Lectora || a.accion != Accion::Entra || a.hebra != hebra_entra_inmediato) {
                return fallo(
                    i, evidencia,
                    "Lectores: lectora pidio sin escritora activa pero la siguiente anotacion no fue su Entra"
                );
            }
            esperando_entra_inmediato = false;
            hebra_entra_inmediato = -1;
        }

        if (a.accion == Accion::Pide) {
            if (a.tipo == Tipo::Lectora) {
                if (politica == Politica::Escritores && escritoras_pendientes > 0) {
                    evidencia++;
                }
                if (politica == Politica::Lectores && escritoras_activas == 0) {
                    esperando_entra_inmediato = true;
                    hebra_entra_inmediato = a.hebra;
                }
                lectoras_pendientes++;
            } else {
                escritoras_pendientes++;
            }
            continue;
        }

        if (a.accion == Accion::Entra) {
            if (a.tipo == Tipo::Lectora) {
                if (lectoras_pendientes <= 0) {
                    return fallo(i, evidencia, "Traza invalida: lectora entra sin haber pedido");
                }
                if (escritoras_activas != 0) {
                    return fallo(i, evidencia, "Todas: lectora entra con escritora activa");
                }
                if (politica == Politica::Escritores && escritoras_pendientes > 0) {
                    return fallo(i, evidencia, "Escritores: lectora entra con escritoras pendientes");
                }
                if (politica == Politica::Fifo && a.turno != ingresos) {
                    return fallo(i, evidencia, "FIFO: el k-esimo Entra no corresponde al turno k");
                }

                if (politica == Politica::Lectores && escritoras_pendientes > 0) {
                    evidencia++;
                } else if (politica == Politica::Fifo && lectoras_activas > 0) {
                    evidencia++;
                }

                lectoras_pendientes--;
                lectoras_activas++;
                ingresos++;
            } else {
                if (escritoras_pendientes <= 0) {
                    return fallo(i, evidencia, "Traza invalida: escritora entra sin haber pedido");
                }
                if (lectoras_activas != 0 || escritoras_activas != 0) {
                    return fallo(i, evidencia, "Todas: escritora entra con lectoras o escritora activas");
                }
                if (politica == Politica::Lectores && lectoras_pendientes > 0) {
                    return fallo(i, evidencia, "Lectores: escritora entra con lectoras pendientes");
                }
                if (politica == Politica::Fifo && a.turno != ingresos) {
                    return fallo(i, evidencia, "FIFO: el k-esimo Entra no corresponde al turno k");
                }

                escritoras_pendientes--;
                escritoras_activas++;
                ingresos++;
            }
            continue;
        }

        // Accion::Sale
        if (a.tipo == Tipo::Lectora) {
            if (lectoras_activas <= 0) {
                return fallo(i, evidencia, "Traza invalida: lectora sale sin estar activa");
            }
            lectoras_activas--;
        } else {
            if (escritoras_activas <= 0) {
                return fallo(i, evidencia, "Traza invalida: escritora sale sin estar activa");
            }
            escritoras_activas--;
        }
    }

    long fin = static_cast<long>(traza.size());
    if (esperando_entra_inmediato) {
        return fallo(fin, evidencia, "Lectores: lectora pidio sin escritora activa pero la traza termino antes de su Entra");
    }
    if (lectoras_activas != 0 || escritoras_activas != 0 || lectoras_pendientes != 0 || escritoras_pendientes != 0) {
        return fallo(fin, evidencia, "Traza incompleta: quedaron hebras activas o pendientes al finalizar");
    }

    return ResultadoVerificacion{true, evidencia, -1, ""};
}
