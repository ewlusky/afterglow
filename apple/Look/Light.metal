// The look of both apps – its shapes, drawn by the GPU: rounded tiles, dots, soft light, rings.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Everything that moves is one of four shapes, each a quad of its own (instanced): a rounded rectangle filled, light that
// falls off to nothing at its rim, a ring, and a dot. Each is cut out of its quad by its distance from the shape's edge, a
// pixel soft, so edges stay smooth at any size and on any screen. Colours are straight alpha in; what comes out is
// premultiplied (the pipeline blends one, one minus source alpha). Shapes.swift makes them.

#include <metal_stdlib>
using namespace metal;

struct Shape {
  float2 centre;      // points, from the view's top left
  float2 extent;      // half its width and height, points
  float4 colour;
  float radius;       // a rectangle's corners, points
  float kind;         // 0 rounded rectangle, 1 light, 2 ring, 3 dot
  float line;         // a ring's width, points
  float spare;
};

struct Frame {
  float2 size;        // the view, points
  float scale;        // pixels a point
  float spare;
};

struct Out {
  float4 position [[position]];
  float2 local;       // points from the shape's centre
  float2 extent;
  float4 colour;
  float radius;
  float kind;
  float line;
  float pixel;        // a pixel, in points
};

constant float2 corner[4] = { float2(-1.0, -1.0), float2(1.0, -1.0), float2(-1.0, 1.0), float2(1.0, 1.0) };

vertex Out light_vertex(uint vid [[vertex_id]], uint iid [[instance_id]],
                       constant Shape *shapes [[buffer(0)]], constant Frame &frame [[buffer(1)]]) {
  const Shape s = shapes[iid];
  const float pixel = 1.0 / frame.scale;
  const float2 room = s.extent + pixel;              // (a pixel more, for the soft edge)
  const float2 local = corner[vid] * room;
  const float2 p = s.centre + local;
  Out o;
  o.position = float4(p.x / frame.size.x * 2.0 - 1.0, 1.0 - p.y / frame.size.y * 2.0, 0.0, 1.0);
  o.local = local;
  o.extent = s.extent;
  o.colour = s.colour;
  o.radius = s.radius;
  o.kind = s.kind;
  o.line = s.line;
  o.pixel = pixel;
  return o;
}

fragment float4 light_fragment(Out in [[stage_in]]) {
  float a;
  if (in.kind < 0.5) {
    const float r = min(in.radius, min(in.extent.x, in.extent.y));
    const float2 q = abs(in.local) - in.extent + r;
    const float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    a = clamp(0.5 - d / in.pixel, 0.0, 1.0);
  } else if (in.kind < 1.5) {
    a = clamp(1.0 - length(in.local) / max(in.extent.x, in.pixel), 0.0, 1.0);
    a *= a;                                          // (it fades out without an edge the eye finds)
  } else if (in.kind > 2.5) {
    a = clamp(0.5 - (length(in.local) - in.extent.x) / in.pixel, 0.0, 1.0);
  } else {
    const float d = abs(length(in.local) - (in.extent.x - in.line * 0.5)) - in.line * 0.5;
    a = clamp(0.5 - d / in.pixel, 0.0, 1.0);
  }
  const float alpha = in.colour.a * a;
  return float4(in.colour.rgb * alpha, alpha);
}
