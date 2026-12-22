//--------------------------------------------------------------------------------------------------
//  Created by Pierre Molinaro on 30/10/2026.
//--------------------------------------------------------------------------------------------------

import SwiftUI

//--------------------------------------------------------------------------------------------------

struct Voie {

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  private var mData = [Double] ()
  private var mMin = 0.0
  private var mMax = 0.0
  private var mName = "?"
  private let mColor : Color

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  init (_ inColor : Color) {
    self.mColor = inColor
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  mutating func reset () {
    self.mData.removeAll ()
    self.mMin = 0.0
    self.mMax = 0.0
    self.mName = "?"
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  mutating func set (name inName : String, min inMin : Double, max inMax : Double) {
    self.mName = inName
    if inMin <= inMax {
      self.mMin = inMin
      self.mMax = inMax
    }else{
      let m = (inMin + inMax) / 2.0
      self.mMin = m
      self.mMax = m
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  mutating func enter (_ inValue : Double, maxCount inMaxCount : Int) {
    self.mData.append (Double (inValue))
    while self.mData.count > inMaxCount {
      self.mData.removeFirst (self.mData.count - inMaxCount)
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  func drawScale (context ioContext : inout GraphicsContext,
                  size inSize : NSSize) {
    if self.mMin == self.mMax {
      ioContext.draw (Text (self.mMin.strg (3)).font (.system (size: 9.0)).foregroundStyle (self.mColor), at: NSPoint (x: inSize.width / 2.0, y: inSize.height / 2.0))
      ioContext.draw (Text (self.mName).font (.system (size: 9.0)).foregroundStyle (self.mColor), at: NSPoint (x: inSize.width / 2.0, y: inSize.height / 2.0 + 20.0))
    }else{
      ioContext.draw (Text (self.mMin.strg (3)).font (.system (size: 9.0)).foregroundStyle (self.mColor), at: NSPoint (x: inSize.width / 2.0, y: inSize.height - VERTICAL_MARGIN))
      ioContext.draw (Text (self.mMax.strg (3)).font (.system (size: 9.0)).foregroundStyle (self.mColor), at: NSPoint (x: inSize.width / 2.0, y: VERTICAL_MARGIN))
      ioContext.draw (Text (self.mName).font (.system (size: 9.0)).foregroundStyle (self.mColor), at: NSPoint (x: inSize.width / 2.0, y: inSize.height / 2.0))
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

  func drawCurve (context ioContext : inout GraphicsContext,
                  size inSize : NSSize) {
    var path = Path ()
    if self.mData.count > 1 {
      if self.mMin == self.mMax {
        let h = inSize.height
        if self.mData [0] > self.mMin {
          path.move (to: NSPoint (x: 0.0, y: h / 4.0))
        }else if self.mData [0] < self.mMin {
          path.move (to: NSPoint (x: 0.0, y: 3.0 * h / 4.0))
        }else{
          path.move (to: NSPoint (x: 0.0, y: h / 2.0))
        }
        for i in 1 ..< self.mData.count {
          if self.mData [i] > self.mMin {
            path.addLine (to: NSPoint (x: Double (i), y: h / 4.0))
          }else if self.mData [i] < self.mMin {
            path.addLine (to: NSPoint (x: Double (i), y: 3.0 * h / 4.0))
          }else{
            path.addLine (to: NSPoint (x: Double (i), y: h / 2.0))
          }
        }
      }else{
        let k = (inSize.height - 2.0 * VERTICAL_MARGIN) / (self.mMax - self.mMin)
        if self.mData [0] < self.mMin {
          path.move (to: NSPoint (x: 0.0, y: VERTICAL_MARGIN))
        }else if self.mData [0] > self.mMax {
          path.move (to: NSPoint (x: 0.0, y: inSize.height - VERTICAL_MARGIN))
        }else{
          path.move (to: NSPoint (x: 0.0, y: inSize.height - VERTICAL_MARGIN - (self.mData [0] - self.mMin) * k))
        }
        for i in 1 ..< self.mData.count {
          if self.mData [i] < self.mMin {
            path.addLine (to: NSPoint (x: Double (i), y: VERTICAL_MARGIN))
          }else if self.mData [i] > self.mMax {
            path.addLine (to: NSPoint (x: Double (i), y: inSize.height - VERTICAL_MARGIN))
          }else{
            path.addLine (to: NSPoint (x: Double (i), y: inSize.height - VERTICAL_MARGIN - (self.mData [i] - self.mMin) * k))
          }
        }
      }
      ioContext.stroke (path, with: .color (self.mColor))
    }
  }

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

}

//--------------------------------------------------------------------------------------------------
