#pragma once

//-----------------------------------------------------------------------------
// Inclure la bibliothèque Ethernet pour Teensy 4.1
//-----------------------------------------------------------------------------

#include <NativeEthernet.h>

//-----------------------------------------------------------------------------
// Initialisation (appeler dans le setup)
//-----------------------------------------------------------------------------

void initialiserTraceur (const IPAddress & inIP,
                         const uint16_t inPort,
                         void (* openCallBack) (void)) ;

//-----------------------------------------------------------------------------
// Gestion (appeler dans le loop)
//-----------------------------------------------------------------------------

void gererTraceur (void) ;

//-----------------------------------------------------------------------------
// Gestion des boutons
//-----------------------------------------------------------------------------

void declarerBouton (const String & inNomBouton, void (*actionBouton) (void)) ;

void activerBouton (const String & inNomBouton, const bool inActivation) ;

//-----------------------------------------------------------------------------
// Gestion des champs de texte
//-----------------------------------------------------------------------------

void declarerChampTexte (const String & inNomChamp) ;

void valuerChampTexte (const String & inNomChamp, const String & inTexte) ;

//-----------------------------------------------------------------------------
