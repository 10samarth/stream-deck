#pragma once

#include <Adafruit_ILI9341.h>
#include <USB.h>
#include <USBHIDConsumerControl.h>
#include <USBHIDKeyboard.h>

extern Adafruit_ILI9341 display;
extern USBHIDKeyboard Keyboard;
extern USBHIDConsumerControl ConsumerControl;
extern USBCDC DeckSerial;
