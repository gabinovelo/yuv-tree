#ifndef CACHE_H
#define CACHE_H

#include "video.h"

/*
 * Cache de quadros em memoria: tabela de dispersao com encadeamento
 * (quadro -> pixels), descarte LRU e threads que leem quadros adiante.
 */
typedef struct Cache Cache;

/* capacidade: maximo de quadros em memoria (cerca de 12 MB cada). */
Cache *cache_criar(const char *dados, const char *raiz, int total,
                   int capacidade, int threads, ModoLeitura modo);
void cache_destruir(Cache *cache);

/* Informa o quadro desejado e o sentido (+1/-1) para guiar a pre-carga. */
void cache_posicionar(Cache *cache, int quadro, int sentido);
void cache_modo(Cache *cache, ModoLeitura modo);

/*
 * Nao bloqueia: devolve os pixels ou NULL se ainda nao foram lidos. O quadro
 * nao sera descartado ate a chamada correspondente de cache_soltar.
 */
const uint8_t *cache_obter(Cache *cache, int quadro);
void cache_soltar(Cache *cache, int quadro);

/* Quadros prontos na memoria. */
int cache_prontos(Cache *cache);
/* Verdadeiro se alguma leitura da arvore falhou. */
bool cache_erro(Cache *cache);

#endif
