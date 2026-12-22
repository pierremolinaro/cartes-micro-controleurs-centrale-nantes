#include "connexion.h"

//------------------------------------------------------------------------------

static ConnectionState gConnectionState = ConnectionState::disconnected ;
static const size_t RECEIVE_BUFFER_SIZE = 160 ;
static uint8_t gReceiveBuffer [RECEIVE_BUFFER_SIZE] ;

//------------------------------------------------------------------------------

static void handle_connectedNoClient (void) {
  if (!SerialUSB1) {
    gConnectionState = ConnectionState::disconnected ;
    reportConnectionState (gConnectionState) ;
  }else{
    gConnectionState = ConnectionState::connectedWithClient ;
    reportConnectionState (gConnectionState) ;
  }
}

//------------------------------------------------------------------------------

static void enterByteFromClient (const uint8_t inByte,
                                  void (* inCallBack) (const uint8_t inCommand,
                                        const std::vector <CommandParameter> & inParameters)) ;

//------------------------------------------------------------------------------

static void sendViaUSB1 (void) ;

//------------------------------------------------------------------------------

static void handle_connectedWithClient (void (* inCallBack) (const uint8_t inCommand,
                                        const std::vector <CommandParameter> & inParameters)) {
  if (!SerialUSB1) {
    gConnectionState = ConnectionState::disconnected ;
    reportConnectionState (gConnectionState) ;
  }else{
    if (SerialUSB1.available ()) {
      const size_t receivedCount = SerialUSB1.readBytes ((char *) gReceiveBuffer, RECEIVE_BUFFER_SIZE) ;
      for (size_t i = 0 ; i < receivedCount ; i++) {
        const uint8_t byte = gReceiveBuffer [i] ;
        enterByteFromClient (byte, inCallBack) ;
      }
    }
  }
}

//------------------------------------------------------------------------------

static void handle_disconnected () {
  if (SerialUSB1) {
    gConnectionState = ConnectionState::connectedNoClient ;
    reportConnectionState (gConnectionState) ;
  }
}

//------------------------------------------------------------------------------

void handleServer (void (* inCallBack) (const uint8_t inCommand,
                                        const std::vector <CommandParameter> & inParameters),
                   bool & outConnectionDidOpen,
                   bool & outConnectionDidClose) {
  switch (gConnectionState) {
  case ConnectionState::disconnected :
    handle_disconnected () ;
    break ;
  case ConnectionState::connectedNoClient :
    handle_connectedNoClient () ;
    outConnectionDidOpen = gConnectionState == ConnectionState::connectedWithClient ;
    break ;
  case ConnectionState::connectedWithClient :
    handle_connectedWithClient (inCallBack) ;
    outConnectionDidClose = gConnectionState != ConnectionState::connectedWithClient ;
    break ;
  }
}

//------------------------------------------------------------------------------
//   RÉCEPTION
//------------------------------------------------------------------------------

enum class DecoderState {
  idle,
  decodingF32,
  decodingUnsigned,
  decodingSigned,
  decodingString,
  error
} ;

//------------------------------------------------------------------------------

static DecoderState gDecoderState = DecoderState::idle ;
static uint32_t gDecodingU32Value = 0 ;
static uint32_t gDecodingU32Shift = 0 ;
static std::vector <uint8_t> gDecodingString ;
static std::vector <CommandParameter> gValueStack ;

//------------------------------------------------------------------------------

static String decodeStringFromByteArray (void) {
  String result ;
  uint32_t multiByteShift = 0 ;
  uint32_t utf32Value = 0 ;
  for (uint8_t byte : gDecodingString) {
    if (multiByteShift > 0) {
      if ((byte & 0x40) == 0) {
        utf32Value |= uint32_t (byte & 0x3F) << multiByteShift ;
        multiByteShift += 6 ;
      }else{ // End of multi byte
        utf32Value |= uint32_t (byte & 0x3F) << multiByteShift ;
        if (utf32Value <= 0x7F) {
          result += char (utf32Value) ;
        }else if (utf32Value <= 0x7FF) {
          result += char (0xC0 | (utf32Value >> 6)) ;
          result += char (0x80 | (utf32Value & 0x3F)) ;
        }else if (utf32Value <= 0xFFFF) {
          result += char (0xE0 | (utf32Value >> 12)) ;
          result += char (0x80 | ((utf32Value >> 6) & 0x1F)) ;
          result += char (0x80 | (utf32Value & 0x1F)) ;
        }else{
          result += char (0xF0 | (utf32Value >> 18)) ;
          result += char (0x80 | ((utf32Value >> 12) & 0x1F)) ;
          result += char (0x80 | ((utf32Value >> 6) & 0x1F)) ;
          result += char (0x80 | (utf32Value & 0x1F)) ;
        }
        utf32Value = 0 ;
        multiByteShift = 0 ;
      }
    }else if ((byte >= 0x10) && (byte <= 0x1F)) { // Start multibyte
      utf32Value = uint32_t (byte & 0x0F) ;
      multiByteShift = 4 ;
    }else{
      result += char (byte) ;
    }
  }
  return result ;
}

//------------------------------------------------------------------------------

static void closeCurrentValueDecoding (void) {
  switch (gDecoderState) {
  case DecoderState::decodingF32 :
    { union { float f32 ; uint32_t u32 ; } x ;
      x.u32 = gDecodingU32Value ;
      gValueStack.push_back (CommandParameter (x.f32)) ;
      gDecoderState = DecoderState::idle ;
    } break ;
  case DecoderState::decodingUnsigned :
    gValueStack.push_back (CommandParameter (gDecodingU32Value)) ;
    gDecoderState = DecoderState::idle ;
    break ;
  case DecoderState::decodingSigned :
    { const int32_t s32 = int32_t (~gDecodingU32Value) ;
      gValueStack.push_back (CommandParameter (s32)) ;
      gDecoderState = DecoderState::idle ;
    } break ;
  case DecoderState::decodingString :
    { const String str = decodeStringFromByteArray () ;
      gValueStack.push_back (CommandParameter (str)) ;
      gDecoderState = DecoderState::idle ;
    } break ;
  case DecoderState::idle :
  case DecoderState::error :
    break ;
  }
}

//------------------------------------------------------------------------------

enum class ByteFormat {
  extension,
  beginF32,
  beginUnsigned,
  beginNegative,
  beginString,
  alive,
  command,
  undefined
} ;

//------------------------------------------------------------------------------

ByteFormat formatForByte (const uint8_t inByte) {
//  Serial.println (inByte, HEX) ;
  ByteFormat result = ByteFormat::undefined ;
  if ((inByte & 0x80) == 0) {
    result = ByteFormat::extension ;
  }else if ((inByte & 0xF0) == 0x80) {
    result = ByteFormat::beginUnsigned ;
  }else if ((inByte & 0xF0) == 0x90) {
    result = ByteFormat::beginNegative ;
  }else if ((inByte & 0xF0) == 0xB0) {
    // Serial.print ("Rcvd F32: 0x") ;
    // Serial.println (inByte, HEX) ;
    result = ByteFormat::beginF32 ;
  }else if (inByte == 0xA0) {
    result = ByteFormat::beginString ;
  }else if (inByte == 0xA1) {
    result = ByteFormat::alive ;
  }else if ((inByte & 0xC0) == 0xC0) {
    result = ByteFormat::command ;
  }else{
    Serial.print ("Rcvd undef: 0x") ;
    Serial.println (inByte, HEX) ;
  }
  return result ;
}

//------------------------------------------------------------------------------

static void enterByteFromClient (const uint8_t inByte,
                                 void (* inCallBack) (
                                   const uint8_t inCommand,
                                   const std::vector <CommandParameter> & inParameters
                                  )
                                ) {
  //serialPrint ("Wifi byte: 0x") ;
  //serialPrintHexln (inByte) ;
  const ByteFormat f = formatForByte (inByte) ;
  switch (f) {
  case ByteFormat::extension :
    switch (gDecoderState) {
    case DecoderState::decodingF32 :
      if (gDecodingU32Shift >= 0) {
        gDecodingU32Value |= uint32_t (inByte & 0x7F) << gDecodingU32Shift ;
        gDecodingU32Shift -= 7 ;
      }
      break ;
    case DecoderState::decodingUnsigned :
    case DecoderState::decodingSigned :
      gDecodingU32Value |= uint32_t (inByte & 0x7F) << gDecodingU32Shift ;
      gDecodingU32Shift += 7 ;
      break ;
    case DecoderState::decodingString :
      gDecodingString.push_back (inByte) ;
      break ;
    case DecoderState::idle :
    case DecoderState::error :
      break ;
    }
    break ;
  case ByteFormat::beginF32 :
    closeCurrentValueDecoding () ;
    gDecodingU32Value = uint32_t (inByte & 0x0F) << 28 ;
    gDecodingU32Shift = 21 ;
    gDecoderState = DecoderState::decodingF32 ;
    break ;
  case ByteFormat::beginUnsigned :
    closeCurrentValueDecoding () ;
    gDecodingU32Value = uint32_t (inByte & 0x0F) ;
    gDecodingU32Shift = 4 ;
    gDecoderState = DecoderState::decodingUnsigned ;
    break ;
  case ByteFormat::beginNegative :
    closeCurrentValueDecoding () ;
    gDecodingU32Value = uint32_t (inByte & 0x0F) ;
    gDecodingU32Shift = 4 ;
    gDecoderState = DecoderState::decodingSigned ;
    break ;
  case ByteFormat::beginString :
    closeCurrentValueDecoding () ;
    gDecodingString.clear () ;
    gDecoderState = DecoderState::decodingString ;
    break ;
  case ByteFormat::command :
    { closeCurrentValueDecoding () ;
      const std::vector <CommandParameter> parameters = gValueStack ;
      gValueStack.clear () ;
      inCallBack (inByte & 0x3F, parameters) ;
    } break ;
  case ByteFormat::alive :
    break ;
  case ByteFormat::undefined :
    break ;
  }
}

//------------------------------------------------------------------------------
// BUFFER D'ÉMISSION
//------------------------------------------------------------------------------

static const size_t TAILLE_BUFFER = 5000 ;
static size_t gSendBufferIndex = 0 ;
static uint8_t gSendBuffer [TAILLE_BUFFER] ;

//------------------------------------------------------------------------------

uint32_t sendBufferFreeByteCount (void) {
  return TAILLE_BUFFER - gSendBufferIndex ;
}

//------------------------------------------------------------------------------

bool sendBufferIsEmpty (void) {
  return gSendBufferIndex == 0 ;
}

//----------------------------------------------------------------------------------------

void sendEncodedCmd (const uint8_t inCommand) {
  gSendBuffer [gSendBufferIndex] = inCommand | 0xC0 ;
  gSendBufferIndex += 1 ; 
  sendViaUSB1 () ; 
}

//----------------------------------------------------------------------------------------

void sendEncodedU32 (const uint32_t inValue) {
  gSendBuffer [gSendBufferIndex] = uint8_t ((inValue & 0x0F) | 0x80) ; gSendBufferIndex += 1 ;
  uint32_t v = inValue >> 4 ;
  while (v > 0) {
    gSendBuffer [gSendBufferIndex] = uint8_t (v & 0x7F) ; gSendBufferIndex += 1 ;
    v >>= 7 ;
  }
}

//----------------------------------------------------------------------------------------

void sendEncodedFloat (const float inValue) {
  union { float f32 ; uint32_t u32 ; } x ;
  x.f32 = inValue ;
  gSendBuffer [gSendBufferIndex] = uint8_t ((x.u32 >> 28) | 0xB0) ;
  gSendBufferIndex += 1 ;
  x.u32 <<= 4 ;
  while (x.u32 > 0) {
    gSendBuffer [gSendBufferIndex] = uint8_t (x.u32 >> 25) ;
    gSendBufferIndex += 1 ;
    x.u32 <<= 7 ;
  }
}

//------------------------------------------------------------------------------

void sendEncodedU64 (const uint64_t inValue) {
  gSendBuffer [gSendBufferIndex] = uint8_t ((inValue & 0x0F) | 0x80) ; gSendBufferIndex += 1 ;
  uint64_t v = inValue >> 4 ;
  while (v > 0) {
    gSendBuffer [gSendBufferIndex] = uint8_t (v & 0x7F) ; gSendBufferIndex += 1 ;
    v >>= 7 ;
  }
}

//------------------------------------------------------------------------------
//                 UTF8 encoding
//
// 0000 0000  0000 0000  0xxx xxxx -> 0xxx xxxx
// 0000 0000  0000 0yyy  xxxx xxxx -> 110y yyxx  10xx xxxx
// 0000 0000  zzzz yyyy  xxxx xxxx -> 1110 zzzz  10yy yyxx  10xx xxxx
// 000u uuuu  zzzz yyyy  xxxx xxxx -> 1111 0uuu  10uu zzzz  10yy yyxx  10xx xxxx
//------------------------------------------------------------------------------

static uint32_t utf32CharacterForPointer (const uint8_t * inDataString,
                                          size_t & ioIndex,
                                          const size_t inLength,
                                          bool & ioOK) {
  uint32_t result = 0 ;
  uint32_t c = inDataString [ioIndex] ;
  ioIndex += 1 ;
  ioOK = true ;
  if ((c & 0x80) == 0) {
    result = c ;
  }else if ((c & 0xE0) == 0xC0) {
    result = c & 0x1F ;
    result <<= 6 ;
    c = inDataString [ioIndex] ;
    ioOK = ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
    if (ioOK) {
      ioIndex += 1 ;
      result |= c & 0x3F ;
    }
  }else if ((c & 0xF0) == 0xE0) {
    result = c & 0x0F ;
    result <<= 12 ;
    c = inDataString [ioIndex] ;
    ioOK = ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
    if (ioOK) {
      ioIndex += 1 ;
      result |= (c & 0x3F) << 6 ;
      c = inDataString [ioIndex] ;
      if (ioOK) {
        ioOK &= ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
        ioIndex += 1 ;
        result |= c & 0x3F ;
      }
    }
  }else if ((c & 0xF8) == 0xF0) {
    result = (c & 0x07) << 18 ;
    c = inDataString [ioIndex] ;
    ioOK = ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
    if (ioOK) {
      ioIndex += 1 ;
      result |= (c & 0x3F) << 12 ;
      c = inDataString [ioIndex] ;
      ioOK = ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
      if (ioOK) {
        ioIndex += 1 ;
        result |= (c & 0x3F) << 6 ;
        c = inDataString [ioIndex] ;
        ioOK = ((c & 0xC0) == 0x80) && (ioIndex < inLength) ;
        if (ioOK) {
          gSendBufferIndex += 1 ;
          result |= c & 0x3F ;
        }
      }
    }
  }else{
    ioOK = false ;
  }
  if (!ioOK) {
    result = 0x0000FFFD ; // UNICODE_REPLACEMENT_CHARACTER
  }
  return result ;
}

//------------------------------------------------------------------------------

void sendEncodedStr (const String & inUTF8String) {
  gSendBuffer [gSendBufferIndex] = 0xA0 ; gSendBufferIndex += 1 ;
  const uint8_t * cString = (const uint8_t *) inUTF8String.c_str () ;
  const size_t utf8ByteCount = strlen ((const char *) cString) ;
  size_t utf8Index = 0 ;
  bool ok = true ;
  while ((utf8Index < utf8ByteCount) && ok) {
    const uint32_t unicodeChar = utf32CharacterForPointer (cString, utf8Index, utf8ByteCount, ok) ;
    if (ok) {
      if ((unicodeChar >= 0x10) && (unicodeChar <= 0x1F)) { // control 0001 xxxx
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar) ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = 0x41 ; gSendBufferIndex += 1 ;
      }else if (unicodeChar <= 0x7F) { // ASCII
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar) ; gSendBufferIndex += 1 ;
      }else if (unicodeChar <= 0x3FF) {
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar & 0x0F) | 0x10 ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 4) | 0x40 ; gSendBufferIndex += 1 ;
      }else if (unicodeChar <= 0xFFFF) {
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar & 0x0F) | 0x10 ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 4) & 0x3F ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 10) | 0x40 ; gSendBufferIndex += 1 ;
      }else{
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar & 0x0F) | 0x10 ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 4) & 0x3F ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 10) & 0x3F ; gSendBufferIndex += 1 ;
        gSendBuffer [gSendBufferIndex] = uint8_t (unicodeChar >> 16) | 0x40 ; gSendBufferIndex += 1 ;
      }
    }
  }
}

//------------------------------------------------------------------------------

static void sendViaUSB1 (void) {
  if (gSendBufferIndex > 0) {
    // Serial.print (gSendBufferIndex) ;
    // Serial.println (" bytes") ;
    const size_t sentCount = SerialUSB1.write (gSendBuffer, gSendBufferIndex);
    if (sentCount > 0) {
      gSendBufferIndex -= sentCount ;
      memmove (gSendBuffer, & gSendBuffer [sentCount], gSendBufferIndex) ;
    }
    SerialUSB1.send_now () ;
  }
}

//----------------------------------------------------------------------------------------
