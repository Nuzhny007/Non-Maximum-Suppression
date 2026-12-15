#include "test_framework.hpp"

#include "nms/nms.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace nn = nms;

using nms::Detection;
using nms::Method;
using nms::NmsOptions;
using nms::Rect;
using nms::SoftNmsOptions;
using nms::area;
using nms::intersectionArea;
using nms::iou;
using nms::unionArea;

namespace {

Detection makeDetection(int x, int y, int width, int height, float score)
{
    return Detection{ Rect{ x, y, width, height }, score };
}

double referenceIou(const Rect& a, const Rect& b)
{
    const double ax1 = static_cast<double>(a.x);
    const double ay1 = static_cast<double>(a.y);
    const double ax2 = ax1 + static_cast<double>(a.width);
    const double ay2 = ay1 + static_cast<double>(a.height);
    const double bx1 = static_cast<double>(b.x);
    const double by1 = static_cast<double>(b.y);
    const double bx2 = bx1 + static_cast<double>(b.width);
    const double by2 = by1 + static_cast<double>(b.height);

    const double width = std::min(ax2, bx2) - std::max(ax1, bx1);
    const double height = std::min(ay2, by2) - std::max(ay1, by1);
    if (width <= 0.0 || height <= 0.0)
        return 0.0;

    const double inter = width * height;
    const double unionArea = static_cast<double>(a.width) * a.height +
                             static_cast<double>(b.width) * b.height - inter;
    return unionArea > 0.0 ? inter / unionArea : 0.0;
}

bool sameDetections(const std::vector<Detection>& a, const std::vector<Detection>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!(a[i] == b[i]))
            return false;
    }
    return true;
}

std::vector<Detection> referenceNms(const std::vector<Detection>& detections,
                                    const NmsOptions& options)
{
    struct Node
    {
        Detection detection;
        std::size_t index;
        bool active;
    };

    std::vector<Node> nodes;
    for (std::size_t i = 0; i < detections.size(); ++i)
    {
        if (static_cast<double>(detections[i].score) >= options.scoreThreshold)
            nodes.push_back({ detections[i], i, true });
    }

    std::vector<Detection> result;
    while (true)
    {
        std::size_t best = nodes.size();
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            if (!nodes[i].active)
                continue;
            if (best == nodes.size() ||
                nodes[i].detection.score > nodes[best].detection.score ||
                (nodes[i].detection.score == nodes[best].detection.score &&
                 nodes[i].index < nodes[best].index))
            {
                best = i;
            }
        }
        if (best == nodes.size())
            break;

        nodes[best].active = false;
        int neighbors = 0;
        double scoreSum = static_cast<double>(nodes[best].detection.score);

        for (std::size_t j = 0; j < nodes.size(); ++j)
        {
            if (!nodes[j].active)
                continue;
            if (referenceIou(nodes[best].detection.rect, nodes[j].detection.rect) >
                options.iouThreshold)
            {
                nodes[j].active = false;
                ++neighbors;
                scoreSum += static_cast<double>(nodes[j].detection.score);
            }
        }

        if (neighbors >= options.minNeighbors && scoreSum >= options.minScoreSum)
            result.push_back(nodes[best].detection);
    }
    return result;
}

std::vector<Detection> referenceSoftNms(const std::vector<Detection>& detections,
                                        const SoftNmsOptions& options)
{
    struct Node
    {
        Detection detection;
        std::size_t index;
        bool active;
    };

    std::vector<Node> nodes;
    for (std::size_t i = 0; i < detections.size(); ++i)
    {
        if (static_cast<double>(detections[i].score) >= options.scoreThreshold)
            nodes.push_back({ detections[i], i, true });
    }

    std::vector<Detection> result;
    while (true)
    {
        std::size_t best = nodes.size();
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            if (!nodes[i].active)
                continue;
            if (best == nodes.size() ||
                nodes[i].detection.score > nodes[best].detection.score ||
                (nodes[i].detection.score == nodes[best].detection.score &&
                 nodes[i].index < nodes[best].index))
            {
                best = i;
            }
        }
        if (best == nodes.size())
            break;

        nodes[best].active = false;
        const Detection selected = nodes[best].detection;
        result.push_back(selected);

        for (Node& node : nodes)
        {
            if (!node.active)
                continue;

            const double overlap = referenceIou(selected.rect, node.detection.rect);
            if (!(overlap > options.iouThreshold))
                continue;

            if (options.method == Method::Classic)
            {
                node.active = false;
                continue;
            }

            const double weight =
                options.method == Method::Linear
                    ? 1.0 - overlap
                    : std::exp(-(overlap * overlap) / options.sigma);
            const double newScore =
                static_cast<double>(node.detection.score) * weight;
            if (newScore < options.scoreThreshold)
            {
                node.active = false;
            }
            else
            {
                node.detection.score = static_cast<float>(newScore);
            }
        }
    }
    return result;
}

} // namespace

TEST_CASE(TestIouBasics)
{
    CHECK_NEAR(iou(Rect{ 0, 0, 10, 10 }, Rect{ 5, 5, 10, 10 }), 25.0 / 175.0, 1e-12);
    CHECK_NEAR(iou(Rect{ 0, 0, 10, 10 }, Rect{ 2, 2, 4, 4 }), 0.16, 1e-12);
    CHECK_EQ(iou(Rect{ 0, 0, 10, 10 }, Rect{ 10, 0, 10, 10 }), 0.0);
    CHECK_NEAR(iou(Rect{ 0, 0, 10, 10 }, Rect{ 0, 0, 10, 10 }), 1.0, 1e-12);
    CHECK_NEAR(iou(Rect{ -10, -10, 20, 20 }, Rect{ 0, 0, 10, 10 }), 0.25, 1e-12);
    CHECK_NEAR(area(Rect{ 0, 0, 10, 20 }), 200.0, 1e-12);
    CHECK_NEAR(intersectionArea(Rect{ 0, 0, 10, 10 }, Rect{ 5, 5, 10, 10 }), 25.0, 1e-12);
    CHECK_NEAR(unionArea(Rect{ 0, 0, 10, 10 }, Rect{ 5, 5, 10, 10 }), 175.0, 1e-12);
}

TEST_CASE(TestDegenerateAndHugeRectangles)
{
    const Rect empty{ 0, 0, 0, 0 };
    CHECK_EQ(area(empty), 0.0);
    CHECK_EQ(intersectionArea(empty, empty), 0.0);
    CHECK_EQ(unionArea(empty, empty), 0.0);
    CHECK(!std::isnan(iou(empty, empty)));
    CHECK_EQ(iou(empty, empty), 0.0);
    CHECK_EQ(area(Rect{ 0, 0, -10, 10 }), 0.0);
    CHECK_EQ(iou(Rect{ 0, 0, -10, 10 }, Rect{ 0, 0, 10, 10 }), 0.0);

    const Rect huge{ 0, 0, 50000, 50000 };
    CHECK_NEAR(area(huge), 2.5e9, 1.0);
    CHECK_NEAR(intersectionArea(huge, huge), 2.5e9, 1.0);
    CHECK_NEAR(iou(huge, huge), 1.0, 1e-12);
}

TEST_CASE(TestValidation)
{
    const std::vector<Rect> oneRect{ Rect{ 0, 0, 10, 10 } };
    const std::vector<Detection> oneDetection{ makeDetection(0, 0, 10, 10, 0.5f) };

    NmsOptions options;
    options.iouThreshold = -0.01;
    CHECK_THROWS((nn::nms(oneRect, options)), std::invalid_argument);
    CHECK_THROWS((nn::nms(std::vector<Rect>{}, options)), std::invalid_argument);
    options = NmsOptions{};
    options.iouThreshold = 1.01;
    CHECK_THROWS((nn::nms(oneRect, options)), std::invalid_argument);
    options = NmsOptions{};
    options.iouThreshold = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS((nn::nms(oneRect, options)), std::invalid_argument);
    options = NmsOptions{};
    options.iouThreshold = std::numeric_limits<double>::infinity();
    CHECK_THROWS((nn::nms(oneDetection, options)), std::invalid_argument);
    options = NmsOptions{};
    options.minNeighbors = -1;
    CHECK_THROWS((nn::nms(oneDetection, options)), std::invalid_argument);
    options = NmsOptions{};
    options.scoreThreshold = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS((nn::nms(oneDetection, options)), std::invalid_argument);
    options = NmsOptions{};
    options.minScoreSum = std::numeric_limits<double>::infinity();
    CHECK_THROWS((nn::nms(oneDetection, options)), std::invalid_argument);

    CHECK_THROWS((nn::nms(std::vector<Rect>{ Rect{ 0, 0, 0, 10 } }, NmsOptions{})),
                 std::invalid_argument);
    CHECK_THROWS((nn::nms(std::vector<Rect>{ Rect{ 0, 0, 10, -1 } }, NmsOptions{})),
                 std::invalid_argument);
    CHECK_THROWS((nn::nms(std::vector<Detection>{ makeDetection(0, 0, 0, 10, 0.5f) },
                      NmsOptions{})),
                 std::invalid_argument);
    CHECK_THROWS((nn::nms(std::vector<Detection>{ makeDetection(
                      0, 0, 10, 10, std::numeric_limits<float>::quiet_NaN()) },
                      NmsOptions{})),
                 std::invalid_argument);
    CHECK_THROWS((nn::nms(std::vector<Detection>{ makeDetection(
                      0, 0, 10, 10, std::numeric_limits<float>::infinity()) },
                      NmsOptions{})),
                 std::invalid_argument);

    SoftNmsOptions softOptions;
    softOptions.iouThreshold = -0.1;
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);
    softOptions = SoftNmsOptions{};
    softOptions.scoreThreshold = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);
    softOptions = SoftNmsOptions{};
    softOptions.sigma = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);
    softOptions = SoftNmsOptions{};
    softOptions.method = Method::Gaussian;
    softOptions.sigma = 0.0;
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);
    softOptions.sigma = -1.0;
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);
    softOptions = SoftNmsOptions{};
    softOptions.method = static_cast<Method>(99);
    CHECK_THROWS((nn::softNms(oneDetection, softOptions)), std::invalid_argument);

    softOptions = SoftNmsOptions{};
    softOptions.method = Method::Linear;
    softOptions.sigma = 0.0;
    const std::vector<Detection> linearResult = nn::softNms(oneDetection, softOptions);
    CHECK_EQ(linearResult.size(), 1u);

    CHECK_THROWS((nn::softNms(std::vector<Detection>{ makeDetection(0, 0, 0, 10, 0.5f) },
                          SoftNmsOptions{})),
                 std::invalid_argument);
    CHECK_THROWS((nn::softNms(std::vector<Detection>{ makeDetection(
                      0, 0, 10, 10, std::numeric_limits<float>::quiet_NaN()) },
                      SoftNmsOptions{})),
                 std::invalid_argument);
}

TEST_CASE(TestRectNmsBasic)
{
    const std::vector<Rect> rects{
        Rect{ 0, 0, 100, 100 },
        Rect{ 0, 50, 100, 100 },
        Rect{ 500, 500, 50, 50 },
    };

    const std::vector<Rect> result = nn::nms(rects);
    CHECK_EQ(result.size(), 2u);
    CHECK(result[0] == (Rect{ 500, 500, 50, 50 }));
    CHECK(result[1] == (Rect{ 0, 50, 100, 100 }));

    const std::vector<Rect> unchangedCopy = rects;
    CHECK(rects == unchangedCopy);
    CHECK(nn::nms(std::vector<Rect>{}).empty());

    std::vector<Rect> alias = rects;
    nn::nms(alias, alias);
    CHECK(alias == result);
}

TEST_CASE(TestRectNmsThresholdAndOrdering)
{
    // IoU is exactly 0.25. The comparison is strict, so both boxes survive at
    // threshold 0.25 and the second one is suppressed just below it.
    const std::vector<Rect> pair{
        Rect{ 0, 0, 100, 100 },
        Rect{ 60, 0, 100, 100 },
    };
    NmsOptions options;
    options.iouThreshold = 0.25;
    const std::vector<Rect> both = nn::nms(pair, options);
    CHECK_EQ(both.size(), 2u);

    options.iouThreshold = 0.2499;
    const std::vector<Rect> one = nn::nms(pair, options);
    CHECK_EQ(one.size(), 1u);
    CHECK(one[0] == (Rect{ 0, 0, 100, 100 }));

    // Equal bottom edges are ordered by input index.
    const std::vector<Rect> sameBottom{
        Rect{ 100, 0, 10, 10 },
        Rect{ 0, 0, 10, 10 },
    };
    const std::vector<Rect> ordered = nn::nms(sameBottom);
    CHECK_EQ(ordered.size(), 2u);
    CHECK(ordered[0] == (Rect{ 100, 0, 10, 10 }));
    CHECK(ordered[1] == (Rect{ 0, 0, 10, 10 }));
}

TEST_CASE(TestRectNmsNeighborsAndOverflow)
{
    const std::vector<Rect> duplicates{
        Rect{ 0, 0, 100, 100 },
        Rect{ 0, 0, 100, 100 },
    };

    NmsOptions options;
    options.minNeighbors = 0;
    CHECK_EQ(nn::nms(duplicates, options).size(), 1u);

    options.minNeighbors = 1;
    const std::vector<Rect> keptOne = nn::nms(duplicates, options);
    CHECK_EQ(keptOne.size(), 1u);
    CHECK(keptOne[0] == (Rect{ 0, 0, 100, 100 }));

    options.minNeighbors = 2;
    CHECK(nn::nms(duplicates, options).empty());
    options.minNeighbors = 1;
    CHECK(nn::nms(std::vector<Rect>{ Rect{ 0, 0, 10, 10 } }, options).empty());

    const Rect huge{ 0, 0, 50000, 50000 };
    const std::vector<Rect> hugeRects{ huge, huge };
    CHECK_EQ(nn::nms(hugeRects, NmsOptions{}).size(), 1u);
}

TEST_CASE(TestDetectionNmsScoresAndTies)
{
    const std::vector<Detection> detections{
        makeDetection(0, 0, 100, 100, 0.5f),
        makeDetection(0, 0, 100, 100, 0.9f),
        makeDetection(500, 500, 50, 50, 0.2f),
    };

    const std::vector<Detection> result = nn::nms(detections);
    CHECK_EQ(result.size(), 2u);
    CHECK_EQ(result[0].score, 0.9f);
    CHECK_EQ(result[1].score, 0.2f);

    const std::vector<Detection> copy = detections;
    CHECK(detections == copy);

    // Equal scores: the earlier input box wins.
    const std::vector<Detection> tie{
        makeDetection(0, 0, 100, 100, 0.8f),
        makeDetection(10, 0, 100, 100, 0.8f),
    };
    const std::vector<Detection> tieResult = nn::nms(tie);
    CHECK_EQ(tieResult.size(), 1u);
    CHECK(tieResult[0].rect == (Rect{ 0, 0, 100, 100 }));

    std::vector<Detection> alias = detections;
    nn::nms(alias, alias);
    CHECK(alias == result);
    CHECK(nn::nms(std::vector<Detection>{}).empty());
}

TEST_CASE(TestDetectionNmsThresholds)
{
    const std::vector<Detection> detections{
        makeDetection(0, 0, 10, 10, 0.5f),
        makeDetection(100, 0, 10, 10, 0.4f),
        makeDetection(200, 0, 10, 10, 0.8f),
    };

    NmsOptions options;
    options.scoreThreshold = 0.5;
    const std::vector<Detection> kept = nn::nms(detections, options);
    CHECK_EQ(kept.size(), 2u);
    CHECK_EQ(kept[0].score, 0.8f);
    CHECK_EQ(kept[1].score, 0.5f);

    options.scoreThreshold = 0.8;
    const std::vector<Detection> exact = nn::nms(detections, options);
    CHECK_EQ(exact.size(), 1u);
    CHECK_EQ(exact[0].score, 0.8f);

    options.scoreThreshold = 0.81;
    CHECK(nn::nms(detections, options).empty());
}

TEST_CASE(TestDetectionNmsNeighborsAndScoreSum)
{
    // A (0.75) suppresses B (0.5); C (0.7) is isolated.
    const std::vector<Detection> detections{
        makeDetection(0, 0, 100, 100, 0.75f),
        makeDetection(0, 0, 100, 100, 0.5f),
        makeDetection(500, 500, 50, 50, 0.7f),
    };

    NmsOptions options;
    options.minNeighbors = 1;
    const std::vector<Detection> one = nn::nms(detections, options);
    CHECK_EQ(one.size(), 1u);
    CHECK_EQ(one[0].score, 0.75f);

    options.minNeighbors = 2;
    CHECK(nn::nms(detections, options).empty());

    const std::vector<Detection> pair{
        makeDetection(0, 0, 100, 100, 0.75f),
        makeDetection(0, 0, 100, 100, 0.5f),
    };
    options = NmsOptions{};
    options.minScoreSum = 1.25;
    const std::vector<Detection> summed = nn::nms(pair, options);
    CHECK_EQ(summed.size(), 1u);
    CHECK_EQ(summed[0].score, 0.75f);

    options.minScoreSum = 1.2501;
    CHECK(nn::nms(pair, options).empty());
}

TEST_CASE(TestSoftNmsLinearAndGaussian)
{
    // IoU of the two boxes is exactly 0.25.
    const std::vector<Detection> pair{
        makeDetection(0, 0, 100, 100, 0.9f),
        makeDetection(60, 0, 100, 100, 0.8f),
    };

    SoftNmsOptions options;
    options.iouThreshold = 0.2;
    options.method = Method::Linear;
    const std::vector<Detection> linear = nn::softNms(pair, options);
    CHECK_EQ(linear.size(), 2u);
    CHECK(linear[0].rect == (Rect{ 0, 0, 100, 100 }));
    CHECK_EQ(linear[0].score, 0.9f);
    CHECK(linear[1].rect == (Rect{ 60, 0, 100, 100 }));
    CHECK_NEAR(linear[1].score, 0.8 * (1.0 - 0.25), 1e-6);

    options.method = Method::Gaussian;
    options.sigma = 0.5;
    const std::vector<Detection> gaussian = nn::softNms(pair, options);
    CHECK_EQ(gaussian.size(), 2u);
    CHECK_EQ(gaussian[0].score, 0.9f);
    CHECK_NEAR(gaussian[1].score, 0.8 * std::exp(-(0.25 * 0.25) / 0.5), 1e-6);

    const std::vector<Detection> copy = pair;
    CHECK(pair == copy);
}

TEST_CASE(TestSoftNmsClassicAndThresholds)
{
    const std::vector<Detection> pair{
        makeDetection(0, 0, 100, 100, 0.9f),
        makeDetection(60, 0, 100, 100, 0.8f),
    };

    SoftNmsOptions options;
    options.iouThreshold = 0.2;
    options.method = Method::Classic;
    options.scoreThreshold = 0.0;
    const std::vector<Detection> classic = nn::softNms(pair, options);
    CHECK_EQ(classic.size(), 1u);
    CHECK(classic[0].rect == (Rect{ 0, 0, 100, 100 }));

    // A zero threshold must not keep boxes with zero weight (ClassicNMS).
    const std::vector<Detection> duplicates{
        makeDetection(0, 0, 100, 100, 0.9f),
        makeDetection(0, 0, 100, 100, 0.7f),
    };
    options.iouThreshold = 0.3;
    const std::vector<Detection> dedup = nn::softNms(duplicates, options);
    CHECK_EQ(dedup.size(), 1u);
    CHECK_EQ(dedup[0].score, 0.9f);

    // Initial score threshold: lower-scored boxes are dropped before NMS.
    const std::vector<Detection> three{
        makeDetection(0, 0, 10, 10, 0.9f),
        makeDetection(100, 0, 10, 10, 0.4f),
        makeDetection(200, 0, 10, 10, 0.6f),
    };
    options = SoftNmsOptions{};
    options.method = Method::Linear;
    options.scoreThreshold = 0.5;
    const std::vector<Detection> filtered = nn::softNms(three, options);
    CHECK_EQ(filtered.size(), 2u);
    CHECK_EQ(filtered[0].score, 0.9f);
    CHECK_EQ(filtered[1].score, 0.6f);

    // Decay pushes the second box below the threshold and removes it.
    options = SoftNmsOptions{};
    options.method = Method::Linear;
    options.iouThreshold = 0.2;
    options.scoreThreshold = 0.7;
    const std::vector<Detection> decayed = nn::softNms(pair, options);
    CHECK_EQ(decayed.size(), 1u);
    CHECK(decayed[0].rect == (Rect{ 0, 0, 100, 100 }));

    // The new score 0.8 * 0.75 = 0.6 is kept at threshold 0.6 (>=).
    options.scoreThreshold = 0.6;
    const std::vector<Detection> boundary = nn::softNms(pair, options);
    CHECK_EQ(boundary.size(), 2u);

    // Classic soft-NMS is equivalent to greedy score-aware NMS.
    SoftNmsOptions classicOptions;
    classicOptions.iouThreshold = 0.2;
    classicOptions.scoreThreshold = 0.5;
    classicOptions.method = Method::Classic;
    NmsOptions greedyOptions;
    greedyOptions.iouThreshold = 0.2;
    greedyOptions.scoreThreshold = 0.5;
    CHECK(nn::softNms(pair, classicOptions) == nn::nms(pair, greedyOptions));
}

TEST_CASE(TestSoftNmsOrderingTiesAndAliasing)
{
    const std::vector<Detection> far{
        makeDetection(0, 0, 10, 10, 0.2f),
        makeDetection(100, 0, 10, 10, 0.9f),
    };
    const std::vector<Detection> ordered = nn::softNms(far);
    CHECK_EQ(ordered.size(), 2u);
    CHECK_EQ(ordered[0].score, 0.9f);
    CHECK_EQ(ordered[1].score, 0.2f);

    const std::vector<Detection> tie{
        makeDetection(0, 0, 100, 100, 0.8f),
        makeDetection(10, 0, 100, 100, 0.8f),
    };
    SoftNmsOptions options;
    options.method = Method::Classic;
    const std::vector<Detection> tieResult = nn::softNms(tie, options);
    CHECK_EQ(tieResult.size(), 1u);
    CHECK(tieResult[0].rect == (Rect{ 0, 0, 100, 100 }));

    const std::vector<Detection> pair{
        makeDetection(0, 0, 100, 100, 0.9f),
        makeDetection(60, 0, 100, 100, 0.8f),
    };
    options = SoftNmsOptions{};
    options.iouThreshold = 0.2;
    const std::vector<Detection> expected = nn::softNms(pair, options);
    std::vector<Detection> alias = pair;
    nn::softNms(alias, alias, options);
    CHECK(alias == expected);
    CHECK_EQ(alias.size(), 2u);
}

TEST_CASE(TestPropertiesAndDeterminism)
{
    std::mt19937 rng(777u);
    std::uniform_int_distribution<int> xDistribution(-50, 150);
    std::uniform_int_distribution<int> yDistribution(-50, 150);
    std::uniform_int_distribution<int> widthDistribution(1, 80);
    std::uniform_int_distribution<int> heightDistribution(1, 80);
    std::uniform_real_distribution<float> scoreDistribution(0.0f, 1.0f);

    std::vector<Detection> detections;
    for (int i = 0; i < 60; ++i)
    {
        detections.push_back(makeDetection(
            xDistribution(rng), yDistribution(rng),
            widthDistribution(rng), heightDistribution(rng),
            scoreDistribution(rng)));
    }
    const std::vector<Detection> inputCopy = detections;

    NmsOptions options;
    options.iouThreshold = 0.3;
    const std::vector<Detection> first = nn::nms(detections, options);
    const std::vector<Detection> second = nn::nms(detections, options);
    CHECK(first == second);
    CHECK(detections == inputCopy);
    CHECK(first.size() <= detections.size());

    for (std::size_t i = 0; i < first.size(); ++i)
    {
        for (std::size_t j = i + 1; j < first.size(); ++j)
            CHECK(iou(first[i].rect, first[j].rect) <= options.iouThreshold + 1e-12);
        if (i > 0)
            CHECK(first[i - 1].score >= first[i].score);
    }

    SoftNmsOptions softOptions = SoftNmsOptions{};
    softOptions.method = Method::Gaussian;
    softOptions.sigma = 0.5;
    const std::vector<Detection> softFirst = nn::softNms(detections, softOptions);
    const std::vector<Detection> softSecond = nn::softNms(detections, softOptions);
    CHECK(softFirst == softSecond);
    CHECK(detections == inputCopy);
    for (std::size_t i = 0; i < softFirst.size(); ++i)
    {
        if (i > 0)
            CHECK(softFirst[i - 1].score >= softFirst[i].score);
    }
}

TEST_CASE(TestRandomizedDifferentialNms)
{
    std::mt19937 rng(0xC0FFEEu);
    std::uniform_int_distribution<int> countDistribution(0, 40);
    std::uniform_int_distribution<int> coordinateDistribution(-50, 150);
    std::uniform_int_distribution<int> sizeDistribution(1, 60);
    std::uniform_int_distribution<int> neighborDistribution(0, 2);
    std::uniform_real_distribution<float> scoreDistribution(0.0f, 1.0f);
    std::uniform_real_distribution<double> thresholdDistribution(0.0, 1.0);
    std::uniform_real_distribution<double> scoreThresholdDistribution(0.0, 0.3);
    std::uniform_real_distribution<double> scoreSumDistribution(0.0, 1.2);

    for (int iteration = 0; iteration < 200; ++iteration)
    {
        const int count = countDistribution(rng);
        std::vector<Detection> detections;
        detections.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            detections.push_back(makeDetection(
                coordinateDistribution(rng), coordinateDistribution(rng),
                sizeDistribution(rng), sizeDistribution(rng),
                scoreDistribution(rng)));
        }

        NmsOptions options;
        options.iouThreshold = thresholdDistribution(rng);
        options.minNeighbors = neighborDistribution(rng);
        options.scoreThreshold = scoreThresholdDistribution(rng);
        options.minScoreSum = scoreSumDistribution(rng);

        const std::vector<Detection> actual = nn::nms(detections, options);
        const std::vector<Detection> expected = referenceNms(detections, options);
        if (!sameDetections(actual, expected))
        {
            nms_test::fail(__FILE__, __LINE__,
                           "NMS differential mismatch at iteration " +
                               std::to_string(iteration));
            break;
        }
    }
}

TEST_CASE(TestRandomizedDifferentialSoftNms)
{
    std::mt19937 rng(0xBADC0DEu);
    std::uniform_int_distribution<int> countDistribution(0, 30);
    std::uniform_int_distribution<int> coordinateDistribution(-50, 150);
    std::uniform_int_distribution<int> sizeDistribution(1, 60);
    std::uniform_real_distribution<float> scoreDistribution(0.0f, 1.0f);
    std::uniform_real_distribution<double> thresholdDistribution(0.0, 1.0);
    std::uniform_real_distribution<double> scoreThresholdDistribution(0.0, 0.3);
    std::uniform_real_distribution<double> sigmaDistribution(0.05, 2.0);

    for (int iteration = 0; iteration < 150; ++iteration)
    {
        const int count = countDistribution(rng);
        std::vector<Detection> detections;
        detections.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            detections.push_back(makeDetection(
                coordinateDistribution(rng), coordinateDistribution(rng),
                sizeDistribution(rng), sizeDistribution(rng),
                scoreDistribution(rng)));
        }

        SoftNmsOptions options;
        options.iouThreshold = thresholdDistribution(rng);
        options.scoreThreshold = scoreThresholdDistribution(rng);
        options.method = static_cast<Method>(iteration % 3);
        options.sigma = options.method == Method::Gaussian
                            ? sigmaDistribution(rng)
                            : 0.5;

        const std::vector<Detection> actual = nn::softNms(detections, options);
        const std::vector<Detection> expected =
            referenceSoftNms(detections, options);
        if (!sameDetections(actual, expected))
        {
            nms_test::fail(__FILE__, __LINE__,
                           "Soft-NMS differential mismatch at iteration " +
                               std::to_string(iteration));
            break;
        }
    }
}
