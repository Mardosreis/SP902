
#include <Arduino.h>
#include <USBHost_t36.h>

/* ==============================================================================
   1. CONFIGURACIÓN USB HOST
   ============================================================================== */

USBHost myusb;
USBHub hub1(myusb);
USBSerial ecuSerial(myusb);

/* ==============================================================================
   2. CONFIGURACIÓN DE LOS EXTENSÓMETROS
   ============================================================================== */

const int PIN_SENSOR_1 = A0;
const int PIN_SENSOR_2 = A17;
const int PIN_SENSOR_3 = A16;

float valor_filtrado_1 = 0.0;
float valor_filtrado_2 = 0.0;
float valor_filtrado_3 = 0.0;

const float SUAVIZADO = 0.1;

int lectura_cruda_1 = 0;
int lectura_cruda_2 = 0;
int lectura_cruda_3 = 0;

bool alerta_tope_1 = false;
bool alerta_tope_2 = false;
bool alerta_tope_3 = false;

/* ==============================================================================
   3. PARÁMETROS DE COMUNICACIÓN ECU
   ============================================================================== */

const uint32_t ECU_BAUDRATE = 115200;
const unsigned long ECU_PERIODO_MS = 40;
const unsigned long ECU_OK_TIMEOUT_MS = 1000;
const unsigned long ECU_RESYNC_TIMEOUT_MS = 2000;
const unsigned long DEBUG_PERIODO_MS = 200;

const int ECU_BUFFER_MAX = 2048;

uint8_t buffer[ECU_BUFFER_MAX];
int bufIndex = 0;

/* ==============================================================================
   4. MÁQUINA DE ESTADOS ECU
   ============================================================================== */

enum EstadoECU {
    ECU_DESCONECTADA,
    ECU_HANDSHAKE,
    ECU_ACTIVA
};

EstadoECU estadoEcu = ECU_DESCONECTADA;

unsigned long tHandshake = 0;

/* ==============================================================================
   5. VARIABLES DE ESTADO Y CRONÓMETROS
   ============================================================================== */

bool ecuOk = false;
bool huboFrame = false;

unsigned long ultimoPedido = 0;
unsigned long ultimoFrameOk = 0;
unsigned long ultimoResync = 0;
unsigned long ultimoDebug = 0;

/* ==============================================================================
   6. CONTADORES DE DIAGNÓSTICO
   ============================================================================== */

uint32_t framesOk = 0;
uint32_t framesRechazados = 0;
uint32_t framesOtros = 0;
uint32_t lastFramesOk = 0;

/* ==============================================================================
   7. DATOS DE TELEMETRÍA ECU
   ============================================================================== */

int16_t rpm = 0;
float tps = 0.0;
float afr = 0.0;
float temp_refrigerante = 0.0;
float temp_aire = 0.0;
float bateria_v = 0.0;

/* ==============================================================================
   8. TAREA DE LECTURA DE EXTENSÓMETROS
   ============================================================================== */

void tareaExtensometros() {

    // Lecturas crudas
    lectura_cruda_1 = analogRead(PIN_SENSOR_1);
    lectura_cruda_2 = analogRead(PIN_SENSOR_2);
    lectura_cruda_3 = analogRead(PIN_SENSOR_3);

    // Filtro exponencial
    valor_filtrado_1 =
        (lectura_cruda_1 * SUAVIZADO) +
        (valor_filtrado_1 * (1.0 - SUAVIZADO));

    valor_filtrado_2 =
        (lectura_cruda_2 * SUAVIZADO) +
        (valor_filtrado_2 * (1.0 - SUAVIZADO));

    valor_filtrado_3 =
        (lectura_cruda_3 * SUAVIZADO) +
        (valor_filtrado_3 * (1.0 - SUAVIZADO));

    // Detección de valores en los topes del ADC
    alerta_tope_1 =
        (lectura_cruda_1 <= 1 || lectura_cruda_1 >= 4094);

    alerta_tope_2 =
        (lectura_cruda_2 <= 1 || lectura_cruda_2 >= 4094);

    alerta_tope_3 =
        (lectura_cruda_3 <= 1 || lectura_cruda_3 >= 4094);
}

/* ==============================================================================
   9. ENVÍO DE PEDIDOS A LA ECU
   ============================================================================== */

void enviarPedido(uint8_t cmd1, uint8_t cmd2, uint8_t cmd3) {

    uint8_t base[] = {
        0xFF, 0x7F, cmd1, cmd2, cmd3, 10, 0x7F, 0xFF
    };

    uint32_t chk = 0;

    for (int i = 0; i < 8; i++) {
        chk += base[i];
    }

    uint8_t trama[12] = {
        0xFF, 0x7F, cmd1, cmd2,
        (uint8_t)(chk & 0xFF),
        (uint8_t)((chk >> 8) & 0xFF),
        (uint8_t)((chk >> 16) & 0xFF),
        (uint8_t)((chk >> 24) & 0xFF),
        cmd3, 10,
        0x7F, 0xFF
    };

    if (ecuSerial) {
        ecuSerial.write(trama, 12);
    }
}

/* ==============================================================================
   10. DECODIFICACIÓN DE TRAMAS ECU
   ============================================================================== */

void decodificarTrama(int ini, int fin) {

    int trama_len = (fin + 2) - ini;

    if (trama_len >= 36) {

        if (buffer[ini + 2] == 180) {

            int16_t tmp_rpm =
                (int16_t)((buffer[ini + 18] << 8) |
                           buffer[ini + 19]);

            float tmp_bateria =
                (int16_t)((buffer[ini + 32] << 8) |
                           buffer[ini + 33]) / 100.0;

            if (tmp_rpm >= 0 &&
                tmp_rpm < 18000 &&
                tmp_bateria >= 5.0 &&
                tmp_bateria <= 20.0) {

                rpm = tmp_rpm;
                bateria_v = tmp_bateria;

                afr = buffer[ini + 20] / 10.0;

                tps =
                    (int16_t)((buffer[ini + 24] << 8) |
                               buffer[ini + 25]) / 10.0;

                temp_refrigerante =
                    (int16_t)((buffer[ini + 28] << 8) |
                               buffer[ini + 29]) / 10.0;

                temp_aire =
                    (int16_t)((buffer[ini + 30] << 8) |
                               buffer[ini + 31]) / 10.0;

                ultimoFrameOk = millis();
                huboFrame = true;
                framesOk++;

            } else {
                framesRechazados++;
            }

        } else {
            framesOtros++;
        }
    }
}

/* ==============================================================================
   11. PROCESAMIENTO DEL BUFFER USB
   ============================================================================== */

void procesarBuffer() {

    while (bufIndex >= 36) {

        int ini = -1;

        // Buscar inicio
        for (int i = 0; i < bufIndex - 1; i++) {

            if (buffer[i] == 0xFF &&
                buffer[i + 1] == 0x7F) {

                ini = i;
                break;
            }
        }

        if (ini == -1) {

            if (buffer[bufIndex - 1] == 0xFF) {
                buffer[0] = 0xFF;
                bufIndex = 1;
            } else {
                bufIndex = 0;
            }

            return;
        }

        // Alinear buffer
        if (ini > 0) {

            memmove(buffer, buffer + ini, bufIndex - ini);

            bufIndex -= ini;
            ini = 0;
        }

        // Buscar final
        int start_search = 34;

        if (start_search > bufIndex - 2) {
            return;
        }

        int fin = -1;

        for (int i = start_search; i < bufIndex - 1; i++) {

            if (buffer[i] == 0x7F &&
                buffer[i + 1] == 0xFF) {

                fin = i;
                break;
            }
        }

        if (fin == -1) {
            return;
        }

        // Decodificar
        decodificarTrama(0, fin);

        // Eliminar trama procesada
        memmove(buffer, buffer + fin + 2, bufIndex - (fin + 2));

        bufIndex -= (fin + 2);
    }
}

/* ==============================================================================
   12. GESTIÓN DE CONEXIÓN ECU
   ============================================================================== */

void gestionarConexionECU(unsigned long ahora) {

    if (!ecuSerial) {

        if (estadoEcu != ECU_DESCONECTADA) {

            estadoEcu = ECU_DESCONECTADA;

            ecuOk = false;
            huboFrame = false;
            bufIndex = 0;

            if (Serial) {
                Serial.println("[ECU] Desconectada");
            }
        }

        return;
    }

    if (estadoEcu == ECU_DESCONECTADA) {

        ecuSerial.begin(ECU_BAUDRATE);

        enviarPedido(0, 0, 0);

        tHandshake = ahora;

        estadoEcu = ECU_HANDSHAKE;
    }

    else if (estadoEcu == ECU_HANDSHAKE &&
             (ahora - tHandshake) >= 50) {

        while (ecuSerial.available()) {
            ecuSerial.read();
        }

        bufIndex = 0;
        huboFrame = false;

        ultimoFrameOk = ahora;
        ultimoResync = ahora;

        estadoEcu = ECU_ACTIVA;

        if (Serial) {
            Serial.println("[ECU] Conectada (USB Serial Host)");
        }
    }
}

/* ==============================================================================
   13. TAREA PRINCIPAL ECU
   ============================================================================== */

void tareaECU(unsigned long ahora) {

    if (estadoEcu != ECU_ACTIVA) {
        return;
    }

    // Solicitar datos cada 40 ms
    if (ahora - ultimoPedido >= ECU_PERIODO_MS) {

        enviarPedido(6, 0, 0);

        ultimoPedido = ahora;
    }

    // Leer datos USB
    while (ecuSerial.available()) {

        if (bufIndex < ECU_BUFFER_MAX) {
            buffer[bufIndex++] = ecuSerial.read();
        } else {
            ecuSerial.read();
        }
    }

    procesarBuffer();

    ahora = millis();

    ecuOk = huboFrame &&
            (ahora - ultimoFrameOk <= ECU_OK_TIMEOUT_MS);

    // Recuperación por timeout
    if (bufIndex > 0 &&
        (ahora - ultimoFrameOk) > ECU_RESYNC_TIMEOUT_MS &&
        (ahora - ultimoResync) > ECU_RESYNC_TIMEOUT_MS) {

        if (Serial) {
            Serial.println("[ECU] Sin frames válidos hace 2s, purgando buffer...");
        }

        bufIndex = 0;
        ultimoResync = ahora;
    }

    // Buffer excedido
    else if (bufIndex >= ECU_BUFFER_MAX) {

        if (Serial) {
            Serial.println("[ECU] Buffer físico excedido sin sync, purgando...");
        }

        bufIndex = 0;
        ultimoResync = ahora;
    }
}

/* ==============================================================================
   14. SETUP
   ============================================================================== */

void setup() {

    Serial.begin(115200);

    // Configuración ADC
    analogReadResolution(12);
    analogReadAveraging(32);

    pinMode(PIN_SENSOR_1, INPUT);
    pinMode(PIN_SENSOR_2, INPUT);
    pinMode(PIN_SENSOR_3, INPUT);

    // Inicialización USB Host
    myusb.begin();

    delay(5000);
}

/* ==============================================================================
   15. LOOP PRINCIPAL
   ============================================================================== */

void loop() {

    // Mantener activo USB Host
    myusb.Task();

    unsigned long ahora = millis();

    // Leer extensómetros continuamente
    tareaExtensometros();

    // Gestionar comunicación ECU
    gestionarConexionECU(ahora);

    // Procesar telemetría ECU
    tareaECU(ahora);

    // Diagnóstico general cada 200 ms
    if (Serial && (ahora - ultimoDebug >= DEBUG_PERIODO_MS)) {

        // Calcular frecuencia de recepción ECU
        float hz_efectivos = 0.0;

        if (ahora > ultimoDebug) {

            hz_efectivos =
                (float)(framesOk - lastFramesOk) *
                (1000.0 / (ahora - ultimoDebug));
        }

        lastFramesOk = framesOk;

        // Estado ECU
        const char* estadoStr;

        if (estadoEcu == ECU_DESCONECTADA) {
            estadoStr = "DESCONECTADA";
        }
        else if (estadoEcu == ECU_HANDSHAKE) {
            estadoStr = "HANDSHAKE";
        }
        else if (ecuOk) {
            estadoStr = "OK";
        }
        else {
            estadoStr = "SIN DATOS";
        }

        // Telemetría ECU + extensómetros
        Serial.printf(
            "ECU %-12s | Hz: %4.1f | OK: %lu | Rech: %lu | Otr: %lu | "
            "RPM: %d | TPS: %.1f%% | AFR: %.1f | "
            "T.Refr: %.1f | T.Aire: %.1f | VBat: %.2f V || "
            "S1: %4d | F1: %6.1f | Tope: %s || "
            "S2: %4d | F2: %6.1f | Tope: %s || "
            "S3: %4d | F3: %6.1f | Tope: %s\n",

            estadoStr,
            hz_efectivos,
            (unsigned long)framesOk,
            (unsigned long)framesRechazados,
            (unsigned long)framesOtros,

            rpm,
            ecuOk ? tps : 0.0,
            ecuOk ? afr : 0.0,
            ecuOk ? temp_refrigerante : 0.0,
            ecuOk ? temp_aire : 0.0,
            bateria_v,

            lectura_cruda_1,
            valor_filtrado_1,
            alerta_tope_1 ? "SI" : "NO",

            lectura_cruda_2,
            valor_filtrado_2,
            alerta_tope_2 ? "SI" : "NO",

            lectura_cruda_3,
            valor_filtrado_3,
            alerta_tope_3 ? "SI" : "NO"
        );

        ultimoDebug = ahora;
    }

    // Espacio para futuras tareas
    // tareaSPI(ahora);
    // tareaCAN(ahora);
    // tareaSD(ahora);
}
