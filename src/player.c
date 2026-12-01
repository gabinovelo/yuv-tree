/*
 * Player que exibe, com SDL, o video yuv420p armazenado na arvore B+.
 */
#include "cache.h"
#include "filtros.h"
#include "interface.h"
#include "video.h"

#include <SDL2/SDL.h>

#include <stdlib.h>
#include <string.h>

#define CACHE_PADRAO 64
#define THREADS 6
#define PULO (2 * VIDEO_FPS)
#define PASSO_BRILHO 16
#define SEGUNDOS_CAPITULO 1 /* depois disso, "anterior" volta ao inicio do capitulo */

static const double VELOCIDADES[] = {0.25, 0.5, 1.0, 2.0};
#define N_VELOCIDADES ((int)(sizeof VELOCIDADES / sizeof *VELOCIDADES))
#define VELOCIDADE_NORMAL 2 /* 1x */

typedef struct {
    SDL_Window *janela;
    SDL_Renderer *renderer;
    SDL_Texture *textura;
    uint8_t *filtrado;
    Cache *cache;
    int total;

    int alvo;     /* quadro a exibir */
    int exibido;  /* quadro que esta na textura, ou -1 */
    int sentido;  /* +1 normal, -1 inverso */
    int velocidade;
    bool pausado, rodando;
    bool refazer; /* filtros mudaram: refazer a textura */
    bool redesenhar;
    Filtros filtros;
    ModoLeitura modo;
    Interface ui;
    int retomar; /* quadro em que o video parou, ou -1 */
} Player;

static void ajuda(const char *programa)
{
    printf("Uso: %s [--faixa] [--cache N] <arvore.dat> <raiz.dat>\n"
           "  --faixa    inicia lendo pelas folhas encadeadas\n"
           "  --cache N  quadros em memoria, 12 MB cada (padrao %d, minimo 2)\n"
           "\n"
           "Espaco        pausa            R          inverte o sentido\n"
           "Esq / Dir     volta/avanca 2s  , / .      quadro a quadro\n"
           "Cima / Baixo  velocidade       + / -      brilho\n"
           "C             cinza            N          negativo\n"
           "B             busca / faixa    0          remove os filtros\n"
           "F             tela cheia       Home       inicio\n"
           "Q / Esc       sai              Mouse      controles na tela\n"
           "M             menu do DVD      Enter      escolhe no menu\n",
           programa, CACHE_PADRAO);
}

static void ir_para(Player *p, int quadro)
{
    p->alvo = ((quadro % p->total) + p->total) % p->total;
}

static void pausar(Player *p, bool pausado)
{
    p->pausado = pausado;
    /* Ao pausar, o proximo quadro ainda nao exibido nao deve aparecer. */
    if (pausado && p->exibido >= 0)
        p->alvo = p->exibido;
}

static void mudar_sentido(Player *p, int sentido)
{
    if (sentido == p->sentido)
        return;
    p->sentido = sentido;
    if (!p->pausado && p->exibido >= 0)
        ir_para(p, p->exibido + p->sentido);
}

static bool normal(const Player *p)
{
    return !p->pausado && p->sentido > 0
        && p->velocidade == VELOCIDADE_NORMAL;
}

static int atual(const Player *p)
{
    return p->exibido >= 0 ? p->exibido : p->alvo;
}

static Estado estado(const Player *p)
{
    return (Estado){.quadro = p->exibido,
                    .total = p->total,
                    .pausado = p->pausado,
                    .sentido = p->sentido,
                    .velocidade = VELOCIDADES[p->velocidade],
                    .modo = p->modo,
                    .filtros = p->filtros,
                    .pode_continuar = p->retomar >= 0};
}

static void avisar(Player *p, double agora, const char *formato, int valor)
{
    char texto[48];
    snprintf(texto, sizeof texto, formato, valor);
    interface_avisar(&p->ui, texto, agora);
}

/* Toca do quadro dado, em velocidade normal, na tela do video. */
static void assistir(Player *p, int quadro, double agora)
{
    p->pausado = false;
    p->sentido = 1;
    p->velocidade = VELOCIDADE_NORMAL;
    ir_para(p, quadro);
    interface_ir(&p->ui, TELA_VIDEO);
    interface_mostrar(&p->ui, agora);
}

static void ir_capitulo(Player *p, int capitulo, double agora)
{
    ir_para(p, interface_inicio_capitulo(capitulo, p->total));
    avisar(p, agora, "CAPITULO %d", capitulo + 1);
}

static void aplicar(Player *p, Acao a, double agora)
{
    int capitulo = interface_capitulo(atual(p), p->total);

    switch (a.tipo) {
    case ACAO_NENHUMA:
        break;
    case ACAO_CONTINUAR:
        assistir(p, p->retomar, agora);
        break;
    case ACAO_REPRODUZIR:
        assistir(p, 0, agora);
        break;
    case ACAO_CAPITULO:
        assistir(p, 0, agora);
        ir_capitulo(p, a.valor, agora);
        break;
    case ACAO_PLAY_PAUSA:
        /* Como no DVD: o play tambem desfaz o avanco e o retrocesso. */
        if (normal(p)) {
            pausar(p, true);
        } else {
            p->velocidade = VELOCIDADE_NORMAL;
            pausar(p, false);
            mudar_sentido(p, 1);
        }
        break;
    case ACAO_PARAR:
        /* O video continua ao fundo do menu, como num DVD. */
        p->retomar = atual(p);
        interface_ir(&p->ui, TELA_MENU);
        p->velocidade = VELOCIDADE_NORMAL;
        pausar(p, false);
        mudar_sentido(p, 1);
        break;
    case ACAO_RETROCEDER:
    case ACAO_AVANCAR:
        p->velocidade = N_VELOCIDADES - 1;
        pausar(p, false);
        mudar_sentido(p, a.tipo == ACAO_AVANCAR ? 1 : -1);
        break;
    case ACAO_CAP_ANTERIOR:
        if (atual(p) - interface_inicio_capitulo(capitulo, p->total)
            <= SEGUNDOS_CAPITULO * VIDEO_FPS)
            capitulo = SDL_max(capitulo - 1, 0);
        ir_capitulo(p, capitulo, agora);
        break;
    case ACAO_CAP_SEGUINTE:
        if (capitulo + 1 < INTERFACE_CAPITULOS)
            ir_capitulo(p, capitulo + 1, agora);
        break;
    case ACAO_IR:
        ir_para(p, a.valor);
        break;
    case ACAO_MODO:
        p->modo = p->modo == LEITURA_BUSCA ? LEITURA_FAIXA : LEITURA_BUSCA;
        cache_modo(p->cache, p->modo);
        interface_avisar(&p->ui, p->modo == LEITURA_FAIXA ? "LEITURA: FAIXA"
                                                          : "LEITURA: BUSCA",
                         agora);
        break;
    case ACAO_CINZA:
        p->filtros.cinza = !p->filtros.cinza;
        p->refazer = true;
        break;
    case ACAO_NEGATIVO:
        p->filtros.negativo = !p->filtros.negativo;
        p->refazer = true;
        break;
    case ACAO_BRILHO:
        p->filtros.brilho = SDL_clamp(p->filtros.brilho
                                          + a.valor * PASSO_BRILHO,
                                      -255, 255);
        p->refazer = true;
        if (p->ui.tela == TELA_VIDEO)
            avisar(p, agora, "BRILHO %+d", p->filtros.brilho);
        break;
    case ACAO_SAIR:
        p->rodando = false;
        break;
    }
}

static void tela_cheia(Player *p)
{
    bool cheia = SDL_GetWindowFlags(p->janela) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(p->janela, cheia ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

/* Teclas da tela do video; as dos menus ficam com a interface. */
static void tecla(Player *p, SDL_Keycode t, double agora)
{
    switch (t) {
    case SDLK_ESCAPE:
    case SDLK_q:
        aplicar(p, (Acao){ACAO_SAIR, 0}, agora);
        break;
    case SDLK_m:
        aplicar(p, (Acao){ACAO_PARAR, 0}, agora);
        break;
    case SDLK_SPACE:
        pausar(p, !p->pausado);
        break;
    case SDLK_r:
        mudar_sentido(p, -p->sentido);
        break;
    case SDLK_LEFT:
        ir_para(p, p->alvo - PULO);
        break;
    case SDLK_RIGHT:
        ir_para(p, p->alvo + PULO);
        break;
    case SDLK_COMMA:
    case SDLK_PERIOD:
        pausar(p, true);
        ir_para(p, p->alvo + (t == SDLK_PERIOD ? 1 : -1));
        break;
    case SDLK_HOME:
        ir_para(p, 0);
        break;
    case SDLK_UP:
        if (p->velocidade < N_VELOCIDADES - 1)
            p->velocidade++;
        break;
    case SDLK_DOWN:
        if (p->velocidade > 0)
            p->velocidade--;
        break;
    case SDLK_c:
        aplicar(p, (Acao){ACAO_CINZA, 0}, agora);
        break;
    case SDLK_n:
        aplicar(p, (Acao){ACAO_NEGATIVO, 0}, agora);
        break;
    case SDLK_PLUS:
    case SDLK_EQUALS:
    case SDLK_KP_PLUS:
        aplicar(p, (Acao){ACAO_BRILHO, 1}, agora);
        break;
    case SDLK_MINUS:
    case SDLK_KP_MINUS:
        aplicar(p, (Acao){ACAO_BRILHO, -1}, agora);
        break;
    case SDLK_0:
    case SDLK_KP_0:
        p->filtros = (Filtros){0};
        p->refazer = true;
        break;
    case SDLK_b:
        aplicar(p, (Acao){ACAO_MODO, 0}, agora);
        break;
    default:
        return;
    }
    interface_mostrar(&p->ui, agora);
}

static void tratar_eventos(Player *p, double agora)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        Estado e_atual = estado(p);
        if (e.type == SDL_QUIT) {
            p->rodando = false;
        } else if (e.type == SDL_KEYDOWN) {
            SDL_Keycode t = e.key.keysym.sym;
            p->redesenhar = true;
            if (t == SDLK_f)
                tela_cheia(p);
            else if (p->ui.tela == TELA_VIDEO)
                tecla(p, t, agora);
            else
                aplicar(p, interface_tecla(&p->ui, t, &e_atual), agora);
        } else if (e.type == SDL_MOUSEMOTION
                   || e.type == SDL_MOUSEBUTTONDOWN) {
            p->redesenhar = true;
            aplicar(p, interface_mouse(&p->ui, &e, &e_atual, agora), agora);
        }
    }
}

/* Envia o quadro para a textura; false se ele ainda nao foi lido. */
static bool mostrar(Player *p, int quadro)
{
    const uint8_t *pixels = cache_obter(p->cache, quadro);
    if (!pixels)
        return false;

    const uint8_t *y = pixels;
    if (filtros_ativos(&p->filtros)) {
        filtros_aplicar(&p->filtros, pixels, p->filtrado);
        y = p->filtrado;
    }
    if (SDL_UpdateYUVTexture(p->textura, NULL,
                             y, VIDEO_LARGURA,
                             y + VIDEO_BYTES_Y, VIDEO_LARGURA / 2,
                             y + VIDEO_BYTES_Y + VIDEO_BYTES_UV,
                             VIDEO_LARGURA / 2) != 0) {
        fprintf(stderr, "SDL_UpdateYUVTexture: %s\n", SDL_GetError());
        p->rodando = false;
    }
    cache_soltar(p->cache, quadro);
    p->exibido = quadro;
    p->refazer = false;
    return true;
}

static void desenhar(Player *p, double agora)
{
    Estado e = estado(p);

    SDL_SetRenderDrawColor(p->renderer, 0, 0, 0, 255);
    SDL_RenderClear(p->renderer);
    if (p->exibido >= 0)
        SDL_RenderCopy(p->renderer, p->textura, NULL, NULL);
    interface_desenhar(&p->ui, p->renderer, &e, agora);
    SDL_RenderPresent(p->renderer);
    p->redesenhar = false;
}

static void atualizar_titulo(Player *p, double fps)
{
    char titulo[256];
    snprintf(titulo, sizeof titulo,
             "B+ | quadro %d/%d | %.1f fps | %s%.2fx%s | leitura: %s | "
             "cache: %d%s%s",
             p->exibido + 1, p->total, fps, p->sentido < 0 ? "-" : "",
             VELOCIDADES[p->velocidade], p->pausado ? " pausado" : "",
             p->modo == LEITURA_FAIXA ? "faixa" : "bmais_buscar",
             cache_prontos(p->cache), p->filtros.cinza ? " | cinza" : "",
             p->filtros.negativo ? " | negativo" : "");
    SDL_SetWindowTitle(p->janela, titulo);
}

static double agora(void)
{
    return (double)SDL_GetPerformanceCounter()
         / (double)SDL_GetPerformanceFrequency();
}

static void executar(Player *p)
{
    double prazo = agora(); /* instante do proximo quadro */
    double inicio_medida = prazo;
    double ultimo_desenho = 0;
    int medidos = 0;

    while (p->rodando) {
        tratar_eventos(p, agora());
        if (cache_erro(p->cache))
            break;
        cache_posicionar(p->cache, p->alvo, p->sentido);

        double t = agora();
        bool mudou = false;
        if (p->pausado) {
            if (p->exibido != p->alvo || p->refazer)
                mudou = mostrar(p, p->alvo);
            prazo = t;
        } else if (t >= prazo) {
            mudou = mostrar(p, p->alvo);
            if (mudou) {
                double intervalo =
                    1.0 / (VIDEO_FPS * VELOCIDADES[p->velocidade]);
                ir_para(p, p->alvo + p->sentido);
                medidos++;
                /* Se atrasou mais de um quadro, nao tenta compensar. */
                prazo += intervalo;
                if (prazo < t)
                    prazo = t + intervalo;
            }
        }

        if (t - inicio_medida >= 0.5) {
            atualizar_titulo(p, medidos / (t - inicio_medida));
            inicio_medida = t;
            medidos = 0;
        }
        /* Redesenha tambem sem quadro novo, por causa de redimensionamentos. */
        if (mudou || p->redesenhar || t - ultimo_desenho > 0.1) {
            desenhar(p, t);
            ultimo_desenho = t;
        }
        SDL_Delay(1);
    }
}

static bool iniciar_sdl(Player *p)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        return false;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    p->janela = SDL_CreateWindow("B+", SDL_WINDOWPOS_CENTERED,
                                 SDL_WINDOWPOS_CENTERED, 1280, 720,
                                 SDL_WINDOW_RESIZABLE);
    if (!p->janela)
        return false;
    p->renderer = SDL_CreateRenderer(p->janela, -1, SDL_RENDERER_ACCELERATED);
    if (!p->renderer)
        return false;
    SDL_SetRenderDrawBlendMode(p->renderer, SDL_BLENDMODE_BLEND);
    /* Mantem a proporcao do video em qualquer tamanho de janela. */
    SDL_RenderSetLogicalSize(p->renderer, VIDEO_LARGURA, VIDEO_ALTURA);
    p->textura = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_IYUV,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   VIDEO_LARGURA, VIDEO_ALTURA);
    return p->textura != NULL;
}

static void encerrar_sdl(Player *p)
{
    if (p->textura)
        SDL_DestroyTexture(p->textura);
    if (p->renderer)
        SDL_DestroyRenderer(p->renderer);
    if (p->janela)
        SDL_DestroyWindow(p->janela);
    SDL_Quit();
}

static int ler_cache(const char *texto)
{
    char *fim;
    long valor = strtol(texto, &fim, 10);
    return *texto && !*fim && valor >= 2 && valor <= 10000 ? (int)valor : 0;
}

int main(int argc, char **argv)
{
    int capacidade = CACHE_PADRAO;
    const char *arquivos[2];
    int n = 0;
    bool valido = true;
    Player p = {.exibido = -1, .sentido = 1, .velocidade = VELOCIDADE_NORMAL,
                .rodando = true, .modo = LEITURA_BUSCA, .retomar = -1};

    for (int i = 1; i < argc && valido; i++) {
        if (strcmp(argv[i], "--faixa") == 0)
            p.modo = LEITURA_FAIXA;
        else if (strcmp(argv[i], "--cache") == 0 && i + 1 < argc)
            valido = (capacidade = ler_cache(argv[++i])) != 0;
        else if (argv[i][0] != '-' && n < 2)
            arquivos[n++] = argv[i];
        else
            valido = false;
    }
    ajuda(argv[0]);
    if (!valido || n != 2)
        return EXIT_FAILURE;

    BMais arvore;
    if (!video_abrir(&arvore, arquivos[0], arquivos[1]))
        return EXIT_FAILURE;
    interface_iniciar(&p.ui);
    p.total = video_contar_quadros(&arvore);
    bmais_fechar(&arvore);
    if (p.total == 0) {
        fprintf(stderr, "Nenhum quadro completo na arvore\n");
        return EXIT_FAILURE;
    }

    int status = EXIT_FAILURE;
    p.filtrado = malloc(VIDEO_BYTES_QUADRO);
    if (!p.filtrado) {
        fprintf(stderr, "Memoria insuficiente\n");
    } else if (!iniciar_sdl(&p)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
    } else {
        p.cache = cache_criar(arquivos[0], arquivos[1], p.total, capacidade,
                              THREADS, p.modo);
        if (!p.cache) {
            fprintf(stderr, "Erro ao criar o cache\n");
        } else {
            executar(&p);
            status = cache_erro(p.cache) ? EXIT_FAILURE : EXIT_SUCCESS;
            cache_destruir(p.cache);
        }
    }
    encerrar_sdl(&p);
    free(p.filtrado);
    return status;
}
