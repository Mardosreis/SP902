/*
Codigo para recibir y decodificar las tramas recibidas de los sensores de temperatura de los 
neumáticos. El código usa la librería FlexCAN_T4 para implementar el bus CAN sobre el cual
se envían las tramas. Una vez decodificadas, las temperaturas se imprimen por puerto serial.
*/

#include <FlexCAN_T4.h>

// Usa CAN1 del Teensy 4.1 (pines 22 = TX, 23 = RX), a través de un transceptor externo de 3.3V

FlexCAN_T4<CAN1, RX_SIZE_256, TX_SIZE_16> canBus;

const uint32_t CAN_BITRATE = 1000000; // bitrate de 1 Mbit/s
const uint32_t PERIODO_MS = 40;  // período de trabajo de 40 ms (25 Hz)

// IDs neumáticos
const uint32_t CAN_ID_NEUMATICO_DI = 0x3F0;  // Delantera izquierda
const uint32_t CAN_ID_NEUMATICO_DD = 0x3F4;  // Delantera derecha
const uint32_t CAN_ID_NEUMATICO_TI = 0x3F8;  // Trasera izquierda
const uint32_t CAN_ID_NEUMATICO_TD = 0x3FC;  // Trasera derecha

// Declaración de variables
float estadoNeumaticos[4] = {NAN, NAN, NAN, NAN};
const char* neumaticoCampos[4] = {"DI", "DD", "TI", "TD"};
enum Neumatico { DI, DD, TI, TD };
uint32_t tAnt = 0;

// funciones auxiliares

// función para imprimir las tramas que llegan
/*void sinfferCAN(const CAN_message_t &msg) {
  Serial.printf("ID: 0x%03X  Len: %d  Datos: ", msg.id, msg.len);
  for (uint8_t i = 0; i < msg.len; i++) {
    Serial.printf("%02X ", msg.buf[i]);
  }
  Serial.println();
}*/

float decoderNeumaticos(const CAN_message_t &msg) {
  // Si un frame es demasiado corto se descarta y se continúa con los otros
  if (msg.len < 2) {
    return NAN;
  }
  
  // Las 4 ruedas usan el mismo payload (2 bytes big-endian, escala 0.1 °C);
  uint8_t byte1 = msg.buf[0]; // byte más significativo
  uint8_t byte2 = msg.buf[1]; // 2do byte más significativo

  // Se calcula la temperatura shifteando los bits del byte más significativo y sumándolo con el otro
  // Luego se divide todo por 10 para recuperar la temperatura en °C
  return ((byte1<<8) + byte2)/10.0;
}

void imprimirValores() {
  for (uint8_t i = 0; i < 4; i++) {
    Serial.printf("Temp. %s: %.1f °C", neumaticoCampos[i], estadoNeumaticos[i]);
    Serial.println();
  }
  Serial.println();
}

void callback(const CAN_message_t &msg) {
  switch (msg.id) {
    case CAN_ID_NEUMATICO_DI:
      float dato = decoderNeumaticos(msg);
      if (dato != NAN) {
        estadoNeumaticos[DI] = dato;   // se guarda la temperatura en el array en la posición del neumático correspondiente  
      }
      break;
    case CAN_ID_NEUMATICO_DD:
      float dato = decoderNeumaticos(msg);
      if (dato != NAN) {
        estadoNeumaticos[DD] = dato;
      }
      break;
    case CAN_ID_NEUMATICO_TI:
      float dato = decoderNeumaticos(msg);
      if (dato != NAN) {
        estadoNeumaticos[TI] = dato;
      }
      break;
    case CAN_ID_NEUMATICO_TD:
      float dato = decoderNeumaticos(msg);
      if (dato != NAN) {
        estadoNeumaticos[TD] = dato;
      }
      break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000); // Le da tiempo a la PC de abrir el monitor serie

  canBus.begin();
  canBus.setBaudRate(CAN_BITRATE);
  canBus.enableFIFO();
  canBus.enableFIFOInterrupt();
  canBus.onReceive(FIFO, callback);

  Serial.println("[CAN] Escuchando el bus...");
  Serial.printf("[CAN] Bitrate configurado: %lu\n", CAN_BITRATE);
}

void loop() {
  canBus.events(); // Procesa las tramas recibidas por interrupción
  if (millis() - tAnt > PERIODO_MS) {
    tAnt = millis();
    imprimirValores();
  }
}
