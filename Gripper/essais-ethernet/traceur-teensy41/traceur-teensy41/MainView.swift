//--------------------------------------------------------------------------------------------------
//  Created by Pierre Molinaro on 09/10/2026.
//--------------------------------------------------------------------------------------------------

import SwiftUI

//--------------------------------------------------------------------------------------------------

enum EthernetSendCode : UInt8, EthernetSendCodeProtocol {
  case buttonAction = 0x01
//  case startWithFilter = 0x02
//  case queryWifiParameters = 0x06
//  case registerWifiParameters = 0x07
//  case stopImmediatly = 0x3F
}

//--------------------------------------------------------------------------------------------------

enum EthernetReceiveCode : UInt8, EthernetReceiveCodeProtocol {
  case reset = 0x00
  case declareButton = 0x01
  case activateButton = 0x02
  case declareTextField = 0x03
  case populateTextField = 0x04
}

//--------------------------------------------------------------------------------------------------

struct ButtonDescriptor : Identifiable {
  let id = UUID ()

  let title : String
  let enabled : Bool
}

//--------------------------------------------------------------------------------------------------

struct TextFieldDescriptor : Identifiable {
  let id = UUID ()

  let title : String
  let value : String
}

//--------------------------------------------------------------------------------------------------

struct MainView : View {

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  @State var mButtons = [ButtonDescriptor] ()
  @State var mTextFields = [TextFieldDescriptor] ()

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  @State private var mConnection = Teensy41Connection <EthernetSendCode, EthernetReceiveCode> (
    serverIP: "192.168.1.177",
    serverPort: 13898,
    trace: false
  )

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  var body : some View {
    VStack (spacing: 0)  {
      self.connectionBar
      Divider ()
      HStack {
        self.leftColumn
        Divider ()
        self.rightColumn
      }
    }
    .onAppear () {
      self.mConnection.setCompletionCallBack { self.receiveEthernetCommandCallBack ($0) }
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var connectionBar : some View {
    HStack {
      Button ("Connecter") { self.mConnection.openConnection () }
      .disabled (self.mConnection.isConnected)
      Text ("Connexion : ")
      Text (self.mConnection.mConnectionState.message)
      Text ("S").foregroundStyle (Color.red)
      .isHidden (!self.mConnection.mSendingPublishedState)
      Text ("R").foregroundStyle (Color.green.mix (with: .black, by: 0.25))
      .isHidden (!self.mConnection.mReceivingPublishedState)
      Spacer ()
//      Button ("Paramètres Wifi…") { self.mPresentingWifiParametersSettingsView = true }
//      .disabled (!self.mConnection.isConnected)
//      Button ("Acquisition…") { self.mPresentingAcquisitionConfigurationSheet = true }
    }.padding (6)
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var leftColumn : some View {
    VStack {
      ForEach (self.mButtons, id: \.id) { descriptor in
        Button (descriptor.title) {
          self.mConnection.send (encodedString: descriptor.title)
          self.mConnection.send (command: .buttonAction)
        }.disabled (!descriptor.enabled)
      }
      ForEach (self.mTextFields, id: \.id) { descriptor in
        HStack {
          Text (descriptor.title)
          Spacer ()
          Text (descriptor.value)
        }
      }
      Spacer ()
    }.padding (6).frame (width: 150)
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var rightColumn : some View {
    HStack {
      Spacer ()
      Text ("Hello")
      Spacer ()
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private func receiveEthernetCommandCallBack (_ inCommand : Teensy41Connection <EthernetSendCode, EthernetReceiveCode>.Command) {
    switch inCommand.code {
    case .reset :
      self.mButtons.removeAll ()
      self.mTextFields.removeAll ()
    case .declareButton :
      if let nomAction = inCommand.parameters [0].str {
        self.mButtons.append (ButtonDescriptor (title: nomAction, enabled: false))
      }
    case .activateButton :
      if let nomAction = inCommand.parameters [0].str,
         let activation = inCommand.parameters [1].u64,
         let idx = self.mButtons.firstIndex (where: { $0.title == nomAction} ) {
        self.mButtons [idx] = ButtonDescriptor (title: nomAction, enabled: activation != 0)
      }
    case .declareTextField :
      if let nomChampTexte = inCommand.parameters [0].str {
        self.mTextFields.append (TextFieldDescriptor (title: nomChampTexte, value: ""))
      }
    case .populateTextField :
      if let nomChampTexte = inCommand.parameters [0].str,
         let valeurChampTexte = inCommand.parameters [1].str,
         let idx = self.mTextFields.firstIndex (where: { $0.title == nomChampTexte} ) {
        self.mTextFields [idx] = TextFieldDescriptor (title: nomChampTexte, value: valeurChampTexte)
      }
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

}

//--------------------------------------------------------------------------------------------------

extension Teensy41Connection.ConnectionState {

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  var message : String {
    switch self {
    case .disconnected :
      return "déconnecté"
    case .searching :
      return "recherche en cours…"
    case .connecting  :
      return "connexion en cours…"
    case .preparing  :
      return "préparation de la connexion…"
    case .connected (let str) :
      return "connecté à \(str)"
    case .connectionLost (let erreur) :
      return "connexion perdue : \(erreur)"
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

}

//--------------------------------------------------------------------------------------------------
