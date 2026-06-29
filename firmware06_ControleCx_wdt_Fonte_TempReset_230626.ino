/*
  FADESA
  SISTEMA DE MONITORAMENTO E CONTROLE DE ABASTECIMENTO DE ÁGUA DE DUAS CAIXAS D'ÁGUA
  Autor: Eng. Felix Bezerra
  Data: 06/01/2026
  Placa: CLP KONTRONIK
  ATUALIZAÇÃO: 07/01/2026 - Criado alternação em millis da sirene, e ao mudar para manual desligar as bombas;
               23/01/2026 - Alteração das variáveis tempo em conversão e tempo bomba ligada para 6h;
               23/06/2026 - Implementação tempo de bomba ligada e reset;
  Obs.: 
    - Monitoramento de nível caixa metálica (3 sensores)
    - Monitoramento de nível caixa do prédio (2 sensores)
    - Exibição no LCD 20x4 I2C
    - Medição de temperatura DS18B20
    - Acionamento de bombas, alerta e alarme
    - Log serial de monitoramento da tensão da fonte
    - Alarme de falha se tensão da fonte ficar abaixo de 20V
*/


#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <avr/wdt.h>

// Inicialização LCD 20x4 I2C (endereço 0x27 ou 0x3F)
LiquidCrystal_I2C lcd(0x27, 20, 4);

// DS18B20
#define ONE_WIRE_BUS 10
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

// Entradas Digitais
#define FALHA1 A0      // E1 - Disjuntor caixa metálica
#define FALHA2 A1      // E2 - Disjuntor caixa prédio
#define BOIA1 A2       // E3 - Nível cheio caixa metálica
#define BOIA2 A3       // E4 - Nível meio caixa metálica
#define BOIA3 2        // E5 - Nível baixo caixa metálica
#define BOIA4 3        // E6 - Nível cheio caixa prédio
#define BOIA5 4        // E7 - Nível baixo caixa prédio
#define AUT_MAN 5      // E8 - Chave automático/manual
#define VOLTIMETRO A6  // EA1 - Entrada analógica voltímetro

// Saídas Digitais
#define LED1 6         // RL4 - Sinalização bomba1 CAIXA METAL
#define LED2 7         // RL5 - Sinalização bomba2 CAIXA PRÉDIO
#define VENTILADOR 8   // RL6 - Controle ventilador
#define FALHA_FONTE 9  // RL7 - Indicação falha fonte
#define SIRENE 11      // RL3 - Alarme falhas Sonoro
#define BOMBA2 12      // RL2 - Bomba caixa prédio
#define BOMBA1 13      // RL1 - Bomba caixa metálica

//Conversão unidades de Tempo
#define SEGUNDO  1000UL
#define MINUTO   (60UL * SEGUNDO)
#define HORA     (60UL * MINUTO)

// Variáveis de tempo (ajustáveis)
unsigned long tempoLigarBomba1    = 4 * SEGUNDO;
unsigned long tempoDesligarBomba1 = 3 * SEGUNDO;
unsigned long tempoMaxBomba1     = 10 * HORA;
unsigned long tempoLigarBomba2   = 4 * SEGUNDO;
unsigned long tempoDesligarBomba2= 4 * SEGUNDO;


// Temperaturas ventilador
float tempMaxVent = 35.0;
float tempMinVent = 29.0;

// Tensão mínima fonte
float tensaoMinima = 20.0;

// Controle de estados
bool bomba1Ligada = false;
bool bomba2Ligada = false;
bool ventiladorLigado = false;
bool falhaReservatorioVazio = false;
bool lcdFalhaReservatorio = false;
bool boia3Atingida = false;
unsigned long tempoInicialBoia3 = 0;
unsigned long tempoInicialBoia1 = 0;
unsigned long tempoInicialBoia4 = 0;
unsigned long tempoInicialBoia5 = 0;
unsigned long tempoLigadaBomba1 = 0;
bool contagemBoia3Ativa = false;
bool contagemBoia1Ativa = false;
bool contagemBoia4Ativa = false;
bool contagemBoia5Ativa = false;

// Controle display
unsigned long ultimaAtualizacaoTemp = 0;
unsigned long ultimaPiscada = 0;
bool estadoPiscada = false;

// Controle Alterna Sirene
//unsigned long ultimaAtualizacaoTemp = 0;
unsigned long ultimaAlterna = 0;
bool sireneAlterna = false;

// Controle de log de transição de estado (evita spam no Serial)
#define ESTADO_NORMAL        0
#define ESTADO_MANUAL        1
#define ESTADO_FALHA1        2
#define ESTADO_FALHA2        3
#define ESTADO_FALHA_FONTE   4
#define ESTADO_RESERV_VAZIO  5
int estadoAnterior = -1; // força log na primeira passagem do loop

// Caracteres customizados para barra de progresso e símbolo de grau
byte vazio[8] = {0b11111, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11111};
byte cheio[8] = {0b11111, 0b11111, 0b11111, 0b11111, 0b11111, 0b11111, 0b11111, 0b11111};
byte grau[8] = {0b00110, 0b01001, 0b01001, 0b00110, 0b00000, 0b00000, 0b00000, 0b00000};

void setup() {
  // Desabilita watchdog no início
  wdt_disable();
  
  Serial.begin(9600);
  
  // Configuração pinos entrada
  pinMode(FALHA1, INPUT_PULLUP);
  pinMode(FALHA2, INPUT_PULLUP);
  pinMode(BOIA1, INPUT_PULLUP);
  pinMode(BOIA2, INPUT_PULLUP);
  pinMode(BOIA3, INPUT_PULLUP);
  pinMode(BOIA4, INPUT_PULLUP);
  pinMode(BOIA5, INPUT_PULLUP);
  pinMode(AUT_MAN, INPUT_PULLUP);
  
  // Configuração pinos saída
  pinMode(BOMBA1, OUTPUT);
  pinMode(BOMBA2, OUTPUT);
  pinMode(SIRENE, OUTPUT);
  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(VENTILADOR, OUTPUT);
  pinMode(FALHA_FONTE, OUTPUT);
  
  // Estado inicial
  digitalWrite(BOMBA1, LOW);
  digitalWrite(BOMBA2, LOW);
  digitalWrite(SIRENE, LOW);
  digitalWrite(LED1, LOW);
  digitalWrite(LED2, LOW);
  digitalWrite(VENTILADOR, LOW);
  digitalWrite(FALHA_FONTE, LOW);
  
  // Inicializa LCD
  lcd.init();
  lcd.backlight();
  lcd.createChar(0, vazio);
  lcd.createChar(1, cheio);
  lcd.createChar(2, grau);
  
  // Inicializa sensor temperatura
  sensors.begin();

  lcd.setCursor(0,0);
  lcd.print("EletroneveMecatronic");
  lcd.setCursor(0,1);
  lcd.print("Automacao Especializ");
  lcd.setCursor(0,2);
  lcd.print(" Eng. Felix Bezerra ");
  lcd.setCursor(0,3);
  lcd.print("v1.0 - Rev3 Jun2026 ");
  delay(8000);
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("       FADESA        ");
  lcd.setCursor(0,1);
  lcd.print(" CONTROLE AUTOMATICO ");
  lcd.setCursor(0,2);
  lcd.print(" SISTEMAS DE BOMBAS  ");
  lcd.setCursor(0,3);
  lcd.print("    CAIXAS D'AGUA    ");
  delay(6000);
  lcd.clear();
  
  lcd.setCursor(0, 0);
  lcd.print("INICIALIZANDO...");
  delay(2000);
  lcd.clear();
  
  // Habilita watchdog (8 segundos)
  wdt_enable(WDTO_4S);
}

void loop() {
  wdt_reset(); // Reset watchdog
  
  // Leitura temperatura
  float temperatura = lerTemperatura();
  
  // Leitura tensão
  float tensao = lerTensao();
  Serial.print("Tensão: ");
  Serial.print(tensao);
  Serial.println("V");
  
  // Controle ventilador por temperatura
  controlarVentilador(temperatura);
  
  // Verificar falha de tensão
  bool falhaFonte = tensao < tensaoMinima;
  
  // Leitura dos sensores
  bool modoAuto = digitalRead(AUT_MAN) == HIGH;
  bool falha1 = digitalRead(FALHA1) == LOW;
  bool falha2 = digitalRead(FALHA2) == LOW;
  bool boia1 = digitalRead(BOIA1) == HIGH; // bóia NA nivel cheio
  bool boia2 = digitalRead(BOIA2) == HIGH; // bóia NA nivel meio
  bool boia3 = digitalRead(BOIA3) == HIGH; // bóia NA nivel baixo
  bool boia4 = digitalRead(BOIA4) == HIGH; // bóia NA nivel cheio
  bool boia5 = digitalRead(BOIA5) == LOW;

  static bool ultimaBoia4 = false;
  static bool ultimaBoia5 = false;

  if (boia4 != ultimaBoia4) {
    Serial.print("[LOG] BOIA4 mudou para ");
    Serial.println(boia4 ? "HIGH (NIVEL CHEIO)" : "LOW");
    ultimaBoia4 = boia4;
  }

  if (boia5 != ultimaBoia5) {
    Serial.print("[LOG] BOIA5 mudou para ");
    Serial.println(boia5 ? "HIGH (NIVEL BAIXO)" : "LOW");
    ultimaBoia5 = boia5;
  }  // bóia NF nivel baixo
  
  // Controle de piscada (500ms)
  if (millis() - ultimaPiscada >= 500) {
    estadoPiscada = !estadoPiscada;
    ultimaPiscada = millis();
  }

   // Controle de alterna sirene (500ms)
  if (millis() - ultimaAlterna >= 500) {
    sireneAlterna = !sireneAlterna;
    ultimaAlterna = millis();
  }
  
  // Controle falha fonte
  if (falhaFonte) {
    digitalWrite(FALHA_FONTE, estadoPiscada ? HIGH : LOW);
  } else {
    digitalWrite(FALHA_FONTE, LOW);
  }
  
  if (!modoAuto) {
    // Modo Manual
    if (estadoAnterior != ESTADO_MANUAL) {
      Serial.print("[LOG] MODO MANUAL ATIVADO | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_MANUAL;
    }
    desligarBombas();
    digitalWrite(SIRENE, LOW);
    mostrarDisplayModoManual(temperatura);
    // Atualizar LEDs
    digitalWrite(LED1, LOW);
    digitalWrite(LED2, LOW);

  } else if (falha1) {
    // Falha na Caixa 1
    if (estadoAnterior != ESTADO_FALHA1) {
      Serial.print("[LOG] FALHA1 DETECTADA (disjuntor caixa metalica) | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_FALHA1;
    }
    desligarBomba1();
    //digitalWrite(SIRENE, HIGH);
    if (sireneAlterna) digitalWrite(SIRENE, HIGH);
    else digitalWrite(SIRENE, LOW);

    if (estadoPiscada) digitalWrite(LED1, HIGH);
    else digitalWrite(LED1, LOW);
    mostrarDisplayFalha1(temperatura, boia1, boia2, boia4, boia5);
  } else if (falha2) {
    // Falha na Caixa 2
    if (estadoAnterior != ESTADO_FALHA2) {
      Serial.print("[LOG] FALHA2 DETECTADA (disjuntor caixa predio) | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_FALHA2;
    }
    desligarBomba2();
    //digitalWrite(SIRENE, HIGH);
    if (sireneAlterna) digitalWrite(SIRENE, HIGH);
    else digitalWrite(SIRENE, LOW);
    
    if (estadoPiscada) digitalWrite(LED2, HIGH);
    else digitalWrite(LED2, LOW);
    mostrarDisplayFalha2(temperatura, boia1, boia2, boia4, boia5);
  } else if (falhaFonte) {
    // Falha de tensão
    if (estadoAnterior != ESTADO_FALHA_FONTE) {
      Serial.print("[LOG] FALHA DE FONTE DETECTADA | tensao=");
      Serial.print(tensao);
      Serial.print("V | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_FALHA_FONTE;
    }
    mostrarDisplayFalhaTensao(temperatura);
  } else if (falhaReservatorioVazio) {
    if (estadoAnterior != ESTADO_RESERV_VAZIO) {
      Serial.print("[LOG] RESERVATORIO VAZIO - AGUARDANDO RESET | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_RESERV_VAZIO;
    }
    desligarBomba1();   // mantém Bomba2 operando normalmente

    // Continua controlando a caixa do prédio normalmente
    controlarBomba2(boia4, boia5);

    digitalWrite(SIRENE, HIGH);
    digitalWrite(LED1, LOW);
    digitalWrite(LED2, bomba2Ligada ? HIGH : LOW);
    mostrarDisplayReservatorioVazio();
  } else {
    // Modo Automático Normal
    if (estadoAnterior != ESTADO_NORMAL) {
      Serial.print("[LOG] MODO AUTOMATICO NORMAL | millis=");
      Serial.println(millis());
      estadoAnterior = ESTADO_NORMAL;
    }
    digitalWrite(SIRENE, LOW);
    
    // Controle Bomba 1 (Caixa Metálica)
    controlarBomba1(boia1, boia3);
    
    // Controle Bomba 2 (Caixa Prédio)
    controlarBomba2(boia4, boia5);
    
    // Atualizar LEDs
    digitalWrite(LED1, bomba1Ligada ? HIGH : LOW);
    digitalWrite(LED2, bomba2Ligada ? HIGH : LOW);
    
    // Mostrar display normal
    mostrarDisplayNormal(temperatura, boia1, boia2, boia4, boia5);
  }
  
  delay(100);
}

float lerTemperatura() {
  static unsigned long ultimaLeitura = 0;
  static float tempAtual = -999.0; // Indica sensor desconectado inicialmente
  
  if (millis() - ultimaLeitura >= 2000) {
    sensors.requestTemperatures();
    float temp = sensors.getTempCByIndex(0);
    if (temp != DEVICE_DISCONNECTED_C && temp > -50 && temp < 100) {
      tempAtual = temp;
    } else {
      tempAtual = -999.0; // Marca como erro de leitura
    }
    ultimaLeitura = millis();
  }
  
  return tempAtual;
}

float lerTensao() {
  int valorADC = analogRead(VOLTIMETRO);
  // Conversão: 0-1023 ADC = 0-5V entrada = 0-24V real
  float tensao = (valorADC / 1023.0) * 5.0 * (28.0 / 5.0);
  return tensao;
}

void controlarVentilador(float temp) {
  if (temp >= tempMaxVent && !ventiladorLigado) {
    digitalWrite(VENTILADOR, HIGH);
    ventiladorLigado = true;
    Serial.print("[LOG] VENTILADOR LIGADO | temp=");
    Serial.print(temp);
    Serial.print("C | millis=");
    Serial.println(millis());
  } else if (temp <= tempMinVent && ventiladorLigado) {
    digitalWrite(VENTILADOR, LOW);
    ventiladorLigado = false;
    Serial.print("[LOG] VENTILADOR DESLIGADO | temp=");
    Serial.print(temp);
    Serial.print("C | millis=");
    Serial.println(millis());
  }
}

void controlarBomba1(bool boia1, bool boia3) {
  if (falhaReservatorioVazio) {
    desligarBomba1();
    return;
  }

  // Lógica para ligar bomba1
  if (!bomba1Ligada) {
    // Liga quando a caixa está abaixo da bóia mínima (BOIA3 = LOW)
    if (!boia3) {
      if (!contagemBoia3Ativa) {
        tempoInicialBoia3 = millis();
        contagemBoia3Ativa = true;
      } else if (millis() - tempoInicialBoia3 >= tempoLigarBomba1) {
        digitalWrite(BOMBA1, HIGH);
        bomba1Ligada = true;
        tempoLigadaBomba1 = millis();
        // Reinicia o rastreamento de Boia3 a CADA novo ciclo de acionamento,
        // para que o tempoMaxBomba1 nunca fique "travado" por um atuar/desatuar
        // de Boia3 ocorrido em um ciclo anterior.
        boia3Atingida = false;
        contagemBoia3Ativa = false;

        Serial.print("[LOG] BOMBA1 LIGADA | millis=");
        Serial.println(millis());
      }
    } else {
      contagemBoia3Ativa = false;
    }
  }

  // Lógica para desligar bomba1 — checagens independentes, nenhuma delas
  // usa "return" antecipado, garantindo que ambas sejam sempre avaliadas
  // enquanto a bomba estiver ligada.
  if (bomba1Ligada) {

    // Supervisão contínua da BOIA3.
    // Sempre que BOIA3 ficar LOW inicia a contagem.
    // Se voltar HIGH, reinicia a contagem.
    if (!boia3) {
      if (!boia3Atingida) {
        boia3Atingida = true;
        tempoLigadaBomba1 = millis();
      }

      if (millis() - tempoLigadaBomba1 >= tempoMaxBomba1) {
        falhaReservatorioVazio = true;
        Serial.print("[LOG] FALHA RESERVATORIO VAZIO (CX1) | BOIA3 permaneceu LOW | millis=");
        Serial.println(millis());
        desligarBomba1();
        return;
      }
    } else {
      boia3Atingida = false;
    }

    bool desligouPorTempo = false;

    // Verificar nível cheio (Boia1) — sempre avaliado se a bomba ainda
    // estiver ligada neste ciclo (não é pulado pelo desligamento por tempo)
    if (!desligouPorTempo) {
      if (boia1) {
        if (!contagemBoia1Ativa) {
          tempoInicialBoia1 = millis();
          contagemBoia1Ativa = true;
        } else if (millis() - tempoInicialBoia1 >= tempoDesligarBomba1) {
          Serial.print("[LOG] BOMBA1 DESLIGADA por BOIA1 (nivel cheio CX1) | millis=");
          Serial.println(millis());
          desligarBomba1();
        }
      } else {
        contagemBoia1Ativa = false;
      }
    }
  }
}

void controlarBomba2(bool boia4, bool boia5) {
  // Lógica para desligar bomba2
  if (bomba2Ligada) {
    if (boia4) {
      if (!contagemBoia4Ativa) {
        tempoInicialBoia4 = millis();
        contagemBoia4Ativa = true;
      } else if (millis() - tempoInicialBoia4 >= tempoDesligarBomba2) {
        Serial.println("=================================");
          Serial.println("[LOG] DESLIGANDO BOMBA2");
          Serial.print("BOIA4 = ");
          Serial.println(boia4);
          Serial.print("BOIA5 = ");
          Serial.println(boia5);
          Serial.print("millis = ");
          Serial.println(millis());
          Serial.println("=================================");
          Serial.print("[LOG] BOMBA2 DESLIGADA por BOIA4 (nivel cheio CX2) | millis=");
        Serial.println(millis());
        desligarBomba2();
      }
    } else {
      contagemBoia4Ativa = false;
    }
  }
  
  // Lógica para ligar bomba2
  if (!bomba2Ligada) {
    if (boia5) {
      if (!contagemBoia5Ativa) {
        tempoInicialBoia5 = millis();
        contagemBoia5Ativa = true;
      } else if (millis() - tempoInicialBoia5 >= tempoLigarBomba2) {
        digitalWrite(BOMBA2, HIGH);
        bomba2Ligada = true;
        contagemBoia5Ativa = false;
        Serial.print("[LOG] BOMBA2 LIGADA | millis=");
        Serial.println(millis());
      }
    } else {
      contagemBoia5Ativa = false;
    }
  }
}

void desligarBomba1() {
  if (bomba1Ligada) {
    Serial.print("[LOG] BOMBA1 -> OFF (comando geral) | millis=");
    Serial.println(millis());
  }
  digitalWrite(BOMBA1, LOW);
  bomba1Ligada = false;
  contagemBoia1Ativa = false;
  contagemBoia3Ativa = false;
}

void desligarBomba2() {
  if (bomba2Ligada) {
    Serial.print("[LOG] BOMBA2 -> OFF (comando geral) | millis=");
    Serial.println(millis());
  }
  digitalWrite(BOMBA2, LOW);
  bomba2Ligada = false;
  contagemBoia4Ativa = false;
  contagemBoia5Ativa = false;
}

void desligarBombas() {
  desligarBomba1();
  desligarBomba2();
}

void desenharBarraProgresso(int linha, int coluna, int nivel, bool piscar) {
  lcd.setCursor(coluna, linha);
  
  if (piscar && !estadoPiscada) {
    for (int i = 0; i < 10; i++) {
      lcd.print(" ");
    }
    return;
  }
  
  for (int i = 0; i < 10; i++) {
    if (i < nivel) {
      lcd.write(1); // Cheio
    } else {
      lcd.write(0); // Vazio
    }
  }
}

int calcularNivelCX1(bool boia1, bool boia2) {
  if (boia1) return 10;      // Cheio
  else if (boia2) return 5;  // Meio
  else return 2;             // Baixo
}

int calcularNivelCX2(bool boia4, bool boia5) {
  if (boia4) return 10;      // Cheio
  else if (!boia5) return 5; // Meio
  else return 2;             // Baixo
}

void mostrarDisplayNormal(float temp, bool boia1, bool boia2, bool boia4, bool boia5) {
  lcd.setCursor(0, 0);
  lcd.print("CONTROLE DAS CAIXAS ");
  
  lcd.setCursor(0, 1);
  lcd.print("SISTEMA OK     ");
  lcd.setCursor(15, 1);
  if (temp == -999.0) {
    lcd.print("--");
    lcd.write(2);
    lcd.print("C");
  } else {
    if (temp < 10) lcd.print(" ");
    lcd.print((int)temp);
    lcd.write(2);
    lcd.print("C");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("CX1:");
  int nivelCX1 = calcularNivelCX1(boia1, boia2);
  desenharBarraProgresso(2, 4, nivelCX1, false);
  
  lcd.setCursor(0, 3);
  lcd.print("CX2:");
  int nivelCX2 = calcularNivelCX2(boia4, boia5);
  desenharBarraProgresso(3, 4, nivelCX2, false);
  
  // Mostrar tensão
  float tensao = lerTensao();
  //lcd.setCursor(14, 2);
  //lcd.print("Fonte");
  lcd.setCursor(14, 3);
  lcd.print(tensao, 1);
  lcd.print("V ");
}

void mostrarDisplayModoManual(float temp) {
  lcd.setCursor(0, 0);
  lcd.print("CONTROLE DAS CAIXAS ");
  
  lcd.setCursor(0, 1);
  lcd.print("MODO MANUAL    ");
  lcd.setCursor(15, 1);
  if (temp == -999.0) {
    lcd.print("--");
    lcd.write(2);
    lcd.print("C");
  } else {
    if (temp < 10) lcd.print(" ");
    lcd.print((int)temp);
    lcd.write(2);
    lcd.print("C");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("CX1:");
  desenharBarraProgresso(2, 4, 5, true);
  
  lcd.setCursor(0, 3);
  lcd.print("CX2:");
  desenharBarraProgresso(3, 4, 5, true);
  
  // Mostrar tensão
  float tensao = lerTensao();
  //lcd.setCursor(14, 2);
  //lcd.print("Fonte");
  lcd.setCursor(14, 3);
  lcd.print(tensao, 1);
  lcd.print("V ");
}

void mostrarDisplayFalha1(float temp, bool boia1, bool boia2, bool boia4, bool boia5) {
  lcd.setCursor(0, 0);
  lcd.print("CONTROLE DAS CAIXAS ");
  
  lcd.setCursor(0, 1);
  lcd.print("**Falha CX1**  ");
  lcd.setCursor(15, 1);
  if (temp == -999.0) {
    lcd.print("--");
    lcd.write(2);
    lcd.print("C");
  } else {
    if (temp < 10) lcd.print(" ");
    lcd.print((int)temp);
    lcd.write(2);
    lcd.print("C");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("CX1:");
  desenharBarraProgresso(2, 4, 5, true);
  
  lcd.setCursor(0, 3);
  lcd.print("CX2:");
  int nivelCX2 = calcularNivelCX2(boia4, boia5);
  desenharBarraProgresso(3, 4, nivelCX2, false);
  
  // Mostrar tensão
  float tensao = lerTensao();
  //lcd.setCursor(14, 2);
  //lcd.print("Fonte");
  lcd.setCursor(14, 3);
  lcd.print(tensao, 1);
  lcd.print("V ");
}

void mostrarDisplayFalha2(float temp, bool boia1, bool boia2, bool boia4, bool boia5) {
  lcd.setCursor(0, 0);
  lcd.print("CONTROLE DAS CAIXAS ");
  
  lcd.setCursor(0, 1);
  lcd.print("**Falha CX2**  ");
  lcd.setCursor(15, 1);
  if (temp == -999.0) {
    lcd.print("--");
    lcd.write(2);
    lcd.print("C");
  } else {
    if (temp < 10) lcd.print(" ");
    lcd.print((int)temp);
    lcd.write(2);
    lcd.print("C");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("CX1:");
  int nivelCX1 = calcularNivelCX1(boia1, boia2);
  desenharBarraProgresso(2, 4, nivelCX1, false);
  
  lcd.setCursor(0, 3);
  lcd.print("CX2:");
  desenharBarraProgresso(3, 4, 5, true);
  
  // Mostrar tensão
  float tensao = lerTensao();
  //lcd.setCursor(14, 2);
  //lcd.print("Fonte");
  lcd.setCursor(14, 3);
  lcd.print(tensao, 1);
  lcd.print("V ");
}

void mostrarDisplayFalhaTensao(float temp) {
  lcd.setCursor(0, 0);
  lcd.print("CONTROLE DAS CAIXAS ");
  
  lcd.setCursor(0, 1);
  lcd.print("  **AVARIA FONTE**  ");
  //lcd.setCursor(15, 1);
  if (temp == -999.0) {
    lcd.print("--");
    lcd.write(2);
    lcd.print("C");
  } else {
    if (temp < 10) lcd.print(" ");
    lcd.print((int)temp);
    lcd.write(2);
    lcd.print("C");
  }
  
  lcd.setCursor(0, 2);
  lcd.print("CX1:");
  desenharBarraProgresso(2, 4, 5, true);
  
  lcd.setCursor(0, 3);
  lcd.print("CX2:");
  desenharBarraProgresso(3, 4, 5, true);
  
  // Mostrar tensão
  //float tensao = lerTensao();
  //lcd.setCursor(14, 2);
  //lcd.print("Fonte");
  //lcd.setCursor(14, 3);
  //lcd.print(tensao, 1);
  //lcd.print("V");
}

void mostrarDisplayReservatorioVazio() {

  {
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print(" ***RESERV VAZIO*** ");

    lcd.setCursor(0, 1);
    lcd.print("  Aguardando RESET  ");

    lcd.setCursor(0, 2);
    lcd.print(" ***TEMPO BOMBA***  ");

    lcd.setCursor(0, 3);
    lcd.print(" >>>LIGADA ALTO<<<  ");


  }
}
