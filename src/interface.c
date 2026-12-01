#include "interface.h"
#include "fonte.h"

#include <stdio.h>
#include <string.h>

#define LARGURA VIDEO_LARGURA
#define ALTURA VIDEO_ALTURA

/* O azul, o veu e a barra fina vem da barra de progresso original. */
static const SDL_Color DESTAQUE = {116, 183, 231, 255};
static const SDL_Color TEXTO = {240, 240, 240, 255};
static const SDL_Color APAGADO = {160, 160, 160, 255};
static const SDL_Color PRETO = {0, 0, 0, 255};
#define VEU 160
#define ALTURA_BARRA_FINA 24

#define SEGUNDOS_BARRA 3.0
#define SEGUNDOS_AVISO 2.0

/* Telas de menu */
#define MARGEM_MENU 310
#define TOPO_TITULO 300
#define TOPO_MENU 1000
#define TOPO_AJUSTES 640
#define TOPO_VOLTAR 1580
#define TOPO_DICA (ALTURA - 200)
#define LISTA_LARGURA 2000
#define LISTA_ALTURA 130
#define LISTA_PASSO 165
#define FAIXA_FOCO 12
#define RECUO_VALOR 60
#define MODELO_BRILHO "< %+4d >"
#define ESCALA_LOGO 30
#define ESCALA_TITULO 16
#define ESCALA_ITEM 12
#define ESCALA_SUBTITULO 8
#define ESCALA_DICA 5
#define SOMBRA_LARGURA 2600
#define SOMBRA_PASSOS 26
#define SOMBRA_ALFA 170

/* Selecao de capitulos */
#define COLUNAS 4
#define CARTAO_LARGURA 760
#define CARTAO_ALTURA 420
#define CARTAO_ESPACO 60
#define TOPO_CARTOES 560
#define ESCALA_NUMERO 22

/* Barra de controles sobre o video */
#define MARGEM 160
#define PAINEL_ALTURA 420
#define PAINEL_PASSOS 12
#define PAINEL_ALFA 220
#define PROGRESSO_ALTURA 14
#define PROGRESSO_TOLERANCIA 40
#define PEGADOR 40
#define N_BOTOES 6
#define BOTAO 120
#define BOTAO_ESPACO 70
#define BOTAO_RECUO 30
#define ESCALA_TEMPO 7
#define ESCALA_INFO 6
#define ESCALA_STATUS 9

#define AJUSTE_BRILHO 3
#define AJUSTE_VOLTAR 4
#define N_AJUSTES 5
#define MAX_ITENS_MENU 5

typedef enum {
    ICONE_PLAY,
    ICONE_PAUSA,
    ICONE_PARAR,
    ICONE_RETROCEDER,
    ICONE_AVANCAR,
    ICONE_ANTERIOR,
    ICONE_SEGUINTE
} Icone;

static const TipoAcao BOTOES[N_BOTOES] = {
    ACAO_CAP_ANTERIOR, ACAO_RETROCEDER, ACAO_PLAY_PAUSA,
    ACAO_PARAR,        ACAO_AVANCAR,    ACAO_CAP_SEGUINTE};
#define BOTAO_PRINCIPAL 2

typedef struct {
    const char *texto;
    TipoAcao acao;
    Tela abre; /* TELA_MENU: o item nao abre outra tela */
} Item;

static Acao nenhuma(void)
{
    return (Acao){ACAO_NENHUMA, 0};
}

static Acao acao(TipoAcao tipo)
{
    return (Acao){tipo, 0};
}

/* ---------- Capitulos e tempo ---------- */

int interface_inicio_capitulo(int capitulo, int total)
{
    return (int)((long long)capitulo * total / INTERFACE_CAPITULOS);
}

int interface_capitulo(int quadro, int total)
{
    int c = 0;
    while (c + 1 < INTERFACE_CAPITULOS
           && interface_inicio_capitulo(c + 1, total) <= quadro)
        c++;
    return c;
}

static void tempo(char *destino, size_t n, int quadro)
{
    int s = SDL_max(quadro, 0) / VIDEO_FPS;
    if (s >= 3600)
        snprintf(destino, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else
        snprintf(destino, n, "%02d:%02d", s / 60, s % 60);
}

static bool normal(const Estado *e)
{
    return !e->pausado && e->sentido > 0 && e->velocidade == 1.0;
}

/* ---------- Estado da interface ---------- */

void interface_iniciar(Interface *ui)
{
    *ui = (Interface){.tela = TELA_MENU, .sob_mouse = -1};
}

void interface_ir(Interface *ui, Tela tela)
{
    ui->tela = tela;
    ui->foco = 0;
    ui->sob_mouse = -1;
}

void interface_mostrar(Interface *ui, double agora)
{
    ui->barra_ate = agora + SEGUNDOS_BARRA;
}

void interface_avisar(Interface *ui, const char *texto, double agora)
{
    snprintf(ui->aviso, sizeof ui->aviso, "%s", texto);
    ui->aviso_ate = agora + SEGUNDOS_AVISO;
}

static bool barra_visivel(const Interface *ui, const Estado *e, double agora)
{
    return ui->tela == TELA_VIDEO && (agora < ui->barra_ate || e->pausado);
}

static int itens_menu(const Estado *e, Item itens[MAX_ITENS_MENU])
{
    int n = 0;
    if (e->pode_continuar)
        itens[n++] = (Item){"CONTINUAR", ACAO_CONTINUAR, TELA_MENU};
    itens[n++] = (Item){"REPRODUZIR", ACAO_REPRODUZIR, TELA_MENU};
    itens[n++] = (Item){"CAPITULOS", ACAO_NENHUMA, TELA_CAPITULOS};
    itens[n++] = (Item){"AJUSTES", ACAO_NENHUMA, TELA_AJUSTES};
    itens[n++] = (Item){"SAIR", ACAO_SAIR, TELA_MENU};
    return n;
}

static int n_itens(const Interface *ui, const Estado *e)
{
    Item itens[MAX_ITENS_MENU];
    switch (ui->tela) {
    case TELA_MENU:
        return itens_menu(e, itens);
    case TELA_CAPITULOS:
        return INTERFACE_CAPITULOS + 1; /* o ultimo e VOLTAR */
    case TELA_AJUSTES:
        return N_AJUSTES;
    default:
        return 0;
    }
}

/* Volta ao menu com o foco no item que abriu a tela atual. */
static void voltar(Interface *ui, const Estado *e)
{
    Item itens[MAX_ITENS_MENU];
    int n = itens_menu(e, itens);
    Tela origem = ui->tela;

    interface_ir(ui, TELA_MENU);
    for (int i = 0; i < n; i++)
        if (itens[i].abre == origem)
            ui->foco = i;
}

/* ---------- Geometria, compartilhada pelo desenho e pelo mouse ---------- */

static SDL_Rect item_rect(int topo, int i)
{
    return (SDL_Rect){MARGEM_MENU, topo + i * LISTA_PASSO, LISTA_LARGURA,
                      LISTA_ALTURA};
}

/* Centro do valor do brilho, que tem largura fixa. */
static int centro_brilho(SDL_Rect item)
{
    char modelo[16];
    snprintf(modelo, sizeof modelo, MODELO_BRILHO, 0);
    return item.x + item.w - RECUO_VALOR
         - fonte_largura(modelo, ESCALA_ITEM) / 2;
}

static SDL_Rect cartao_rect(int c)
{
    return (SDL_Rect){
        MARGEM_MENU + c % COLUNAS * (CARTAO_LARGURA + CARTAO_ESPACO),
        TOPO_CARTOES + c / COLUNAS * (CARTAO_ALTURA + CARTAO_ESPACO),
        CARTAO_LARGURA, CARTAO_ALTURA};
}

static SDL_Rect foco_rect(Tela tela, int i)
{
    switch (tela) {
    case TELA_CAPITULOS:
        return i < INTERFACE_CAPITULOS ? cartao_rect(i)
                                       : item_rect(TOPO_VOLTAR, 0);
    case TELA_AJUSTES:
        return item_rect(TOPO_AJUSTES, i);
    default:
        return item_rect(TOPO_MENU, i);
    }
}

static SDL_Rect botao_rect(int i)
{
    int largura = N_BOTOES * BOTAO + (N_BOTOES - 1) * BOTAO_ESPACO;
    return (SDL_Rect){(LARGURA - largura) / 2 + i * (BOTAO + BOTAO_ESPACO),
                      ALTURA - PAINEL_ALTURA + 220, BOTAO, BOTAO};
}

static SDL_Rect progresso_rect(void)
{
    return (SDL_Rect){MARGEM, ALTURA - PAINEL_ALTURA + 140,
                      LARGURA - 2 * MARGEM, PROGRESSO_ALTURA};
}

static int quadro_em(int x, SDL_Rect barra, int total)
{
    long long q = (long long)(x - barra.x) * total / barra.w;
    return (int)SDL_clamp(q, 0, total - 1);
}

/* ---------- Teclado ---------- */

static Acao ativar(Interface *ui, const Estado *e, int direcao)
{
    switch (ui->tela) {
    case TELA_MENU: {
        Item itens[MAX_ITENS_MENU];
        int n = itens_menu(e, itens);
        Item item = itens[SDL_min(ui->foco, n - 1)];
        if (item.abre == TELA_MENU)
            return acao(item.acao);
        interface_ir(ui, item.abre);
        return nenhuma();
    }
    case TELA_CAPITULOS:
        if (ui->foco < INTERFACE_CAPITULOS)
            return (Acao){ACAO_CAPITULO, ui->foco};
        voltar(ui, e);
        return nenhuma();
    case TELA_AJUSTES:
        switch (ui->foco) {
        case 0:
            return acao(ACAO_MODO);
        case 1:
            return acao(ACAO_CINZA);
        case 2:
            return acao(ACAO_NEGATIVO);
        case AJUSTE_BRILHO:
            return direcao ? (Acao){ACAO_BRILHO, direcao} : nenhuma();
        default:
            voltar(ui, e);
            return nenhuma();
        }
    default:
        return nenhuma();
    }
}

static void navegar_grade(Interface *ui, SDL_Keycode t)
{
    int f = ui->foco;
    int ultima_linha = (INTERFACE_CAPITULOS - 1) / COLUNAS * COLUNAS;

    if (f == INTERFACE_CAPITULOS) {
        if (t == SDLK_UP)
            ui->foco = ultima_linha;
        else if (t == SDLK_DOWN)
            ui->foco = 0;
        return;
    }
    switch (t) {
    case SDLK_LEFT:
        if (f % COLUNAS > 0)
            f--;
        break;
    case SDLK_RIGHT:
        if (f % COLUNAS < COLUNAS - 1 && f + 1 < INTERFACE_CAPITULOS)
            f++;
        break;
    case SDLK_UP:
        f = f >= COLUNAS ? f - COLUNAS : INTERFACE_CAPITULOS;
        break;
    default:
        f = SDL_min(f + COLUNAS, INTERFACE_CAPITULOS);
        break;
    }
    ui->foco = f;
}

Acao interface_tecla(Interface *ui, SDL_Keycode t, const Estado *e)
{
    int n = n_itens(ui, e);
    if (n == 0)
        return nenhuma();
    ui->foco = SDL_min(ui->foco, n - 1);

    switch (t) {
    case SDLK_q:
        return acao(ACAO_SAIR);
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
    case SDLK_m:
        if (ui->tela != TELA_MENU) {
            voltar(ui, e);
            return nenhuma();
        }
        if (t == SDLK_m)
            return e->pode_continuar ? acao(ACAO_CONTINUAR) : nenhuma();
        return t == SDLK_ESCAPE ? acao(ACAO_SAIR) : nenhuma();
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        return ativar(ui, e, 0);
    case SDLK_UP:
    case SDLK_DOWN:
    case SDLK_LEFT:
    case SDLK_RIGHT: {
        int passo = t == SDLK_UP || t == SDLK_LEFT ? -1 : 1;
        if (ui->tela == TELA_CAPITULOS)
            navegar_grade(ui, t);
        else if (t == SDLK_UP || t == SDLK_DOWN)
            ui->foco = (ui->foco + passo + n) % n;
        else if (ui->tela == TELA_AJUSTES && ui->foco < AJUSTE_VOLTAR)
            return ativar(ui, e, passo);
        return nenhuma();
    }
    default:
        return nenhuma();
    }
}

/* ---------- Mouse ---------- */

static Acao mouse_video(Interface *ui, SDL_Point p, bool clique,
                        const Estado *e, double agora)
{
    bool visivel = barra_visivel(ui, e, agora);
    interface_mostrar(ui, agora);
    ui->sob_mouse = -1;

    if (!visivel) {
        /* Como antes: a faixa de baixo e mais alta que a barra fina. */
        SDL_Rect fina = {0, ALTURA - 3 * ALTURA_BARRA_FINA, LARGURA,
                         3 * ALTURA_BARRA_FINA};
        if (clique && SDL_PointInRect(&p, &fina))
            return (Acao){ACAO_IR, quadro_em(p.x, fina, e->total)};
        return clique ? acao(ACAO_PLAY_PAUSA) : nenhuma();
    }

    for (int i = 0; i < N_BOTOES; i++) {
        SDL_Rect b = botao_rect(i);
        if (SDL_PointInRect(&p, &b)) {
            ui->sob_mouse = i;
            return clique ? acao(BOTOES[i]) : nenhuma();
        }
    }
    SDL_Rect barra = progresso_rect();
    SDL_Rect alvo = {barra.x, barra.y - PROGRESSO_TOLERANCIA, barra.w,
                     barra.h + 2 * PROGRESSO_TOLERANCIA};
    if (!clique)
        return nenhuma();
    if (SDL_PointInRect(&p, &alvo))
        return (Acao){ACAO_IR, quadro_em(p.x, barra, e->total)};
    /* Clique no video pausa; no painel, nao faz nada. */
    return p.y < ALTURA - PAINEL_ALTURA ? acao(ACAO_PLAY_PAUSA) : nenhuma();
}

Acao interface_mouse(Interface *ui, const SDL_Event *ev, const Estado *e,
                     double agora)
{
    bool clique = ev->type == SDL_MOUSEBUTTONDOWN
               && ev->button.button == SDL_BUTTON_LEFT;
    if (ev->type != SDL_MOUSEMOTION && !clique)
        return nenhuma();
    SDL_Point p = clique ? (SDL_Point){ev->button.x, ev->button.y}
                         : (SDL_Point){ev->motion.x, ev->motion.y};

    if (ui->tela == TELA_VIDEO)
        return mouse_video(ui, p, clique, e, agora);

    int n = n_itens(ui, e);
    for (int i = 0; i < n; i++) {
        SDL_Rect r = foco_rect(ui->tela, i);
        if (!SDL_PointInRect(&p, &r))
            continue;
        ui->foco = i;
        if (!clique)
            return nenhuma();
        /* No brilho, a metade esquerda do valor diminui e a direita aumenta. */
        int direcao = 0;
        if (ui->tela == TELA_AJUSTES && i == AJUSTE_BRILHO)
            direcao = p.x < centro_brilho(r) ? -1 : 1;
        return ativar(ui, e, direcao);
    }
    return nenhuma();
}

/* ---------- Desenho ---------- */

static void cor(SDL_Renderer *r, SDL_Color c, Uint8 alfa)
{
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, alfa);
}

static void preencher(SDL_Renderer *r, SDL_Rect a, SDL_Color c, Uint8 alfa)
{
    cor(r, c, alfa);
    SDL_RenderFillRect(r, &a);
}

static void moldura(SDL_Renderer *r, SDL_Rect a, int espessura, SDL_Color c,
                    Uint8 alfa)
{
    SDL_Rect lados[4] = {
        {a.x, a.y, a.w, espessura},
        {a.x, a.y + a.h - espessura, a.w, espessura},
        {a.x, a.y, espessura, a.h},
        {a.x + a.w - espessura, a.y, espessura, a.h}};
    cor(r, c, alfa);
    SDL_RenderFillRects(r, lados, 4);
}

static void texto(SDL_Renderer *r, const char *s, int x, int y, int escala,
                  SDL_Color c)
{
    cor(r, c, 255);
    fonte_desenhar(r, s, x, y, escala);
}

static void texto_direita(SDL_Renderer *r, const char *s, int direita, int y,
                          int escala, SDL_Color c)
{
    texto(r, s, direita - fonte_largura(s, escala), y, escala, c);
}

static void triangulo(SDL_Renderer *r, float x1, float y1, float x2, float y2,
                      float x3, float y3, SDL_Color c)
{
    SDL_Vertex v[3] = {{{x1, y1}, c, {0, 0}},
                       {{x2, y2}, c, {0, 0}},
                       {{x3, y3}, c, {0, 0}}};
    SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}

static void icone(SDL_Renderer *r, Icone i, SDL_Rect a, SDL_Color c)
{
    float x = (float)a.x, y = (float)a.y, w = (float)a.w, h = (float)a.h;
    float meio = y + h / 2;

    switch (i) {
    case ICONE_PLAY:
        triangulo(r, x + w * .15f, y, x + w * .15f, y + h, x + w * .95f, meio,
                  c);
        break;
    case ICONE_PAUSA:
        preencher(r, (SDL_Rect){a.x + a.w * 15 / 100, a.y, a.w / 4, a.h}, c,
                  c.a);
        preencher(r, (SDL_Rect){a.x + a.w * 60 / 100, a.y, a.w / 4, a.h}, c,
                  c.a);
        break;
    case ICONE_PARAR:
        preencher(r, (SDL_Rect){a.x + a.w / 10, a.y + a.h / 10, a.w * 8 / 10,
                                a.h * 8 / 10},
                  c, c.a);
        break;
    case ICONE_RETROCEDER:
        triangulo(r, x + w / 2, y, x + w / 2, y + h, x, meio, c);
        triangulo(r, x + w, y, x + w, y + h, x + w / 2, meio, c);
        break;
    case ICONE_AVANCAR:
        triangulo(r, x, y, x, y + h, x + w / 2, meio, c);
        triangulo(r, x + w / 2, y, x + w / 2, y + h, x + w, meio, c);
        break;
    case ICONE_ANTERIOR:
        preencher(r, (SDL_Rect){a.x, a.y, a.w * 15 / 100, a.h}, c, c.a);
        triangulo(r, x + w, y, x + w, y + h, x + w * .15f, meio, c);
        break;
    case ICONE_SEGUINTE:
        triangulo(r, x, y, x, y + h, x + w * .85f, meio, c);
        preencher(r, (SDL_Rect){a.x + a.w * 85 / 100, a.y, a.w * 15 / 100,
                                a.h},
                  c, c.a);
        break;
    }
}

/* Etiqueta com fundo escuro, usada no status e nos avisos. */
static void etiqueta(SDL_Renderer *r, int x, int y, const Icone *ic,
                     const char *s, bool direita)
{
    int lado = FONTE_ALTURA * ESCALA_STATUS;
    int folga = lado / 2;
    int largura = fonte_largura(s, ESCALA_STATUS) + (ic ? lado + folga : 0);
    SDL_Rect fundo = {direita ? x - largura - folga : x - folga, y - folga,
                      largura + 2 * folga, lado + 2 * folga};
    int esquerda = fundo.x + folga;

    preencher(r, fundo, PRETO, VEU);
    if (ic) {
        icone(r, *ic, (SDL_Rect){esquerda, y, lado, lado}, DESTAQUE);
        esquerda += lado + folga;
    }
    texto(r, s, esquerda, y, ESCALA_STATUS, TEXTO);
}

static void status(SDL_Renderer *r, const Estado *e)
{
    char s[32];
    Icone ic;
    if (e->pausado) {
        ic = ICONE_PAUSA;
        snprintf(s, sizeof s, "PAUSA");
    } else if (normal(e)) {
        ic = ICONE_PLAY;
        snprintf(s, sizeof s, "PLAY");
    } else {
        ic = e->sentido < 0       ? ICONE_RETROCEDER
           : e->velocidade > 1.0 ? ICONE_AVANCAR
                                 : ICONE_PLAY;
        snprintf(s, sizeof s, "%gX", e->velocidade);
    }
    etiqueta(r, MARGEM, MARGEM, &ic, s, false);
}

static void barra_fina(SDL_Renderer *r, const Estado *e)
{
    SDL_Rect barra = {0, ALTURA - ALTURA_BARRA_FINA, LARGURA,
                      ALTURA_BARRA_FINA};
    preencher(r, barra, PRETO, VEU);
    barra.w = (int)((long long)LARGURA * (e->quadro + 1) / e->total);
    preencher(r, barra, DESTAQUE, 255);
}

static void progresso(SDL_Renderer *r, const Estado *e)
{
    SDL_Rect barra = progresso_rect();
    SDL_Rect cheia = barra;
    cheia.w = (int)((long long)barra.w * (e->quadro + 1) / e->total);

    preencher(r, barra, TEXTO, 60);
    preencher(r, cheia, DESTAQUE, 255);
    /* Divisoes entre os capitulos. */
    for (int c = 1; c < INTERFACE_CAPITULOS; c++) {
        int x = barra.x + (int)((long long)barra.w
                                * interface_inicio_capitulo(c, e->total)
                                / e->total);
        preencher(r, (SDL_Rect){x - 3, barra.y, 6, barra.h}, PRETO, 255);
    }
    preencher(r,
              (SDL_Rect){cheia.x + cheia.w - PEGADOR / 2,
                         barra.y + barra.h / 2 - PEGADOR / 2, PEGADOR,
                         PEGADOR},
              TEXTO, 255);
}

static void painel(SDL_Renderer *r, const Interface *ui, const Estado *e)
{
    int topo = ALTURA - PAINEL_ALTURA;
    int passo = PAINEL_ALTURA / PAINEL_PASSOS;
    char s[64], atual[16], total[16];

    /* Degrade: transparente em cima, escuro embaixo. */
    for (int i = 0; i < PAINEL_PASSOS; i++)
        preencher(r, (SDL_Rect){0, topo + i * passo, LARGURA, passo}, PRETO,
                  (Uint8)(PAINEL_ALFA * (i + 1) / PAINEL_PASSOS));
    progresso(r, e);

    int linha_texto = progresso_rect().y - 40
                    - FONTE_ALTURA * ESCALA_TEMPO;
    tempo(atual, sizeof atual, e->quadro);
    tempo(total, sizeof total, e->total);
    snprintf(s, sizeof s, "%s / %s", atual, total);
    texto(r, s, MARGEM, linha_texto, ESCALA_TEMPO, TEXTO);
    snprintf(s, sizeof s, "CAPITULO %d DE %d",
             interface_capitulo(e->quadro, e->total) + 1,
             INTERFACE_CAPITULOS);
    texto_direita(r, s, LARGURA - MARGEM, linha_texto, ESCALA_TEMPO, TEXTO);

    for (int i = 0; i < N_BOTOES; i++) {
        SDL_Rect b = botao_rect(i);
        SDL_Rect dentro = {b.x + BOTAO_RECUO, b.y + BOTAO_RECUO,
                           b.w - 2 * BOTAO_RECUO, b.h - 2 * BOTAO_RECUO};
        bool sob = ui->sob_mouse == i;
        Icone ic = (Icone[]){ICONE_ANTERIOR, ICONE_RETROCEDER,
                             normal(e) ? ICONE_PAUSA : ICONE_PLAY,
                             ICONE_PARAR, ICONE_AVANCAR, ICONE_SEGUINTE}[i];
        if (i == BOTAO_PRINCIPAL) {
            preencher(r, b, DESTAQUE, sob ? 255 : 210);
            icone(r, ic, dentro, PRETO);
        } else {
            if (sob)
                preencher(r, b, TEXTO, 40);
            icone(r, ic, dentro, sob ? DESTAQUE : TEXTO);
        }
    }

    int linha_info = botao_rect(0).y
                   + (BOTAO - FONTE_ALTURA * ESCALA_INFO) / 2;
    texto(r, e->modo == LEITURA_FAIXA ? "LEITURA: FAIXA" : "LEITURA: BUSCA",
          MARGEM, linha_info, ESCALA_INFO, APAGADO);
    snprintf(s, sizeof s, "%s%s%s", e->filtros.cinza ? "CINZA  " : "",
             e->filtros.negativo ? "NEGATIVO  " : "",
             e->filtros.brilho ? "BRILHO" : "");
    if (e->filtros.brilho)
        snprintf(s + strlen(s), sizeof s - strlen(s), " %+d",
                 e->filtros.brilho);
    texto_direita(r, s, LARGURA - MARGEM, linha_info, ESCALA_INFO, APAGADO);
}

static void desenhar_video(Interface *ui, SDL_Renderer *r, const Estado *e,
                           double agora)
{
    bool visivel = barra_visivel(ui, e, agora);
    SDL_ShowCursor(visivel ? SDL_ENABLE : SDL_DISABLE);
    if (visivel)
        painel(r, ui, e);
    else
        barra_fina(r, e);
    if (visivel || !normal(e))
        status(r, e);
}

static void titulo(SDL_Renderer *r, const char *s, int escala, int y)
{
    texto(r, s, MARGEM_MENU, y, escala, TEXTO);
    preencher(r,
              (SDL_Rect){MARGEM_MENU, y + FONTE_ALTURA * escala + 28,
                         fonte_largura(s, escala) / 2, FAIXA_FOCO},
              DESTAQUE, 255);
}

static void dica(SDL_Renderer *r, const char *s)
{
    texto(r, s, MARGEM_MENU, TOPO_DICA, ESCALA_DICA, APAGADO);
}

static void item(SDL_Renderer *r, SDL_Rect a, const char *rotulo,
                 const char *valor, bool foco)
{
    int y = a.y + (a.h - FONTE_ALTURA * ESCALA_ITEM) / 2;
    if (foco) {
        preencher(r, a, DESTAQUE, 40);
        preencher(r, (SDL_Rect){a.x, a.y, FAIXA_FOCO, a.h}, DESTAQUE, 255);
    }
    texto(r, rotulo, a.x + 80, y, ESCALA_ITEM, foco ? DESTAQUE : TEXTO);
    if (valor)
        texto_direita(r, valor, a.x + a.w - RECUO_VALOR, y, ESCALA_ITEM,
                      foco ? DESTAQUE : APAGADO);
}

static void desenhar_menu(const Interface *ui, SDL_Renderer *r,
                          const Estado *e)
{
    Item itens[MAX_ITENS_MENU];
    int n = itens_menu(e, itens);
    char s[64], duracao[16];

    texto(r, "YUV-TREE", MARGEM_MENU, 330, ESCALA_LOGO, TEXTO);
    preencher(r,
              (SDL_Rect){MARGEM_MENU, 330 + FONTE_ALTURA * ESCALA_LOGO + 40,
                         fonte_largura("YUV-TREE", ESCALA_LOGO) / 2,
                         FAIXA_FOCO},
              DESTAQUE, 255);
    tempo(duracao, sizeof duracao, e->total);
    snprintf(s, sizeof s, "ARVORE B+  -  %d X %d  -  %d FPS  -  %s",
             VIDEO_LARGURA, VIDEO_ALTURA, VIDEO_FPS, duracao);
    texto(r, s, MARGEM_MENU, 330 + FONTE_ALTURA * ESCALA_LOGO + 110,
          ESCALA_SUBTITULO, APAGADO);

    for (int i = 0; i < n; i++)
        item(r, item_rect(TOPO_MENU, i), itens[i].texto, NULL,
             ui->foco == i);
    dica(r, "SETAS NAVEGAM  -  ENTER ESCOLHE  -  ESC SAI");
}

static void desenhar_capitulos(const Interface *ui, SDL_Renderer *r,
                               const Estado *e)
{
    titulo(r, "CAPITULOS", ESCALA_TITULO, TOPO_TITULO);

    for (int c = 0; c < INTERFACE_CAPITULOS; c++) {
        SDL_Rect a = cartao_rect(c);
        bool foco = ui->foco == c;
        int inicio = interface_inicio_capitulo(c, e->total);
        int fim = interface_inicio_capitulo(c + 1, e->total);
        char s[48], de[16], ate[16];

        preencher(r, a, PRETO, VEU);
        if (foco)
            moldura(r, a, FAIXA_FOCO, DESTAQUE, 255);
        else
            moldura(r, a, 3, TEXTO, 60);

        snprintf(s, sizeof s, "%02d", c + 1);
        texto(r, s, a.x + 50, a.y + 50, ESCALA_NUMERO,
              foco ? DESTAQUE : TEXTO);
        tempo(de, sizeof de, inicio);
        tempo(ate, sizeof ate, fim);
        snprintf(s, sizeof s, "%s - %s", de, ate);
        texto(r, s, a.x + 50, a.y + 240, ESCALA_TEMPO, APAGADO);

        /* Onde o capitulo fica no video inteiro. */
        SDL_Rect linha = {a.x + 50, a.y + a.h - 90, a.w - 100,
                          PROGRESSO_ALTURA};
        preencher(r, linha, TEXTO, 50);
        linha.x += (int)((long long)linha.w * inicio / e->total);
        linha.w = SDL_max(
            (int)((long long)(a.w - 100) * (fim - inicio) / e->total), 1);
        preencher(r, linha, foco ? DESTAQUE : APAGADO, 255);
    }
    item(r, item_rect(TOPO_VOLTAR, 0), "VOLTAR", NULL,
         ui->foco == INTERFACE_CAPITULOS);
    dica(r, "SETAS NAVEGAM  -  ENTER ASSISTE  -  ESC VOLTA");
}

static void desenhar_ajustes(const Interface *ui, SDL_Renderer *r,
                             const Estado *e)
{
    char brilho[16];
    snprintf(brilho, sizeof brilho, MODELO_BRILHO, e->filtros.brilho);
    const char *rotulos[N_AJUSTES] = {"LEITURA", "CINZA", "NEGATIVO",
                                      "BRILHO", "VOLTAR"};
    const char *valores[N_AJUSTES] = {
        e->modo == LEITURA_FAIXA ? "FAIXA" : "BUSCA",
        e->filtros.cinza ? "SIM" : "NAO",
        e->filtros.negativo ? "SIM" : "NAO", brilho, NULL};

    titulo(r, "AJUSTES", ESCALA_TITULO, TOPO_TITULO);
    for (int i = 0; i < N_AJUSTES; i++)
        item(r, item_rect(TOPO_AJUSTES, i), rotulos[i], valores[i],
             ui->foco == i);
    dica(r, "ENTER MUDA  -  ESQUERDA E DIREITA AJUSTAM  -  ESC VOLTA");
}

void interface_desenhar(Interface *ui, SDL_Renderer *r, const Estado *e,
                        double agora)
{
    if (ui->tela == TELA_VIDEO) {
        desenhar_video(ui, r, e, agora);
    } else {
        SDL_ShowCursor(SDL_ENABLE);
        preencher(r, (SDL_Rect){0, 0, LARGURA, ALTURA}, PRETO, VEU);
        /* Escurece mais o lado do texto, para ler sobre qualquer quadro. */
        int faixa = SOMBRA_LARGURA / SOMBRA_PASSOS;
        for (int i = 0; i < SOMBRA_PASSOS; i++)
            preencher(r, (SDL_Rect){i * faixa, 0, faixa, ALTURA}, PRETO,
                      (Uint8)(SOMBRA_ALFA * (SOMBRA_PASSOS - i)
                              / SOMBRA_PASSOS));
        if (ui->tela == TELA_MENU)
            desenhar_menu(ui, r, e);
        else if (ui->tela == TELA_CAPITULOS)
            desenhar_capitulos(ui, r, e);
        else
            desenhar_ajustes(ui, r, e);
    }
    if (agora < ui->aviso_ate)
        etiqueta(r, LARGURA - MARGEM, MARGEM, NULL, ui->aviso, true);
}
