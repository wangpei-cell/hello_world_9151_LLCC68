LLCC68 LoRa Example On nRF9151 DK
#################################

Overview
********

This project is a Zephyr/NCS example for driving an external LLCC68 over SPI
from an ``nrf9151dk/nrf9151/ns`` target.

It provides three compile-time test modes:

* ``APP_MODE_TX``: periodic LoRa packet transmit
* ``APP_MODE_RX``: continuous LoRa receive
* ``APP_MODE_CW``: continuous wave output

The current mode is selected in
:zephyr_file:`src/main.c` by changing ``APP_MODE``.

Hardware Wiring
***************

The example assumes the following connection between nRF9151 and LLCC68:

* ``P0.07``: ``CS``
* ``P0.11``: ``MOSI``
* ``P0.12``: ``MISO``
* ``P0.13``: ``SCK``
* ``P0.03``: ``BUSY``
* ``P0.05``: ``DIO1``
* ``P0.14``: ``RESET``
* ``P0.08``: RF switch control

RF switch behavior:

* TX state: pull low
* RX/idle state: pull high

Status LEDs:

* ``P0.18``: TX LED, active high
* ``P0.19``: RX LED, active high

Notes
*****

* On the nRF9151 DK, the default UART console pinctrl conflicts with
  ``P0.14``. This project overrides ``uart0`` to use only TX/RX so the LLCC68
  reset pin can stay on ``P0.14``.
* If your external LED or interface board expects ``3.3V`` logic, make sure
  the board-side IO voltage is configured accordingly. With the default lower
  IO voltage, the LEDs may appear not to work even though GPIO toggling is
  correct.

Project Layout
**************

* :zephyr_file:`src/main.c`: application logic and compile-time mode selection
* :zephyr_file:`boards/nrf9151dk_nrf9151_ns.overlay`: LLCC68 SPI and GPIO wiring
* :zephyr_file:`prj.conf`: Zephyr feature configuration

Mode Selection
**************

Edit the following section in :zephyr_file:`src/main.c`:

.. code-block:: c

   #define APP_MODE_TX 1
   #define APP_MODE_RX 2
   #define APP_MODE_CW 3
   #define APP_MODE APP_MODE_RX

Set ``APP_MODE`` to one of:

* ``APP_MODE_TX``
* ``APP_MODE_RX``
* ``APP_MODE_CW``

Radio Parameters
****************

The main radio parameters are also defined in :zephyr_file:`src/main.c`:

* frequency: ``470000000``
* bandwidth: ``BW_125_KHZ``
* spreading factor: ``SF_9``
* coding rate: ``CR_4_5``
* preamble: ``8``
* TX power: ``14 dBm``

Build
*****

Example build command:

.. code-block:: console

   west build -b nrf9151dk/nrf9151/ns

If ``west`` is not in your shell ``PATH``, use the toolchain-local command or
build from the IDE environment provided by nRF Connect for VS Code.

Output
******

The firmware prints logs on ``uart0`` at ``115200 8N1``.

Typical RX mode log:

.. code-block:: console

   <inf> app: LLCC68 example started
   <inf> app: TX switch on P0.08 is driven by the SX126x driver
   <inf> app: Mode: RX
   <inf> app: Frequency: 470000000 Hz

Typical TX mode log:

.. code-block:: console

   <inf> app: Mode: TX
   <inf> app: TX 20 bytes: 9151->LLCC68 packet 0

Artifacts
*********

After a successful build, the merged image is generated at:

.. code-block:: text

   build/merged.hex
