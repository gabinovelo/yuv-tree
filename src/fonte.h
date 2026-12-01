#ifndef FONTE_H
#define FONTE_H

#include <SDL2/SDL.h>

/*
 * Fonte de mapa de bits 5 x 7, desenhada com retangulos na cor atual do
 * renderer. Cada ponto ocupa escala x escala pixels. Letras minusculas sao
 * desenhadas como maiusculas; caracteres sem desenho viram espaco.
 */
#define FONTE_LARGURA 5
#define FONTE_ALTURA 7
#define FONTE_AVANCO (FONTE_LARGURA + 1)

int fonte_largura(const char *texto, int escala);
void fonte_desenhar(SDL_Renderer *renderer, const char *texto, int x, int y,
                    int escala);

#endif
