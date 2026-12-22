//-----------------------------------------------------------------------------
// EXEMPLE TRACEUR POUR TEENSY 4.1
//-----------------------------------------------------------------------------

#ifndef ARDUINO_TEENSY41
  #error "This sketch should be compiled for Teensy 4.1"
#endif

//-----------------------------------------------------------------------------

#ifndef USB_DUAL_SERIAL
  #error "Sélectionner \"Dual Serial\""
#endif

//-----------------------------------------------------------------------------

#include "traceur.h"
#include "ConnectionState.h"

//-----------------------------------------------------------------------------
// Ports utilisés pour la led rouge / verte qui reporte l'état de la connexion
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// Reporter l'état de la connexion
//-----------------------------------------------------------------------------

void reportConnectionState (const ConnectionState inState) {
  switch (inState) {
  case ConnectionState::disconnected :
    Serial.println ("** Déconnecté") ;
    break ;
  case ConnectionState::connectedNoClient :
    Serial.println ("** Câble branché") ;
    break ;
  case ConnectionState::connectedWithClient :
    Serial.println ("** Connexion établie") ;
    break ;
  }
}

//-----------------------------------------------------------------------------

static uint32_t gBlink = 0 ;

//-----------------------------------------------------------------------------
// Cette fonction est appelée à l'ouverture de la connexion
//-----------------------------------------------------------------------------

static const String titreBouton1 = "Mon action" ;
static const String titreBouton2 = "Autre action" ;
static const String titreChampTexte = "Time" ;

//-----------------------------------------------------------------------------

void actionBouton1 (void) {
  activerBouton (titreBouton2, true) ;
}

//-----------------------------------------------------------------------------

void actionBouton2 (void) {
  activerBouton (titreBouton2, false) ;
}

//-----------------------------------------------------------------------------

uint32_t acquisition0 (void) {
  return gBlink % 113 ;
}

//-----------------------------------------------------------------------------

uint32_t acquisition1 (void) {
  return gBlink % 97 ;
}

//-----------------------------------------------------------------------------

uint32_t acquisition2 (void) {
  return gBlink % 11 ;
}

//-----------------------------------------------------------------------------

uint32_t acquisition3 (void) {
  return gBlink % 513 ;
}

//-----------------------------------------------------------------------------

void surOuvertureConnexion (void) {
  declarerBouton (titreBouton1, actionBouton1) ;
  declarerChampTexte (titreChampTexte) ;
  declarerBouton (titreBouton2, actionBouton2) ;
  activerBouton (titreBouton1, true) ;
  declarerObservationU32 (Voie::voie0, "gBlink0", acquisition0, 0, 113) ;
  declarerObservationU32 (Voie::voie1, "gBlink1", acquisition1, 0, 97) ;
  declarerObservationU32 (Voie::voie2, "gBlink2", acquisition2, 0, 11) ;
  declarerObservationU32 (Voie::voie3, "gBlink3", acquisition3, 0, 513) ;
}

//-----------------------------------------------------------------------------
// SETUP
//-----------------------------------------------------------------------------

void setup () {
//--- Clignoter tant que le moniteur série n'est pas activé
  pinMode (LED_BUILTIN, OUTPUT) ;
  Serial.begin (9600) ;
  // while (!Serial) { 
  //   digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
  //   delay (50) ;
  // }
//--- Configurer la led rouge / verte qui reporte l'état de la connexion

//--- Initialiser la connexion ethernet et le traceur
  initialiserTraceur (surOuvertureConnexion) ;
}

//-----------------------------------------------------------------------------
// LOOP
//-----------------------------------------------------------------------------

void loop () {
  if (gBlink <= millis ()) {
    gBlink += 500 ;
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    valuerChampTexte (titreChampTexte, String (millis ())) ;
  }
  gererTraceur () ;
}

//-----------------------------------------------------------------------------
