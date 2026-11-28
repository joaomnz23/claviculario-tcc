/*
 * Claviculario - LEDs no Arduino Micro
 *
 * Recebe do ESP32, pelo pino 0 (RX), linhas de 7 caracteres:   L:xxxx\n
 * Cada x e o estado de um LED (chave 1 a 4):
 *   o = apagado | r = vermelho | y = amarelo | g = verde
 *   maiuscula (R, Y, G) = a mesma cor PISCANDO
 * Exemplo: "L:gRYo" = chave 1 verde, chave 2 vermelha piscando,
 *          chave 3 amarela piscando, chave 4 apagada.
 *
 * Sem dados do ESP32 por 3 s (ou antes da primeira mensagem), todos os
 * LEDs piscam em AZUL: indica "sem comunicacao com o ESP32".
 *
 * LEDs MISTOS: ajuste a tabela ANODO_COMUM (um valor para cada LED).
 *
 * DIAGNOSTICO DE LIGACAO: no Monitor Serial (USB, 115200) envie a letra T.
 * Cada cor acende sozinha por 1,5 s e o Monitor diz qual cor DEVERIA ser.
 *
 * TESTE SEM O ESP32: no Monitor Serial, com "Nova linha", envie:  L:gryo
 *
 * LIGACAO (Arduino Micro, 5 V). Pernas, da esquerda para a direita:
 *   VERMELHO, COMUM, VERDE, AZUL
 * Um resistor de 220 ohms em serie em cada perna de COR (nao no comum).
 *   LED 1: R=D2  G=D3  B=D4
 *   LED 2: R=D5  G=D6  B=D7
 *   LED 3: R=D8  G=D9  B=D10
 *   LED 4: R=D11 G=D12 B=A0
 *   Perna COMUM: catodo comum -> GND  |  anodo comum -> 5V
 *   ESP32 GPIO 27 (TX) -> pino 0 (RX) do Micro, e GND com GND.
 */

const int NUM_LEDS = 4;

// ================== AJUSTE AQUI ==================
// false = catodo comum (perna comum no GND)
// true  = anodo comum  (perna comum no 5V)
//                                   LED1   LED2   LED3  LED4
const bool ANODO_COMUM[NUM_LEDS] = { false, false, true, true };
// =================================================

const int PINOS[NUM_LEDS][3] = { { 2, 3, 4 }, { 5, 6, 7 }, { 8, 9, 10 }, { 11, 12, A0 } };  // R, G, B
const unsigned long PISCA_MS = 500;                                                         // periodo completo do piscar
const unsigned long SEM_DADOS_MS = 3000;

char estado[NUM_LEDS] = { 'o', 'o', 'o', 'o' };
unsigned long ultimoDado = 0;
bool temDados = false;

const char* NOMES[NUM_LEDS][3] = { { "D2", "D3", "D4" }, { "D5", "D6", "D7" }, { "D8", "D9", "D10" }, { "D11", "D12", "A0" } };
const char* CANAIS[3] = { "VERMELHO", "VERDE", "AZUL" };

char bufEsp[16], bufUsb[16];
uint8_t nEsp = 0, nUsb = 0;

// Liga ou desliga uma cor, respeitando o tipo daquele LED.
void escrever(int led, int canal, bool aceso) {
  bool nivelAlto = aceso != ANODO_COMUM[led];  // no anodo comum a logica inverte
  digitalWrite(PINOS[led][canal], nivelAlto ? HIGH : LOW);
}

void setLed(int i, bool r, bool g, bool b) {
  escrever(i, 0, r);
  escrever(i, 1, g);
  escrever(i, 2, b);
}

void testeInicial() {
  for (int i = 0; i < NUM_LEDS; i++) {
    setLed(i, true, false, false);
    delay(250);
    setLed(i, false, true, false);
    delay(250);
    setLed(i, false, false, true);
    delay(250);
    setLed(i, false, false, false);
  }
  for (int i = 0; i < NUM_LEDS; i++) setLed(i, true, true, false);  // amarelo
  delay(500);
  for (int i = 0; i < NUM_LEDS; i++) setLed(i, false, false, false);
}

// Acende uma cor por vez para conferir a ligacao (envie T no Monitor Serial).
void diagnostico() {
  Serial.println("--- DIAGNOSTICO: observe a cor de cada pino ---");
  for (int i = 0; i < NUM_LEDS; i++) {
    for (int k = 0; k < 3; k++) {
      setLed(i, false, false, false);
      escrever(i, k, true);
      Serial.print("LED ");
      Serial.print(i + 1);
      Serial.print(ANODO_COMUM[i] ? " (anodo, comum no 5V)" : " (catodo, comum no GND)");
      Serial.print(" - pino ");
      Serial.print(NOMES[i][k]);
      Serial.print(" - deveria ser ");
      Serial.println(CANAIS[k]);
      delay(1500);
    }
    setLed(i, false, false, false);
  }
  Serial.println("--- fim ---");
}

// texto = os 4 caracteres depois de "L:"
void aplicar(const char* texto) {
  for (int i = 0; i < NUM_LEDS; i++) {
    char c = texto[i];
    if (!c || !strchr("oOrRyYgG", c)) return;  // mensagem invalida: ignora tudo
  }
  for (int i = 0; i < NUM_LEDS; i++) estado[i] = texto[i];
  ultimoDado = millis();
  temDados = true;
}

void tratarByte(char c, char* buf, uint8_t& n) {
  if (c == '\n') {
    buf[n] = 0;
    if (n >= 6 && buf[0] == 'L' && buf[1] == ':') aplicar(buf + 2);
    n = 0;
  } else if (c != '\r') {
    if (n < 15) buf[n++] = c;
    else n = 0;  // linha longa demais: descarta
  }
}

void setup() {
  for (int i = 0; i < NUM_LEDS; i++) {
    for (int k = 0; k < 3; k++) pinMode(PINOS[i][k], OUTPUT);
    setLed(i, false, false, false);
  }
  Serial.begin(115200);  // USB: teste pelo Monitor Serial
  Serial1.begin(9600);   // pino 0 (RX): vem do ESP32
  testeInicial();
}

void loop() {
  while (Serial1.available()) tratarByte(Serial1.read(), bufEsp, nEsp);
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'T' || c == 't') diagnostico();
    else tratarByte(c, bufUsb, nUsb);
  }

  unsigned long agora = millis();
  bool semLink = !temDados || agora - ultimoDado > SEM_DADOS_MS;
  bool fase = ((agora / (PISCA_MS / 2)) % 2) == 0;
  bool azul = ((agora / 1000) % 2) == 0;

  for (int i = 0; i < NUM_LEDS; i++) {
    if (semLink) {
      setLed(i, false, false, azul);
    } else {
      char c = estado[i];
      bool pisca = (c >= 'A' && c <= 'Z');
      char m = pisca ? c + 32 : c;  // minuscula
      bool aceso = !pisca || fase;
      setLed(i, aceso && (m == 'r' || m == 'y'), aceso && (m == 'g' || m == 'y'), false);
    }
  }
}