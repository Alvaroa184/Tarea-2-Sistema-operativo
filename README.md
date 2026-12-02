# Tarea-2-Sistema-operativo
Implementación del problema de lectores y escritores en C++17.

## Requisitos

- Linux o WSL de 64 bits con soporte para operaciones atómicas de 64 bits sin bloqueo.
- g++ compatible con C++17 y Make.

## Compilación

Desde la raíz del proyecto:

```bash
make
```

## Ejecución

```bash
./rw <modo> <politica> <L> <E> <K> <dur_lec_us> <dur_esc_us> [notraza]
```

- `modo`: `cond` o `atomic`.
- `politica`: `lectores`, `escritores` o `fifo` (`atomic` solo admite `escritores`).
- `L` y `E`: cantidad de lectoras y escritoras (mínimo 1 cada una, máximo 1000 en total).
- `K`: operaciones por hebra (mínimo 1).
- `dur_lec_us` y `dur_esc_us`: duración de lectura y escritura en microsegundos (mínimo 0).
- `notraza`: opcional, desactiva las trazas en modo `cond`.

Ejemplos:

```bash
./rw cond lectores 4 2 10 100 100
./rw cond escritores 4 2 10 100 100
./rw cond fifo 4 2 10 100 100
./rw atomic escritores 4 2 10 100 100
```

## Pruebas

```bash
g++ -std=c++17 -O2 -Wall -Wextra -pthread test_parte3.cpp MonitorRW.cpp ControlAtomicoRW.cpp Verificador.cpp -o test_parte3
./test_parte3
```

## Limpieza

```bash
make clean
rm -f test_parte3
```
