// =============================================================================
//  Arduino.h falso, só para compilar a lógica pura (Desafio, Elementos) no PC.
//  Não é usado pelo Arduino IDE: a pasta testes/ fica fora do sketch.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using byte = uint8_t;

// Mesmo contrato do Arduino: sorteia em [min, max)
inline long random(long min, long max) { return min + std::rand() % (max - min); }
