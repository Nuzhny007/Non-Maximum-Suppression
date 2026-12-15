[![Build Ubuntu](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/ubuntu.yml/badge.svg)](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/ubuntu.yml)
[![Build MacOS](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/macos.yml/badge.svg)](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/macos.yml)
[![Build Windows](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/windows.yml/badge.svg)](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/windows.yml)
[![CodeQL](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/codeql-analysis.yml/badge.svg)](https://github.com/Nuzhny007/Non-Maximum-Suppression/actions/workflows/codeql-analysis.yml)

# Non-Maximum Suppression

Header-only C++17 implementation of greedy NMS and Soft-NMS.

The core algorithm has no OpenCV dependency: it works with `nms::Rect` and
`nms::Detection`. A small optional adapter in `<nms/opencv.hpp>` converts from
and to `cv::Rect`. The demo and benchmark still use OpenCV, but consumers of
the library do not have to.

## Features

- Greedy NMS for rectangles with the original bottom-edge ordering.
- Score-aware greedy NMS with `minNeighbors`, `scoreThreshold` and `minScoreSum`.
- Soft-NMS with classic, linear and Gaussian score decay.
- Deterministic ordering and tie-breaking.
- Input validation: invalid rectangles, non-finite scores/options and mismatched
  sizes fail with `std::invalid_argument` instead of producing undefined behavior.
- Safe geometry: areas are computed in `double`/`int64_t`, so large rectangles
  do not overflow `int`, and empty rectangles do not produce `NaN`.
- Output-parameter overloads are safe when the input and output vectors alias.
- Unit tests, randomized differential tests, benchmarks and CI with sanitizers.

## Requirements

- C++17 compiler.
- OpenCV is needed only for the optional demo (`core`, `imgproc`, `imgcodecs`,
  `highgui`) and benchmark (`dnn`).

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
      -DNMS_BUILD_TESTS=ON -DNMS_BUILD_DEMO=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Options:

| Option | Default | Description |
|---|---|---|
| `NMS_BUILD_TESTS` | `ON` | Build and register the unit tests with CTest. |
| `NMS_BUILD_DEMO` | `ON` | Build `nms_demo`; requires OpenCV `core`, `imgproc`, `imgcodecs`, `highgui`. |
| `NMS_BUILD_BENCHMARKS` | `OFF` | Build `nms_benchmark`; requires OpenCV `dnn`. |
| `NMS_ENABLE_SANITIZERS` | `OFF` | Add AddressSanitizer and UBSan for GCC/Clang. |

To build without OpenCV:

```bash
cmake -S . -B build -DNMS_BUILD_DEMO=OFF -DNMS_BUILD_BENCHMARKS=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## API

The public headers are:

- `<nms/rect.hpp>`: `Rect`, `Detection`, `area`, `intersectionArea`, `unionArea`, `iou`.
- `<nms/nms.hpp>`: `NmsOptions`, `SoftNmsOptions`, `Method`, `nms`, `softNms`.
- `<nms/opencv.hpp>`: conversion helpers between `cv::Rect` and `nms::Rect`.

### Basic usage

```cpp
#include <nms/nms.hpp>

#include <vector>

int main()
{
    std::vector<nms::Detection> detections{
        { nms::Rect{ 0, 0, 100, 100 }, 0.9f },
        { nms::Rect{ 10, 10, 100, 100 }, 0.8f },
        { nms::Rect{ 500, 500, 50, 50 }, 0.7f },
    };

    nms::NmsOptions options;
    options.iouThreshold = 0.3;
    options.minNeighbors = 0;

    std::vector<nms::Detection> kept = nms::nms(detections, options);

    std::vector<nms::Detection> reused;
    nms::nms(detections, reused, options); // output-parameter overload

    return 0;
}
```

### Soft-NMS

```cpp
nms::SoftNmsOptions softOptions;
softOptions.iouThreshold = 0.3;
softOptions.scoreThreshold = 0.5;
softOptions.method = nms::Method::Gaussian;
softOptions.sigma = 0.5;

std::vector<nms::Detection> result = nms::softNms(detections, softOptions);
```

### OpenCV interoperability

```cpp
#include <nms/nms.hpp>
#include <nms/opencv.hpp>

std::vector<cv::Rect> rects{ /* ... */ };
std::vector<float> scores{ /* ... */ };

std::vector<nms::Detection> detections =
    nms::opencv::toDetections(rects, scores);

nms::NmsOptions options;
options.iouThreshold = 0.5;
std::vector<nms::Detection> kept = nms::nms(detections, options);
std::vector<cv::Rect> keptRects = nms::opencv::toCvRects(kept);
```

`toDetections` throws `std::invalid_argument` when the two input vectors have
different sizes.

The namespace and the greedy function are both named `nms`, so call the
function qualified as `nms::nms(...)`; avoid unqualified `nms(...)` after
`using namespace nms;`.

## Semantics

All algorithms use

```
IoU(A, B) = area(A ∩ B) / area(A ∪ B)
```

and suppress/decay a box when `IoU > iouThreshold` (strict comparison). A box
with `IoU == iouThreshold` is not suppressed.

### Greedy NMS

- Rectangle overload `nms(const std::vector<Rect>&, ...)` sorts by the bottom
  edge (`y + height`) descending, with ties broken by the original input index
  ascending. It ignores `scoreThreshold` and `minScoreSum`.
- Detection overload `nms(const std::vector<Detection>&, ...)` sorts by score
  descending, with ties broken by the original input index ascending. Its output
  scores are non-increasing.
- `scoreThreshold`: candidates with `score < scoreThreshold` are dropped before
  NMS. A score equal to the threshold is kept.
- `minNeighbors` (default `0`): a box is returned only if it suppressed at least
  `minNeighbors` other still-active boxes. `0` is standard greedy NMS. Note that
  a box still suppresses its neighbors even when it is not returned because of
  this condition, and an isolated box is dropped when `minNeighbors > 0`.
- `minScoreSum` (default `0`): a box is returned only if its score plus the
  scores of the boxes it suppressed is at least `minScoreSum`.
- The result is in greedy selection order. Rectangle output order follows the
  bottom-edge ordering; detection output order follows score ordering.

### Soft-NMS

Soft-NMS repeatedly selects the remaining box with the highest current score
(ties: lower original input index first), adds it to the result, and processes
the remaining boxes whose IoU with the selected box is greater than
`iouThreshold`:

- `Method::Classic`: remove the box immediately.
- `Method::Linear`: `score *= 1 - IoU`.
- `Method::Gaussian`: `score *= exp(-IoU * IoU / sigma)`, with `sigma > 0`.

Boxes are removed if the score after decay is strictly below `scoreThreshold`;
boxes with score below `scoreThreshold` are also removed before the algorithm
starts. `Method::Classic` is equivalent to score-aware greedy NMS with
`minNeighbors = 0`, `minScoreSum = 0` and the same thresholds.

The result is in selection order; its scores are the decayed scores at the time
the box was selected and are non-increasing. `sigma` is ignored for Classic and
Linear methods.

## Validation and safety

The following conditions throw `std::invalid_argument`:

- rectangle `width <= 0` or `height <= 0`;
- non-finite detection score;
- non-finite option values;
- `iouThreshold` outside `[0, 1]`;
- negative `minNeighbors`;
- `sigma <= 0` when `Method::Gaussian` is used;
- an unknown `Method` value.

Input coordinates may be negative. Empty input vectors return an empty result.
`nms::iou` itself is total and returns `0` for invalid rectangles or an empty
union; it never returns `NaN`.

Validation is explicit and does not depend on `assert`, so it also works in
Release builds with `NDEBUG`.

## Demo

```bash
./build/nms_demo --list
./build/nms_demo soft-nms
./build/nms_demo scores-min-sum --no-gui --out /tmp/nms_demo
```

Cases: `only-rect-0`, `only-rect-1`, `only-rect-2`, `scores`,
`scores-min-sum`, `soft-nms` (default). Without `--no-gui` the demo opens
OpenCV windows; with `--no-gui` it writes `PREFIX_before.png` and
`PREFIX_after.png`. If a GUI is unavailable, the demo falls back to writing
images.

Screenshots from the original demo:

![Simple with neighbors](data/simple_n1.png)
![With scores](data/score.png)
![With scores and minimum score sum](data/score_min08.png)

## Benchmarks

```bash
cmake -S . -B build -DNMS_BUILD_BENCHMARKS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel --target nms_benchmark
./build/nms_benchmark --sizes 1000,10000 --repeat 5
```

The benchmark compares `nms::nms` with `cv::dnn::NMSBoxes` on generated dense
clusters of overlapping boxes. Default sizes are `1000,10000,100000`; use
`--sizes` for a quick run. Both algorithms are quadratic in the worst case, so
the 100000-box run can take a while.

## Tests and CI

The test suite is plain C++ with no external test framework dependency and is
run through CTest. It covers:

- IoU geometry, degenerate rectangles and large boxes that used to overflow
  `int`;
- validation and exception behavior;
- rectangle and score-aware NMS, threshold boundaries, tie-breaking, output
  aliasing and reuse;
- `minNeighbors`, `minScoreSum` and `scoreThreshold`;
- all Soft-NMS methods, decay values, threshold boundaries and stale-output
  regressions;
- OpenCV conversion helpers and their size-mismatch validation (when OpenCV is
  available);
- property checks (non-increasing scores, pairwise IoU of NMS output, input
  immutability, determinism);
- randomized differential tests against independent reference
  implementations of NMS and Soft-NMS.

CI runs the tests on Ubuntu, macOS and Windows; the Ubuntu build also includes
an AddressSanitizer/UBSan job, and the Windows job runs a Debug build with
checked MSVC iterators.

## Migration from the old API

The old `nms.h`, `nms(...)`, `nms2(...)` and `soft_nms(...)` functions were
replaced by the namespace `nms` and the `Options` structures. This is an
intentional breaking change.

| Old API | New API |
|---|---|
| `nms(srcRects, resRects, thresh, neighbors)` | `nms::nms(rects, result, options)` with `NmsOptions` |
| `nms2(srcRects, scores, resRects, thresh, neighbors, minSum)` | convert to `std::vector<nms::Detection>` and call `nms::nms(detections, options)` |
| `soft_nms(rects, scores, res, resScores, iouThresh, scoreThresh, method, sigma)` | convert to `std::vector<nms::Detection>` and call `nms::softNms(detections, options)` |

The old `nms.h` header is intentionally removed; include `<nms/nms.hpp>`
(and `<nms/opencv.hpp>` for OpenCV conversions).

## License

MIT. See [LICENSE](LICENSE).
