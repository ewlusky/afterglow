// ATELIER for the iPad – the wiring table's light, drawn by the GPU: every line, dark face and glow of a frame, in one call.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// WiringLight.swift makes the corners (nine words each) and the triangles. A line is four corners round it, and each knows
// how far along the line and across it it lies: so every point between them knows its distance from the line. Within half
// the line's width it is the line itself, a pixel soft at its edge; beyond, out to the line's reach, it is its glow. A
// corner whose half width is below 0 belongs to a flat face. What comes out is premultiplied (the pipeline blends one,
// one minus source alpha): a line only adds its light, a face covers by as much as it is told to.
//
// This is the draft's own shader by hand (gl.js in apple/tools/table), line for line. Nothing on Linux can run it:
// WiringLight.swift keeps the SHA-256 of the draft's (`made`), and a test says when the draft's is another.

#include <metal_stdlib>
using namespace metal;

struct TableCorner {
  packed_float2 place;   // points, from the view's top left
  packed_float4 line;    // along, across, how long, half as wide; half as wide below 0: a flat face
  packed_float2 glow;    // how far it glows and how hot its middle is; a face: 1 covers what is behind it, 0 only adds light
  uint colour;           // red, green, blue and strength, a byte each, red the lowest
};

struct TableFrame {
  float2 size;           // the view, points
  float scale;           // pixels a point
};

struct TableLit {
  float4 position [[position]];
  float4 line;
  float2 glow;
  float4 colour;
  float scale [[flat]];
};

vertex TableLit table_vertex(uint vid [[vertex_id]], constant TableCorner *corners [[buffer(0)]], constant TableFrame &frame [[buffer(1)]]) {
  const TableCorner c = corners[vid];
  const float2 p = float2(c.place);
  TableLit o;
  o.position = float4(p.x / frame.size.x * 2.0 - 1.0, 1.0 - p.y / frame.size.y * 2.0, 0.0, 1.0);
  o.line = float4(c.line);
  o.glow = float2(c.glow);
  o.colour = float4(float(c.colour & 0xFF), float((c.colour >> 8) & 0xFF), float((c.colour >> 16) & 0xFF), float(c.colour >> 24)) / 255.0;
  o.scale = frame.scale;
  return o;
}

fragment float4 table_fragment(TableLit in [[stage_in]]) {
  if (in.line.w < 0.0) {
    return float4(in.colour.rgb * in.colour.a, in.colour.a * in.glow.y);
  }
  const float d = length(float2(in.line.x - clamp(in.line.x, 0.0, in.line.z), in.line.y));
  const float core = clamp((in.line.w - d) * in.scale + 0.5, 0.0, 1.0);
  float g = max(0.0, 1.0 - d / in.glow.x);
  g = g * g * g * 0.42;
  const float3 hot = mix(in.colour.rgb, float3(1.0), clamp(in.glow.y, 0.0, 1.0) * 0.75);
  return float4((hot * core + in.colour.rgb * g) * in.colour.a, 0.0);
}
