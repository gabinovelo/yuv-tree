# yuv-tree

Player de vídeo sem compressão que lê os quadros diretamente de uma árvore B+ em disco, sem gerar arquivos intermediários. Escrito em C11 com SDL2.

## Recursos

- Reprodução de vídeo yuv420p em 3840 × 2160 a partir da árvore B+
- Cache de quadros em tabela hash, com descarte LRU e pré-carga em threads
- Dois modos de leitura, alternáveis durante a reprodução
- Velocidade de 0,25x a 2x, reprodução inversa e avanço quadro a quadro
- Filtros de cinza, negativo e brilho
- Interface no estilo de um DVD: menu inicial, seleção de capítulos, ajustes e controles na tela
- Barra de progresso clicável, dividida em capítulos

## Requisitos

- Linux de 64 bits
- GCC (ou outro compilador C11) e Make
- SDL2 e pkg-config
- Cerca de 1 GB de memória livre na configuração padrão

No Debian e no Ubuntu:

```bash
sudo apt install build-essential libsdl2-dev pkg-config
```

## Instalação

```bash
git clone https://github.com/gabinovelo/yuv-tree.git
cd yuv-tree
make
```

O executável é gerado em `build/player`.

## Dados

O player usa dois arquivos:

| Arquivo | Conteúdo | No repositório |
|---|---|---|
| `data/arquivo.dat` | Nós da árvore B+ (7,6 GB) | Não |
| `data/raizABM.dat` | Número do nó raiz (4 bytes) | Sim |

O `arquivo.dat` não é versionado por causa do tamanho e deve ser colocado em `data/`.

## Uso

```bash
make run         # inicia com uma busca por chave
make run-faixa   # inicia com a leitura por faixa
```

Ou diretamente:

```bash
./build/player [--faixa] [--cache N] <arvore.dat> <raiz.dat>
```

| Opção | Descrição |
|---|---|
| `--faixa` | Inicia lendo pelas folhas encadeadas |
| `--cache N` | Máximo de quadros em memória, de 12 MB cada (padrão: 64; mínimo: 2) |

### Controles

| Tecla | Ação |
|---|---|
| `Espaço` | Pausa ou continua |
| `←` / `→` | Volta ou avança 2 s |
| `,` / `.` | Quadro anterior ou seguinte |
| `↑` / `↓` | Aumenta ou diminui a velocidade |
| `R` | Inverte o sentido da reprodução |
| `Home` | Vai para o início |
| `C` / `N` | Cinza / negativo |
| `+` / `-` | Aumenta ou diminui o brilho |
| `0` | Remove os filtros |
| `B` | Alterna o modo de leitura |
| `F` | Tela cheia |
| `M` | Para e volta ao menu |
| `Q` / `Esc` | Sai |

### Menu

O player abre no menu, com o vídeo rodando ao fundo:

- **Continuar**: volta ao ponto em que o vídeo parou (só aparece depois de parar)
- **Reproduzir**: começa do início
- **Capítulos**: o vídeo dividido em 8 partes iguais
- **Ajustes**: modo de leitura, cinza, negativo e brilho
- **Sair**

Nos menus, as setas navegam, `Enter` escolhe e `Esc` volta. O mouse também funciona.

### Controles na tela

Ao mexer o mouse ou apertar uma tecla durante o vídeo, aparece a barra de controles. Ela some depois de 3 s e fica visível com o vídeo pausado:

| Botão | Ação |
|---|---|
| ⏮ / ⏭ | Capítulo anterior ou seguinte |
| ⏪ / ⏩ | Retrocede ou avança em 2x |
| ▶ / ⏸ | Reproduz em 1x ou pausa |
| ⏹ | Para e volta ao menu |

Um clique no vídeo pausa ou continua.

O título da janela mostra o quadro atual, a taxa de quadros, o modo de leitura e a ocupação do cache.

## Como funciona

```
arquivo.dat ──> threads de pré-carga ──> tabela hash (LRU) ──> filtros ──> SDL2
```

O vídeo é dividido em blocos de 1024 bytes, com chaves sequenciais a partir de 0. Cada quadro ocupa 12.150 chaves: o quadro `q` começa na chave `q × 12150`. As threads leem os próximos quadros no sentido da reprodução e os guardam no cache.

### Modos de leitura

| Modo | Leitura de um quadro | Desempenho |
|---|---|---|
| Busca | Uma descida completa na árvore por chave | 14 a 18 fps |
| Faixa | Uma única descida, seguida das folhas encadeadas | 30 fps (60 em 2x) |

Medições em um Intel Core i5-1235U, com parte do arquivo já no cache do sistema.

## Estrutura do projeto

```
yuv-tree/
├── Makefile
├── data/                        # árvore e raiz
├── lib/
│   ├── bmais.c, bmais.h         # árvore B+ em disco
│   └── pilha.c, pilha.h         # pilha usada pela árvore
└── src/
    ├── player.c                 # janela, controles e reprodução
    ├── video.c, video.h         # leitura de quadros da árvore
    ├── cache.c, cache.h         # tabela hash, LRU e pré-carga
    ├── filtros.c, filtros.h     # filtros de imagem
    ├── interface.c, interface.h # menu, capítulos, ajustes e controles
    └── fonte.c, fonte.h         # fonte de mapa de bits para os textos
```

## Limitações

- Resolução, formato e taxa de quadros são fixos em tempo de compilação.
- Não há reprodução de áudio.
- O formato da árvore depende do layout das estruturas em memória.

## Licença

Distribuído sob a licença MIT. Consulte [LICENSE](LICENSE).
