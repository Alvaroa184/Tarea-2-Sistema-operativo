#pragma once

#include "Traza.h"
#include "MonitorRW.h"

#include <string>
#include <vector>

struct ResultadoVerificacion {
    bool ok = true;
    long evidencia = 0;
    long indice_violacion = -1;
    std::string regla_incumplida;
};

ResultadoVerificacion verificar_traza(
    const std::vector<AnotacionTraza>& traza,
    Politica politica
);
