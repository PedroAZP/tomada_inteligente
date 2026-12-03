/*
  RELÓGIO + TEMPORIZADOR + BLUETOOTH + PROGRAMAÇÃO DIÁRIA (PHABS)
  Arduino UNO + RTC DS3231 + LCD 16x2 I2C + módulo BLE HC-08
  Arduino IDE 2.3.8

  LIGAÇÕES
    LCD I2C  : GND -> GND | VCC -> 5V | SDA -> A4 | SCL -> A5
    DS3231   : GND -> GND | VCC -> 5V | SDA -> A4 | SCL -> A5
    Bluetooth: VCC -> 5V  | GND -> GND
               TXD do módulo -> pino 11 do UNO   (o UNO RECEBE por aqui)
               RXD do módulo -> pino 10 do UNO   (o UNO ENVIA por aqui)
               (confira com as constantes BT_RX e BT_TX mais abaixo)
               ATENÇÃO: o RXD do módulo trabalha com 3,3 V. Entre o pino de
               envio do UNO e o RXD use um divisor de tensão:
                  pino UNO --[1 kΩ]--+--> RXD do módulo
                                     |
                                   [2 kΩ]  (ou 2 resistores de 1 kΩ em série)
                                     |
                                    GND
    Buzzer   : D8 (positivo) e GND (negativo)  [opcional]
    Relé     : VCC -> 5V | GND -> GND | IN -> pino 7 do UNO
               Relé de NÍVEL BAIXO (invertido): ele ativa quando o pino IN
               recebe LOW (0 V, ou seja, "puxado" para o GND) e desativa
               quando recebe HIGH (5 V).

  BIBLIOTECAS (Ferramentas > Gerenciar Bibliotecas):
    - "LiquidCrystal I2C" (Frank de Brabander)
    - "RTClib" (Adafruit)
    - SoftwareSerial e EEPROM já vêm instaladas com o Arduino IDE

  COMANDOS (valem no Monitor Serial 9600 "Nova linha" E no Bluetooth):
    H 26/10/2026 14:30:00   -> acerta data e hora do RTC
    T 5:00                  -> define o temporizador (minutos:segundos)
    S                       -> inicia (ou continua se estiver pausado)
    P                       -> pausa
    R                       -> reseta / para o alarme
    1                       -> LIGA o relé (pino 7 em LOW; o LED "L" acende junto)
    0                       -> DESLIGA o relé (pino 7 em HIGH; o LED "L" apaga)
    A 18:00 20:00           -> programação diária: liga às 18:00, desliga às 20:00
    A 0                     -> desativa a programação
    A                       -> mostra a programação atual
    E                       -> responde PONG (teste de comunicação)
    E ola                   -> responde "ECO: ola" (teste de comunicação)
    D                       -> devolve data, hora, temporizador, lâmpada e programação
    I                       -> varre o barramento I2C (diagnóstico)
    ?                       -> mostra a ajuda

  Quem enviou o comando recebe a resposta (Serial responde no Serial,
  Bluetooth responde no Bluetooth).

  PROGRAMAÇÃO DIÁRIA:
    - Usa a hora do RTC DS3231 (acerte com o comando H).
    - Fica salva na EEPROM: continua valendo depois de faltar energia.
    - Só age quando a hora muda de "fora" para "dentro" do intervalo (e
      vice-versa). Os comandos 1 e 0 continuam funcionando e valem até a
      próxima mudança da programação.
    - Funciona também atravessando a meia-noite (ex.: A 22:00 06:00).

  DISPLAY 16x2:
    Linha 0:  02/12/26 Qua LIG    -> data, dia da semana e status da lâmpada
    Linha 1:  14:30:05  T04:59    -> hora e estado do temporizador
    Status da lâmpada: LIG = ligada (relé em LOW) | DES = desligada (relé em HIGH)

  DEPURAÇÃO DO BLUETOOTH (DEBUG_BT = true):
    Cada caractere que chegar pelo Bluetooth é mostrado no Monitor Serial
    com o seu código. Exemplo ao enviar o texto 1:   BT: '1' (49)
    - Se aparecer: a ligação e a velocidade estão corretas.
    - Se aparecer outro código (ex.: 1): o app enviou BYTES em vez de TEXTO.
      No nRF Connect escolha o formato Text/UTF-8 (ou envie 31 em hex).
    - Se nada aparecer: TXD/RXD trocados, velocidade (BT_BAUD) errada, ou
      escrita na característica errada.
    Para ver as RESPOSTAS no celular, ative Notify na característica do
    módulo (no HC-08 costuma ser a FFE1, dentro do serviço FFE0).
    Quando tudo estiver funcionando, mude DEBUG_BT para false.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <RTClib.h>
#include <SoftwareSerial.h>     // cria uma porta serial extra em pinos comuns
#include <EEPROM.h>             // guarda a programação mesmo sem energia

// ---------------------------------------------------------------
// 1) OBJETOS E CONSTANTES
// ---------------------------------------------------------------

LiquidCrystal_I2C lcd(0x27, 16, 2);   // troque por 0x3F se o LCD não responder
RTC_DS3231 rtc;                       // DS3231 responde no endereço 0x68

const byte BUZZER = 8;

// --- Relé de nível baixo (invertido) ---
// Neste tipo de módulo a lógica é ao contrário do que parece:
//   pino em LOW  (0 V) -> relé LIGADO  (ativado)
//   pino em HIGH (5 V) -> relé DESLIGADO
// Os nomes abaixo evitam confusão no resto do código.
const byte RELE_PIN = 7;                    // troque aqui se usar outro pino
const byte RELE_NIVEL_LIGADO = LOW;
const byte RELE_NIVEL_DESLIGADO = HIGH;
bool releLigado = false;                    // guarda o estado atual do relé

// --- Bluetooth com SoftwareSerial ---
// O construtor é SoftwareSerial(pinoRX, pinoTX), visto do lado do Arduino:
//   BT_RX = pino onde o Arduino RECEBE  <- liga no TXD do módulo
//   BT_TX = pino onde o Arduino ENVIA   -> liga no RXD do módulo
const byte BT_RX = 11;
const byte BT_TX = 10;
const long BT_BAUD = 9600;            // baud UART usual do HC-08 (confira o firmware)
SoftwareSerial bluetooth(BT_RX, BT_TX);

// true  = mostra no Monitor Serial cada caractere recebido pelo Bluetooth
// false = desliga a depuração (use depois que tudo estiver funcionando)
const bool DEBUG_BT = true;

const char diasSemana[7][4] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sab"};

// ---------------------------------------------------------------
// 2) VARIÁVEIS DE ESTADO
// ---------------------------------------------------------------

bool rtcOk = false;
unsigned long ultimaTentativaRtc = 0;
unsigned long ultimaTela = 0;

enum EstadoTimer { PARADO, RODANDO, PAUSADO, FIM };
EstadoTimer timer = PARADO;
long timerConfigurado = 0;     // segundos escolhidos pelo usuário
long timerRestante = 0;        // segundos que faltam
uint32_t timerFimUnix = 0;     // instante (unixtime) em que o tempo acaba
unsigned long inicioFim = 0;
unsigned long ultimoBip = 0;

// --- Programação diária (liga/desliga por horário) ---
bool progAtiva = false;
int progIni = 0;               // minutos desde 00:00 (18:00 = 1080)
int progFim = 0;
int8_t progUltimo = -1;        // último estado aplicado (-1 = ainda não aplicou)

// Cada canal de entrada (Serial e Bluetooth) tem seu próprio buffer,
// para que um comando pela Serial não se misture com um do Bluetooth.
const byte TAM_LINHA = 40;
char linhaSerial[TAM_LINHA];
byte posSerial = 0;
char linhaBt[TAM_LINHA];
byte posBt = 0;
unsigned long ultimaEntradaSerial = 0;
unsigned long ultimaEntradaBt = 0;
const unsigned long TEMPO_FIM_COMANDO = 300UL; // aceita envio BLE sem quebra de linha

// Guarda o que já está escrito em cada linha do LCD. Só reescrevemos
// quando o texto muda: isso reduz o tráfego I2C e evita perder
// caracteres do Bluetooth (SoftwareSerial é sensível a interrupções).
char cacheLinha[2][17] = {"", ""};

// ---------------------------------------------------------------
// 3) FUNÇÕES AUXILIARES
// ---------------------------------------------------------------

bool anoBissexto(int a) {
  return (a % 4 == 0 && a % 100 != 0) || (a % 400 == 0);
}

int diasNoMes(int a, int m) {
  const byte dias[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && anoBissexto(a)) return 29;
  return dias[m - 1];
}

bool dataValida(int a, int m, int d, int h, int mi, int s) {
  if (a < 2000 || a > 2099) return false;
  if (m < 1 || m > 12) return false;
  if (d < 1 || d > diasNoMes(a, m)) return false;
  if (h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) return false;
  return true;
}

// Escreve uma linha de 16 caracteres no LCD (só se o texto mudou)
void escreverLinha(byte linhaLcd, const char *texto) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", texto);
  if (strcmp(buf, cacheLinha[linhaLcd]) == 0) return;   // nada mudou
  strcpy(cacheLinha[linhaLcd], buf);
  lcd.setCursor(0, linhaLcd);
  lcd.print(buf);
}

// Envia uma mensagem para o Monitor Serial E para o Bluetooth
// (usado em avisos que interessam a todos, como "tempo esgotado").
void avisarTodos(const __FlashStringHelper *msg) {
  Serial.println(msg);
  bluetooth.println(msg);
}

// Liga (true) ou desliga (false) o relé. Como o módulo é de nível baixo,
// "ligar" significa colocar o pino em LOW. O LED "L" da placa acompanha o
// estado do relé: serve de teste visual mesmo sem o relé ligado.
void definirRele(bool ligar) {
  releLigado = ligar;
  digitalWrite(RELE_PIN, ligar ? RELE_NIVEL_LIGADO : RELE_NIVEL_DESLIGADO);
  digitalWrite(LED_BUILTIN, ligar ? HIGH : LOW);
}

// --- Programação diária: EEPROM ---
// Endereço 0 = marca 0xA5 (indica que há dados válidos)
// Endereço 1 = ativa (0/1) | 2-3 = início | 4-5 = fim
void salvarProg() {
  EEPROM.update(0, 0xA5);
  EEPROM.update(1, progAtiva ? 1 : 0);
  EEPROM.put(2, progIni);      // put só grava se o valor mudou
  EEPROM.put(4, progFim);
}

void carregarProg() {
  if (EEPROM.read(0) != 0xA5) return;       // nunca foi gravada
  progAtiva = EEPROM.read(1) == 1;
  EEPROM.get(2, progIni);
  EEPROM.get(4, progFim);
  // proteção contra dados corrompidos
  if (progIni < 0 || progIni > 1439 || progFim < 0 || progFim > 1439) {
    progAtiva = false;
  }
}

// Responde "Prog 18:00-20:00" ou "Prog desativada" (o site lê este texto)
void mostrarProg(Stream &saida) {
  if (!progAtiva) {
    saida.println(F("Prog desativada"));
    return;
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "Prog %02d:%02d-%02d:%02d",
           progIni / 60, progIni % 60, progFim / 60, progFim % 60);
  saida.println(buf);
}

// Chamada a cada atualização do display. Só age quando o estado muda
// (entrou ou saiu do intervalo), para não anular os comandos 1 e 0.
void verificarProg(const DateTime &agora) {
  if (!progAtiva) return;
  int t = agora.hour() * 60 + agora.minute();
  bool dentro = (progIni < progFim) ? (t >= progIni && t < progFim)
                                    : (t >= progIni || t < progFim);
  if ((int8_t)dentro != progUltimo) {
    progUltimo = dentro;
    definirRele(dentro);
    avisarTodos(dentro ? F("Lampada LIGADA (programacao)")
                       : F("Lampada DESLIGADA (programacao)"));
  }
}

// Mostra no Monitor Serial um byte recebido pelo Bluetooth.
// Caracteres visíveis aparecem entre aspas; os de controle (Enter etc.)
// aparecem só pelo código (10 = \n, 13 = \r).
void depurarByte(char c) {
  Serial.print(F("BT: "));
  if (c >= 32 && c < 127) {
    Serial.print('\'');
    Serial.print(c);
    Serial.print('\'');
  } else {
    Serial.print(F("(controle)"));
  }
  Serial.print(F(" ("));
  Serial.print((int)(unsigned char)c);
  Serial.println(')');
}

// "Stream &saida" é a referência ao canal que enviou o comando.
// Serial e SoftwareSerial são ambos Stream, então o mesmo código
// serve para os dois.
void varrerI2C(Stream &saida) {
  saida.println(F("Varredura I2C..."));
  byte achados = 0;
  for (byte endereco = 1; endereco < 127; endereco++) {
    Wire.beginTransmission(endereco);
    if (Wire.endTransmission() == 0) {
      saida.print(F("  Encontrado: 0x"));
      if (endereco < 16) saida.print('0');
      saida.println(endereco, HEX);
      achados++;
    }
  }
  if (achados == 0) saida.println(F("  Nenhum dispositivo. Confira SDA/SCL, VCC e GND."));
}

void mostrarAjuda(Stream &saida) {
  saida.println(F("--- COMANDOS ---"));
  saida.println(F("H dd/mm/aaaa hh:mm:ss  acerta data/hora"));
  saida.println(F("T mm:ss  define o timer"));
  saida.println(F("S inicia/continua  P pausa  R reseta"));
  saida.println(F("D status  I scan I2C  ? ajuda"));
  saida.println(F("1 liga rele  0 desliga rele"));
  saida.println(F("A hh:mm hh:mm  programa  A 0  desativa"));
  saida.println(F("E ping  E texto eco"));
}

// Responde com data, hora, estado do temporizador, lâmpada e programação
void enviarStatus(Stream &saida) {
  if (!rtcOk) {
    saida.println(F("RTC nao encontrado."));
    return;
  }
  DateTime a = rtc.now();
  char buf[32];
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d %s %02d:%02d:%02d",
           a.day(), a.month(), a.year(), diasSemana[a.dayOfTheWeek()],
           a.hour(), a.minute(), a.second());
  saida.println(buf);

  saida.print(F("Timer: "));
  switch (timer) {
    case PARADO:  saida.print(F("parado"));  break;
    case RODANDO: saida.print(F("rodando")); break;
    case PAUSADO: saida.print(F("pausado")); break;
    case FIM:     saida.print(F("FIM"));     break;
  }
  snprintf(buf, sizeof(buf), " - restante %02d:%02d - ajustado %02d:%02d",
           (int)(timerRestante / 60), (int)(timerRestante % 60),
           (int)(timerConfigurado / 60), (int)(timerConfigurado % 60));
  saida.println(buf);

  saida.print(F("Lampada: "));
  saida.println(releLigado ? F("LIGADO") : F("DESLIGADO"));

  mostrarProg(saida);
}

bool iniciarRtc() {
  if (!rtc.begin()) return false;
  if (rtc.lostPower()) {
    Serial.println(F("RTC sem hora valida (bateria?). Usando hora da compilacao."));
    Serial.println(F("Acerte com o comando H."));
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
  return true;
}

// ---------------------------------------------------------------
// 4) COMANDOS (Serial e Bluetooth usam esta mesma função)
// ---------------------------------------------------------------

void tratarComando(char *cmd, Stream &saida) {
  while (*cmd == ' ') cmd++;
  if (*cmd == 0) return;

  char tipo = toupper(*cmd);
  char *arg = cmd + 1;

  switch (tipo) {

    case 'H': {                       // acertar data e hora
      int d, m, a, h, mi, s;
      if (!rtcOk) {
        saida.println(F("ERRO: RTC nao encontrado."));
      } else if (sscanf(arg, "%d/%d/%d %d:%d:%d", &d, &m, &a, &h, &mi, &s) == 6) {
        if (a < 100) a += 2000;
        if (dataValida(a, m, d, h, mi, s)) {
          rtc.adjust(DateTime(a, m, d, h, mi, s));
          progUltimo = -1;            // reavalia a programação com a nova hora
          saida.println(F("OK: data e hora acertadas."));
        } else {
          saida.println(F("ERRO: data ou hora invalida."));
        }
      } else {
        saida.println(F("ERRO: use  H 26/10/2026 14:30:00"));
      }
      break;
    }

    case 'T': {                       // definir o temporizador
      int mi = 0, s = 0;
      int lidos = sscanf(arg, "%d:%d", &mi, &s);
      long total = (long)mi * 60 + s;
      if (lidos >= 1 && total > 0 && total <= 5999 && timer != RODANDO) {
        timerConfigurado = total;
        timerRestante = total;
        timer = PARADO;
        saida.println(F("OK: timer definido. Envie S para iniciar."));
      } else {
        saida.println(F("ERRO: use  T 5:00  (1 s a 99:59, parado)"));
      }
      break;
    }

    case 'S':                         // iniciar / continuar
      if (!rtcOk) {
        saida.println(F("ERRO: RTC nao encontrado."));
      } else if (timer == PARADO && timerConfigurado > 0) {
        timerRestante = timerConfigurado;
        timerFimUnix = rtc.now().unixtime() + timerRestante;
        timer = RODANDO;
        saida.println(F("Timer iniciado."));
      } else if (timer == PAUSADO) {
        timerFimUnix = rtc.now().unixtime() + timerRestante;
        timer = RODANDO;
        saida.println(F("Timer continuando."));
      } else {
        saida.println(F("Defina o tempo (T mm:ss) ou use R."));
      }
      break;

    case 'P':                         // pausar
      if (timer == RODANDO && rtcOk) {
        timerRestante = (long)timerFimUnix - (long)rtc.now().unixtime();
        if (timerRestante < 0) timerRestante = 0;
        timer = PAUSADO;
        saida.println(F("Pausado."));
      } else {
        saida.println(F("Nada rodando para pausar."));
      }
      break;

    case 'R':                         // resetar e silenciar alarme
      noTone(BUZZER);
      timer = PARADO;
      timerRestante = timerConfigurado;
      saida.println(F("Resetado."));
      break;

    // ----- RELÉ (nível baixo) -----
    case '1':                         // LIGA o relé: pino em LOW
      definirRele(true);
      saida.println(F("Lampada LIGADA (rele em LOW)"));
      break;

    case '0':                         // DESLIGA o relé: pino em HIGH
      definirRele(false);
      saida.println(F("Lampada DESLIGADA (rele em HIGH)"));
      break;

    // ----- PROGRAMAÇÃO DIÁRIA -----
    case 'A': {                       // A 18:00 20:00 | A 0 | A
      while (*arg == ' ') arg++;
      int h1, m1, h2, m2;
      if (*arg == 0) {
        mostrarProg(saida);
      } else if (*arg == '0' && arg[1] == 0) {
        progAtiva = false;
        progUltimo = -1;
        salvarProg();
        mostrarProg(saida);
      } else if (sscanf(arg, "%d:%d %d:%d", &h1, &m1, &h2, &m2) == 4
                 && h1 >= 0 && h1 < 24 && h2 >= 0 && h2 < 24
                 && m1 >= 0 && m1 < 60 && m2 >= 0 && m2 < 60
                 && (h1 * 60 + m1) != (h2 * 60 + m2)) {
        progIni = h1 * 60 + m1;
        progFim = h2 * 60 + m2;
        progAtiva = true;
        progUltimo = -1;              // força aplicar o estado certo agora
        salvarProg();
        mostrarProg(saida);
      } else {
        saida.println(F("ERRO: use  A 18:00 20:00  ou  A 0"));
      }
      break;
    }

    // ----- TESTE DE COMUNICAÇÃO -----

    case 'E': {                       // "E" -> PONG | "E texto" -> ECO: texto
      while (*arg == ' ') arg++;
      if (*arg == 0) {
        saida.println(F("PONG"));
      } else {
        saida.print(F("ECO: "));
        saida.println(arg);
      }
      break;
    }

    case 'D':
      enviarStatus(saida);
      break;

    case 'I':
      varrerI2C(saida);
      break;

    case '?':
      mostrarAjuda(saida);
      break;

    default:
      saida.println(F("Comando desconhecido. Envie ? para ajuda."));
  }
}

// Lê Serial ou Bluetooth. Executa ao receber quebra de linha OU
// após 300 ms sem novos caracteres (útil para apps BLE que enviam só o texto).
// "depurar" = true mostra cada byte recebido no Monitor Serial.
void lerCanal(Stream &canal, char *buf, byte &pos, unsigned long &ultimaEntrada, bool depurar) {
  while (canal.available()) {
    char c = canal.read();

    if (depurar) depurarByte(c);

    if (c == '\n' || c == '\r') {
      if (pos > 0) {
        buf[pos] = 0;
        tratarComando(buf, canal);    // responde no mesmo canal
        pos = 0;
      }
    } else if (pos < TAM_LINHA - 1) {
      buf[pos++] = c;
      ultimaEntrada = millis();
    }
  }

  // Muitos aplicativos BLE não acrescentam Enter ao texto enviado.
  if (pos > 0 && millis() - ultimaEntrada >= TEMPO_FIM_COMANDO) {
    buf[pos] = 0;
    tratarComando(buf, canal);
    pos = 0;
  }
}

// ---------------------------------------------------------------
// 5) TEMPORIZADOR E DISPLAY
// ---------------------------------------------------------------

void atualizarTimer(const DateTime &agora) {
  if (timer != RODANDO) return;

  long r = (long)timerFimUnix - (long)agora.unixtime();
  if (r <= 0) {
    r = 0;
    timer = FIM;
    inicioFim = millis();
    ultimoBip = 0;
    avisarTodos(F("FIM: tempo esgotado!"));   // avisa Serial e celular
  }
  timerRestante = r;
}

void atualizarAlarme() {
  if (timer != FIM) return;
  if (millis() - inicioFim < 15000UL && millis() - ultimoBip >= 1000UL) {
    ultimoBip = millis();
    tone(BUZZER, 2000, 300);
  }
}

void desenharTela(const DateTime &agora) {
  char buf[20];

  // Linha 0 (16 colunas): "02/12/26 Qua LIG"
  //   8 caracteres de data (ano com 2 dígitos) + dia da semana + status da lâmpada.
  // O ano foi reduzido para 2 dígitos para sobrar espaço ao status.
  // Para mudar os textos, troque "LIG" e "DES" (sempre com 3 letras).
  snprintf(buf, sizeof(buf), "%02d/%02d/%02d %s %s",
           agora.day(), agora.month(), agora.year() % 100,
           diasSemana[agora.dayOfTheWeek()],
           releLigado ? "LIG" : "DES");
  escreverLinha(0, buf);

  char campoTimer[8] = "      ";
  int mm = (int)(timerRestante / 60);
  int ss = (int)(timerRestante % 60);
  if (timer == RODANDO)      snprintf(campoTimer, sizeof(campoTimer), "T%02d:%02d", mm, ss);
  else if (timer == PAUSADO) snprintf(campoTimer, sizeof(campoTimer), "P%02d:%02d", mm, ss);
  else if (timer == FIM)     snprintf(campoTimer, sizeof(campoTimer), " FIM! ");
  else if (timerConfigurado > 0) snprintf(campoTimer, sizeof(campoTimer), "t%02d:%02d",
                                          (int)(timerConfigurado / 60), (int)(timerConfigurado % 60));

  snprintf(buf, sizeof(buf), "%02d:%02d:%02d  %s",
           agora.hour(), agora.minute(), agora.second(), campoTimer);
  escreverLinha(1, buf);
}

// ---------------------------------------------------------------
// 6) SETUP E LOOP
// ---------------------------------------------------------------

void setup() {
  Serial.begin(9600);          // USB / Monitor Serial
  bluetooth.begin(BT_BAUD);    // porta serial por software (BT_RX / BT_TX)
  pinMode(BUZZER, OUTPUT);
  // Relé de nível baixo: escrevemos HIGH ANTES de virar saída, para o relé
  // não disparar (clique) durante a inicialização do Arduino.
  digitalWrite(RELE_PIN, RELE_NIVEL_DESLIGADO);
  pinMode(RELE_PIN, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);   // LED "L" da placa: acompanha o estado do relé
  definirRele(false);             // começa sempre desligado
  carregarProg();                 // recupera a programação salva na EEPROM

  lcd.init();
  lcd.backlight();

  // Mensagens do Bluetooth ficam fora do "if" do RTC: assim você pode
  // testar o Bluetooth mesmo que o RTC ainda não esteja funcionando.
  Serial.println(F("Bluetooth UART iniciado em 9600 baud."));
  if (DEBUG_BT) Serial.println(F("DEBUG_BT ligado: bytes recebidos aparecem aqui como  BT: 'x' (codigo)"));
  bluetooth.println(F("Bluetooth pronto. Envie E para testar; ? para ajuda."));

  rtcOk = iniciarRtc();
  if (rtcOk) {
    Serial.println(F("RTC DS3231 OK."));
    mostrarAjuda(Serial);
    mostrarProg(Serial);
  } else {
    Serial.println(F("RTC NAO ENCONTRADO. Envie I para varrer o I2C."));
    escreverLinha(0, "RTC nao achado!");
    escreverLinha(1, "Veja SDA/SCL/5V");
  }
}

void loop() {
  // 1) Escuta os dois canais de entrada
  lerCanal(Serial,    linhaSerial, posSerial, ultimaEntradaSerial, false);
  lerCanal(bluetooth, linhaBt,     posBt,     ultimaEntradaBt,     DEBUG_BT);

  // 2) Se o RTC não foi encontrado, tenta de novo a cada 2 s
  if (!rtcOk) {
    if (millis() - ultimaTentativaRtc >= 2000UL) {
      ultimaTentativaRtc = millis();
      rtcOk = iniciarRtc();
      if (rtcOk) avisarTodos(F("RTC DS3231 encontrado!"));
    }
    return;
  }

  // 3) Atualiza o display 5 vezes por segundo
  if (millis() - ultimaTela >= 200UL) {
    ultimaTela = millis();
    DateTime agora = rtc.now();
    atualizarTimer(agora);
    verificarProg(agora);          // liga/desliga conforme a programação
    desenharTela(agora);
  }

  atualizarAlarme();
}
