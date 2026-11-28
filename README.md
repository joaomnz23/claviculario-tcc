# Claviculário inteligente SENAI (TCC)

Armário de chaves com leitor de cartão: a pessoa passa o cartão no totem, escolhe retirar ou devolver, a porta abre e sensores (reeds) confirmam qual chave saiu ou voltou. Pelo site, qualquer pessoa vê o estado real das chaves e faz reservas; o administrador acompanha tudo em um painel.

## Estrutura

```
claviculario\
├── api\        API Flask: regras, banco, rotas do site, do totem e do ESP32
├── site\       Site (HTML/JS puro): login, chaves, reservas, painel do admin e tela do totem
└── firmware\   esp32-claviculario (cartão, motor, reeds) e leds-micro (LEDs no Arduino Micro)
```

Cada pasta tem seu próprio README com os detalhes: [api/README.md](api/README.md) e [site/README.md](site/README.md). O firmware (ESP32 e Arduino Micro) e a montagem estão descritos na seção **Hardware** deste arquivo.

## Como as partes se conectam

```
Cartão RFID ─> ESP32 ──(X-Device-Token)──> API <──(JWT)── Site (celular, notebook, desktop)
                 ▲  reeds, LEDs, motor        ▲
                 └── consulta a cada ~1 s     └──(X-Terminal-Token)── Totem (tela no claviculário)
                                              │
                                        banco (MySQL ou SQLite)
```

- **Site**: login único (o administrador vai para o painel). Mostra por chave se está disponível, reservada (quem e quando) ou com alguém (quem e desde quando), com atualização automática a cada 5 s. Permite reservar e cancelar reservas.
- **Painel do administrador**: estado em tempo real, histórico de retiradas e devoluções, eventos dos sensores e alertas de retirada sem autorização.
- **Totem**: tela física, aberta pelo cartão, para retirar e devolver.
- **ESP32**: lê o cartão, aciona a porta e os LEDs e informa os sensores. Quem decide é sempre a API.

## Teste rápido no Windows (sem MySQL)

Duas janelas do CMD.

API, em `claviculario\api`:

```
set DATABASE_URL=sqlite:///claviculario.db
flask --app app init-db
flask --app app run --host 0.0.0.0 --port 5000
```

Site, em `claviculario\site`:

```
py serve_frontend.py
```

Abra `http://localhost:5500/login.html`. Pelo celular, na mesma rede Wi-Fi, use `http://IP-DO-PC:5500/login.html` (o firewall precisa liberar as portas 5000 e 5500 na rede privada). O endereço da API é deduzido do endereço da página, sem editar nada.

Dados de teste: administrador `admin@exemplo.com`; usuário `teste@escola.edu` com cartão `714A2803`; chave `LAB-01`. O `sensor_id` das chaves deve ser `1` a `4`, igual ao reed e ao LED de cada uma.

## Hardware

Peças: **ESP32 DevKit de 38 pinos (WROOM-32)**, leitor RFID MFRC522, motor EV3 com ponte H TB6612FNG, 4 reeds (um por chave), 4 LEDs RGB e um **Arduino Micro** que controla os LEDs. O ESP32 decide tudo junto com a API e manda as cores dos LEDs ao Micro por um fio serial.

```
ESP32 ──GPIO 27 (TX)──> pino 0 (RX) do Arduino Micro ──> 4 LEDs RGB
  │  └─ GND ───────────────── GND
  ├─ RFID, ponte H (motor), 4 reeds
```

### Pinagem do ESP32

| Função | Sinal | GPIO | Observação |
|---|---|---|---|
| Leitor RFID MFRC522 | SDA/SS | 5 | alimentar em **3,3 V** |
| | SCK | 18 | |
| | MISO | 19 | |
| | MOSI | 23 | |
| | RST | 22 | |
| Ponte H TB6612 (motor) | IN1 | 16 | direção |
| | IN2 | 17 | direção |
| | PWM | 4 | velocidade |
| Reed da chave 1 | entrada | 32 | resistor interno (`INPUT_PULLUP`) |
| Reed da chave 2 | entrada | 33 | idem |
| Reed da chave 3 | entrada | 25 | idem |
| Reed da chave 4 | entrada | 26 | idem |
| Arduino Micro (LEDs) | TX | 27 | vai ao pino 0 (RX) do Micro |

Não usar: GPIO 0, 2, 12 e 15 (boot), 1 e 3 (serial/USB) e 6 a 11 (flash). O GPIO 14 é declarado como RX da serial dos LEDs mas não precisa de fio.

### Pinagem do Arduino Micro (LEDs, 5 V)

| LED | Vermelho | Verde | Azul |
|---|---|---|---|
| Chave 1 | D2 | D3 | D4 |
| Chave 2 | D5 | D6 | D7 |
| Chave 3 | D8 | D9 | D10 |
| Chave 4 | D11 | D12 | A0 |

Um resistor em série em **cada perna**: **330 Ω no vermelho, 220 Ω no verde e 220 Ω no azul**. O terminal comum vai ao GND (catodo comum, padrão do código) ou ao 5 V (anodo comum; troque `ANODO_COMUM` para `true` no sketch). Cores: verde = chave presente e livre; vermelho = ausente; amarelo (vermelho + verde) = reservada por outra pessoa; piscando = chave escolhida ou reservada para quem está logado; **azul piscando em todos = Micro sem comunicação com o ESP32**.

### Ligações

- **Reeds:** um fio no GPIO e o outro no **GND**. Sem resistor externo. Ímã perto = contato fechado = LOW = chave presente.
- **ESP32 ↔ Micro:** GPIO 27 → pino 0 (RX) do Micro e **GND com GND**. Só isso. O Micro é alimentado pelo mesmo 5 V do ESP32 (pino 5V do Micro). **Ao gravar o Micro pelo USB, desligue o 5 V externo dele.**
- **Motor:** fonte própria, com **GND comum** com o ESP32, a ponte H e o Micro. STBY do TB6612 em 3,3 V. Nunca alimentar o motor pelo 5 V do ESP32 ou da USB.
- **ESP32:** fonte de 5 V com cerca de 2 A.

### Capacitores (3, para o motor não derrubar o ESP32)

| Capacitor | Valor | Tensão | Onde |
|---|---|---|---|
| C1 | 100 nF (marcado "104") | 50 V | direto nos 2 terminais do motor, sem polaridade |
| C2 | 100 µF eletrolítico | 25 V ou 50 V | na ponte H, entre VM (+) e GND (−) |
| C3 | 100 µF eletrolítico | 25 V ou 50 V | no ESP32, entre VIN/5 V (+) e GND (−) |

No eletrolítico a listra marca o negativo (GND). O Micro não precisa de capacitor próprio. Só o teste do motor depende deles; todo o resto pode ser testado sem.

### Firmware

Duas pastas, cada sketch dentro de uma pasta com o mesmo nome do `.ino`:

- `firmware\esp32-claviculario\esp32-claviculario.ino`: ESP32 (placa **ESP32 Dev Module**). Bibliotecas: **MFRC522** e **ArduinoJson 7.x**.
- `firmware\leds-micro\leds-micro.ino`: Arduino Micro (placa **Arduino Micro**). Sem bibliotecas extras.

Crie ao lado do `.ino` do ESP32 o arquivo `segredos.h` (não é versionado):

```cpp
#define WIFI_SSID "nome-da-rede"
#define WIFI_PASSWORD "senha-da-rede"
#define API_BASE "http://IP-DO-PC:5000"
#define DEVICE_TOKEN "mesmo-valor-do-DEVICE_TOKEN-do-.env-da-API"
```

Se aparecer `Wrong boot mode` ao gravar o ESP32, segure o botão BOOT durante o upload. Monitor Serial do ESP32: **115200**.

Ajustes no início de cada `.ino`: ESP32 (`INVERTER_MOTOR`, `TEMPO_ABRIR_MS`, `TEMPO_FECHAR_MS`, `VELOCIDADE`, `FECHAR_AO_LIGAR`, deixar `false` até existir batente mecânico) e Micro (`ANODO_COMUM`).

### Roteiro de testes

Faça nesta ordem. Só a etapa 6 precisa dos capacitores.

1. **API e site no ar** (seção "Teste rápido"). Em Usuários, cadastre o UID do cartão do usuário de teste. Cadastre 4 chaves com `sensor_id` de `1` a `4`.
2. **Micro e LEDs, sem o ESP32.** Grave o `leds-micro.ino`. Na partida cada LED acende vermelho, verde e azul, e no fim todos amarelos; depois ficam piscando em azul (sem ESP32). Abra o Monitor Serial do Micro (115200, "Nova linha") e envie `L:gryo`: chave 1 verde, 2 vermelha, 3 amarela, 4 apagada. Envie `L:GRYo`: as três primeiras piscam. Se o teste da partida ficar invertido ou os LEDs acesos quando deveriam estar apagados, troque `ANODO_COMUM`.
3. **ESP32 → Micro.** Grave o `esp32-claviculario.ino` e ligue GPIO 27 → pino 0 e GND com GND. O azul pisca some e os LEDs passam a mostrar verde (reed com ímã) ou vermelho (sem ímã), sem piscar.
4. **Reeds.** Aproxime e afaste o ímã de cada reed. O Serial do ESP32 mostra `[REED] chave N: PRESENTE/AUSENTE`, o LED correspondente muda de cor e o painel do administrador registra o evento em até 5 s.
5. **API completa, sem o motor.** Passe o cartão: o totem entra na conta; escolha Retirar, selecione a chave e confirme. Tire a chave (ímã sai) e devolva. Confira o histórico no painel. Crie uma reserva para outra pessoa: o LED da chave fica amarelo. Reserve para você e passe o cartão: o LED pisca. Tire um ímã sem passar o cartão: o painel mostra o alerta de retirada sem autorização. Desligue a API: os LEDs voltam a só verde/vermelho; ligue de novo e eles voltam ao normal.
6. **Motor (por último, com os capacitores).** Confirme o batente mecânico, ajuste `INVERTER_MOTOR` e os tempos de abrir e fechar e só então use `FECHAR_AO_LIGAR = true`.

### Problemas comuns

- `[DICA] DEVICE_TOKEN diferente do .env`: o token do `segredos.h` não é igual ao `DEVICE_TOKEN` da API.
- `[DICA] confira API_BASE, firewall...`: use o IPv4 do PC (`ipconfig`), inicie a API com `--host 0.0.0.0` e libere a porta 5000 no firewall (rede privada).
- `[DICA] cadastre o cartão ...`: o UID do cartão não está em nenhum usuário ativo.
- `[DICA] cadastre uma chave com sensor_id N`: falta a chave com esse `sensor_id` no site.
- LEDs piscando em azul: o Micro não está recebendo dados. Confira GPIO 27 → pino 0, o GND comum e se o ESP32 está ligado.
- Ao ligar com uma chave ausente e sem empréstimo, o painel mostra alerta de retirada sem autorização: está correto.
- Leitor RFID `SEM RESPOSTA`: confira a ligação e a alimentação em 3,3 V.
- ESP32 reiniciando quando o motor gira: confira o GND comum e os capacitores C1, C2 e C3.

## Regras principais

- Retirada, devolução, hora e responsável nunca são editados nem apagados. Horários ficam em UTC no banco; as telas mostram o horário local.
- Os reeds são a fonte de verdade. Pegar uma chave diferente da escolhida, ou uma reservada por outra pessoa, não bloqueia: registra quem pegou.
- Reed que muda sem sessão ativa vira retirada sem autorização e gera alerta.
- A sessão física termina com o mesmo cartão de novo, com "Encerrar" no totem ou por inatividade.

## Estado atual

- Pronto e testado: API (sessão física, reeds, poll, totem, estado das chaves, histórico, login com aviso de conta desativada), site completo (chaves com estado real, reservas e cancelamento, painel do admin, gestão de usuários com cartão RFID, login único, uso no celular) e tela do totem.
- Firmware: leitura do cartão e comunicação com a API testadas. **Reeds, LEDs (Arduino Micro) e fila de eventos estão escritos, mas ainda não foram testados em hardware**; o motor também não.
- Pendente: testes de hardware (roteiro acima) e implantação no Raspberry Pi, que hospedará API e site.
- Decisões: todos os usuários logados veem quem está com cada chave. Sessão do site expira em 60 minutos. Sem limite de duração ou antecedência de reserva por enquanto.

## Segredos

Não versionar `.env`, bancos `.db`, `segredos.h` nem `.venv` (já estão no `.gitignore`; confira antes do primeiro commit). Troque `FLASK_SECRET_KEY`, `JWT_SECRET_KEY`, `DEVICE_TOKEN` e `TERMINAL_TOKEN` antes de usar fora de testes.
