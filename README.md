# PHABS

Controle de uma lâmpada (ou outro aparelho ligado a um relé) pelo celular, usando Bluetooth e um Arduino.

O projeto tem duas partes:

- **Site (`index.html`)**: página simples com botões de **Ligar** e **Desligar**, que se conecta ao módulo Bluetooth direto pelo navegador.
- **Firmware (`relogio_phabs.ino`)**: código do Arduino que recebe os comandos, aciona o relé, mostra data e hora no display e executa a programação diária.

## Funcionalidades

- Ligar e desligar o relé pelo celular via Bluetooth (BLE)
- Ícone que muda conforme o aparelho: lâmpada, tomada ou ventilador
- Estado do aparelho sincronizado com o Arduino
- Programação diária de horário (ex.: liga às 18:00 e desliga às 20:00), salva na memória do Arduino e mantida mesmo sem energia
- Relógio com data e hora no display LCD
- Temporizador regressivo com alarme sonoro

## Hardware

| Componente                   | Função                                   |
| ---------------------------- | ---------------------------------------- |
| Arduino UNO                  | Controlador principal                    |
| Módulo Bluetooth HC-08 (BLE) | Comunicação com o celular                |
| Módulo relé de nível baixo   | Liga e desliga o aparelho                |
| RTC DS3231                   | Relógio de tempo real                    |
| Display LCD 16x2 com I2C     | Mostra data, hora, estado e temporizador |
| Buzzer (opcional)            | Alarme do temporizador                   |

As ligações estão descritas no cabeçalho do arquivo `relogio_phabs.ino`.

> **Atenção:** o pino RXD do HC-08 trabalha com 3,3 V. Use um divisor de tensão entre o Arduino e o módulo.

## Como usar

### 1. Arduino

1. Instale as bibliotecas **LiquidCrystal I2C** (Frank de Brabander) e **RTClib** (Adafruit) na Arduino IDE.
2. Abra o arquivo `relogio_phabs.ino`, grave no Arduino UNO e faça as ligações.
3. Acerte a hora do relógio pelo Monitor Serial (9600, "Nova linha"):

   ```
   H 03/12/2026 17:45:00
   ```

### 2. Site

1. Abra o site no **Chrome do Android** (ou Chrome/Edge no computador).
2. Ative o Bluetooth e a localização do celular.
3. Toque em **Conectar ao HC-08** e escolha o módulo na lista.
4. Use **Ligar** e **Desligar**, ou defina a programação diária no cartão correspondente.

## Comandos do Arduino

Valem no Monitor Serial e pelo Bluetooth:

| Comando                 | Ação                                  |
| ----------------------- | ------------------------------------- |
| `1`                     | Liga o relé                           |
| `0`                     | Desliga o relé                        |
| `A 18:00 20:00`         | Programa liga/desliga diário          |
| `A 0`                   | Desativa a programação                |
| `A`                     | Mostra a programação atual            |
| `H 26/10/2026 14:30:00` | Acerta data e hora                    |
| `T 5:00`                | Define o temporizador (min:seg)       |
| `S` / `P` / `R`         | Inicia, pausa e reseta o temporizador |
| `D`                     | Mostra o status completo              |
| `?`                     | Mostra a ajuda                        |

## Limitações

- O **Web Bluetooth não funciona no iPhone** (Safari e Chrome do iOS). No iPhone é preciso um navegador com suporte, como o Bluefy, ou um app nativo.
- O site precisa ser aberto em **HTTPS** (a Vercel já fornece) e fora de janelas incorporadas.
- O HC-08 aceita **uma conexão por vez**: desconecte de outros aplicativos antes.
- O Arduino não consegue identificar o que está ligado ao relé. O tipo de aparelho (lâmpada, tomada, ventilador) é escolhido manualmente no site.
- Use sempre o relé com cuidado: ele comanda tensão da rede elétrica. Se não tiver experiência, peça ajuda a quem tenha.

## Publicação

O site é um único arquivo estático. Para publicar na Vercel ou no GitHub Pages, basta manter o `index.html` na raiz do repositório.

## Estrutura

```
.
├── index.html           # Site (interface + Web Bluetooth)
├── relogio_phabs.ino    # Firmware do Arduino
└── README.md
```
