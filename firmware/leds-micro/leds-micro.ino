/*
 * Claviculario - LEDs e MOTOR DA PORTA no Arduino Micro
 *
 * Recebe do ESP32, pelo pino 0 (RX), linhas de 7 caracteres:   L:xxxp\n
 *   xxx = estado de cada LED (chave 1 a 3):
 *     o = apagado | r = vermelho | y = amarelo | g = verde
 *     maiuscula (R, Y, G) = a mesma cor PISCANDO
 *   p = porta desejada: a = aberta | f = fechada
 * Exemplo: "L:gRYf" = chave 1 verde, chave 2 vermelha piscando,
 *          chave 3 amarela piscando, porta fechada.
 *
 * Sem dados do ESP32 por 3 s (ou antes da primeira mensagem), todos os
 * LEDs piscam em AZUL. Sem dados por 30 s com a porta aberta, ela fecha.
 *
 * MOTOR (ponte H L298N, jumper do ENA retirado):
 *   ENA = D11 (PWM) | IN1 = D12 | IN2 = A1
 *   A posicao da porta e guardada aqui: se o ESP32 reiniciar, o motor nao gira.
 *   Ligue o Micro sempre com a porta FECHADA.
 *   Alimentacao: Micro e ESP32 no USB do notebook; so a ponte H na fonte 12 V.
 *   GND da fonte/L298N ligado ao GND do Micro e do ESP32. Borne 5V do L298N: vazio.
 *
 * DIAGNOSTICO: no Monitor Serial (USB, 115200, "Nova linha"):
 *   T = acende cada cor de cada LED por 1,5 s
 *   A = abrir a porta | F = fechar a porta (teste do motor, sem o ESP32)
 *   ou envie uma linha, ex.:  L:gryf   ou   L:grya
 *
 * LEDS (Arduino Micro, 5 V). Pernas, da esquerda para a direita:
 *   VERMELHO, COMUM, VERDE, AZUL. Resistor de 220 ohms em cada perna de COR.
 *   LED 1: R=D2  G=D3  B=D4
 *   LED 2: R=D5  G=D6  B=D7
 *   LED 3: R=D8  G=D9  B=D10
 *   Perna COMUM: catodo comum -> GND  |  anodo comum -> 5V
 *   ESP32 GPIO 27 (TX) -> pino 0 (RX) do Micro, e GND com GND.
 */

const int NUM_LEDS = 3;

// ================== AJUSTES ==================
// false = catodo comum (comum no GND) | true = anodo comum (comum no 5V)
//                                   LED1   LED2   LED3
const bool ANODO_COMUM[NUM_LEDS] = { false, true, false };

const int PINO_ENA = 11, PINO_IN1 = 12, PINO_IN2 = A1;
const unsigned long TEMPO_ABRIR_MS = 3400;
const unsigned long TEMPO_FECHAR_MS = 3400;
const int VELOCIDADE = 215;           // 0 a 255 (se mal girar, suba para 255)
const bool INVERTER_MOTOR = true;    // true se abrir e fechar estiverem trocados
const unsigned long SEM_API_FECHA_MS = 30000;
// =============================================

const int PINOS[NUM_LEDS][3] = { { 2, 3, 4 }, { 5, 6, 7 }, { 8, 9, 10 } };  // R, G, B
const unsigned long PISCA_MS = 500;
const unsigned long SEM_DADOS_MS = 3000;

char estado[NUM_LEDS] = { 'o', 'o', 'o' };
unsigned long ultimoDado = 0;
bool temDados = false;

// porta
bool portaAberta = false;   // posicao real
bool querAberta = false;    // pedido do ESP32
uint8_t mov = 0;            // 0 parado | 1 abrindo | 2 fechando
unsigned long movInicio = 0;

const char* NOMES[NUM_LEDS][3] = { { "D2", "D3", "D4" }, { "D5", "D6", "D7" }, { "D8", "D9", "D10" } };
const char* CANAIS[3] = { "VERMELHO", "VERDE", "AZUL" };

char bufEsp[16], bufUsb[16];
uint8_t nEsp = 0, nUsb = 0;

// ---------- LEDs ----------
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

// ---------- motor (sem travar o loop) ----------
void pararMotor() {
  analogWrite(PINO_ENA, 0);
  digitalWrite(PINO_IN1, LOW);
  digitalWrite(PINO_IN2, LOW);
}

void iniciarMovimento(bool abrir) {
  bool sentido = abrir != INVERTER_MOTOR;
  digitalWrite(PINO_IN1, sentido ? HIGH : LOW);
  digitalWrite(PINO_IN2, sentido ? LOW : HIGH);
  analogWrite(PINO_ENA, VELOCIDADE);
  mov = abrir ? 1 : 2;
  movInicio = millis();
  Serial.println(abrir ? "[PORTA] abrindo..." : "[PORTA] fechando...");
}

void cuidarMotor() {
  if (mov == 0) {
    if (querAberta != portaAberta) iniciarMovimento(querAberta);
    return;
  }
  unsigned long duracao = (mov == 1) ? TEMPO_ABRIR_MS : TEMPO_FECHAR_MS;
  if (millis() - movInicio >= duracao) {
    pararMotor();
    portaAberta = (mov == 1);
    mov = 0;
    Serial.println(portaAberta ? "[PORTA] ABERTA" : "[PORTA] FECHADA");
  }
}

// ---------- recepcao ----------
// texto = os 4 caracteres depois de "L:" (3 LEDs + porta)
void aplicar(const char* texto) {
  for (int i = 0; i < NUM_LEDS; i++) {
    if (!texto[i] || !strchr("oOrRyYgG", texto[i])) return;  // invalida: ignora tudo
  }
  char p = texto[NUM_LEDS];
  if (p != 'a' && p != 'f') return;
  for (int i = 0; i < NUM_LEDS; i++) estado[i] = texto[i];
  querAberta = (p == 'a');
  ultimoDado = millis();
  temDados = true;
}

void tratarByte(char c, char* buf, uint8_t& n) {
  if (c == '\n') {
    buf[n] = 0;
    if (n >= 2 + NUM_LEDS + 1 && buf[0] == 'L' && buf[1] == ':') aplicar(buf + 2);
    n = 0;
  } else if (c != '\r') {
    if (n < 15) buf[n++] = c;
    else n = 0;  // linha longa demais: descarta
  }
}

void setup() {
  pinMode(PINO_ENA, OUTPUT);
  pinMode(PINO_IN1, OUTPUT);
  pinMode(PINO_IN2, OUTPUT);
  pararMotor();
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
    else if (c == 'A' || c == 'a') { querAberta = true; ultimoDado = millis(); temDados = true; }
    else if (c == 'F' || c == 'f') { querAberta = false; ultimoDado = millis(); temDados = true; }
    else tratarByte(c, bufUsb, nUsb);
  }

  unsigned long agora = millis();
  if (querAberta && agora - ultimoDado > SEM_API_FECHA_MS) {
    querAberta = false;
    Serial.println("[AVISO] sem dados do ESP32; fechando a porta");
  }
  cuidarMotor();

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