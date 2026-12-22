#pragma once

//------------------------------------------------------------------------------

enum class ConnectionState {
  disconnected, // Le câble Ethernet n'est pas connecté
  connectedNoClient, // Câble connecté, pas de client
  connectedWithClient // Câble connecté, client connecté
} ;

//------------------------------------------------------------------------------

void configureConnectionStateReport (void) ;

//------------------------------------------------------------------------------

void reportConnectionState (const ConnectionState inState) ;

//------------------------------------------------------------------------------
