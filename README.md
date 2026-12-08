# VEGA V1.3 — Flight Computer

**Ignitia Rocket Lab · Electrónica**

Vega es una computadora de vuelo independiente de la computadora principal de Ignitia Rocket Lab. La diseñamos como una plataforma sencilla y modular para volar cohetes pequeños y realizar vuelos de prueba. Durante el vuelo, registra datos a bordo y envía telemetría a tierra. El hardware combina un ESP32, sensores inerciales y barométricos, radio LoRa y almacenamiento microSD.

Quiero que este repo cuente la historia completa de la placa, desde el primer esquemático hasta los datos del primer vuelo. Por ahora, la siguiente prueba es más sencilla: tener la placa en la mesa y ver que los primeros datos tengan sentido.

## Estado de la V1.3

Ya llegaron las primeras PCB y arrancó el ensamble. Las fotos del 7 de diciembre de 2026 muestran una placa en el soporte, dos placas en el horno y el frente y reverso de una unidad parcialmente ensamblada. El encendido inicial, la validación en banco y las pruebas de vuelo siguen pendientes.

[Ver las fotos del ensamble del 7 de diciembre](docs/ensamble/2026-12-07/README.md).

- [x] Cerrar la revisión de hardware V1.3.
- [x] Recibir las primeras placas.
- [ ] Completar el ensamble de las primeras placas.
- [ ] Validar alimentación, lectura de sensores, registro en microSD y enlace LoRa en banco.
- [ ] Documentar resultados y preparar la validación de vuelo.

## Archivos

| Archivo o carpeta | Contenido |
| --- | --- |
| [Grupo de proyectos de Altium](VegaV1.3/Project_Group_VegaV1.3.DsnWrk) | Abre el proyecto principal y los paquetes de librerías incluidos. |
| [Proyecto de la PCB](VegaV1.3/VegaV1.3.PrjPcb) | Esquemáticos, PCB y configuración de salidas. |
| [Librerías](components/) | Fuentes de símbolos y huellas con sus paquetes de Altium. |
| [Lista de componentes (Excel)](docs/Componentes-Vega.xlsx) | Cantidades, referencias y enlaces a proveedores. |
| [Planos PDF](docs/VegaV1.3.pdf) · [Modelo STEP](docs/VegaV1.3.step) | Exportaciones de la revisión V1.3. |
| [Gerbers V1.3](fabrication/GerberVega1.3.zip) | Paquete de fabricación original con archivos de perforación. |

Para abrir el diseño en Altium Designer, conserva la estructura de carpetas y abre el grupo desde `VegaV1.3/`.

## Créditos

Luis Lara y Julián Yáñez · Electrónica, Ignitia Rocket Lab.
