//----------------------------------------------------------------------------------------
// Croquis de test de la carte RP2350 RTOS
//----------------------------------------------------------------------------------------

#ifndef ARDUINO_OLIMEX_PICO2XL
  #error "Select Olimex Pico2XL board"
#endif

//----------------------------------------------------------------------------------------

#if F_CPU != 150000000
  #error "Select CPU Speed 150 MHz"
#endif

//----------------------------------------------------------------------------------------

#include <LiquidCrystal.h>
#include <hardware/pwm.h>
#include <SPI.h>
#include <ACAN2515.h>

//----------------------------------------------------------------------------------------
// LCD : Liaison 4 bits de données
//----------------------------------------------------------------------------------------

static const byte LCD_D4 = 35 ;
static const byte LCD_D5 = 36 ;
static const byte LCD_D6 = 37 ;
static const byte LCD_D7 = 38 ;

static const byte LCD_E  = 39 ;
static const byte LCD_RS = 40 ;

static LiquidCrystal gLCD (LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7) ;

//----------------------------------------------------------------------------------------
// Leds et poussoirs
//----------------------------------------------------------------------------------------

static const byte L4 = 24 ;
static const byte L3 = 23 ;
static const byte L2 = 22 ;
static const byte L1 = 21 ;
static const byte L0 = 20 ;
static const byte P4 = 19 ;
static const byte P3 = 18 ;
static const byte P2 = 17 ;
static const byte P1 = 16 ;
static const byte P0 = 15 ;

//----------------------------------------------------------------------------------------

static const uint32_t LED_COUNT = 5 ;
static const uint32_t LEDS [LED_COUNT] = {
  LED_BUILTIN,
  33, // Activité 1
  32, // Activité 0
  41, // PWM
  42  // Relais sens
} ;

//----------------------------------------------------------------------------------------
// ENCODEUR
//----------------------------------------------------------------------------------------

static const byte ENCODEUR_A = 28 ;
static const byte ENCODEUR_B = 29 ;
static const byte ENCODEUR_CLIC = 30 ;
static bool gEncoderA = false ;
static volatile int32_t gSharedEncoderValue = 0 ;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static bool encoderInterruptHandler (repeating_timer_t *) {
  const bool encoderA = digitalRead (ENCODEUR_A) ;
  if (!encoderA && gEncoderA) {
    if (digitalRead (ENCODEUR_B)) {
      gSharedEncoderValue -- ;
    }else{
      gSharedEncoderValue ++ ;
    }
  }
  gEncoderA = encoderA ;
  return true ;
}

//----------------------------------------------------------------------------------------
// CAN
//----------------------------------------------------------------------------------------

static const byte MCP2515_RX  = 12 ; // SDO output of MCP2515 (MISO)
static const byte MCP2515_CS  = 13 ; // CS input of MCP2515
static const byte MCP2515_SCK = 14 ; // SCK input of MCP2515
static const byte MCP2515_TX  = 11 ; // SDI input of MCP2515 (MOSI)

static const byte MCP2515_INT   = 10 ; // INT output of MCP2515
static const byte MCP2515_RESET = 31 ; // RESET input of MCP2515

static const byte MCP2515_PIN_HORLOGE = 34 ; // PWM 9A
static const uint32_t slice9 = 9 ;

static const uint32_t MCP2515_FREQUENCE_HORLOGE = 15'000'000 ; // Hz

static ACAN2515 gCAN (MCP2515_CS, SPI1, MCP2515_INT) ;
static bool gCanOk = false ;

//----------------------------------------------------------------------------------------

void setup () {
  gLCD.begin (20, 4); // Utilisation d'un écran 20 colonnes et 4 lignes
  gLCD.print ("Hello") ;
  pinMode (L0, OUTPUT) ;
  pinMode (L1, OUTPUT) ;
  pinMode (L2, OUTPUT) ;
  pinMode (L3, OUTPUT) ;
  pinMode (L4, OUTPUT) ;
  pinMode (P0, INPUT_PULLUP) ;
  pinMode (P1, INPUT_PULLUP) ;
  pinMode (P2, INPUT_PULLUP) ;
  pinMode (P3, INPUT_PULLUP) ;
  pinMode (P4, INPUT_PULLUP) ;
  pinMode (ENCODEUR_A, INPUT_PULLUP) ;
  pinMode (ENCODEUR_B, INPUT_PULLUP) ;
  pinMode (ENCODEUR_CLIC, INPUT_PULLUP) ;
  for (uint32_t i = 0 ; i < LED_COUNT ; i++) {
    pinMode (LEDS [i], OUTPUT) ;
  }
 //---
  static repeating_timer_t timer;
  add_repeating_timer_ms (1, encoderInterruptHandler, NULL, &timer) ;
//--- CAN
  pinMode (MCP2515_INT, INPUT_PULLUP) ;
  digitalWrite (MCP2515_RESET, LOW) ;
  pinMode (MCP2515_RESET, OUTPUT) ;
  // digitalWrite (MCP2515_CS, HIGH) ;
  // pinMode  (MCP2515_CS, OUTPUT) ;
//--- Programmer la PWM de l'horloge MCP2515 (pin 31, PWM 9A)
//--- Fixer la sortance
  gpio_set_drive_strength (MCP2515_PIN_HORLOGE, GPIO_DRIVE_STRENGTH_12MA) ;
//--- GP31 est conduit par la PWM
  gpio_set_function (MCP2515_PIN_HORLOGE, GPIO_FUNC_PWM) ;
//--- Appliquer le diviseur au canal 9
  pwm_set_clkdiv_int_frac (slice9, 5, 0) ; // Horloge : 150 MHz / 5 = 30 MHz
//--- Fixer la valeur où le compteur est remis à 0 (période = valeur + 1)
  pwm_set_wrap (slice9, 1) ; // Période = 30 MHz / (1 + 1) = 15 MHz
//--- Fixer le rapport cyclique (1 -> rapport cyclique = 1 / (1 + 1) = 50 %)
  pwm_set_chan_level (slice9, PWM_CHAN_A, 1) ;
//--- Démarrer la PWM
  pwm_set_enabled (slice9, true) ;
//----------------------------------------------- Configurer le MCP2515
//--- There are no default SPI pins so they must be explicitly assigned
  SPI1.setSCK (MCP2515_SCK) ;
  SPI1.setTX  (MCP2515_TX) ;
  SPI1.setRX  (MCP2515_RX) ;
//--- Begin SPI
  SPI1.begin () ;
//--- ACAN2515 Tablette
  ACAN2515Settings configuration (MCP2515_FREQUENCE_HORLOGE, 125'000) ; // CAN bit rate 125 kb/s
  configuration.mRequestedMode = ACAN2515Settings::LoopBackMode ; // Select loopback mode
  digitalWrite (MCP2515_RESET, HIGH) ;
  delay (2) ; // Hardware reset delay
  uint16_t errorCode = gCAN.begin (configuration, [] { gCAN.isr () ; }) ;
  gCanOk = errorCode == 0 ;
  gLCD.print (" CAN ") ;
  gCanOk = errorCode == 0 ;
  if (gCanOk) {
    gLCD.print ("ok") ;
  }else{
    gLCD.print (errorCode) ;
  }
}

//----------------------------------------------------------------------------------------

static uint32_t gTop = 0 ;
static uint32_t gPhase = 0 ;
static bool gEncodeurClic = false ;
static int32_t gEncoderValue = -1 ;
static CANMessage gCanMessage ;
static uint32_t gSentCount = 0 ;
static uint32_t gDisplayedSentCount = 0 ;
static uint32_t gReceivedCount = 0 ;
static uint32_t gDisplayedReceivedCount = 0 ;

//----------------------------------------------------------------------------------------

void loop () {
  if (gTop < millis ()) {
    gTop += 1000 ;
    digitalWrite (LEDS [gPhase], LOW) ;
    gPhase = (gPhase + 1) % LED_COUNT ;
    digitalWrite (LEDS [gPhase], HIGH) ;
    if (gDisplayedSentCount != gSentCount) {
      gDisplayedSentCount = gSentCount ;
      gLCD.setCursor (0, 2) ;
      gLCD.print (gDisplayedSentCount) ;
    }
    if (gDisplayedReceivedCount != gReceivedCount) {
      gDisplayedReceivedCount = gReceivedCount ;
      gLCD.setCursor (10, 2) ;
      gLCD.print (gDisplayedReceivedCount) ;
    }
  }
  digitalWrite (L4, !digitalRead (P4)) ;
  digitalWrite (L3, !digitalRead (P3)) ;
  digitalWrite (L2, !digitalRead (P2)) ;
  digitalWrite (L1, !digitalRead (P1)) ;
  digitalWrite (L0, !digitalRead (P0)) ;
  const bool encodeurClic = digitalRead (ENCODEUR_CLIC) == 0 ;
  if (gEncodeurClic != encodeurClic) {
    gEncodeurClic = encodeurClic ;
    gLCD.setCursor (0, 3) ;
    gLCD.print (encodeurClic ? "Clic" : "    ") ;
  }
  if (gEncoderValue != gSharedEncoderValue) {
    gEncoderValue = gSharedEncoderValue ;
    gLCD.setCursor (6, 3) ;
    gLCD.print ("             ") ;
    gLCD.setCursor (6, 3) ;
    gLCD.print (gEncoderValue) ;
  }
  if (gCanOk) {
    const bool sent = gCAN.tryToSend (gCanMessage) ;
    if (sent) {
      gSentCount += 1 ;
    }
    while (gCAN.receive (gCanMessage)) {
      gReceivedCount += 1 ;
    }
  }
}

//----------------------------------------------------------------------------------------
