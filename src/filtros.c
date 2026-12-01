#include "filtros.h"
#include "video.h"

#include <string.h>

bool filtros_ativos(const Filtros *f)
{
    return f->cinza || f->negativo || f->brilho != 0;
}

/* Tabela com a transformacao de cada valor possivel de um byte. */
static void aplicar_tabela(const uint8_t tabela[256], const uint8_t *origem,
                           uint8_t *destino, size_t n)
{
    for (size_t i = 0; i < n; i++)
        destino[i] = tabela[origem[i]];
}

void filtros_aplicar(const Filtros *f, const uint8_t *origem, uint8_t *destino)
{
    uint8_t y[256], uv[256];

    for (int v = 0; v < 256; v++) {
        int luma = (f->negativo ? 255 - v : v) + f->brilho;
        y[v] = (uint8_t)(luma < 0 ? 0 : luma > 255 ? 255 : luma);
        uv[v] = (uint8_t)(f->negativo ? 255 - v : v);
    }

    aplicar_tabela(y, origem, destino, VIDEO_BYTES_Y);
    if (f->cinza) /* 128 e a ausencia de cor em U e V */
        memset(destino + VIDEO_BYTES_Y, 128, 2 * VIDEO_BYTES_UV);
    else if (f->negativo)
        aplicar_tabela(uv, origem + VIDEO_BYTES_Y, destino + VIDEO_BYTES_Y,
                       2 * VIDEO_BYTES_UV);
    else
        memcpy(destino + VIDEO_BYTES_Y, origem + VIDEO_BYTES_Y,
               2 * VIDEO_BYTES_UV);
}
