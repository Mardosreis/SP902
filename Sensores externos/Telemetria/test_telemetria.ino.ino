 /* ==============================================================================
   TEST TELEMETRIA LoRa (DX-LR31-433T22S) - Teensy 4.1
   ==============================================================================
   Conexiones según esquemático KiCad (OJO: usar el número de PIN DIGITAL de
   Teensy, NO el número de pad físico del símbolo U1):
     - Serial2 TX  (Digital 8  / Pad 10)  ---> RXD (Pin 7 del DX-LR31)
     - Serial2 RX  (Digital 7  / Pad 9)   <--- TXD (Pin 8 del DX-LR31)
     - LORA_M0     (Digital 2  / Pad 4)   ---> M0  (Pin 5 del DX-LR31)
     - LORA_M1     (Digital 3  / Pad 5)   ---> M1  (Pin 6 del DX-LR31)
     - LORA_AUX    (Digital 4  / Pad 6)   <--- AUX (Pin 9 del DX-LR31)
     - LORA_RST    (Digital 5  / Pad 7)   ---> RST (Pin 12 del DX-LR31)
     - VIN (Pin 10) a +5V estable con capacitores 100nF + 10uF/47uF a GND.
   ============================================================================== */

#include <Arduino.h>

// ----------------- CONFIGURACION DE PINES (Arduino/Teensy) --------------------
const uint8_t PIN_LORA_M0  = 2;
const uint8_t PIN_LORA_M1  = 3;
const uint8_t PIN_LORA_AUX = 4;
const uint8_t PIN_LORA_RST = 5;

// ----------------- CONFIGURACION DE VELOCIDAD ---------------------------------
// De fábrica el DX-LR31 viene en 9600 bps. Cuando lo pases a AT+BAUD7,
// cambiá este valor a 115200 y volvé a subir el código.
const uint32_t LORA_BAUDRATE = 9600;
const uint32_t USB_BAUDRATE  = 115200;

// ----------------- ESTRUCTURA DE PAQUETE BINARIO ------------------------------
// __attribute__((packed)) evita que el compilador agregue bytes de relleno
struct __attribute__((packed)) TramaTelemetria {
    uint8_t  header1;       // 0xAA (sincronismo)
    uint8_t  header2;       // 0x55 (sincronismo)
    uint32_t timestamp_ms;  // Tiempo en ms desde el arranque
    uint16_t rpm;           // Ej: 0 - 15000 RPM
    uint16_t freno_del;     // Presión freno delantero (ej. bar * 10)
    uint16_t freno_tras;    // Presión freno trasero (ej. bar * 10)
    int16_t  temp_agua;     // °C * 10 (ej. 925 = 92.5 °C)
    uint8_t  marcha;        // 0 = N, 1..6 = marchas
    uint8_t  checksum;      // XOR simple de todos los bytes anteriores
};

// ----------------- VARIABLES DE ESTADO ----------------------------------------
bool modoTelemetria = false;          // Arranca en modo puente (AT) por seguridad
uint32_t ultimoEnvioMs = 0;
const uint32_t INTERVALO_ENVIO_MS = 100; // 10 Hz
uint16_t simRpm = 1500;

// ----------------- FUNCIONES AUXILIARES ---------------------------------------
uint8_t calcularChecksum(const uint8_t *data, size_t len) {
    uint8_t chk = 0;
    for (size_t i = 0; i < len; i++) {
        chk ^= data[i];
    }
    return chk;
}

void resetearModuloLoRa() {
    digitalWrite(PIN_LORA_RST, LOW);
    delay(50);
    digitalWrite(PIN_LORA_RST, HIGH);
    delay(200);
}

void enviarTramaPrueba() {
    // Si AUX está en HIGH, el módulo está ocupado transmitiendo o recibiendo
    if (digitalRead(PIN_LORA_AUX) == HIGH) {
        return;
    }

    TramaTelemetria trama;
    trama.header1      = 0xAA;
    trama.header2      = 0x55;
    trama.timestamp_ms = millis();
    trama.rpm          = simRpm;
    trama.freno_del    = 125;  // 12.5 bar simulado
    trama.freno_tras   = 80;   // 8.0 bar simulado
    trama.temp_agua    = 885;  // 88.5 °C simulado
    trama.marcha       = 2;

    // Calcular checksum excluyendo el último byte (el propio checksum)
    trama.checksum = calcularChecksum((uint8_t *)&trama, sizeof(trama) - 1);

    // Enviar bytes crudos por Serial2 hacia el DX-LR31
    Serial2.write((uint8_t *)&trama, sizeof(trama));

    // Mostrar resumen legible por USB para depurar
    Serial.printf("[TX] t=%lu ms | RPM=%u | Bytes=%u | CHK=0x%02X\n",
                  trama.timestamp_ms, trama.rpm, sizeof(trama), trama.checksum);

    // Variar RPM para ver datos dinámicos en la recepción
    simRpm += 250;
    if (simRpm > 11000) simRpm = 1500;
}

// ----------------- SETUP ------------------------------------------------------
void setup() {
    Serial.begin(USB_BAUDRATE);
    delay(1000); // Tiempo para abrir el monitor serie en la PC

    pinMode(PIN_LORA_M0, OUTPUT);
    pinMode(PIN_LORA_M1, OUTPUT);
    pinMode(PIN_LORA_RST, OUTPUT);
    pinMode(PIN_LORA_AUX, INPUT);

    // Modo Alta Eficiencia (si AT+SWITCH=1 está activo en el módulo)
    digitalWrite(PIN_LORA_M0, LOW);
    digitalWrite(PIN_LORA_M1, LOW);
    digitalWrite(PIN_LORA_RST, HIGH);

    Serial2.begin(LORA_BAUDRATE);
    resetearModuloLoRa();

    Serial.println("====================================================");
    Serial.println("  TEST DX-LR31-433T22S + TEENSY 4.1 (Serial2)");
    Serial.printf("  Baudrate LoRa: %lu bps\n", LORA_BAUDRATE);
    Serial.println("  Comandos locales por Monitor Serie:");
    Serial.println("    #TELEM  -> Activa envio simulado a 10 Hz");
    Serial.println("    #BRIDGE -> Vuelve a modo puente (comandos AT)");
    Serial.println("    #RESET  -> Pulso de reset al modulo LoRa");
    Serial.println("====================================================");
}

// ----------------- LOOP -------------------------------------------------------
void loop() {
    // 1. Reenviar todo lo que llega desde el módulo LoRa hacia la PC
    while (Serial2.available()) {
        int b = Serial2.read();
        Serial.write(b);
    }

    // 2. Leer lo que escribís en la PC
    if (Serial.available()) {
        String entrada = Serial.readStringUntil('\n');
        entrada.trim(); // Quita \r o espacios sobrantes

        if (entrada == "#TELEM") {
            modoTelemetria = true;
            Serial.println("[MODO] Enviando tramas binarias de prueba a 10 Hz...");
        } else if (entrada == "#BRIDGE") {
            modoTelemetria = false;
            Serial.println("[MODO] Puente serie activo (podes enviar +++, AT, etc.)");
        } else if (entrada == "#RESET") {
            resetearModuloLoRa();
            Serial.println("[RST] Modulo reiniciado.");
        } else if (!modoTelemetria && entrada.length() > 0) {
            // Reenviar comando AT terminado en \r\n (CR+LF)
            Serial2.print(entrada);
            Serial2.print("\r\n");
        }
    }

    // 3. Si está en modo telemetría, enviar paquete de forma no bloqueante
    if (modoTelemetria && (millis() - ultimoEnvioMs >= INTERVALO_ENVIO_MS)) {
        ultimoEnvioMs = millis();
        enviarTramaPrueba();
    }
}void setup() {
  // put your setup code here, to run once:

}

void loop() {
  // put your main code here, to run repeatedly:

}
