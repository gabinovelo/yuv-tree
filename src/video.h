#ifndef VIDEO_H
#define VIDEO_H

#include "bmais.h"

#include <stdint.h>

/* Formato fixo do video: yuv420p, 3840 x 2160, 30 quadros por segundo. */
#define VIDEO_LARGURA 3840
#define VIDEO_ALTURA 2160
#define VIDEO_FPS 30

/* Plano Y completo, seguido dos planos U e V com 1/4 do tamanho cada. */
#define VIDEO_BYTES_Y (VIDEO_LARGURA * VIDEO_ALTURA)
#define VIDEO_BYTES_UV (VIDEO_BYTES_Y / 4)
#define VIDEO_BYTES_QUADRO (VIDEO_BYTES_Y + 2 * VIDEO_BYTES_UV)

#define VIDEO_BYTES_CHAVE 1024
#define VIDEO_CHAVES_QUADRO (VIDEO_BYTES_QUADRO / VIDEO_BYTES_CHAVE)

typedef enum {
    LEITURA_BUSCA, /* uma chamada de bmais_buscar por chave */
    LEITURA_FAIXA  /* uma descida e depois as folhas encadeadas */
} ModoLeitura;

/* Cada thread deve abrir a sua: o FILE da arvore tem um unico cursor. */
bool video_abrir(BMais *arvore, const char *dados, const char *raiz);

/* Numero de quadros completos, ou 0 se nao houver nenhum. */
int video_contar_quadros(BMais *arvore);

/* Copia o quadro para destino, que deve ter VIDEO_BYTES_QUADRO bytes. */
bool video_ler_quadro(BMais *arvore, int quadro, ModoLeitura modo,
                      uint8_t *destino);

#endif
