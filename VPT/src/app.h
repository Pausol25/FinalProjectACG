#ifndef VPT_APP_H
#define VPT_APP_H

// Helpers defined in main.cpp and shared with presentation.cpp
#include <cstdint>
#include <string>

#include "scenes/scenes.h"

class Camera;
class Shader;
class Film;
class Scene;

// Render loop (jittered samples, deterministic seed per pixel, OpenMP over the rows)
void raytraceVPT(Camera* cam, Shader* shader, Film* film, Scene& scene, int spp,
                 uint32_t seedOffset = 0);

// Camera of the forest scene: 0 = front, 1 = side, 2 = under the tree, 3 = wide shot
void applyCameraView(ForestFogParams& p, int view);

// Parameters of the forest scene for stages 1, 2, 3 and 5 (and the output name)
ForestFogParams forestParams(int stage, std::string& renderName, int view);

// Stage 4: one cell of the g x sigma_s parameter study
ForestFogParams studyParams(double sigmaS, double g, int view);

#endif // VPT_APP_H
