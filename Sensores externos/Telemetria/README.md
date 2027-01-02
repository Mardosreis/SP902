# Módulo de Telemetría LoRa — FIUBA Racing Team (SP902 / Teensy 4.1)

Instructivo para configurar, cablear y validar en laboratorio el enlace de telemetría inalámbrica entre el **auto (`Teensy 4.1` + `DX-LR31-433T22S #1`)** y **boxes (`PC` + conversor USB-UART + `DX-LR31-433T22S #2`)**.

## 1. Materiales necesarios
- 1 × `Teensy 4.1` con cable USB de datos.
- 2 × módulos LoRa **`DX-LR31-433T22S`** (chip Semtech SX1262).
- 2 × antenas sintonizadas a **433 MHz** con pigtail **IPEX / U.FL**.
- 1 × conversor **USB-UART de 3.3 V** (CP2102, FT232 o CH340).
- Fuente regulada de **5 V** (estable, mínimo 250 mA) + capacitores de desacoplo (`100 nF` y `10 µF`–`47 µF`).
- Cables Dupont / protoboard y multímetro.
- Software: Arduino IDE (con *Teensyduino*) y Python 3 con `pyserial` (`pip install pyserial`).

## 2. Advertencias críticas antes de energizar
> 1. **NUNCA energices ni transmitas sin la antena de 433 MHz conectada.** Emitir a `+22 dBm` sin carga puede quemar la etapa de RF.
> 2. **Alimentación (`VIN`): 5 V típicos** (rango `2.7 V` a `5.5 V`; se requieren `≥ 5 V` para garantizar los `+22 dBm`). No conectar a `12 V`.
> 3. **Lógica UART (`TXD`/`RXD`): 3.3 V.** Aplicar `5 V TTL` puede dañar permanentemente el módulo.
> 4. **En Teensy 4.1 usar números de pin digital**, no el número de pad físico del símbolo en KiCad.

## 3. Cableado de laboratorio

### A. Lado Auto (`Teensy 4.1` ↔ `DX-LR31 #1`)

| Pin DX-LR31 | Señal módulo | Pad en KiCad (`U1`) | Pin digital en código (Teensy 4.1) | Función |
| :---: | :--- | :---: | :---: | :--- |
| 1–4, 11, 13, 19, 20, 22 | `GND` | 1 | `GND` | Masa común |
| 10 | `VIN` | — | — | `+5 V` externos (con `100 nF` + `10 µF` a `GND`) |
| 7 | `RXD` | 10 (`8_TX2_IN1`) | **Digital `8` (`Serial2 TX`)** | Cruzado: Teensy → LoRa |
| 8 | `TXD` | 9 (`7_RX2_OUT1A`) | **Digital `7` (`Serial2 RX`)** | Cruzado: LoRa → Teensy |
| 5 | `M0` | 4 (`2_OUT2`) | **Digital `2`** | Control de modo |
| 6 | `M1` | 5 (`3_LRCLK2`) | **Digital `3`** | Control de modo |
| 9 | `AUX` | 6 (`4_BCLK2`) | **Digital `4`** | Estado ocupado / dato entrante |
| 12 | `RST` | 7 (`5_IN2`) | **Digital `5`** | Reset por hardware (activo en `LOW`) |

### B. Lado Boxes (`Conversor USB-UART 3.3 V` ↔ `DX-LR31 #2`)
- `VIN` del LoRa #2 → `5 V` (del USB o fuente).
- `GND` del LoRa #2 → `GND` del conversor.
- `RXD` (pin 7) del LoRa #2 → `TX` del conversor.
- `TXD` (pin 8) del LoRa #2 → `RX` del conversor.
- *(Opcional)* `RST` sin conectar o con pull-up a `3.3 V`.

## 4. Procedimiento paso a paso

### Paso 1 — Verificación eléctrica previa
1. Con todo apagado, conectá ambas antenas de `433 MHz` en los conectores IPEX/U.FL.
2. Medí continuidad y verificá que no haya cortocircuitos entre `5 V`, `3.3 V` y `GND`.
3. Energizá la línea de `5 V` y comprobá con el multímetro que `VIN` respecto a `GND` esté entre `4.8 V` y `5.2 V`.

### Paso 2 — Cargar el firmware en el Teensy 4.1
1. Abrí `test_telemetria_lora.ino` en Arduino IDE.
2. Verificá que `LORA_BAUDRATE` esté en **`9600`** (valor de fábrica).
3. Seleccioná **Tools → Board → Teensy 4.1** y subí el programa.
4. Abrí el **Monitor Serie** (ícono de la lupa) a **`115200 bps`** con terminación **`Both NL & CR`**.
5. Verificá que aparezca el banner de bienvenida (`TEST DX-LR31-433T22S + TEENSY 4.1`).

### Paso 3 — Configurar el LoRa #1 (Auto)
El código arranca en modo `#BRIDGE` (puente directo entre la PC y el módulo):
1. Escribí `+++` y presioná Enter → debe responder `Entry AT`.
2. Enviá uno por uno (verificando que conteste `OK` en cada paso):
   - `AT+HELP` *(para registrar la configuración de fábrica)*
   - `AT+MODE0` *(transmisión transparente)*
   - `AT+SLEEP2` *(alta eficiencia / escucha continua)*
   - `AT+LEVEL5` *(18.2 kbps en aire / ~2.4 km línea de vista)*
   - `AT+CHANNEL02` *(435.15 MHz)*
   - `AT+BAUD7` *(pasa el UART a 115200 bps)*
   - `AT+RESET` *(guarda y reinicia con los cambios aplicados)*
3. En `test_telemetria_lora.ino`, cambiá `LORA_BAUDRATE` de `9600` a **`115200`** y volvé a subir el sketch.
4. Validá enviando `+++` y luego `AT+HELP` → debe responder con los nuevos parámetros. Salí de modo AT enviando `+++`.

### Paso 4 — Configurar el LoRa #2 (Boxes)
1. Conectá el conversor USB-UART a la PC de boxes e identificá su puerto (`COMx` en Windows, `/dev/ttyUSB0` o `/dev/tty.usbserial-*` en Linux/macOS).
2. Abrí una terminal serie (Arduino Monitor Serie, PuTTY, CoolTerm o SSCOM) a **`9600 bps`** con terminación **`Both NL & CR`**.
3. Enviá `+++` → `Entry AT`, y repetí exactamente la misma secuencia del Paso 3 (`AT+MODE0`, `AT+SLEEP2`, `AT+LEVEL5`, `AT+CHANNEL02`, opcional **`AT+DRSSI1`** si querés medir calidad de señal en boxes, `AT+BAUD7`, `AT+RESET`).
4. Reconectá la terminal a **`115200 bps`**, enviá `+++` y `AT+HELP` para confirmar que `MODE`, `LEVEL`, `CHANNEL` y `KEY` coincidan con el LoRa #1. Salí con `+++`.

### Paso 5 — Prueba de enlace de radio en vivo
1. Cerrá la terminal serie de la PC de boxes para liberar el puerto `COM`.
2. En la PC de boxes, ejecutá el script receptor:
   ```bash
   python recibir_telemetria.py --port COM4 --baud 115200 --csv log_prueba.csv
   ```
   *(Agregá `--rssi` si activaste `AT+DRSSI1` en el LoRa #2).*
3. En el Monitor Serie del Teensy, enviá **`#TELEM`**.
4. **Criterio de éxito:**
   - El Teensy imprime `[TX] t=... | RPM=... | Bytes=16 | CHK=0x...` cada `100 ms`.
   - La PC de boxes imprime las tramas decodificadas con las RPM subiendo de `1500` a `11000` y `OK` en checksum, y guarda el archivo `log_prueba.csv`.

## 5. Solución rápida de problemas
- **No responde a `+++`:** verificar cruce `TX↔RX`, masa común (`GND`), alimentación de `5 V` y probar otro baudrate (`9600` o `115200`).
- **Responde `OK` en AT pero no llegan paquetes por aire:** ambos módulos deben tener exactamente el mismo `LEVEL`, `CHANNEL`, `MODE`, `OPENKEY` y `KEY`. Confirmar con `AT+HELP` en los dos.
- **Llegan bytes pero el script descarta por checksum:** verificar si `AT+DRSSI1` está activo en el receptor (usar flag `--rssi`) o si el módulo perdió paquetes por saturación (probar `AT+LEVEL5` o bajar la frecuencia de envío en el Teensy).
