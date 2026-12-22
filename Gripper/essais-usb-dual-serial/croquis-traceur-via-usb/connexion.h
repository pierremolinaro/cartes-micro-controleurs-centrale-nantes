#pragma once

//------------------------------------------------------------------------------

#include "ConnectionState.h"

//------------------------------------------------------------------------------

#include <Arduino.h>

//------------------------------------------------------------------------------

class CommandParameter final {

  public: enum class Type { u32, s32, f32, str } ;

  public: Type mType ;
  public: uint32_t mU32 ;
  public: int32_t mS32 ;
  public: float mF32 ;
  public: String mStr ;
  
  public: CommandParameter (const uint32_t inU32) :
  mType (Type::u32),
  mU32 (inU32),
  mS32 (0),
  mF32 (0.0),
  mStr ("") {
  }
 
  public: CommandParameter (const int32_t inS32) :
  mType (Type::s32),
  mU32 (0),
  mS32 (inS32),
  mF32 (0.0),
  mStr ("") {
  }

  public: CommandParameter (const float inF32) :
  mType (Type::f32),
  mU32 (0),
  mS32 (0),
  mF32 (inF32),
  mStr ("") {
  }

  public: CommandParameter (const String & inString) :
  mType (Type::str),
  mU32 (0),
  mS32 (0),
  mF32 (0.0),
  mStr (inString) {
  }
  
} ;

//------------------------------------------------------------------------------

void sendEncodedFloat (const float inValue) ;

void sendEncodedU32 (const uint32_t inValue) ;

void sendEncodedU64 (const uint64_t inValue) ;

void sendEncodedStr (const String & inValue) ;

void sendEncodedCmd (const uint8_t inCommand) ;

//------------------------------------------------------------------------------

void handleServer (void (* inCallBack) (const uint8_t inCommand,
                                                const std::vector <CommandParameter> & inParameters),
                           bool & outConnectionDidOpen,
                           bool & outConnectionDidClose) ;


//------------------------------------------------------------------------------

uint32_t sendBufferFreeByteCount (void) ;

bool sendBufferIsEmpty (void) ;

//------------------------------------------------------------------------------
