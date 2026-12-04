# VEGA v1.3 — Flight Computer

**FC-01 · Ignitia Rocket Lab · Electrónica**

Vega es una computadora de vuelo para cohetería estudiantil. La diseñamos para medir lo que pasa durante el vuelo, guardar los datos a bordo y enviar telemetría a tierra. El hardware combina un ESP32, sensores inerciales y barométricos, radio LoRa y almacenamiento microSD.

Quiero que este repo cuente la historia completa de la placa, desde el primer esquemático hasta los datos del primer vuelo. Por ahora, la siguiente prueba es más sencilla: tener la placa en la mesa y ver que los primeros datos tengan sentido.

## Estado de la v1.3

Estamos esperando que lleguen las PCB para empezar el ensamble. Esta revisión se va a armar **sin cámara**. El encendido inicial, la validación en banco y las pruebas de vuelo siguen pendientes.

- [x] Cerrar la revisión de hardware 1.3.
- [ ] Recibir y ensamblar las primeras placas.
- [ ] Validar alimentación, lectura de sensores, registro en microSD y enlace LoRa en banco.
- [ ] Documentar resultados y preparar la validación de vuelo.

## Archivos

| Archivo o carpeta | Contenido |
| --- | --- |
| [Grupo de proyectos de Altium](VegaV1.3/Project_Group_VegaV1.3.DsnWrk) | Abre el proyecto principal y los paquetes de librerías incluidos. |
| [Proyecto de la PCB](VegaV1.3/VegaV1.3.PrjPcb) | Esquemáticos, PCB y configuración de salidas. |
| [Librerías](components/) | Fuentes de símbolos y huellas con sus paquetes de Altium. |
| [Planos PDF](docs/VegaV1.3.pdf) · [Modelo STEP](docs/VegaV1.3.step) | Exportaciones de la revisión 1.3. |
| [Gerbers v1.3](fabrication/GerberVega1.3.zip) | Paquete de fabricación original con archivos de perforación. |

Para abrir el diseño en Altium Designer, conserva la estructura de carpetas y abre el grupo desde `VegaV1.3/`. El BOM de Altium conserva su nombre original, `VegaV1.1.BomDoc`, y la versión de la placa la identifica `VegaV1.3.PcbDoc`.

El grupo original apuntaba a tres paquetes externos ausentes del ZIP: Terminal Screw 5.08 mm (6 pin), SML-LXT0805IW-TR y MLT-8530. La copia de este repo enlaza las librerías disponibles. La apertura y la compilación en Altium quedan por verificar.

## Créditos

Luis Lara y Julián Yáñez · Electrónica, Ignitia Rocket Lab.
