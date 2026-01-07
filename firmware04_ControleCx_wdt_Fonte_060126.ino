/*
  FADESA
  SISTEMA DE MONITORAMENTO E CONTROLE DE ABASTECIMENTO DE ÁGUA DE DUAS CAIXAS D'ÁGUA
  Autor: Eng. Felix Bezerra
  Data: 06/01/2026
  Placa: CLP KONTRONIK
  ATUALIZAÇÃO: 07/01/2026 - Criado alternação em millis da sirene, e ao mudar para manual desligar as bombas;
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

// Variáveis de tempo (ajustáveis)
unsigned long tempoLigarBomba1 = 4000;      // 4s
unsigned long tempoDesligarBomba1 = 3000;   // 3s
unsigned long tempoMaxBomba1 = 3600000;     // 1 hora (60min) 3600000ms
unsigned long tempoLigarBomba2 = 4000;      // 4s
unsigned long tempoDesligarBomba2 = 4000;   // 4s

// Temperaturas ventilador
float tempMaxVent = 35.0;
float tempMinVent = 29.0;

// Tensão mínima fonte
float tensaoMinima = 20.0;

// Controle de estados
bool bomba1Ligada = false;
bool bomba2Ligada = false;
bool ventiladorLigado = false;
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
  lcd.print("v1.0 - Rev1 Jan2026 ");
  delay(8000);
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("        FADESA       ");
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
  bool boia1 = digitalRead(BOIA1) == HIGH;
  bool boia2 = digitalRead(BOIA2) == HIGH;
  bool boia3 = digitalRead(BOIA3) == LOW;
  bool boia4 = digitalRead(BOIA4) == HIGH;
  bool boia5 = digitalRead(BOIA5) == LOW;
  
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
    desligarBombas();
    digitalWrite(SIRENE, LOW);
    mostrarDisplayModoManual(temperatura);
    // Atualizar LEDs
    digitalWrite(LED1, LOW);
    digitalWrite(LED2, LOW);

  } else if (falha1) {
    // Falha na Caixa 1
    desligarBomba1();
    //digitalWrite(SIRENE, HIGH);
    if (sireneAlterna) digitalWrite(SIRENE, HIGH);
    else digitalWrite(SIRENE, LOW);

    if (estadoPiscada) digitalWrite(LED1, HIGH);
    else digitalWrite(LED1, LOW);
    mostrarDisplayFalha1(temperatura, boia1, boia2, boia4, boia5);
  } else if (falha2) {
    // Falha na Caixa 2
    desligarBomba2();
    //digitalWrite(SIRENE, HIGH);
    if (sireneAlterna) digitalWrite(SIRENE, HIGH);
    else digitalWrite(SIRENE, LOW);
    
    if (estadoPiscada) digitalWrite(LED2, HIGH);
    else digitalWrite(LED2, LOW);
    mostrarDisplayFalha2(temperatura, boia1, boia2, boia4, boia5);
  } else if (falhaFonte) {
    // Falha de tensão
    mostrarDisplayFalhaTensao(temperatura);
  } else {
    // Modo Automático Normal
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
  } else if (temp <= tempMinVent && ventiladorLigado) {
    digitalWrite(VENTILADOR, LOW);
    ventiladorLigado = false;
  }
}

void controlarBomba1(bool boia1, bool boia3) {
  // Lógica para ligar bomba1
  if (!bomba1Ligada) {
    if (boia3) {
      if (!contagemBoia3Ativa) {
        tempoInicialBoia3 = millis();
        contagemBoia3Ativa = true;
      } else if (millis() - tempoInicialBoia3 >= tempoLigarBomba1) {
        digitalWrite(BOMBA1, HIGH);
        bomba1Ligada = true;
        tempoLigadaBomba1 = millis();
        contagemBoia3Ativa = false;
      }
    } else {
      contagemBoia3Ativa = false;
    }
  }
  
  // Lógica para desligar bomba1
  if (bomba1Ligada) {
    // Verificar timeout de 1 hora
    if (millis() - tempoLigadaBomba1 >= tempoMaxBomba1) {
      desligarBomba1();
      return;
    }
    
    // Verificar nível cheio
    if (boia1) {
      if (!contagemBoia1Ativa) {
        tempoInicialBoia1 = millis();
        contagemBoia1Ativa = true;
      } else if (millis() - tempoInicialBoia1 >= tempoDesligarBomba1) {
        desligarBomba1();
      }
    } else {
      contagemBoia1Ativa = false;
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
      }
    } else {
      contagemBoia5Ativa = false;
    }
  }
}

void desligarBomba1() {
  digitalWrite(BOMBA1, LOW);
  bomba1Ligada = false;
  contagemBoia1Ativa = false;
  contagemBoia3Ativa = false;
}

void desligarBomba2() {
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