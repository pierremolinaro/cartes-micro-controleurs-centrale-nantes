#include "traceur.h"
#include "ethernet-connection.h"

#include <map>

//-----------------------------------------------------------------------------
// Adresse Ethernet ou adresse MAC (Medium Access Control)
//-----------------------------------------------------------------------------

byte gAdresseMAC [] = {0xDE, 0xAD, 0xBE, 0xEF, 0xFE, 0xED} ;

//-----------------------------------------------------------------------------
// Le serveur Ethernet
//-----------------------------------------------------------------------------

static EthernetServer gServer ;

//-----------------------------------------------------------------------------
// La fonction à appeler lors de l'ouverture de la connexion
//-----------------------------------------------------------------------------

static void (*onConnectionOpening) (void) = nullptr ;

//-----------------------------------------------------------------------------
// Initialisation (appeler une fois dans le setup)
//-----------------------------------------------------------------------------

void initialiserTraceur (const IPAddress & inAdresseIP,
                         const uint16_t inPort,
                         void (* openCallBack) (void)) {
  onConnectionOpening = openCallBack ;
  Serial.println ("Initialisation du traceur");
  reportConnectionState (ConnectionState::disconnected) ;
//--- Configurer le serveur
  const IPAddress subnet (255, 255, 255, 0) ;
  const IPAddress dns (0, 0, 0, 0) ; // No DNS !!!!
  Ethernet.begin (gAdresseMAC, inAdresseIP, dns, dns, subnet) ;
  Serial.println ("Ethernet started");
//--- Matériel Ethernet présent ?
  if (Ethernet.hardwareStatus () == EthernetNoHardware) {
    Serial.println("Ethernet shield was not found.  Sorry, can't run without hardware. :(");
    while (true) {
      delay (50) ; // do nothing, no point running without Ethernet hardware
      digitalWrite (LED_BUILTIN, !digitalRead (LED_BUILTIN)) ;
    }
  }
//--- Démarrer le serveur
  Serial.println ("Start serveur");
  gServer.begin (inPort) ;
  Serial.print ("Server: ");
  Serial.print (Ethernet.localIP());
  Serial.print (":");
  Serial.println (inPort) ;
}

//-----------------------------------------------------------------------------

static std::map <String, void (*) (void)> gActionDictionary ;

//-----------------------------------------------------------------------------
// Gestion (appeler dans le loop)
//-----------------------------------------------------------------------------

void gererTraceur (void) {
  bool connectionDidOpen = false ;
  bool connectionDidClose = false ;
  handleEthernetServer (gServer, connectionDidOpen, connectionDidClose) ;
  if (connectionDidOpen) {
  //--- Envoyer la commande d'initialisation
    sendEncodedCmd (0x00) ;
    Serial.println ("Commande initialisation") ;
    if (onConnectionOpening != nullptr) {
      onConnectionOpening () ;
    }
  }
  if (connectionDidClose) {
    gActionDictionary.clear () ;
  }
}

//-----------------------------------------------------------------------------

void declarerBouton (const String & inNomBouton, void (*actionBouton) (void)) {
  sendEncodedStr (inNomBouton) ;
  sendEncodedCmd (0x01) ;
  if (actionBouton != nullptr) {
    gActionDictionary [inNomBouton] = actionBouton ;
  }
}

//-----------------------------------------------------------------------------

void activerBouton (const String & inNomBouton, const bool inActivation) {
  sendEncodedStr (inNomBouton) ;
  sendEncodedU32 (inActivation) ;
  sendEncodedCmd (0x02) ;
}

//-----------------------------------------------------------------------------
// Gestion des champs de texte
//-----------------------------------------------------------------------------

void declarerChampTexte (const String & inNomChamp) {
  sendEncodedStr (inNomChamp) ;
  sendEncodedCmd (0x03) ;
}

//-----------------------------------------------------------------------------

void valuerChampTexte (const String & inNomChamp, const String & inTexte) {
  sendEncodedStr (inNomChamp) ;
  sendEncodedStr (inTexte) ;
  sendEncodedCmd (0x04) ;
}

//------------------------------------------------------------------------------

void handleReceivedCommand (const uint8_t inCommand,
                            const std::vector <EthernetCommandParameter> & inParameters) {
  if (inCommand == 0x01) {
    // Serial.println ("Action !") ;
    const String nomAction = inParameters [0].mStr ;
    auto it = gActionDictionary.find (nomAction) ;
    if (it != gActionDictionary.end ()) {
      it->second () ;
    }
  }
}

//-----------------------------------------------------------------------------
