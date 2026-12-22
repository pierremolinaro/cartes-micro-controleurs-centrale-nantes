//--------------------------------------------------------------------------------------------------
//  Created by Pierre Molinaro on 30/10/2026.
//--------------------------------------------------------------------------------------------------

import BinarySerialFormat

//--------------------------------------------------------------------------------------------------

enum ReceiveCommand : UInt8, BinaryReceiveCodeProtocol {
  case reset = 0x00
  case declareButton = 0x01
  case activateButton = 0x02
  case declareTextField = 0x03
  case populateTextField = 0x04
  case declareU32Observation = 0x05
  case acquisitionSample = 0x06
}

//--------------------------------------------------------------------------------------------------
