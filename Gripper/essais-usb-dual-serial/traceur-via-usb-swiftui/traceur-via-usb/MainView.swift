//--------------------------------------------------------------------------------------------------
//  Created by Pierre Molinaro on 10/10/2026.
//--------------------------------------------------------------------------------------------------

import SwiftUI
import BinarySerialPort
import BinarySerialFormat

//--------------------------------------------------------------------------------------------------

private let SCALE_WIDTH   = 60
private let CANVAS_WIDTH  = 600
private let CANVAS_HEIGHT = 300
let VERTICAL_MARGIN = 10.0

//--------------------------------------------------------------------------------------------------

private enum WidgetDescriptor {
  case button (title : String, enabled : Bool, id : UUID)
  case text (title : String, value : String, id : UUID)
}

//--------------------------------------------------------------------------------------------------

extension WidgetDescriptor : Identifiable {
  var id : UUID {
    switch self {
    case .button (_, _, let id) : id
    case .text (_, _, let id) : id
    }
  }
}

//--------------------------------------------------------------------------------------------------

struct MainView : View {

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  @State private var mWidgets = [WidgetDescriptor] ()

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  @State private var mConnection = BinaryCommandSerialPort <SendCommand, ReceiveCommand> ()
  @AppStorage("frequence.acquisition") private var mAcquisitionFrequency = AcquisitionFrequency.Hz_100
  @State private var mAcquisitionInProgress = false
  @State private var mVoies = [Voie (.red), Voie (.green), Voie (.blue), Voie (.gray)]

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  var body : some View {
    VStack (spacing: 0) {
      SerialPortView (
        serialPort: self.mConnection,
        filteredPortsBaseName: "usbmodem",
        showSerialSettings: false,
        auxiliaryLeftView: nil
      )
      Divider ()
      HStack {
        self.leftColumn
        Divider ()
        self.rightColumn
      }
    }
    .onAppear () {
      self.mConnection.setReceiveCallBack { self.receiveCommandCallBack ($0) }
    }
    .onChange (of: self.mConnection.isSerialPortConnected) {
      if self.mConnection.isSerialPortConnected {
        for i in 0 ..< self.mVoies.count {
          self.mVoies [i].reset ()
        }
      }else{
        self.mAcquisitionInProgress = false
      }
    }
    .onChange (of: self.mAcquisitionFrequency) {
      if self.mAcquisitionInProgress {
        self.mConnection.send (encodedU64: UInt64 (self.mAcquisitionFrequency.rawValue))
        self.mConnection.send (command: .startAcquisition)
      }
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var leftColumn : some View {
    VStack {
      ForEach (self.mWidgets, id: \.id) { widget in
        switch widget {
        case .button (let title, let enabled, _) :
          Button (title) {
            self.mConnection.send (encodedString: title)
            self.mConnection.send (command: .buttonAction)
          }.disabled (!enabled)
        case .text (let title, let value, _) :
          HStack {
            Text (title)
            Spacer ()
            Text (value)
          }
        }
      }
      Spacer ()
    }.padding (6).frame (width: 150)
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var rightColumn : some View {
    VStack (spacing: 0) {
      HStack {
        Picker ("Fréquence d'acquisition", selection: self.$mAcquisitionFrequency) {
          ForEach (AcquisitionFrequency.allCases, id: \.self) {
            Text ($0.title).tag ($0)
          }
        }
        Button ("Start") {
          Task { @MainActor in
            self.mConnection.send (encodedU64: UInt64 (self.mAcquisitionFrequency.rawValue))
            self.mConnection.send (command: .startAcquisition)
          }
          self.mAcquisitionInProgress = true
        }
        .disabled (!self.mConnection.isSerialPortConnected || self.mAcquisitionInProgress)
        Button ("Stop") {
          Task { @MainActor in
            self.mConnection.send (command: .stopAcquisition)
          }
          self.mAcquisitionInProgress = false
        }.disabled (!self.mAcquisitionInProgress)
        Spacer ()
      }.padding (6)
      HStack (spacing: 1) {
        ForEach (0 ... 1, id: \.self) { idx in
          Canvas { context, size in
            self.mVoies [idx].drawScale (context: &context, size: size)
          }.frame (width: Double (SCALE_WIDTH), height: Double (CANVAS_HEIGHT))
        }
        Canvas { context, size in
          var p = Path ()
          p.move (to: CGPoint (x: 0.0, y: VERTICAL_MARGIN))
          p.addLine (to: CGPoint (x: size.width, y: VERTICAL_MARGIN))
          p.move (to: CGPoint (x: 0.0, y: size.height - VERTICAL_MARGIN))
          p.addLine (to: CGPoint (x: size.width, y: size.height - VERTICAL_MARGIN))
          context.stroke (p, with: .color(.orange))
          for i in 0 ..< 4 {
            self.mVoies [i].drawCurve (context: &context, size: size)
          }
        }
        .frame (width: Double (CANVAS_WIDTH), height: Double (CANVAS_HEIGHT))
        .overlay { Rectangle ().stroke (.black) }
        ForEach (2 ... 3, id: \.self) { idx in
          Canvas { context, size in
            self.mVoies [idx].drawScale (context: &context, size: size)
          }.frame (width: Double (SCALE_WIDTH), height: Double (CANVAS_HEIGHT))
        }
      }
      Spacer ()
    }.padding (0)
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private func receiveCommandCallBack (_ inCommand : BinarySerialCommand <ReceiveCommand>) {
    switch inCommand.code {
    case .reset :
      self.mWidgets.removeAll ()
    case .declareButton :
      if let nomAction = inCommand.parameters [0].str {
        self.mWidgets.append (.button (title: nomAction, enabled: false, id: UUID ()))
      }
    case .activateButton :
      if let nomAction = inCommand.parameters [0].str,
         let activation = inCommand.parameters [1].u64,
         let idx = self.mWidgets.firstIndex (where: { if case .button (let title, _, _) = $0, title == nomAction { true } else { false } } ) {
        self.mWidgets [idx] = .button (title: nomAction, enabled: activation != 0, id: UUID ())
      }
    case .declareTextField :
      if let nomChampTexte = inCommand.parameters [0].str {
        self.mWidgets.append (.text (title: nomChampTexte, value: "", id: UUID ()))
      }
    case .populateTextField :
      if let nomChampTexte = inCommand.parameters [0].str,
         let valeurChampTexte = inCommand.parameters [1].str,
         let idx = self.mWidgets.firstIndex (where: { if case .text (let title, _, _) = $0, title == nomChampTexte { true } else { false } } ) {
        self.mWidgets [idx] = .text (title: nomChampTexte, value: valeurChampTexte, id: UUID ())
      }
    case .declareU32Observation :
      let voie = inCommand.parameters [0].u64!
      let name = inCommand.parameters [1].str!
      let min = inCommand.parameters [2].u64!
      let max = inCommand.parameters [3].u64!
      self.mVoies [Int (voie)].set (name: name, min: Double (min), max: Double (max))
    case .acquisitionSample :
      let voies = inCommand.parameters [0].u64!
      var idx = 1
      if (voies & 1) != 0 {
        let v = inCommand.parameters [idx].u64!
        idx += 1
        self.mVoies [0].enter (Double (v), maxCount: CANVAS_WIDTH)
      }
      if (voies & 2) != 0 {
        let v = inCommand.parameters [idx].u64!
        idx += 1
        self.mVoies [1].enter (Double (v), maxCount: CANVAS_WIDTH)
      }
      if (voies & 4) != 0 {
        let v = inCommand.parameters [idx].u64!
        idx += 1
        self.mVoies [2].enter (Double (v), maxCount: CANVAS_WIDTH)
      }
      if (voies & 8) != 0 {
        let v = inCommand.parameters [idx].u64!
        idx += 1
        self.mVoies [3].enter (Double (v), maxCount: CANVAS_WIDTH)
      }
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

}

//--------------------------------------------------------------------------------------------------
