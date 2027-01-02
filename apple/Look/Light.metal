// The look of both apps – its shapes, drawn by the GPU: rounded tiles, dots, soft light, rings.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Everything that moves is one of seven shapes, each a quad of its own (instanced): a rounded rectangle filled with one colour
// or two, light that falls off to nothing at its rim, a ring, a dot, a piece of a string, and a strip of cut paper. Each is cut out of its quad by its distance from the shape's edge, a
// pixel soft, so edges stay smooth at any size and on any screen. Colours are straight alpha in; what comes out is
// premultiplied (the pipeline blends one, one minus source alpha). Shapes.swift makes them.

#include <metal_stdlib>
using namespace metal;

struct Shape {
  float2 centre;      // points, from the view's top left
  float2 extent;      // half its width and height, points
  float4 colour;
  float radius;       // a rectangle's corners, points; half as thick as a string is
  float kind;         // 0 rounded rectangle, 1 light, 2 ring, 3 dot, 4 string, 5 a rectangle of two colours, 6 paper: a strip whose upper edge
                      // goes from radius under the box's top at the left to line at the right, darker at its foot by lift
  float line;         // a ring's width, points; a rectangle: how light its upper rim is, 0 to 1; of two colours: the second, 0xRRGGBB
  float lift;         // a rectangle: how much lighter its top is than its middle (and darker its foot), 0 to 1; a string: 1 it falls to
                      // the right, -1 it rises
};

struct Frame {
  float2 size;        // the view, points
  float scale;        // pixels a point
  float grain;        // how much lighter or darker its specks are, 0: none
};

struct Out {
  float4 position [[position]];
  float2 local;       // points from the shape's centre
  float2 extent;
  float4 colour;
  float radius;
  float kind;
  float line [[flat]];
  float lift;
  float pixel;        // a pixel, in points
  float grain [[flat]];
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
  o.lift = s.lift;
  o.pixel = pixel;
  o.grain = frame.grain;
  return o;
}

fragment float4 light_fragment(Out in [[stage_in]]) {
  float a;
  float3 rgb = in.colour.rgb;
  if (in.kind > 5.5) {
    // (its sides are cut hard, so that the next strip joins without a seam)
    const float edge = mix(in.radius, in.line, clamp(0.5 + 0.5 * in.local.x / max(in.extent.x, 0.0001), 0.0, 1.0)) - in.extent.y;
    a = abs(in.local.x) <= in.extent.x && in.local.y <= in.extent.y ? clamp(0.5 + (in.local.y - edge) / in.pixel, 0.0, 1.0) : 0.0;
    rgb *= 1.0 - in.lift * clamp(0.5 + 0.5 * in.local.y / max(in.extent.y, in.pixel), 0.0, 1.0);
  } else if (in.kind > 4.5) {
    const float r = min(in.radius, min(in.extent.x, in.extent.y));
    const float2 q = abs(in.local) - in.extent + r;
    a = clamp(0.5 - (length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r) / in.pixel, 0.0, 1.0);
    const float3 head = float3(floor(in.line / 65536.0), fmod(floor(in.line / 256.0), 256.0), fmod(in.line, 256.0)) / 255.0;
    const float2 u = in.local / max(in.extent, in.pixel);
    rgb = mix(rgb, head, clamp(0.5 + 0.18 * u.x - 0.36 * u.y, 0.0, 1.0));
  } else if (in.kind > 3.5) {
    const float2 end = float2(in.extent.x - in.radius, (in.extent.y - in.radius) * in.lift);
    const float along = clamp(dot(in.local, end) / max(dot(end, end), 0.0001), -1.0, 1.0);
    a = clamp(0.5 - (length(in.local - end * along) - in.radius) / in.pixel, 0.0, 1.0);
  } else if (in.kind < 0.5) {
    const float r = min(in.radius, min(in.extent.x, in.extent.y));
    const float2 q = abs(in.local) - in.extent + r;
    const float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    a = clamp(0.5 - d / in.pixel, 0.0, 1.0);
    const float down = clamp(in.local.y / max(in.extent.y, in.pixel), -1.0, 1.0);
    rgb *= 1.0 - in.lift * down;
    rgb = mix(rgb, float3(1.0), in.line * clamp(1.0 + d / 1.5, 0.0, 1.0) * max(-down, 0.0));
    rgb = min(rgb, float3(1.0));
  } else if (in.kind < 1.5) {
    a = clamp(1.0 - length(in.local) / max(in.extent.x, in.pixel), 0.0, 1.0);
    a *= a;                                          // (it fades out without an edge the eye finds)
  } else if (in.kind > 2.5) {
    a = clamp(0.5 - (length(in.local) - in.extent.x) / in.pixel, 0.0, 1.0);
  } else {
    const float d = abs(length(in.local) - (in.extent.x - in.line * 0.5)) - in.line * 0.5;
    a = clamp(0.5 - d / in.pixel, 0.0, 1.0);
  }
  if (in.grain > 0.0) {
    // (specks of two pixels that stay where they are: all the shapes at a place are lighter or darker together)
    const float2 speck = floor(in.position.xy * 0.5);
    const float n = fract(sin(dot(speck, float2(12.9898, 78.233))) * 43758.5453);
    rgb = clamp(rgb * (1.0 + in.grain * (2.0 * n - 1.0)), 0.0, 1.0);
  }
  const float alpha = in.colour.a * a;
  return float4(rgb * alpha, alpha);
}
