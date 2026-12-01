#ifndef INTERFACE_H
#define INTERFACE_H

#include "filtros.h"
#include "video.h"

#include <SDL2/SDL.h>

/*
 * Interface no estilo de um DVD: menu inicial, selecao de capitulos, ajustes
 * e barra de controles sobre o video. Tudo e desenhado em pixels do video
 * (o renderer usa o tamanho logico do video) e nao altera o player: cada
 * entrada vira uma Acao, que o player aplica.
 */
#define INTERFACE_CAPITULOS 8

typedef enum { TELA_MENU, TELA_CAPITULOS, TELA_AJUSTES, TELA_VIDEO } Tela;

typedef enum {
    ACAO_NENHUMA,
    ACAO_CONTINUAR,  /* volta ao ponto em que o video parou */
    ACAO_REPRODUZIR, /* do inicio */
    ACAO_CAPITULO,   /* valor: capitulo, a partir de 0 */
    ACAO_PLAY_PAUSA,
    ACAO_PARAR,      /* guarda o ponto e volta ao menu */
    ACAO_RETROCEDER,
    ACAO_AVANCAR,
    ACAO_CAP_ANTERIOR,
    ACAO_CAP_SEGUINTE,
    ACAO_IR,         /* valor: quadro */
    ACAO_MODO,
    ACAO_CINZA,
    ACAO_NEGATIVO,
    ACAO_BRILHO,     /* valor: +1 ou -1 */
    ACAO_SAIR
} TipoAcao;

typedef struct {
    TipoAcao tipo;
    int valor;
} Acao;

/* O que a interface precisa saber do player para se desenhar. */
typedef struct {
    int quadro; /* quadro exibido */
    int total;
    bool pausado;
    int sentido;
    double velocidade;
    ModoLeitura modo;
    Filtros filtros;
    bool pode_continuar;
} Estado;

typedef struct {
    Tela tela;
    int foco;           /* item escolhido no menu atual */
    int sob_mouse;      /* botao da barra sob o mouse, ou -1 */
    double barra_ate;   /* a barra de controles fica visivel ate aqui */
    double aviso_ate;
    char aviso[48];
} Interface;

void interface_iniciar(Interface *ui);
void interface_ir(Interface *ui, Tela tela);

/* Mostra a barra de controles por alguns segundos. */
void interface_mostrar(Interface *ui, double agora);
/* Mensagem curta no canto superior direito. */
void interface_avisar(Interface *ui, const char *texto, double agora);

int interface_capitulo(int quadro, int total);
int interface_inicio_capitulo(int capitulo, int total);

/* Teclas das telas de menu. Na tela do video, o player trata as teclas. */
Acao interface_tecla(Interface *ui, SDL_Keycode tecla, const Estado *e);
/* Movimento e clique do mouse, em pixels do video. */
Acao interface_mouse(Interface *ui, const SDL_Event *evento, const Estado *e,
                     double agora);

void interface_desenhar(Interface *ui, SDL_Renderer *renderer,
                        const Estado *e, double agora);

#endif
