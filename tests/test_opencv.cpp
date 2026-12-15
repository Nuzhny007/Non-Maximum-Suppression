#include "test_framework.hpp"

#include "nms/nms.hpp"
#include "nms/opencv.hpp"

#include <opencv2/core/types.hpp>

#include <stdexcept>
#include <vector>

TEST_CASE(TestOpenCvConversions)
{
    const cv::Rect cvRect(1, 2, 30, 40);
    const nms::Rect rect = nms::opencv::fromCv(cvRect);
    CHECK(rect == (nms::Rect{ 1, 2, 30, 40 }));
    CHECK(nms::opencv::toCv(rect) == cvRect);

    const nms::Detection detection = nms::opencv::fromCv(cvRect, 0.75f);
    CHECK(detection.rect == rect);
    CHECK_EQ(detection.score, 0.75f);

    const std::vector<cv::Rect> rects{ cv::Rect(0, 0, 10, 10), cv::Rect(20, 20, 10, 10) };
    const std::vector<float> scores{ 0.9f, 0.4f };
    const std::vector<nms::Detection> detections =
        nms::opencv::toDetections(rects, scores);
    CHECK_EQ(detections.size(), 2u);
    CHECK(detections[0].rect == (nms::Rect{ 0, 0, 10, 10 }));
    CHECK_EQ(detections[0].score, 0.9f);
    CHECK(detections[1].rect == (nms::Rect{ 20, 20, 10, 10 }));
    CHECK_EQ(detections[1].score, 0.4f);

    const std::vector<cv::Rect> converted = nms::opencv::toCvRects(detections);
    CHECK_EQ(converted.size(), 2u);
    CHECK(converted[0] == rects[0]);
    CHECK(converted[1] == rects[1]);

    CHECK_THROWS((nms::opencv::toDetections(rects, std::vector<float>{ 0.5f })),
                 std::invalid_argument);
}

TEST_CASE(TestOpenCvPipeline)
{
    const std::vector<cv::Rect> rects{
        cv::Rect(0, 0, 100, 100),
        cv::Rect(10, 10, 100, 100),
        cv::Rect(500, 500, 50, 50),
    };
    const std::vector<float> scores{ 0.9f, 0.8f, 0.7f };
    const std::vector<nms::Detection> detections =
        nms::opencv::toDetections(rects, scores);

    nms::NmsOptions options;
    options.iouThreshold = 0.3;
    const std::vector<nms::Detection> kept = nms::nms(detections, options);
    const std::vector<cv::Rect> keptRects = nms::opencv::toCvRects(kept);

    CHECK_EQ(keptRects.size(), 2u);
    CHECK(keptRects[0] == rects[0]);
    CHECK(keptRects[1] == rects[2]);
}
