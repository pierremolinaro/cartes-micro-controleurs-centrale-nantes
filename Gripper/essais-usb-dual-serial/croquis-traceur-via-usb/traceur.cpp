#include "traceur.h"
#include "connexion.h"

#include <map>

//-----------------------------------------------------------------------------
// La fonction à appeler lors de l'ouverture de la connexion
//-----------------------------------------------------------------------------

static void (*onConnectionOpening) (void) = nullptr ;

//-----------------------------------------------------------------------------
// Initialisation (appeler une fois dans le setup)
//-----------------------------------------------------------------------------

void initialiserTraceur (void (* openCallBack) (void)) {
  onConnectionOpening = openCallBack ;
  Serial.println ("Initialisation du traceur");
  reportConnectionState (ConnectionState::disconnected) ;
//--- Démarrer USB1
  SerialUSB1.begin (9600) ; // La vitesse indiquée n'a aucune importance
  SerialUSB1.setTimeout (0); // Pour que SerialUSB1.readBytes ne soit pas bloquant
  Serial.println ("USB1 started");
}

//-----------------------------------------------------------------------------
// Acquisition
//-----------------------------------------------------------------------------

class AbstractValueSender {
  public: virtual void send (void) = 0 ;

  public: virtual ~AbstractValueSender (void) { }
} ;

//-----------------------------------------------------------------------------

class U32ValueSender : public AbstractValueSender {
 
  private: uint32_t (*mAcquisition) (void) ;

  public: U32ValueSender (uint32_t inAcquisition (void)) :
  AbstractValueSender (),
  mAcquisition (inAcquisition) {
  }

  public: virtual void send (void) override {
    const uint32_t v = mAcquisition () ;
    sendEncodedU32 (v) ;
  }
} ;

//-----------------------------------------------------------------------------

static bool gAcquisitionEnCours = false ;
static uint32_t gAcquisitionTime = 0 ;
static uint32_t gAcquisitionPeriod_ms = 0 ;
static AbstractValueSender * gSender0 = nullptr ;
static AbstractValueSender * gSender1 = nullptr ;
static AbstractValueSender * gSender2 = nullptr ;
static AbstractValueSender * gSender3 = nullptr ;
static std::map <String, void (*) (void)> gActionDictionary ;

//------------------------------------------------------------------------------

static void handleReceivedCommand (const uint8_t inCommand,
                                   const std::vector <CommandParameter> & inParameters) {
  if (inCommand == 0x01) { // Action
    const String nomAction = inParameters [0].mStr ;
    auto it = gActionDictionary.find (nomAction) ;
    if (it != gActionDictionary.end ()) {
      it->second () ;
    }
  }else if (inCommand == 0x02) { // Start acquisition
    gAcquisitionPeriod_ms = inParameters [0].mU32 ;
    gAcquisitionEnCours = true ;
    gAcquisitionTime = millis () ;
  }else if (inCommand == 0x03) { // Stop acquisition
    gAcquisitionEnCours = false ;
  }
}

//-----------------------------------------------------------------------------
// Gestion (appeler dans le loop)
//-----------------------------------------------------------------------------

void gererTraceur (void) {
  bool connectionDidOpen = false ;
  bool connectionDidClose = false ;
  handleServer (handleReceivedCommand, connectionDidOpen, connectionDidClose) ;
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
    gAcquisitionEnCours = false ;
    delete gSender0 ; gSender0 = nullptr ;
    delete gSender1 ; gSender1 = nullptr ;
    delete gSender2 ; gSender2 = nullptr ;
    delete gSender3 ; gSender3 = nullptr ;
  }
  if (gAcquisitionEnCours && (gAcquisitionTime < millis ())) {
    gAcquisitionTime += gAcquisitionPeriod_ms ;
    uint32_t voies = 0 ;
    if (gSender0 != nullptr) {
      voies |= 1 ;
    }
    if (gSender1 != nullptr) {
      voies |= 2 ;
    }
    if (gSender2 != nullptr) {
      voies |= 4 ;
    }
    if (gSender3 != nullptr) {
      voies |= 8 ;
    }
    sendEncodedU32 (voies) ;
    if (gSender0 != nullptr) {
      gSender0->send () ;
    }
    if (gSender1 != nullptr) {
      gSender1->send () ;
    }
    if (gSender2 != nullptr) {
      gSender2->send () ;
    }
    if (gSender3 != nullptr) {
      gSender3->send () ;
    }
    sendEncodedCmd (0x06) ;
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

//-----------------------------------------------------------------------------
// Gestion des variables observées
//-----------------------------------------------------------------------------

void declarerObservationU32 (const Voie inVoie,
                             const String & inNomVariable,
                             uint32_t acquisition (void),
                             const uint32_t inMin,
                             const uint32_t inMax) {
  sendEncodedU32 (uint32_t (inVoie)) ;
  sendEncodedStr (inNomVariable) ;
  sendEncodedU32 (inMin) ;
  sendEncodedU32 (inMax) ;
  sendEncodedCmd (0x05) ;
  switch (inVoie) {
  case Voie::voie0 :
    delete gSender0 ;
    gSender0 = new U32ValueSender (acquisition) ;
    break ;
  case Voie::voie1 :
    delete gSender1 ;
    gSender1 = new U32ValueSender (acquisition) ;
    break ;
  case Voie::voie2 :
    delete gSender2 ;
    gSender2 = new U32ValueSender (acquisition) ;
    break ;
  case Voie::voie3 :
    delete gSender3 ;
    gSender3 = new U32ValueSender (acquisition) ;
    break ;
  }
}

//-----------------------------------------------------------------------------
