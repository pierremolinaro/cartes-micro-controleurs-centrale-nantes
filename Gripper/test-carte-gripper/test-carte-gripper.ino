//-----------------------------------------------------------------------------
// TEST CARTE GRIPPER
//-----------------------------------------------------------------------------

#ifndef ARDUINO_TEENSY41
  #error "This sketch should be compiled for Teensy 4.1"
#endif

//----------------------------------------------------------------------------------------

#include <LiquidCrystal.h>

//----------------------------------------------------------------------------------------
// LCD : Liaison 4 bits de données
//----------------------------------------------------------------------------------------

static const byte LCD_D4 = 16 ;
static const byte LCD_D5 = 17 ;
static const byte LCD_D6 = 18 ;
static const byte LCD_D7 = 19 ;

static const byte LCD_E  = 20 ;
static const byte LCD_RS = 21 ;

static LiquidCrystal gLCD (LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7) ;

//-----------------------------------------------------------------------------
// ENTRÉES / SORTIES
//-----------------------------------------------------------------------------

static const byte DIL1 = 37 ;
static const byte DIL2 = 38 ;
static const byte DIL3 = 39 ;
static const byte DIL4 = 40 ;

static const byte POUSSOIR_ROSE = 15 ;
static const byte POUSSOIR_BLEU = 14 ;
static const byte POUSSOIR_BLANC = 41 ;

static const byte LED_ROUGE_H = 36 ;
static const byte LED_BLEUE = 35 ;
static const byte LED_VERTE = 34 ;
static const byte LED_ROUGE_L = 33 ;

//-----------------------------------------------------------------------------

void setup () {
  pinMode (LED_BUILTIN, OUTPUT) ;
  pinMode (LED_ROUGE_H, OUTPUT) ;
  pinMode (LED_BLEUE, OUTPUT) ;
  pinMode (LED_VERTE, OUTPUT) ;
  pinMode (LED_ROUGE_L, OUTPUT) ;
  pinMode (DIL1, INPUT_PULLUP) ;
  pinMode (DIL2, INPUT_PULLUP) ;
  pinMode (DIL3, INPUT_PULLUP) ;
  pinMode (DIL4, INPUT_PULLUP) ;
  pinMode (POUSSOIR_ROSE, INPUT_PULLUP) ;
  pinMode (POUSSOIR_BLEU, INPUT_PULLUP) ;
  pinMode (POUSSOIR_BLANC, INPUT_PULLUP) ;
  gLCD.begin (16, 2); // Utilisation d'un écran 16 colonnes et 2 lignes
  gLCD.print ("Hello") ;

}

//-----------------------------------------------------------------------------

static uint32_t gBlink = 0 ;
static uint32_t gPhase = 0 ;
static const byte LEDS [] = {LED_ROUGE_H, LED_BUILTIN, LED_ROUGE_L, LED_VERTE, LED_BLEUE} ;

//-----------------------------------------------------------------------------

void loop () {
 if (gBlink <= millis ()) {
    gBlink += 750 ;
    digitalWrite (LEDS [gPhase], false) ;
    gPhase = (gPhase + 1) % 5 ;
    digitalWrite (LEDS [gPhase], true) ;
    gLCD.setCursor (0, 1) ; // X, Y
    gLCD.print (digitalRead (DIL1)) ;
    gLCD.print (digitalRead (DIL2)) ;
    gLCD.print (digitalRead (DIL3)) ;
    gLCD.print (digitalRead (DIL4)) ;
    gLCD.print (" ") ;
    gLCD.print (digitalRead (POUSSOIR_BLEU)) ;
    gLCD.print (digitalRead (POUSSOIR_BLANC)) ;
    gLCD.print (digitalRead (POUSSOIR_ROSE)) ;
  }
}
