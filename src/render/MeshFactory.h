#pragma once

#include "render/Mesh.h"

// Procedural primitives. All are centered at the origin, use counter-clockwise
// winding for front faces, and have outward-facing normals.
namespace MeshFactory {

// Axis-aligned cube with edge length `size`. 24 vertices so each face has flat normals.
Mesh cube(float size = 1.0f);

// Flat plane on XZ facing +Y. `uvRepeat` tiles the texture that many times across it.
Mesh plane(float width, float depth, int subdivisions = 1, float uvRepeat = 1.0f);

// Cylinder along Y from -height/2 to +height/2, with top and bottom caps.
Mesh cylinder(float radius, float height, int segments = 24);

// UV sphere.
Mesh sphere(float radius, int sectors = 32, int stacks = 16);

// Unit quad on the XY plane facing +Z (used for billboards such as health bars).
Mesh quad(float size = 1.0f);

// Flat ring on XZ facing +Y with outer radius 1 and inner radius `innerRatio`
// (0 gives a filled disc). Scale it to draw range circles and shockwaves.
Mesh ring(float innerRatio, int segments = 64);

// Flat-shaded cone along Y from -height/2 (base) to +height/2 (apex), with a base cap.
// 4 segments gives a pyramid. Low-poly facets suit the stylized trees and roofs.
Mesh cone(float radius, float height, int segments = 8);

// Faceted rock: a low-poly sphere with deterministic per-vertex jitter, flat shaded.
Mesh rock();

// Flat-shaded lumpy ball (subdivided octahedron with jitter) for foliage.
Mesh blob();

// Tapered cylinder (diameter 1 at the bottom, `topRatio` at the top, height 1).
Mesh frustum(float topRatio, int segments = 7);

// Six-sided double pyramid, 1 wide and 1 tall.
Mesh crystal();

// A tuft of grass blades standing on the origin, visible from both sides.
Mesh tuft();

}  // namespace MeshFactory
