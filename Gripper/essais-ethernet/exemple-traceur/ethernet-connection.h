#pragma once

//------------------------------------------------------------------------------

#include <NativeEthernet.h>
#include "ConnectionState.h"

//------------------------------------------------------------------------------

void handleEthernetServer (EthernetServer & ioServer,
                           bool & outConnectionDidOpen,
                           bool & outConnectionDidClose) ;

//------------------------------------------------------------------------------

class EthernetCommandParameter final {

  public: enum class Type { u32, s32, str } ;

  public: Type mType ;
  public: uint32_t mU32 ;
  public:  int32_t mS32 ;
  public: String mStr ;
  
  public: EthernetCommandParameter (const uint32_t inU32) :
  mType (Type::u32),
  mU32 (inU32),
  mS32 (0),
  mStr ("") {
  }
 
  public: EthernetCommandParameter (const int32_t inS32) :
  mType (Type::s32),
  mU32 (0),
  mS32 (inS32),
  mStr ("") {
  }

  public: EthernetCommandParameter (const String & inString) :
  mType (Type::str),
  mU32 (0),
  mS32 (0),
  mStr (inString) {
  }
  
} ;

//------------------------------------------------------------------------------

void sendEncodedU32 (const uint32_t inValue) ;

void sendEncodedU64 (const uint64_t inValue) ;

void sendEncodedStr (const String & inValue) ;

void sendEncodedCmd (const uint8_t inCommand) ;

//------------------------------------------------------------------------------

void handleReceivedCommand (const uint8_t inCommand,
                            const std::vector <EthernetCommandParameter> & inParameters) ;

//------------------------------------------------------------------------------

uint32_t sendBufferFreeByteCount (void) ;

bool sendBufferIsEmpty (void) ;

//------------------------------------------------------------------------------
