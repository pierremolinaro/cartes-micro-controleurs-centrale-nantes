//-----------------------------------------------------------------------------
// EXEMPLE TRACEUR POUR TEENSY 4.1
//-----------------------------------------------------------------------------

#ifndef ARDUINO_TEENSY41
  #error "This sketch should be compiled for Teensy 4.1"
#endif

//-----------------------------------------------------------------------------

#include "traceur.h"
#include "ConnectionState.h"

//-----------------------------------------------------------------------------
// L'adresse IP du Teensy
//-----------------------------------------------------------------------------

static const IPAddress kAdresseIP (192, 168, 1, 177);

//-----------------------------------------------------------------------------
// Le port TCP du serveur du traceur
//-----------------------------------------------------------------------------

static const uint16_t kPort = 13898 ; // doit être > 80 et < 49152

//-----------------------------------------------------------------------------
// Ports utilisés pour la led rouge / verte qui reporte l'état de la connexion
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// Reporter l'état de la connexion
//-----------------------------------------------------------------------------

void reportConnectionState (const ConnectionState inState) {


}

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

void surOuvertureConnexion (void) {
  declarerBouton (titreBouton1, actionBouton1) ;
  declarerBouton (titreBouton2, actionBouton2) ;
  activerBouton (titreBouton1, true) ;
  declarerChampTexte (titreChampTexte) ;
}

//-----------------------------------------------------------------------------
// SETUP
//-----------------------------------------------------------------------------

void setup () {
//--- Clignoter tant que le moniteur série n'est pas activé
  pinMode (LED_BUILTIN, OUTPUT) ;
  Serial.begin (9600) ;
  while (!Serial) { 
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    delay (50) ;
  }
//--- Configurer la led rouge / verte qui reporte l'état de la connexion

//--- Initialiser la connexion ethernet et le traceur
  initialiserTraceur (kAdresseIP, kPort, surOuvertureConnexion) ;
}

//-----------------------------------------------------------------------------
// LOOP
//-----------------------------------------------------------------------------

static uint32_t gBlink = 0 ;

//-----------------------------------------------------------------------------

void loop () {
  if (gBlink <= millis ()) {
    gBlink += 500 ;
    digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    valuerChampTexte (titreChampTexte, String (millis ())) ;
  }
  // switch (EthernetClass::linkStatus ()) {
  // case LinkON :
  //   digitalWrite (LED_BUILTIN, true) ;
  //   break ;
  // default :
  //   digitalWrite (LED_BUILTIN, false) ;
  // }
  gererTraceur () ;
}

//-----------------------------------------------------------------------------
