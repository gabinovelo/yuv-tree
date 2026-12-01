#include "video.h"

#include <errno.h>
#include <limits.h>
#include <string.h>

_Static_assert(VIDEO_BYTES_QUADRO % VIDEO_BYTES_CHAVE == 0,
               "um quadro deve ocupar um numero inteiro de chaves");

/*
 * Mesmo layout do tNo privado de lib/bmais.c, repetido aqui para que a
 * leitura por faixa nao exija alterar a biblioteca.
 */
typedef struct {
    bool eh_folha;
    int n;
    int proxima;
    int chaves[BMAIS_MAX];
    tItem itens[BMAIS_MAX];
    int filhos[BMAIS_MAX + 1];
} No;

_Static_assert(sizeof(No) == 104016, "layout diferente do arquivo da arvore");

/* bmais_abrir cria arquivos ausentes, entao a existencia e testada antes. */
static bool existe(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");
    if (!f) {
        fprintf(stderr, "Erro ao abrir '%s': %s\n", caminho, strerror(errno));
        return false;
    }
    fclose(f);
    return true;
}

bool video_abrir(BMais *arvore, const char *dados, const char *raiz)
{
    if (!existe(dados) || !existe(raiz))
        return false;
    if (!bmais_abrir(arvore, dados, raiz)) {
        fprintf(stderr, "Erro ao abrir a arvore\n");
        return false;
    }
    /* Um no ja e lido inteiro por vez: o buffer do stdio so custaria tempo. */
    setvbuf(arvore->dados, NULL, _IONBF, 0);
    return true;
}

static bool quadro_existe(BMais *arvore, int quadro)
{
    return bmais_buscar(arvore, (quadro + 1) * VIDEO_CHAVES_QUADRO - 1, NULL);
}

int video_contar_quadros(BMais *arvore)
{
    /* Chaves sequenciais: busca binaria pelo primeiro quadro inexistente. */
    int menor = 0;
    int maior = INT_MAX / VIDEO_CHAVES_QUADRO;

    while (menor < maior) {
        int meio = menor + (maior - menor) / 2;
        if (quadro_existe(arvore, meio))
            menor = meio + 1;
        else
            maior = meio;
    }
    return menor;
}

static bool copiar_item(const tItem *item, int primeira, uint8_t *destino)
{
    if (item->tamanhoDados != VIDEO_BYTES_CHAVE)
        return false;
    memcpy(destino + (size_t)(item->chave - primeira) * VIDEO_BYTES_CHAVE,
           item->dados, VIDEO_BYTES_CHAVE);
    return true;
}

static bool ler_por_busca(BMais *arvore, int primeira, uint8_t *destino)
{
    tItem item;

    for (int i = 0; i < VIDEO_CHAVES_QUADRO; i++) {
        if (!bmais_buscar(arvore, primeira + i, &item)
            || !copiar_item(&item, primeira, destino))
            return false;
    }
    return true;
}

static bool ler_no(BMais *arvore, int numero, No *no)
{
    return numero >= 0
        && fseek(arvore->dados, (long)numero * (long)sizeof *no, SEEK_SET) == 0
        && fread(no, sizeof *no, 1, arvore->dados) == 1
        && no->n >= 0 && no->n <= BMAIS_MAX;
}

static bool ler_por_faixa(BMais *arvore, int primeira, uint8_t *destino)
{
    No no;

    /* Descida igual a de bmais_buscar, ate a folha da primeira chave. */
    if (!ler_no(arvore, arvore->raiz, &no))
        return false;
    while (!no.eh_folha) {
        int i = 0;
        while (i < no.n && primeira >= no.chaves[i])
            i++;
        if (!ler_no(arvore, no.filhos[i], &no))
            return false;
    }

    /* As demais chaves estao nas folhas seguintes, em ordem. */
    int esperada = primeira;
    const int fim = primeira + VIDEO_CHAVES_QUADRO;
    for (;;) {
        int antes = esperada;
        for (int i = 0; i < no.n && esperada < fim; i++) {
            if (no.itens[i].chave < esperada)
                continue;
            if (no.itens[i].chave != esperada
                || !copiar_item(&no.itens[i], primeira, destino))
                return false;
            esperada++;
        }
        if (esperada == fim)
            return true;
        /* Uma folha sem nenhuma chave util indica arvore corrompida. */
        if (esperada == antes || !ler_no(arvore, no.proxima, &no))
            return false;
    }
}

bool video_ler_quadro(BMais *arvore, int quadro, ModoLeitura modo,
                      uint8_t *destino)
{
    int primeira = quadro * VIDEO_CHAVES_QUADRO;

    return modo == LEITURA_FAIXA
        ? ler_por_faixa(arvore, primeira, destino)
        : ler_por_busca(arvore, primeira, destino);
}
