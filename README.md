
 ESP32-C3 SUPERMINI + SH1106 OLED
 DESK BUDDY - all expressions combined


Behaviour:
NEUTRAL   : default, most of the time
HAPPY     : while the touch sensor is touched
SAD       : after the hand is taken off (SAD_DURATION), then back to NEUTRAL
SLEEPY    : after SLEEP_AFTER of no interaction, lasts SLEEPY_DURATION, then back to NEUTRAL
SURPRISED : at a random time in between (SURPRISE_SHOW), then back to NEUTRAL

Wiring (ESP32-C3 Super Mini)

OLED VCC = 3V3
OLED GND = GND
OLED SDA	= GPIO 8
OLED SCL	= GPIO 9
Touch sensor VCC	= 3V3
Touch sensor GND	= GND
Touch sensor OUT (I/O)	= GPIO 4

Power
Without battery = direct power supply from usb c input
With battery=

LiPo +	= TP4056 B+
LiPo −	= TP4056 B−
TP4056 OUT+	= ESP32 5V pin (through a slide switch)
TP4056 OUT− =	ESP32 GND
All grounds must be joined together.
While testing, power the ESP32 over USB-C. Don't plug USB into the ESP32 and run the battery into its 5V pin at the same time.
Charge the battery by plugging USB into the TP4056 module.

Setup

Install the U8g2 library from Library Manager.
Choose the board "ESP32C3 Dev Module" and set USB CDC On Boot to Enabled.
Your "UGA2" is U8g2, and the 0.96" screen is most likely an SSD1306, which is what the sketch uses. If the picture looks shifted or has noise on one side, switch to the SH1106 line that is commented out in the sketch.
