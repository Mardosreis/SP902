#include <Arduino.h>
#include <SD.h>

// ==============================================================================
// CONFIGURACIÓN DE MEMORIA SD (TEENSY 4.1)
// ==============================================================================
File archivoLog;
char nombreArchivo[20];
bool sdOk = false;

const unsigned long LOG_PERIODO_MS   = 40;   // 25 Hz (misma cadencia que la ECU)
const unsigned long FLUSH_PERIODO_MS = 1000; // Asegura datos en la SD cada 1 segundo

unsigned long ultimoLog   = 0;
unsigned long ultimoFlush = 0;
uint32_t filasGuardadas   = 0;

// ==============================================================================
// BUSCAR UN NOMBRE DE ARCHIVO LIBRE (LOG_000.CSV, LOG_001.CSV, ...)
// ==============================================================================
bool crearNuevoArchivo() {
    for (int i = 0; i < 1000; i++) {
        snprintf(nombreArchivo, sizeof(nombreArchivo), "LOG_%03d.CSV", i);
        if (!SD.exists(nombreArchivo)) {
            archivoLog = SD.open(nombreArchivo, FILE_WRITE);
            if (archivoLog) {
                // Encabezado en el orden exacto de SUPER_TRIUNFAL.csv
                archivoLog.println("TIEMPO,RPM,AFR,TPS,BATERIA,TEMP_MOTOR");
                archivoLog.flush();
                return true;
            }
            return false;
        }
    }
    return false;
}

// ==============================================================================
// SETUP
// ==============================================================================
void setup() {
    Serial.begin(115200);
    delay(2000); // Tiempo para abrir el Monitor Serie

    Serial.println("Inicializando microSD integrada del Teensy 4.1...");

    // BUILTIN_SDCARD usa el zócalo propio del Teensy 4.1 por SDIO
    if (!SD.begin(BUILTIN_SDCARD)) {
        Serial.println("[ERROR] No se detecto la microSD. Revisa formato (FAT32) o conexion.");
        return;
    }

    if (!crearNuevoArchivo()) {
        Serial.println("[ERROR] Se detecto la SD pero no se pudo crear el archivo.");
        return;
    }

    sdOk = true;
    Serial.printf("[OK] Grabando en: %s\n", nombreArchivo);
}

// ==============================================================================
// LOOP
// ==============================================================================
void loop() {
    if (!sdOk) return;

    unsigned long ahora = millis();

    // 1. Escribir una fila nueva cada 40 ms (25 Hz)
    if (ahora - ultimoLog >= LOG_PERIODO_MS) {
        ultimoLog = ahora;

        // Datos de prueba simulados
        int16_t rpmSim      = 3500 + (ahora % 1000);
        float afrSim        = 14.7;
        float tpsSim        = 25.5;
        float bateriaSim    = 13.85;
        float tempMotorSim  = 82.4;

        // Formato CSV: TIEMPO,RPM,AFR,TPS,BATERIA,TEMP_MOTOR
        archivoLog.printf("%lu,%d,%.1f,%.1f,%.2f,%.1f\n",
                          ahora, rpmSim, afrSim, tpsSim, bateriaSim, tempMotorSim);

        filasGuardadas++;
    }

    // 2. Vaciar el buffer a la tarjeta cada 1 segundo (protege ante corte de corriente)
    if (ahora - ultimoFlush >= FLUSH_PERIODO_MS) {
        ultimoFlush = ahora;
        archivoLog.flush();

        if (Serial) {
            Serial.printf("[SD] %s -> %lu filas aseguradas en memoria\n",
                          nombreArchivo, (unsigned long)filasGuardadas);
        }
    }
}
