#include "cache.h"

#include <pthread.h>
#include <stdlib.h>

typedef struct Entrada {
    int quadro;
    bool pronto;             /* false enquanto uma thread le o quadro */
    int usos;                /* cache_obter sem cache_soltar */
    uint8_t *pixels;
    struct Entrada *colisao; /* proxima entrada do mesmo balde */
    struct Entrada *anterior, *proxima; /* fila LRU */
} Entrada;

struct Cache {
    pthread_mutex_t trava;
    pthread_cond_t trabalho;
    pthread_t *threads;
    BMais *arvores; /* uma por thread */
    int n_threads;

    Entrada **baldes;
    int n_baldes;
    Entrada *recente, *antiga;
    int ocupados, prontos, capacidade;

    int total, posicao, sentido, janela;
    ModoLeitura modo;
    bool encerrar, erro;
};

/* ---- Tabela de dispersao (todas as funcoes exigem a trava) ---- */

static int dispersar(const Cache *c, int quadro)
{
    /* Hash multiplicativo de Knuth. */
    return (int)(((uint32_t)quadro * 2654435761u) % (uint32_t)c->n_baldes);
}

static Entrada *tabela_buscar(const Cache *c, int quadro)
{
    Entrada *e = c->baldes[dispersar(c, quadro)];
    while (e && e->quadro != quadro)
        e = e->colisao;
    return e;
}

static void tabela_inserir(Cache *c, Entrada *e)
{
    int balde = dispersar(c, e->quadro);
    e->colisao = c->baldes[balde];
    c->baldes[balde] = e;
}

static void tabela_remover(Cache *c, Entrada *e)
{
    Entrada **p = &c->baldes[dispersar(c, e->quadro)];
    while (*p != e)
        p = &(*p)->colisao;
    *p = e->colisao;
}

/* ---- Fila LRU ---- */

static void lru_remover(Cache *c, Entrada *e)
{
    if (e->anterior)
        e->anterior->proxima = e->proxima;
    else
        c->recente = e->proxima;
    if (e->proxima)
        e->proxima->anterior = e->anterior;
    else
        c->antiga = e->anterior;
}

static void lru_inserir(Cache *c, Entrada *e)
{
    e->anterior = NULL;
    e->proxima = c->recente;
    if (c->recente)
        c->recente->anterior = e;
    else
        c->antiga = e;
    c->recente = e;
}

/* ---- Pre-carga ---- */

static int modulo(int a, int n)
{
    return (a % n + n) % n;
}

static bool na_janela(const Cache *c, int quadro)
{
    return modulo((quadro - c->posicao) * c->sentido, c->total) < c->janela;
}

/* Quadro mais proximo da posicao que ainda nao esta na tabela, ou -1. */
static int proximo_ausente(const Cache *c)
{
    for (int i = 0; i < c->janela; i++) {
        int quadro = modulo(c->posicao + i * c->sentido, c->total);
        if (!tabela_buscar(c, quadro))
            return quadro;
    }
    return -1;
}

/* Entrada livre: nova, ou a menos recente que ninguem usa; NULL se nao ha. */
static Entrada *reservar(Cache *c)
{
    if (c->ocupados < c->capacidade) {
        Entrada *e = calloc(1, sizeof *e);
        if (!e || !(e->pixels = malloc(VIDEO_BYTES_QUADRO))) {
            free(e);
            fprintf(stderr, "Memoria insuficiente para o cache\n");
            c->erro = true;
            return NULL;
        }
        c->ocupados++;
        return e;
    }

    for (Entrada *e = c->antiga; e; e = e->anterior) {
        if (e->pronto && e->usos == 0 && !na_janela(c, e->quadro)) {
            tabela_remover(c, e);
            lru_remover(c, e);
            c->prontos--;
            return e;
        }
    }
    return NULL;
}

typedef struct {
    Cache *cache;
    BMais *arvore;
} Argumento;

static void *precarregar(void *p)
{
    Argumento arg = *(Argumento *)p;
    Cache *c = arg.cache;
    free(p);

    pthread_mutex_lock(&c->trava);
    while (!c->encerrar && !c->erro) {
        int quadro = proximo_ausente(c);
        Entrada *e = quadro >= 0 ? reservar(c) : NULL;
        if (!e) {
            if (!c->erro)
                pthread_cond_wait(&c->trabalho, &c->trava);
            continue;
        }

        e->quadro = quadro;
        e->pronto = false;
        e->usos = 0;
        tabela_inserir(c, e);
        lru_inserir(c, e);
        ModoLeitura modo = c->modo;

        /* A leitura e demorada: feita sem a trava. */
        pthread_mutex_unlock(&c->trava);
        bool ok = video_ler_quadro(arg.arvore, quadro, modo, e->pixels);
        pthread_mutex_lock(&c->trava);

        if (ok) {
            e->pronto = true;
            c->prontos++;
        } else {
            fprintf(stderr, "Falha ao ler o quadro %d da arvore\n", quadro);
            c->erro = true;
        }
        pthread_cond_broadcast(&c->trabalho);
    }
    pthread_mutex_unlock(&c->trava);
    return NULL;
}

/* ---- Interface ---- */

Cache *cache_criar(const char *dados, const char *raiz, int total,
                   int capacidade, int threads, ModoLeitura modo)
{
    Cache *c = calloc(1, sizeof *c);
    if (!c)
        return NULL;
    pthread_mutex_init(&c->trava, NULL);
    pthread_cond_init(&c->trabalho, NULL);

    c->total = total;
    c->sentido = 1;
    c->modo = modo;
    c->capacidade = capacidade;
    /* Metade para os proximos quadros; a outra guarda os ja exibidos. */
    c->janela = capacidade / 2 < total ? capacidade / 2 : total;
    if (c->janela < 1)
        c->janela = 1;
    c->n_baldes = capacidade * 2 + 1;
    c->baldes = calloc((size_t)c->n_baldes, sizeof *c->baldes);
    c->threads = calloc((size_t)threads, sizeof *c->threads);
    c->arvores = calloc((size_t)threads, sizeof *c->arvores);
    if (!c->baldes || !c->threads || !c->arvores) {
        cache_destruir(c);
        return NULL;
    }

    for (int i = 0; i < threads; i++) {
        Argumento *arg = malloc(sizeof *arg);
        if (!arg || !video_abrir(&c->arvores[i], dados, raiz)) {
            free(arg);
            cache_destruir(c);
            return NULL;
        }
        *arg = (Argumento){c, &c->arvores[i]};
        if (pthread_create(&c->threads[i], NULL, precarregar, arg) != 0) {
            free(arg);
            bmais_fechar(&c->arvores[i]);
            cache_destruir(c);
            return NULL;
        }
        c->n_threads++;
    }
    return c;
}

void cache_destruir(Cache *c)
{
    if (!c)
        return;
    pthread_mutex_lock(&c->trava);
    c->encerrar = true;
    pthread_cond_broadcast(&c->trabalho);
    pthread_mutex_unlock(&c->trava);

    for (int i = 0; i < c->n_threads; i++) {
        pthread_join(c->threads[i], NULL);
        bmais_fechar(&c->arvores[i]);
    }
    while (c->recente) {
        Entrada *e = c->recente;
        c->recente = e->proxima;
        free(e->pixels);
        free(e);
    }
    free(c->baldes);
    free(c->threads);
    free(c->arvores);
    pthread_cond_destroy(&c->trabalho);
    pthread_mutex_destroy(&c->trava);
    free(c);
}

void cache_posicionar(Cache *c, int quadro, int sentido)
{
    pthread_mutex_lock(&c->trava);
    if (c->posicao != quadro || c->sentido != sentido) {
        c->posicao = quadro;
        c->sentido = sentido;
        pthread_cond_broadcast(&c->trabalho);
    }
    pthread_mutex_unlock(&c->trava);
}

void cache_modo(Cache *c, ModoLeitura modo)
{
    pthread_mutex_lock(&c->trava);
    c->modo = modo;
    pthread_mutex_unlock(&c->trava);
}

const uint8_t *cache_obter(Cache *c, int quadro)
{
    const uint8_t *pixels = NULL;

    pthread_mutex_lock(&c->trava);
    Entrada *e = tabela_buscar(c, quadro);
    if (e && e->pronto) {
        e->usos++;
        lru_remover(c, e);
        lru_inserir(c, e);
        pixels = e->pixels;
    }
    pthread_mutex_unlock(&c->trava);
    return pixels;
}

void cache_soltar(Cache *c, int quadro)
{
    pthread_mutex_lock(&c->trava);
    Entrada *e = tabela_buscar(c, quadro);
    if (e && e->usos > 0)
        e->usos--;
    pthread_cond_signal(&c->trabalho);
    pthread_mutex_unlock(&c->trava);
}

int cache_prontos(Cache *c)
{
    pthread_mutex_lock(&c->trava);
    int n = c->prontos;
    pthread_mutex_unlock(&c->trava);
    return n;
}

bool cache_erro(Cache *c)
{
    pthread_mutex_lock(&c->trava);
    bool erro = c->erro;
    pthread_mutex_unlock(&c->trava);
    return erro;
}
