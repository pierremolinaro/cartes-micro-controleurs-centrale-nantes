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
#include <hardware/adc.h>
#include <atomic>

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

static const byte PWM_PIN = 41 ; // PWM 8B
static const byte RELAIS_SENS = 42 ;
static const byte MESURE_VITESSE = 43 ;

static const uint32_t slice8 = 8 ;

static const byte ACTIVITÉ0 = 32 ;
static const byte ACTIVITÉ1 = 33 ;

//----------------------------------------------------------------------------------------
// ENCODEUR
//----------------------------------------------------------------------------------------

static const byte ENCODEUR_A = 28 ;
static const byte ENCODEUR_B = 29 ;
static const byte ENCODEUR_CLIC = 30 ;
static bool gEncoderA = false ;
static std::atomic <uint32_t> gSharedEncoderValue = 0 ;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static bool encoderInterruptHandler (repeating_timer_t *) {
  const bool encoderA = digitalRead (ENCODEUR_A) ;
  if (!encoderA && gEncoderA) {
    if (digitalRead (ENCODEUR_B)) {
      if (gSharedEncoderValue > 0) {
        gSharedEncoderValue -= 1 ;
      }
    }else if (gSharedEncoderValue < 64) {
      gSharedEncoderValue += 1 ;
    }
  }
  gEncoderA = encoderA ;
//--- Fixer le rapport cyclique
  // pwm_set_chan_level (slice8, PWM_CHAN_B, gSharedEncoderValue) ;
  return true ;
}

//----------------------------------------------------------------------------------------

void setup () {
  gLCD.begin (20, 4); // Utilisation d'un écran 20 colonnes et 4 lignes
  gLCD.print ("Hello") ;
  pinMode (LED_BUILTIN, OUTPUT) ;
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
 //---
  static repeating_timer_t timer;
  add_repeating_timer_ms (1, encoderInterruptHandler, NULL, &timer) ;
}

//----------------------------------------------------------------------------------------

static uint32_t gPhaseClignotement = 0 ;
static uint32_t gPhaseMoteur = 0 ;
static std::atomic <uint16_t> gSharedMesureVitesse = 0 ;
static std::atomic <uint32_t> gSharedMesureVitesseMoyennée = 0 ;

//----------------------------------------------------------------------------------------

static void pwm_irq_handler (void) { // Période ≈ 54 µs
//--- Acquitter l'interruption du slice 8
  pwm_clear_irq (slice8) ;
//--- Contrôle du moteur
  gPhaseMoteur += 1 ;
  if (gPhaseMoteur == 1) { // Arrêt alimentation du moteur
    pwm_set_chan_level (slice8, PWM_CHAN_B, 0) ;
  }else if (gPhaseMoteur == 12) { // Mesure de vitesse
    digitalWrite (ACTIVITÉ0, HIGH) ;
    gSharedMesureVitesse = adc_read () ;
    uint32_t v = gSharedMesureVitesseMoyennée ;
    v *= 4 ;
    v += gSharedMesureVitesse ;
    v /= 5 ;
    gSharedMesureVitesseMoyennée = v ;
    digitalWrite (ACTIVITÉ0, LOW) ;
  }else if (gPhaseMoteur == 13) { // Reprise alimentation du moteur
    pwm_set_chan_level (slice8, PWM_CHAN_B, gSharedEncoderValue) ;
  }else if (gPhaseMoteur == 200) {
    gPhaseMoteur = 0 ;
  }
//--- Clignotement de la led ACTIVITÉ 1
  gPhaseClignotement += 1 ;
  if (gPhaseClignotement == 10'000) {
    gPhaseClignotement = 0 ;
    digitalWrite (ACTIVITÉ1, !digitalRead (ACTIVITÉ1)) ;
  }
}

//----------------------------------------------------------------------------------------

void setup1 () {
  pinMode (ACTIVITÉ0, OUTPUT) ;
  pinMode (ACTIVITÉ1, OUTPUT) ;
  pinMode (RELAIS_SENS, OUTPUT) ;
//--- Configurer la pin 43 en entrée analogique
  adc_init () ;
  adc_gpio_init (MESURE_VITESSE) ;
  adc_select_input (3) ; // Sélectionne ADC3 (GPIO43)
//--- Programmer la PWM de la PWM (pin 41, PWM 8B)
//--- GP41 est conduit par la PWM
  gpio_set_function (PWM_PIN, GPIO_FUNC_PWM) ;
//--- Appliquer le diviseur au canal 8
  pwm_set_clkdiv_int_frac (slice8, 64, 0) ; // Horloge : 150 MHz / 16 = 2,344 MHz
//--- Fixer la valeur où le compteur est remis à 0 (période = valeur + 1)
  pwm_set_wrap (slice8, 255) ; // Période = 2,344 MHz / (1 + 127) = 18,31 kHz
//--- Fixer le rapport cyclique (0 -> arrêt)
  pwm_set_chan_level (slice8, PWM_CHAN_B, 0) ;
//--- Activer l'interruption IRQ0
  irq_set_exclusive_handler (PWM_IRQ_WRAP, pwm_irq_handler);
  irq_set_enabled (PWM_IRQ_WRAP, true) ;
  pwm_set_irq0_enabled (slice8, true) ;
//--- Démarrer la PWM
  pwm_set_enabled (slice8, true) ;
}

//----------------------------------------------------------------------------------------

static uint32_t gTop = 0 ;
static bool gEncodeurClic = false ;
static uint32_t gEncoderValue = 0 ;

//----------------------------------------------------------------------------------------

void loop () {
  if (gTop < millis ()) {
    gTop += 500 ;
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    gLCD.setCursor (14, 0) ;
    gLCD.print ("     ") ;
    gLCD.setCursor (14, 0) ;
    gLCD.print (gSharedMesureVitesseMoyennée) ;
  }
  digitalWrite (L4, !digitalRead (P4)) ;
  digitalWrite (L3, !digitalRead (P3)) ;
  digitalWrite (L2, !digitalRead (P2)) ;
  digitalWrite (L1, !digitalRead (P1)) ;
  digitalWrite (L0, !digitalRead (P0)) ;
  const bool encodeurClic = digitalRead (ENCODEUR_CLIC) == 0 ;
  if (gEncodeurClic && !encodeurClic) {
    digitalWrite (RELAIS_SENS, !digitalRead (RELAIS_SENS)) ;
    gLCD.setCursor (0, 3) ;
    gLCD.print (digitalRead (RELAIS_SENS) ? "Clic" : "    ") ;
  }
  gEncodeurClic = encodeurClic ;
  if (gEncoderValue != gSharedEncoderValue) {
    gEncoderValue = gSharedEncoderValue ;
    gLCD.setCursor (6, 3) ;
    gLCD.print ("             ") ;
    gLCD.setCursor (6, 3) ;
    gLCD.print (gEncoderValue) ;
  }
}

//----------------------------------------------------------------------------------------
