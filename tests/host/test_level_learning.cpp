#include <cassert>
#include <cmath>
#include <cstdint>
#include "LevelLearning.h"

using namespace level_learning;

static Snapshot stable(float x, float y, float z) {
  GravityWindow window;
  uint32_t time = 1000;
  for (int i = 0; i < 16; ++i, time += 200) {
    const float g[3] = {x, y, z};
    window.push(g, time);
  }
  Snapshot result;
  assert(window.snapshot(time, result) == SampleResult::Ready);
  assert(result.count == 16);
  return result;
}

int main() {
  GravityWindow empty;
  Snapshot out;
  assert(empty.snapshot(1000, out) == SampleResult::NotReady);
  const float down[3] = {0, 0, -1};
  for (int i = 0; i < 16; ++i) empty.push(down, 1000 + i * 200);
  assert(empty.snapshot(5000, out) == SampleResult::Ready);
  assert(empty.snapshot(6001, out) == SampleResult::NotReady);

  GravityWindow moving;
  for (int i = 0; i < 16; ++i) {
    const float g[3] = {i % 2 ? 0.02F : -0.02F, 0, -1};
    moving.push(g, 1000 + i * 200);
  }
  assert(moving.snapshot(5000, out) == SampleResult::Unstable);

  Learner learner;
  const Snapshot reference = stable(0, 0, -1);
  learner.reference(reference);
  Axes axes;
  float measured = 0, required = 0;
  assert(!learner.fromMotion(stable(0.001F, 0, -1), axes, measured, required));
  assert(required >= 0.30F);
  assert(learner.hasReference());
  assert(learner.fromMotion(stable(0.01F, 0, -1), axes, measured, required));
  assert(measured > 0.5F && measured < 0.6F);
  assert(axes.front[0] > 0.99F && axes.up[2] > 0.99F);
  assert(!learner.hasReference());

  learner.reference(reference);
  assert(!learner.fromAxis(4, axes));  // +Z zeigt senkrecht nach oben
  assert(learner.hasReference());
  assert(learner.fromAxis(2, axes));   // +Y zur Deichsel
  assert(axes.front[1] > 0.99F && axes.right[0] > 0.99F);
  learner.reference(reference);
  learner.clearReference();
  assert(!learner.fromAxis(0, axes));

  Axes installed{};
  installed.up[2] = 1;
  installed.front[0] = 1;
  installed.right[1] = 1;
  invertHorizontal(installed);
  assert(installed.up[2] == 1 && installed.front[0] == -1 && installed.right[1] == -1);
  invertHorizontal(installed);
  assert(installed.front[0] == 1 && installed.right[1] == 1);

  SmoothedGravity filter;
  const float still[3] = {0, 0, 1};
  const float noisy[3] = {0.02F, 0, 0.9998F};
  filter.push(still);
  assert(filter.push(noisy)[0] < noisy[0]);
  for (int i = 0; i < 30; ++i) filter.push(noisy);
  assert(filter.push(noisy)[0] > 0.019F);  // eine echte Neigung bleibt sichtbar
  return 0;
}
