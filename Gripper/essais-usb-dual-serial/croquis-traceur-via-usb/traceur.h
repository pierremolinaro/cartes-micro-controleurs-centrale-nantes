#pragma once

//-----------------------------------------------------------------------------

#include <Arduino.h>

//-----------------------------------------------------------------------------
// Initialisation (appeler dans le setup)
//-----------------------------------------------------------------------------

void initialiserTraceur (void (* openCallBack) (void)) ;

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
// Gestion des variables observées
//-----------------------------------------------------------------------------

enum class Voie {
  voie0 = 0,
  voie1 = 1,
  voie2 = 2,
  voie3 = 3
} ;

//-----------------------------------------------------------------------------

void declarerObservationU32 (const Voie inVoie,
                             const String & inNomVariable,
                             uint32_t acquisition (void),
                             const uint32_t inMin,
                             const uint32_t inMax) ;

//-----------------------------------------------------------------------------
