/*
 * Player que exibe, com SDL, o video yuv420p armazenado na arvore B+.
 * Baseado em yuv420p_player_sdl.c, fornecido com o trabalho.
 */
#include "cache.h"
#include "filtros.h"
#include "video.h"

#include <SDL2/SDL.h>

#include <stdlib.h>
#include <string.h>

#define CACHE_PADRAO 64
#define THREADS 6
#define PULO (2 * VIDEO_FPS)
#define PASSO_BRILHO 16
#define ALTURA_BARRA 24 /* em pixels do video */

static const double VELOCIDADES[] = {0.25, 0.5, 1.0, 2.0};
#define N_VELOCIDADES ((int)(sizeof VELOCIDADES / sizeof *VELOCIDADES))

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
    Filtros filtros;
    ModoLeitura modo;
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
           "Q / Esc       sai              Mouse      barra de progresso\n",
           programa, CACHE_PADRAO);
}

static void ir_para(Player *p, int quadro)
{
    p->alvo = ((quadro % p->total) + p->total) % p->total;
}

static void tecla(Player *p, SDL_Keycode t)
{
    switch (t) {
    case SDLK_ESCAPE:
    case SDLK_q:
        p->rodando = false;
        break;
    case SDLK_SPACE:
        p->pausado = !p->pausado;
        /* Ao pausar, o proximo quadro ainda nao exibido nao deve aparecer. */
        if (p->pausado && p->exibido >= 0)
            p->alvo = p->exibido;
        break;
    case SDLK_r:
        p->sentido = -p->sentido;
        if (!p->pausado && p->exibido >= 0)
            ir_para(p, p->exibido + p->sentido);
        break;
    case SDLK_LEFT:
        ir_para(p, p->alvo - PULO);
        break;
    case SDLK_RIGHT:
        ir_para(p, p->alvo + PULO);
        break;
    case SDLK_COMMA:
    case SDLK_PERIOD:
        if (!p->pausado && p->exibido >= 0)
            p->alvo = p->exibido;
        p->pausado = true;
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
        p->filtros.cinza = !p->filtros.cinza;
        p->refazer = true;
        break;
    case SDLK_n:
        p->filtros.negativo = !p->filtros.negativo;
        p->refazer = true;
        break;
    case SDLK_PLUS:
    case SDLK_EQUALS:
    case SDLK_KP_PLUS:
        p->filtros.brilho = SDL_min(p->filtros.brilho + PASSO_BRILHO, 255);
        p->refazer = true;
        break;
    case SDLK_MINUS:
    case SDLK_KP_MINUS:
        p->filtros.brilho = SDL_max(p->filtros.brilho - PASSO_BRILHO, -255);
        p->refazer = true;
        break;
    case SDLK_0:
    case SDLK_KP_0:
        p->filtros = (Filtros){0};
        p->refazer = true;
        break;
    case SDLK_b:
        p->modo = p->modo == LEITURA_BUSCA ? LEITURA_FAIXA : LEITURA_BUSCA;
        cache_modo(p->cache, p->modo);
        break;
    case SDLK_f: {
        bool cheia = SDL_GetWindowFlags(p->janela)
                   & SDL_WINDOW_FULLSCREEN_DESKTOP;
        SDL_SetWindowFullscreen(p->janela,
                                cheia ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        break;
    }
    default:
        break;
    }
}

/* O clique vem em coordenadas do video por causa do tamanho logico. */
static void clique(Player *p, int x, int y)
{
    /* Area clicavel mais alta que a barra, para facilitar o clique. */
    if (y >= VIDEO_ALTURA - 3 * ALTURA_BARRA && x >= 0 && x < VIDEO_LARGURA)
        ir_para(p, (int)((long long)x * p->total / VIDEO_LARGURA));
}

static void tratar_eventos(Player *p)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT)
            p->rodando = false;
        else if (e.type == SDL_KEYDOWN)
            tecla(p, e.key.keysym.sym);
        else if (e.type == SDL_MOUSEBUTTONDOWN
                 && e.button.button == SDL_BUTTON_LEFT)
            clique(p, e.button.x, e.button.y);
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

static void desenhar(Player *p)
{
    SDL_Rect barra = {0, VIDEO_ALTURA - ALTURA_BARRA,
                      VIDEO_LARGURA, ALTURA_BARRA};

    SDL_SetRenderDrawColor(p->renderer, 0, 0, 0, 255);
    SDL_RenderClear(p->renderer);
    if (p->exibido >= 0)
        SDL_RenderCopy(p->renderer, p->textura, NULL, NULL);

    SDL_SetRenderDrawColor(p->renderer, 0, 0, 0, 160);
    SDL_RenderFillRect(p->renderer, &barra);
    barra.w = (int)((long long)VIDEO_LARGURA * (p->exibido + 1) / p->total);
    SDL_SetRenderDrawColor(p->renderer, 116, 183, 231, 255);
    SDL_RenderFillRect(p->renderer, &barra);
    SDL_RenderPresent(p->renderer);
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
        tratar_eventos(p);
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
        if (mudou || t - ultimo_desenho > 0.1) {
            desenhar(p);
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
    Player p = {.exibido = -1, .sentido = 1, .velocidade = 2, .rodando = true,
                .modo = LEITURA_BUSCA};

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
