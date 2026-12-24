cd /tmp/wt/build/stub
export PATH=/tmp/swift/usr/bin:$PATH
S=/tmp/wt/apple/Synth
for m in UniformTypeIdentifiers AVFAudio QuartzCore CoreText UIKit MetalKit SwiftUI AudioToolbox; do [ $m.swiftmodule -nt $m.swift ] || swiftc -swift-version 5 -I . -module-name $m -emit-module -emit-module-path $m.swiftmodule -parse-as-library $m.swift || exit 1; done
sed 's/#selector(FaceClock.tick)/Selector("tick")/; s/@objc func tick/func tick/' $S/Kit/SynthFaceView.swift > SynthFaceView.gen.swift
swiftc -swift-version 5 -enable-testing -emit-module -emit-module-path SynthKit.swiftmodule -I . -I ../../apple/Core/synth/include -module-name SynthKit -parse-as-library SynthFaceView.gen.swift $S/Kit/{FacePane,SynthModel,SynthView,SynthEngine,SynthPatch,SynthHands,SynthShelf,SynthRest,SynthWave,SynthFiles}.swift $S/Face/*.swift ../../apple/Look/{Ink,Shapes,SoundPicture}.swift Unit.swift Surface.swift -Xfrontend -warn-long-expression-type-checking=300 2>&1 | grep -E "error|warning" | sort -u
swiftc -swift-version 5 -typecheck -I . -I ../../apple/Core/synth/include -module-name SynthKitTests $S/KitTests/{ScreenTests,WaveTests,FaceBench}.swift 2>&1 | grep -E "error|warning" | sort -u
