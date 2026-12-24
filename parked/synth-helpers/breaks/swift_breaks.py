import subprocess, os, shutil, sys
R='/tmp/wt'; W='/tmp/wt/build/brk/src'
subprocess.run(['mkdir','-p',W]); subprocess.run(['cp','-r',R+'/apple/Synth',R+'/apple/Look',W+'/'])
ONLY=sys.argv[1:]
subprocess.run(['mkdir','-p',W+'/o'])
S='/tmp/wt/build/synth-swift'
env=dict(os.environ,PATH='/tmp/swift/usr/bin:'+os.environ['PATH'])
BREAKS=[
 ('REST in memory after all','Kit/SynthRest.swift','return SynthRest.at(file, w) ?? w','return w'),
 ('REST a spoiled one is taken','Kit/SynthRest.swift','if let there = SynthRest.at(file, w) { return there }','if FileManager.default.fileExists(atPath: file.path) { return SynthRest.at(file, w) ?? w }'),
 ('REST never compared','Kit/SynthRest.swift',', there == w.samples else',' else'),
 ('REST nothing goes','Kit/SynthRest.swift','where !wanted.contains(file.lastPathComponent)','where false'),
 ('REST all go','Kit/SynthRest.swift','where !wanted.contains(file.lastPathComponent)',''),
 ('an undo forgets the wave','Face/FaceEdit.swift','for (i, w) in waves { synth.set(w, of: i) }',''),
 ('a load notes no wave','Face/FaceEdit.swift','for i in w.indices { open?.note(wave: i, from: w[i], to: synth.waves[i]) }',''),
 ('a change of wave is no change','Face/FaceScene.swift','|| s.waves != synth.waves',''),
 ('kept without it','Face/FaceScene.swift','var p = SynthPatch(name: name, values: synth.values, routes: synth.routes, waves: synth.waves)','var p = SynthPatch(name: name, values: synth.values, routes: synth.routes)'),
 ('whoever comes past is asked','Face/FaceScene.swift','% n, asks: false)','% n, asks: true)'),
 ('a file falls through a card','Face/FaceScene.swift','let (x, y) = at, card == nil','let (x, y) = at'),
 ('never let go of','Kit/SynthEngine.swift','lent.removeAll { synth_table_used(raw, $0.raw) == 0 }','_ = lent'),
 ('let go of too soon','Kit/SynthEngine.swift','lent.removeAll { synth_table_used(raw, $0.raw) == 0 }','lent.removeAll()'),
 ('its own wave is not drawn','Face/FacePictures.swift','own.map { FaceWave.turn($0, morph: morph) } ??',''),
 ('the first of two spoils the second','Kit/SynthPatch.swift','osc2 = try? box.decode(Wave.self, forKey: .osc2)','if osc1 != nil { osc2 = try? box.decode(Wave.self, forKey: .osc2) }'),
 ('the measured picture has none','Face/FaceLook.swift','own[0]?.raw, own[1]?.raw','nil, nil'),
 ('the strip under a finger','Face/FaceLayout.swift','box.h < 104 ? 28 : 32','20'),
]
tests=sys.argv[1:]
T='SynthKitTests'
main=S+'/main.swift'
for name,f,a,b in BREAKS:
    if ONLY and not any(name.startswith(o) for o in ONLY): continue
    p=W+'/Synth/'+f; s=open(p).read(); assert s.count(a)==1,(name,s.count(a))
    open(p,'w').write(s.replace(a,b))
    d=W+'/o'; kit=W+'/Synth/Kit'; look=W+'/Look'
    c=f'''cd {d} && swiftc -swift-version 5 -Onone -I {R}/apple/Core/synth/include -module-name SynthKit -emit-module -emit-module-path SynthKit.swiftmodule -emit-object -parse-as-library -wmo -enable-testing {kit}/SynthEngine.swift {kit}/SynthPatch.swift {kit}/SynthWave.swift {kit}/SynthHands.swift {kit}/SynthShelf.swift {kit}/SynthRest.swift {W}/Synth/Face/*.swift {look}/Ink.swift {look}/Shapes.swift {look}/SoundPicture.swift -o SynthKit.o && swiftc -swift-version 5 -Onone -I {R}/apple/Core/synth/include -I . -module-name SynthKitTests {W}/Synth/KitTests/PatchTests.swift {W}/Synth/KitTests/ShelfTests.swift {W}/Synth/KitTests/WaveTests.swift {W}/Synth/KitTests/FaceBench.swift {W}/Synth/KitTests/FaceTests.swift {main} SynthKit.o {S}/synth.o {S}/synth_params.o {S}/synth_fx.o {S}/synth_wave.o {S}/synth_table.o {S}/synth_follow.o {S}/synth_picture.o -lm -o k'''
    r=subprocess.run(c,shell=True,env=env,capture_output=True,text=True)
    if r.returncode: print(name,': does not build', r.stderr[-300:]); open(p,'w').write(s); continue
    bad=set()
    for t in ['WaveTests','FaceTests/testAWaveOfYourOwn','FaceTests/testThroughTheWaves','FaceTests/testAFileHeldOverAWave','FaceTests/testEveryThingHasRoomForAFinger']:
        q=subprocess.run([d+'/k','SynthKitTests.'+t],capture_output=True,text=True,errors='replace')
        for l in (q.stdout+q.stderr).splitlines():
            if 'KB of memory' in l: print(l)
            if 'error:' in l and 'Tests.test' in l: bad.add(l.split('error: ')[1].split(' :')[0])
        if q.returncode and not bad: bad.add(t+' stops')
    print(('caught  ' if bad else 'MISSED  ')+name+': '+', '.join(sorted(bad)),flush=True)
    open(p,'w').write(s)
