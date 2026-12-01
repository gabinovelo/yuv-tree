CC     ?= gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
CPPFLAGS += -Ilib -MMD -MP -D_POSIX_C_SOURCE=200809L
CFLAGS   += -pthread $(shell pkg-config --cflags sdl2)
LDLIBS   += -pthread $(shell pkg-config --libs sdl2)

BUILD  := build
ARVORE := data/arquivo.dat
RAIZ   := data/raizABM.dat
FONTES := src/player.c src/video.c src/cache.c src/filtros.c \
          src/interface.c src/fonte.c \
          lib/bmais.c lib/pilha.c
OBJ    := $(FONTES:%.c=$(BUILD)/%.o)

.PHONY: all run run-faixa clean

all: $(BUILD)/player

$(BUILD)/player: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

run: all
	./$(BUILD)/player $(ARVORE) $(RAIZ)

run-faixa: all
	./$(BUILD)/player --faixa $(ARVORE) $(RAIZ)

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)
