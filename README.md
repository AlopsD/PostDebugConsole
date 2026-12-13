# PostDebugConsole

Leitor de códigos de debug / POST para **Raspberry Pi Pico (RP2040)** com **LCD 20x4** e **3 botões**. Mostra o código recebido, o tipo, o nome e uma descrição detalhada com rolagem, sem precisar de um PC.

Hoje a captura funciona para **Xbox One / Series** (POST bus I2C). A ideia é expandir para outros aparelhos que tenham uma saída de debug (veja o [Roadmap](#roadmap)).

> [!WARNING]
> **Projeto em desenvolvimento.** A UI e o driver do LCD ainda **não foram testados em hardware real**. Pode ter bugs. Issues e relatos de teste são bem-vindos.

> [!NOTE]
> Este projeto é um fork de [xboxoneresearch/PicoDurangoPOST](https://github.com/xboxoneresearch/PicoDurangoPOST), que fez o trabalho de descobrir e implementar a captura do POST bus do Xbox (emulação do MAX6958 por I2C slave). Sem esse trabalho, este projeto não existiria.

- [Consoles suportados](#consoles-suportados)
- [Como funciona](#como-funciona)
- [Ligações (hardware)](#ligações-hardware)
- [Base de erros (CSV)](#base-de-erros-csv)
- [Compilar e gravar](#compilar-e-gravar)
- [Terminal serial](#terminal-serial)
- [Desenvolvimento](#desenvolvimento)
- [Roadmap](#roadmap)
- [Créditos e licença](#créditos-e-licença)

## Consoles suportados

A captura vem do projeto original. Ainda **não foi validada neste fork**, por falta de hardware.

Via conector **FACET**:

- Xbox One FAT
- Xbox One S
- Xbox One X

Via conector **AARDVARK**:

- Xbox Series S
- Xbox Series X

## Como funciona

O Pico se passa por um chip **MAX6958** (driver de display de 7 segmentos, endereço I2C `0x38`) na placa do console. O console escreve os códigos POST nesse "display", o Pico monta o código e mostra no LCD e pela serial USB.

Referências técnicas:

- [POST bus no Xbox One (wiki)](https://xboxoneresearch.github.io/wiki/hardware/post/)
- [Lista de códigos de erro](https://errors.xboxresearch.com)

### Telas do LCD

Os 3 botões mudam de função conforme a tela:

| Botão | Boot | Monitor | Descrição |
|---|---|---|---|
| **T1** | Iniciar monitor | Ver descrição | Voltar |
| **T2** | Modelo anterior | Código anterior | Subir texto |
| **T3** | Próximo modelo | Código posterior | Descer texto |

**Boot** (escolha do modelo da placa; o monitor também inicia sozinho quando chega o primeiro código):

```
DurangoPOST     v1.0
Base: 1234 codigos
< Xbox One S       >
[T1] Iniciar Monitor
```

**Monitor** (código recebido; `[03/12]` é a posição no histórico de 32 códigos):

```
CPU 0000AB12 [03/12]
TIPO: ERRO       FAT
NOME: MEMORIA RAM
[T1] Ver Descricao
```

**Descrição** (texto com rolagem; `^` e `v` na última coluna indicam mais texto acima/abaixo):

```
CPU 0000AB12 [T1]<-
Falha de memoria   ^
RAM. Verificar
chips U7 e U8      v
```

O código recebido vem com um tipo de origem (*flavor*): **CPU**, **SP**, **SMC** ou **OS**. A busca na base usa o par (flavor, código).

> O texto acima é só para ilustrar o layout (os nomes e valores variam com a base e o `APP_NAME` da compilação). O LCD só mostra **ASCII**, sem acentos.

## Ligações (hardware)

> [!CAUTION]
> **Olhe a marcação dos pinos do conector FACET antes de soldar.**
> O pino 1 é marcado com um ponto branco, e os pinos 2, 25 e 26 por números.
> **A orientação do FACET muda entre revisões do console.**

> [!IMPORTANT]
> No **Xbox Series S/X**, use a porta **AARDVARK**. O FACET dessas consoles precisa de componentes adicionais para funcionar.

> [!IMPORTANT]
> O console precisa estar recebendo pelo menos a alimentação de standby para o Southbridge iniciar. Se uma falha de hardware impede isso, resolva-a primeiro.

### Pico → console

| Sinal | Pico | FACET | AARDVARK (Series S/X) |
|---|---|---|---|
| SDA | **GP0** (pino 1) | pino **26** | pino **3** |
| SCL | **GP1** (pino 2) | pino **25** | pino **1** |
| GND | GND | GND | GND |

O diagrama de ligação com as fotos do conector está no [README do projeto original](https://github.com/xboxoneresearch/PicoDurangoPOST#connection-diagram) (crédito do diagrama: @ACE-AU).

### Pico → LCD 20x4 (backpack I2C PCF8574)

| Sinal | Pico | Observação |
|---|---|---|
| SDA | **GP6** (pino 9) | `Wire1` (I2C1) |
| SCL | **GP7** (pino 10) | `Wire1` (I2C1) |
| VCC | **VBUS** (pino 40) | 5 V da USB |
| GND | GND | |

> [!CAUTION]
> **Cuidado com 5 V nas linhas I2C.** A maioria dos backpacks tem pull-ups de SDA/SCL ligados ao VCC. Alimentando em 5 V, esses 5 V chegam a GP6/GP7, que **não toleram 5 V**.
> Remova os resistores de pull-up da placa do backpack (ou use um level shifter I2C) e ponha pull-ups de **4,7 kΩ** em **3V3 OUT** (pino 36). Confira com um multímetro antes de ligar.

O endereço do backpack é procurado automaticamente (`0x20`–`0x27` e `0x38`–`0x3F`). Se nenhum responder, o firmware segue funcionando só pela serial.

O driver assume o mapeamento mais comum do PCF8574: `RS=P0, RW=P1, EN=P2, BL=P3, D4..D7=P4..P7`. Se a sua placa for diferente, ajuste os `#define` no topo de `src/lcd_ui.cpp`.

### Botões

Cada botão liga o GPIO ao **GND** (pull-up interno, sem resistor externo).

| Botão | GPIO | Pino físico |
|---|---|---|
| T1 | GP14 | 19 |
| T2 | GP15 | 20 |
| T3 | GP18 | 24 |
| T4 (reservado, sem função ainda) | GP19 | 25 |

## Base de erros (CSV)

A base fica em `data/errors.csv`, gravada no sistema de arquivos (LittleFS) do Pico. O arquivo incluído é só um **exemplo com códigos fictícios**. Substitua pela base real.

Formato (ASCII, delimitador `;`, campos com `;` entre aspas duplas):

```
FLAVOR;CODIGO;TIPO;NOME;DESC_FAT;DESC_ONS;DESC_ONX;DESC_SER
```

| Coluna | Descrição |
|---|---|
| `FLAVOR` | `CPU`, `SP`, `SMC` ou `OS` |
| `CODIGO` | Código em hexadecimal (até 64 bits) |
| `TIPO` | Ex.: `ERRO`, `BOOT`, `INFO`. Aparecem **10 caracteres** no LCD |
| `NOME` | Aparecem **14 caracteres** no LCD |
| `DESC_*` | Descrição por modelo (FAT, S, X, Series). Se vazia, usa a de FAT |

Regras:

- Só **ASCII**. Caracteres acima de 0x7F viram `?` no LCD.
- Linhas começando com `#` e o cabeçalho são ignorados.
- Uma linha inteira (com as 4 descrições) deve ter menos de ~2000 bytes.
- A busca é feita lendo o arquivo linha a linha, sem carregar tudo na RAM.

## Compilar e gravar

Requisitos: [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) (ou a extensão do VS Code).

```bash
pio run -e pico            # Raspberry Pi Pico (RP2040)
pio run -e pico2           # Raspberry Pi Pico 2 (RP2350)
```

### Gravar o firmware

1. Segure **BOOTSEL**, conecte a USB e solte. Aparece um drive `RPI-RP2` (Pico 2: `RP2350`).
2. Grave:

```bash
pio run -e pico -t upload
```

(ou arraste `.pio/build/pico/firmware.uf2` para o drive.)

### Gravar a base de erros

O CSV fica em um sistema de arquivos separado, que o UF2 do firmware **não** inclui. Na primeira vez (e sempre que mudar o `data/errors.csv`):

```bash
pio run -e pico -t uploadfs
```

Sem isso, a tela de boot mostra `Base: ERRO CSV`.

<!-- TODO: releases prontas com UF2 e instruções de gravação -->

## Terminal serial

O Pico expõe um terminal pela USB (115200 baud; na USB do Pico o valor é ignorado).

```bash
pio device monitor -b 115200
# ou: picocom -b 115200 /dev/ttyACM0
```

Na inicialização ele entra direto no modo de monitoramento. **CTRL+C** abre o menu (REPL); `post` volta ao monitoramento.

| Comando | Função |
|---|---|
| `post` | Iniciar o monitoramento de códigos |
| `ts` | Ligar/desligar timestamps |
| `colors` | Ligar/desligar cores (ANSI) na saída serial |
| `config` | Mostrar a configuração |
| `save` | Salvar a configuração |
| `i2c0 <sda> <scl>` | Trocar os pinos I2C0 (barramento do console) |
| `version` | Versão do firmware |
| `bootsel` | Reiniciar no modo de gravação (UF2) |
| `help` | Lista de comandos |

Dentro do monitoramento: `r` zera o timestamp e `l` mostra o último código de cada tipo (CPU/SP/SMC/OS).

Se não houver console conectado, ou a ligação estiver errada, o terminal não mostra nada. Para verificar que o Pico está vivo, use **CTRL+C**, depois `help`.

O monitor serial [XboxPostcodeMonitor](https://github.com/xboxoneresearch/XboxPostcodeMonitor) (do projeto original) atualiza a base de erros a partir de [errors.xboxresearch.com](https://errors.xboxresearch.com). Não foi testado com este fork.

## Desenvolvimento

- Use o **VS Code** com a extensão **PlatformIO**, ou o PlatformIO Core pela linha de comando.
- Alvos: **somente RP2040/RP2350** (`pico` e `pico2`). Os alvos ESP32 e Teensy do projeto original foram removidos.
- A versão do firmware vem de `git describe --tags --always --dirty` (hook `hooks/auto_firmware_version.py`). Sem tags, usa o hash do commit.
- As funções de tela (`src/lcd_screens.*`) não dependem do Arduino e podem ser testadas no PC:

```bash
g++ -std=c++11 -Wall -Wextra -I src tests/test_screens.cpp src/lcd_screens.cpp -o /tmp/test_screens
/tmp/test_screens
```

## Roadmap

Ideias, sem prazo:

- Perfis de aparelho em cartão microSD (`profile.ini` + `errors.csv` por aparelho), sem recompilar.
- Entrada de 3 fios (A / B / GND) servindo tanto I2C quanto **UART** (3,3 V) para outros aparelhos.
- Bateria recarregável pela USB, com indicador de carga no LCD.
- Leitor de **LPC** (porta 0x80 de placas-mãe de PC), em outra versão/projeto.
- Função para o botão T4.

## Créditos e licença

- Captura do POST bus do Xbox: [xboxoneresearch/PicoDurangoPOST](https://github.com/xboxoneresearch/PicoDurangoPOST). Wiki técnica e lista de erros: [xboxoneresearch.github.io](https://xboxoneresearch.github.io/wiki/hardware/post/) e [errors.xboxresearch.com](https://errors.xboxresearch.com).
- Diagrama de ligação do conector FACET/AARDVARK: @ACE-AU (no README do projeto original).
- "Xbox" é marca da Microsoft. Este projeto não é afiliado nem endossado por ela.


Veja o arquivo [`LICENSE`](./LICENSE).
