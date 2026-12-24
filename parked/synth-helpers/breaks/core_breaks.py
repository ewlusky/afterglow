import subprocess,sys
src=open('/tmp/wt/apple/Core/synth/synth.c').read()
B=[
("no blend of sources","    if (v->handed & BIT(i)) for","    if (0) for"),
("no blend of level","  v->was_level = v->level + (v->handing ? (v->was_level - v->level) * before(s, v) : 0);\n  if (!v->handing) v->loud = (glide){ v->level, 0 };","  v->was_level = 0; v->loud = (glide){ v->level, 0 };",),
("blend restarts from the target","  v->was_level = v->level + (v->handing ? (v->was_level - v->level) * before(s, v) : 0);","  v->was_level = v->level;"),
("tied blends all","(anew ? HANDED : 0)","HANDED"),
("tied forgets a blend under way","(v->handing ? v->handed : 0) |",""),
("LFO not restarted","    for (int k = 0; k < 2; k++)\n      v->lfo[k] = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE ? s->clocks[k] + (s->at","    for (int k = 0; k < 0; k++)\n      v->lfo[k] = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE ? s->clocks[k] + (s->at"),
("age not restarted","    v->age = 0;\n",""),
("strayed kept","    v->strayed = 0;\n",""),
("env2 not restarted","    v->stage = v->e2.stage = E_ATTACK;\n    v->strayed","    v->stage = E_ATTACK;\n    v->strayed"),
("lift kept","v->key_press = h.press; v->lift = -1;","v->key_press = h.press;"),
("glide from the key, not the bend","v->key + own_bend(s, v) + slides(v, s->clock);\n  }","v->key + slides(v, s->clock);\n  }"),
("went without the slide","s->went = v->key + own_bend(s, v) + v->slid;","s->went = v->key + own_bend(s, v);"),
("went without the bend","s->went = v->key + own_bend(s, v) + v->slid;","s->went = v->key + v->slid;"),
("no chord window","(double)(s->clock - s->v[i].came) >= CHORD_S * s->rate","1"),
("pedal does not tie","(s->v[i].state == V_HELD || s->v[i].state == V_KEPT) && (double)","(s->v[i].state == V_HELD) && (double)"),
("first note glides"," && s->has_gone && ("," && ("),
("120 keeps the keys","    lifted_all(s, ch, fingers);\n",""),
("123 keeps the keys","    lifted_all(s, ch, 0);\n",""),
("hand over keeps the keys","  for (int i = 0; i < 16; i++) lifted_all(s, ch + i, 0);\n  if (s->fingers","  if (s->fingers"),
("rpn keeps the keys","    for (int i = 0; i < 16; i++) lifted_all(s, ch + i, 0);\n    for",'    for'),
("chord comes back twice","!s->holds || others)","!s->holds)"),
("restart without silence rule","(runs_on || one->y > 0)","1"),
("silent keeps the keys","  s->holds = s->has_gone = 0;\n  s->went = 0;\n",""),
("others not cut","&s->v[i] != one) s->v[i].state = V_LEFT;","0) s->v[i].state = V_LEFT;"),
("33rd key overflows? (oldest not dropped)","  if (s->holds == HOLDS) lifted(s, s->held[0].ch, s->held[0].key);\n","  if (s->holds == HOLDS) return;\n"),
("window by the taken key","  set_off(s, v, from, tied);\n}\n\n/* A key is lifted","  set_off(s, v, from, tied); v->came = s->clock;\n}\n\n/* A key is lifted"),
("came back not tied","where(s), 1, s->p","where(s), 0, s->p"),
("keys not shown","one_at_a_time(s) && i < s->holds; i++) keys","0; i++) keys"),
("KEY not read"," press = of_finger > v->key_press ? of_finger : v->key_press"," press = of_finger"),
("KEY pedal kept hears it","if (s->v[i].state == V_HELD && s->v[i].ch == ch && (s->v[i].key == key || key < 0)) s->v[i].key_press = v;","if (s->v[i].ch == ch && (s->v[i].key == key || key < 0)) s->v[i].key_press = v;"),
("KEY waiting forgets","if (s->held[i].ch == ch && (s->held[i].key == key || key < 0)) s->held[i].press = v;",";"),
("KEY takes the last one's","v->key_press = h.press; ",""),
("KEY 121","    press_key(s, ch, -1, 0);\n",""),
("level line half the way","v->loud = way(at, v->level + (v->was_level - v->level) * before(s, v), 0);","v->loud = (glide){ at, 0 };"),
("LFO at the wrong end","(s->at ? s->pace[k] * SYNTH_GRID : 0)","0"),
]
which=sys.argv[1:]
F="-std=c11 -O2 -ffp-contract=off -Wno-psabi -Wno-unused -I/tmp/wt/apple/Core/synth".split()
for name,a,b in B:
    if which and not any(w in name for w in which): continue
    assert src.count(a)==1,(name,src.count(a))
    open('/tmp/wt/build/w/broken.c','w').write(src.replace(a,b))
    subprocess.check_call(['clang',*F,'-c','-o','broken.o','broken.c'])
    r=[]
    for t in ('linetest','synthtest'):
        subprocess.check_call(['clang',*F,'-o','broken_'+t,'../../apple/Core/synth/test/%s.c'%t,'broken.o','synth_params.o','synth_fx.o','synth_wave.o','-lm','-lpthread'])
        if t=='linetest':
            o=subprocess.run(['./broken_'+t],capture_output=True,text=True,timeout=200).stdout
            r+=[l[:90] for l in o.splitlines() if l.startswith('FAIL')]
    print(('NOTICED ' if r else 'missed  ')+name, r[:2], flush=True)
