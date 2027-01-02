// What can stand on the table. kind: 'in' an instrument (gives touches), 'note' changes notes, 'syn' makes the sound, 'fx' changes sound.
// rank is where an effect customarily stands in a chain (gate and press first, rooms last). MIT, (c) 2026 Evan (ewlusky)
const hex = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16) / 255);
const CAT = {
  padL: { kind: 'in', name: 'Left Lightpad', model: 'pad', col: '#F7A92B', hx: 54, hy: 54 },
  padR: { kind: 'in', name: 'Right Lightpad', model: 'pad', col: '#F0509F', hx: 54, hy: 54 },
  keys: { kind: 'in', name: 'LUMI Keys', model: 'keys', col: '#45CEF2', hx: 130, hy: 44, many: 1 },
  screen: { kind: 'in', name: 'Apple Pencil', model: 'pencil', col: '#9478FF', hx: 76, hy: 46 },
  prism: { kind: 'syn', name: 'Prism', is: 'glass choir', model: 'prism', col: '#5FD0E8', mod: 'atelier.syn.prism', snd: 'Glass Choir', gain: .55 },
  bellows: { kind: 'syn', name: 'Bellows', is: 'breath and reeds', model: 'bellows', col: '#FF8246', mod: 'atelier.syn.bellows', snd: 'Mellow Horn', gain: .7 },
  knell: { kind: 'syn', name: 'Knell', is: 'bells and bowls', model: 'knell', col: '#FFB04A', mod: 'atelier.syn.knell', snd: 'Glass Marimba', gain: .8 },
  tine: { kind: 'syn', name: 'Tine', is: 'thumb piano', model: 'tine', col: '#F2C35E', mod: 'atelier.syn.tine', snd: 'Thumb Piano', gain: .8 },
  larynx: { kind: 'syn', name: 'Larynx', is: 'a voice', model: 'larynx', col: '#FF6A72', mod: 'atelier.syn.larynx', snd: 'Choir', gain: 1 },
  flock: { kind: 'syn', name: 'Murmuration', is: 'gliding chords', model: 'flock', col: '#FFA98C', mod: 'atelier.syn.chordglide', snd: 'Starling Choir', gain: .9 },
  chops: { kind: 'syn', name: 'Chops', is: 'a cut-up drummer', model: 'chops', col: '#FF9440', mod: 'atelier.drum.chops', snd: 'Dust, plain', gain: .9 },
  chords: { kind: 'note', name: 'Chords', is: 'one key, a chord', model: 'chords', col: '#B79BFF', rank: 0 },
  arp: { kind: 'note', name: 'Arp', is: 'notes in turn', model: 'arp', col: '#8FB4FF', rank: 1 },
  gate: { kind: 'fx', name: 'Noise Gate', is: 'opens when played', model: 'owl', col: '#9A8CFF', mod: 'atelier.eff.noise-gate', snd: 'Tight Gate', rank: 0 },
  comp: { kind: 'fx', name: 'Compressor', is: 'presses it flat', model: 'press', col: '#FF8A4C', mod: 'atelier.eff.compressor', snd: 'Loud Wall', rank: 1 },
  eq: { kind: 'fx', name: 'EQ', is: 'band by band', model: 'organ', col: '#4FD1A5', mod: 'atelier.eff.eq', snd: 'Smile', rank: 2 },
  filter: { kind: 'fx', name: 'Filter', is: 'lets part through', model: 'funnel', col: '#FF9B52', mod: 'atelier.eff.filter', snd: 'Resonant Sweep', rank: 3 },
  lab: { kind: 'fx', name: 'Drive Lab', is: '25 kinds of drive', model: 'flask', col: '#3FE0FF', mod: 'atelier.eff.model-dist', snd: 'Garage Diodes', rank: 4 },
  dist: { kind: 'fx', name: 'Simple Dist', is: 'bites', model: 'burst', col: '#FF6A4A', mod: 'atelier.eff.simple-dist', snd: 'Bite Lead', rank: 5 },
  crush: { kind: 'fx', name: 'Bitcrusher', is: 'too few steps', model: 'blocks', col: '#FF86C4', mod: 'atelier.eff.bitcrusher', snd: '8-Bit Arcade', rank: 6 },
  chorus: { kind: 'fx', name: 'Chorus', is: 'more than one', model: 'ribbons', col: '#4FF0C4', mod: 'atelier.eff.chorus', snd: 'Deep Swirl', rank: 7 },
  flanger: { kind: 'fx', name: 'Flanger', is: 'a passing jet', model: 'waist', col: '#B388FF', mod: 'atelier.eff.flanger', snd: 'Classic Jet', rank: 8 },
  phaser: { kind: 'fx', name: 'Phaser', is: 'turns inside out', model: 'gyro', col: '#5FF0DC', mod: 'atelier.eff.phaser', snd: 'Deep Swirl', rank: 9 },
  punch: { kind: 'fx', name: 'Punch-ins', is: 'hit it in time', model: 'button', col: '#FF6F7D', mod: 'atelier.eff.punch', snd: 'Straight', rank: 10 },
  delay: { kind: 'fx', name: 'Simple Delay', is: 'bounces back', model: 'leaps', col: '#F2C14E', mod: 'atelier.eff.simple-delay', snd: 'Dub Echo', rank: 11 },
  echo: { kind: 'fx', name: 'Echo Machine', is: 'tape and its wear', model: 'tape', col: '#5FC8FF', mod: 'atelier.eff.model-delay', snd: 'Tape Memory', rank: 12 },
  grain: { kind: 'fx', name: 'Grain Delay', is: 'sand, some falls up', model: 'glass', col: '#FF86A6', mod: 'atelier.eff.grain-delay', snd: 'Reverse Wash', rank: 13 },
  after: { kind: 'fx', name: 'Aftertone', is: 'strings ring along', model: 'lyre', col: '#FFC06A', mod: 'atelier.eff.aftertone', snd: 'Temple Strings', rank: 14 },
  room: { kind: 'fx', name: 'Room Reverb', is: 'a small theatre', model: 'stage', col: '#FFA488', mod: 'atelier.eff.room-reverb', snd: 'Stone Hall', rank: 15 },
  big: { kind: 'fx', name: 'Big Reverb', is: 'as wide as the sky', model: 'dome', col: '#8FA8FF', mod: 'atelier.eff.big-reverb', snd: 'Warm Cathedral', rank: 16 },
  gain: { kind: 'fx', name: 'Utility Gain', is: 'level and sides', model: 'scales', col: '#9BE870', mod: 'atelier.eff.utility-gain', snd: 'Unity', rank: 17 },
};
const SHORT = { padL: 'Left pad', padR: 'Right pad', keys: 'LUMI', screen: 'Pencil', flock: 'Murmur', gate: 'Gate', comp: 'Comp', lab: 'Lab', dist: 'Dist', crush: 'Crush', punch: 'Punch', delay: 'Delay', echo: 'Echo', grain: 'Grain', after: 'After', room: 'Room', big: 'Big', gain: 'Gain', flanger: 'Flange', bellows: 'Bellows' };
for (const k in CAT) { const c = CAT[k]; c.t = k; c.short = SHORT[k] || c.name; c.rgb = hex(c.col); c.hx = c.hx || 46; c.hy = c.hy || 46; }
const TRAY = [['What plays', ['prism', 'bellows', 'knell', 'tine', 'larynx', 'flock', 'chops']], ['Before it', ['chords', 'arp']], ['Shape', ['gate', 'comp', 'eq', 'filter', 'gain']], ['Dirt', ['lab', 'dist', 'crush']], ['Movement', ['chorus', 'flanger', 'phaser', 'punch']], ['Echoes', ['delay', 'echo', 'grain', 'after']], ['Rooms', ['room', 'big']]];
if (typeof module !== 'undefined') module.exports = { CAT, TRAY };
