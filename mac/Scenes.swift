import SwiftUI
import CoreGraphics

private func artwork(_ scene:Int,_ tick:UInt32) -> CGImage? {
    let width=480,height=272
    var buffer=Data(count:width*height*4)
    buffer.withUnsafeMutableBytes { raw in
        deck_scene(Int32(scene),tick,raw.bindMemory(to:UInt32.self).baseAddress!)
    }
    guard let provider=CGDataProvider(data:buffer as CFData) else{return nil}
    return CGImage(width:width,height:height,bitsPerComponent:8,bitsPerPixel:32,bytesPerRow:width*4,
                   space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:[.byteOrder32Little,CGBitmapInfo(rawValue:CGImageAlphaInfo.noneSkipFirst.rawValue)],
                   provider:provider,decode:nil,shouldInterpolate:true,intent:.defaultIntent)
}

struct SceneGallery: View {
    @ObservedObject var model:DeskModel
    let names=["Orbit","Relief","Aurora"]
    let icons=["circle.dotted","mountain.2","wind"]
    @Environment(\.accessibilityReduceMotion) private var reducedMotion
    var body:some View {
        HStack(spacing:24) {
            TimelineView(.animation(minimumInterval:0.1,paused:reducedMotion)) { timeline in
                let t=UInt32(timeline.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy:65536)*10)
                if let frame=artwork(model.scene,t) {
                    Image(decorative:frame,scale:1).resizable().aspectRatio(480/272.0,contentMode:.fit)
                        .overlay(alignment:.topLeading) {
                            Text(timeline.date.formatted(date:.omitted,time:.shortened)).monospacedDigit()
                                .padding(8).background(.ultraThinMaterial,in:RoundedRectangle(cornerRadius:7)).padding(12)
                        }.clipShape(RoundedRectangle(cornerRadius:14))
                }
            }.frame(maxWidth:480)
            VStack(alignment:.leading,spacing:12) {
                Text("Ambient").font(.title2.bold())
                ForEach(names.indices,id:\.self) { i in
                    Button { model.scene=i } label:{
                        HStack {Image(systemName:icons[i]).frame(width:24);Text(names[i]);Spacer()
                            if i==model.scene {Image(systemName:"checkmark.circle.fill").foregroundStyle(.orange)}
                        }.padding(.vertical,4)
                    }.buttonStyle(.bordered)
                }
                Button("Auf dem Deck zeigen") { if model.dirty {model.save()}; if !model.dirty {model.showPage(3)} }
                    .disabled(!model.connected)
                Button("Zurück zum Atelier") {model.showPage(0)}.disabled(!model.connected)
            }.frame(minWidth:170,maxWidth:260)
        }.padding(16).background(Color(red:0.078,green:0.11,blue:0.188),in:RoundedRectangle(cornerRadius:14))
    }
}
