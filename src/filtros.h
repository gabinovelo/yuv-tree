#ifndef FILTROS_H
#define FILTROS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool cinza;
    bool negativo;
    int brilho; /* somado ao plano Y, de -255 a 255 */
} Filtros;

bool filtros_ativos(const Filtros *filtros);

/* Grava em destino o quadro filtrado; a origem (o cache) nao e alterada. */
void filtros_aplicar(const Filtros *filtros, const uint8_t *origem,
                     uint8_t *destino);

#endif
