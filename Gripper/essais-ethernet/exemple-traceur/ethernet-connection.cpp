#include "ethernet-connection.h"

//------------------------------------------------------------------------------

static EthernetClient gClient ;
static ConnectionState gConnectionState = ConnectionState::disconnected ;
static uint32_t gRequiredAliveMessageReceptionDate = 0 ;
static const uint32_t kAliveMessageRequiredDelayMS = 3000 ;
static uint32_t gSendLiveCommandDate = 0 ;
static const size_t RECEIVE_BUFFER_SIZE = 16 ;
static uint8_t gReceiveBuffer [RECEIVE_BUFFER_SIZE] ;

//------------------------------------------------------------------------------

static void aliveMessageDidReceived (void) {
  gRequiredAliveMessageReceptionDate = millis () + kAliveMessageRequiredDelayMS ;
}

//------------------------------------------------------------------------------

static void handleEthernet_connectedNoClient (EthernetServer & ioServer,
                                              const bool inEthernetConnection) {
  if (!inEthernetConnection) {
    gConnectionState = ConnectionState::disconnected ;
    reportConnectionState (gConnectionState) ;
  }else{
    gClient = ioServer.available () ;
    if (gClient) {
      gConnectionState = ConnectionState::connectedWithClient ;
      reportConnectionState (gConnectionState) ;
      Serial.println ("New client") ;
      gSendLiveCommandDate = millis () ;
      gRequiredAliveMessageReceptionDate = millis () + kAliveMessageRequiredDelayMS ;
    }
  }
}

//------------------------------------------------------------------------------

static void enterByteFromClient (const uint8_t inByte) ;
static void sendViaEthernet (EthernetClient & ioEthernetClient) ;
static void sendLiveMessage (void) ;

//------------------------------------------------------------------------------

static void handleEthernet_connectedWithClient (EthernetServer & ioServer,
                                                const bool inEthernetConnection) {
  if (!inEthernetConnection) {
    gClient.stop () ;
    gConnectionState = ConnectionState::disconnected ;
    reportConnectionState (gConnectionState) ;
  }else{
    const bool clientIsStillConnected = gClient.connected () ;
    if (clientIsStillConnected) {
      if (gRequiredAliveMessageReceptionDate < millis ()) {
        gClient.stop () ;
        gConnectionState = ConnectionState::connectedNoClient ;
        reportConnectionState (gConnectionState) ;
      // serialPrintln ("Client disconnected on timout") ;
      }else if (gClient.available ()) {
        const int receivedCount = gClient.read (gReceiveBuffer, RECEIVE_BUFFER_SIZE) ;
        if (receivedCount != 0) {
          aliveMessageDidReceived () ;
          // Serial.print ("Received count[") ;
          // Serial.print (receivedCount) ;
          // Serial.print ("]") ;
          // for (int i = 0 ; i < receivedCount ; i++) {
          //   const uint8_t byte = gReceiveBuffer [i] ;
          //   Serial.print (byte, HEX) ;
          //   Serial.print (" ") ;
          // }
          // Serial.println () ;
        }
        for (int i = 0 ; i < receivedCount ; i++) {
          const uint8_t byte = gReceiveBuffer [i] ;
          enterByteFromClient (byte) ;
        }
        if (gSendLiveCommandDate < millis ()) {
          gSendLiveCommandDate += 1000 ;
          sendLiveMessage () ;
        }
        sendViaEthernet (gClient) ;
      }
    }else{
      gConnectionState = ConnectionState::connectedNoClient ;
      reportConnectionState (gConnectionState) ;
    }
  }
}

//------------------------------------------------------------------------------

static void handleEthernet_disconnected (EthernetServer & ioServer,
                                         const bool inEthernetConnection) {
  if (inEthernetConnection) {
    gConnectionState = ConnectionState::connectedNoClient ;
    reportConnectionState (gConnectionState) ;
  }else if (gConnectionState != ConnectionState::disconnected) {
    gConnectionState = ConnectionState::disconnected ;
    reportConnectionState (gConnectionState) ;
  }
}

//------------------------------------------------------------------------------

void handleEthernetServer (EthernetServer & ioServer,
                           bool & outConnectionDidOpen,
                           bool & outConnectionDidClose) {
  const bool ethernetConnection = Ethernet.linkStatus () == LinkON ;
  switch (gConnectionState) {
  case ConnectionState::disconnected :
    handleEthernet_disconnected (ioServer, ethernetConnection) ;
    break ;
  case ConnectionState::connectedNoClient :
    handleEthernet_connectedNoClient (ioServer, ethernetConnection) ;
    outConnectionDidOpen = gConnectionState == ConnectionState::connectedWithClient ;
    break ;
  case ConnectionState::connectedWithClient :
    handleEthernet_connectedWithClient (ioServer, ethernetConnection) ;
    outConnectionDidClose = gConnectionState != ConnectionState::connectedWithClient ;
    break ;
  }
}

//------------------------------------------------------------------------------
//   RÉCEPTION
//------------------------------------------------------------------------------

enum class DecoderState {
  idle,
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
static std::vector <EthernetCommandParameter> gValueStack ;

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
  case DecoderState::decodingUnsigned :
    gValueStack.push_back (EthernetCommandParameter (gDecodingU32Value)) ;
    gDecoderState = DecoderState::idle ;
    break ;
  case DecoderState::decodingSigned :
    { const int32_t s32 = int32_t (~gDecodingU32Value) ;
      gValueStack.push_back (EthernetCommandParameter (s32)) ;
      gDecoderState = DecoderState::idle ;
    } break ;
  case DecoderState::decodingString :
    { const String str = decodeStringFromByteArray () ;
      gValueStack.push_back (EthernetCommandParameter (str)) ;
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
  beginUnsigned,
  beginSigned,
  beginString,
  alive,
  command,
  undefined
} ;

//------------------------------------------------------------------------------

ByteFormat formatForByte (const uint8_t inByte) {
  ByteFormat result = ByteFormat::undefined ;
  if ((inByte & 0x80) == 0) {
    result = ByteFormat::extension ;
  }else if ((inByte & 0xF0) == 0x80) {
    result = ByteFormat::beginUnsigned ;
  }else if ((inByte & 0xF0) == 0x90) {
    result = ByteFormat::beginSigned ;
  }else if (inByte == 0xA0) {
    result = ByteFormat::beginString ;
 }else if (inByte == 0xA1) {
    result = ByteFormat::alive ;
  }else if ((inByte & 0xC0) == 0xC0) {
    result = ByteFormat::command ;
  }
  return result ;
}

//------------------------------------------------------------------------------

static void enterByteFromClient (const uint8_t inByte) {
  //serialPrint ("Wifi byte: 0x") ;
  //serialPrintHexln (inByte) ;
  const ByteFormat f = formatForByte (inByte) ;
  switch (f) {
  case ByteFormat::extension :
    switch (gDecoderState) {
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
  case ByteFormat::beginUnsigned :
    closeCurrentValueDecoding () ;
    gDecodingU32Value = uint32_t (inByte & 0x0F) ;
    gDecodingU32Shift = 4 ;
    gDecoderState = DecoderState::decodingUnsigned ;
    break ;
  case ByteFormat::beginSigned :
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
      const std::vector <EthernetCommandParameter> parameters = gValueStack ;
      gValueStack.clear () ;
      handleReceivedCommand (inByte & 0x3F, parameters) ;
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

//------------------------------------------------------------------------------

static void sendViaEthernet (EthernetClient & ioEthernetClient) {
  if (gSendBufferIndex > 0) {
    const size_t sentCount = ioEthernetClient.write (gSendBuffer, gSendBufferIndex);
    if (sentCount > 0) {
      gSendBufferIndex -= sentCount ;
      memmove (gSendBuffer, & gSendBuffer [sentCount], gSendBufferIndex) ;
    }
    ioEthernetClient.flush() ;
  }
}

//----------------------------------------------------------------------------------------

static void sendLiveMessage (void) {
  gSendBuffer [gSendBufferIndex] = 0xA1 ;
  gSendBufferIndex += 1 ;  
}

//----------------------------------------------------------------------------------------

void sendEncodedCmd (const uint8_t inCommand) {
  gSendBuffer [gSendBufferIndex] = inCommand | 0xC0 ;
  gSendBufferIndex += 1 ;  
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

//----------------------------------------------------------------------------------------
