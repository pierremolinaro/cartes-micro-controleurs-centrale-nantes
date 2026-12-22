//-----------------------------------------------------------------------------

#ifndef ARDUINO_TEENSY41
  #error "This sketch should be compiled for Teensy 4.1"
#endif

//-----------------------------------------------------------------------------

#ifndef USB_DUAL_SERIAL
  #error "Sélectionner \"Dual Serial\""
#endif

//-----------------------------------------------------------------------------

void setup() {
//--- Clignoter tant que le moniteur série n'est pas activé
  pinMode (LED_BUILTIN, OUTPUT) ;
  Serial.begin (9600) ;
  while (!Serial) { 
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    delay (50) ;
  }
  SerialUSB1.begin (9600) ;
  // while (!SerialUSB1) { 
  //   digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
  //   delay (250) ;
  // }

}

//-----------------------------------------------------------------------------
// LOOP
//-----------------------------------------------------------------------------

static uint32_t gBlink = 0 ;

//-----------------------------------------------------------------------------

void loop() {
  // put your main code here, to run repeatedly:
  if (gBlink <= millis ()) {
    gBlink += 1000 ;
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    Serial.println (millis ()) ;
    if (SerialUSB1) {
      SerialUSB1.write (48) ;
      SerialUSB1.send_now () ;
    }
  }

}

//-----------------------------------------------------------------------------
