# VEGA V1.3 — Flight Computer

**Ignitia Rocket Lab · Electrónica**

Vega es una computadora de vuelo independiente de la computadora principal de Ignitia Rocket Lab. La diseñamos como una plataforma sencilla y modular para volar cohetes pequeños y realizar vuelos de prueba. Durante el vuelo, registra datos a bordo y envía telemetría a tierra. El hardware combina un ESP32, sensores inerciales y barométricos, radio LoRa y almacenamiento microSD.

Quiero que este repo cuente la historia completa de la placa, desde el primer esquemático hasta los datos del primer vuelo. Por ahora, la siguiente prueba es más sencilla: tener la placa en la mesa y ver que los primeros datos tengan sentido.

## Estado de la V1.3

Ya llegaron las primeras PCB y el ensamble está en curso. El encendido inicial, la validación en banco y las pruebas de vuelo siguen pendientes.

- [x] Cerrar la revisión de hardware V1.3.
- [x] Recibir las primeras placas.
- [ ] Completar el ensamble de las primeras placas.
- [ ] Validar alimentación, lectura de sensores, registro en microSD y enlace LoRa en banco.
- [ ] Documentar resultados y preparar la validación de vuelo.

## Ensamble · 7 de diciembre de 2026

<table>
  <tr>
    <td width="50%"><img src="docs/ensamble/2026-12-07/ensamble-frente.jpg" alt="Frente de Vega V1.3"></td>
    <td width="50%"><img src="docs/ensamble/2026-12-07/ensamble-reverso.jpg" alt="Reverso de Vega V1.3"></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/ensamble/2026-12-07/pcb-en-soporte.jpg" alt="PCB en el soporte de banco"></td>
    <td width="50%"><img src="docs/ensamble/2026-12-07/placas-en-horno.jpg" alt="Placas en el horno de ensamble"></td>
  </tr>
</table>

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
